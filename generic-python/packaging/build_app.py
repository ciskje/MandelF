#!/usr/bin/env python
# Build self-contained (one-dir) multipiattaforma per l'app Mandelbrot.
# Ordine: icona -> PyInstaller (mandelbrot.spec) -> post (verifica + zip).
#   Windows: python build_app.py   -> app su disco di sistema + zip nel progetto
#   macOS  : python build_app.py   -> app su disco di sistema + .dmg nel progetto
# Nota: il runtime CUDA NON e' incluso; la GPU CUDA funziona solo se l'utente ha
# installato driver NVIDIA + runtime CUDA (trovati da cupy via cuda-pathfinder).
# La GPU Vulkan (wgpu/wgpu-native, AMD/NVIDIA/Intel) E' invece bundled e funziona
# out-of-the-box.
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
IS_WIN32 = (sys.platform == "win32")
IS_DARWIN = (sys.platform == "darwin")
# Workpath PyInstaller (build/) e output app (dist/) sul DISCO DI SISTEMA (temp
# utente), NON nel progetto (che puo' stare su una share di rete, dove la build
# e' lenta). Sul progetto/NAS resta SOLO lo zip (Windows).
WORKDIR = os.path.join(tempfile.gettempdir(), "mandelbrot_build")
DISTDIR = os.path.join(tempfile.gettempdir(), "mandelbrot_dist")
DMGDIR = os.path.join(tempfile.gettempdir(), "mandelbrot_dmg")
# Regola generale: su dist/ (progetto/NAS) tenere le ultime KEEP_N versioni
# PER PIATTAFORMA (win64.zip e macos.dmg separatamente); le piu' vecchie
# vengono rimosse automaticamente a fine build. KEEP_N = 2: sempre e solo
# le ultime 2 per piattaforma-linguaggio (regola standing, vedi root AGENTS.md).
KEEP_N = 2

with open(os.path.join(HERE, "..", "source", "mandel.py"), encoding="utf-8") as _f:
    _head = _f.read(4096)
VERSION = re.search(r"VERSIONE:\s*([\d.]+)", _head).group(1)


def run(cmd, **kw):
    print("+", " ".join(cmd), flush=True)
    return subprocess.run(cmd, cwd=HERE, **kw)


def fail(msg):
    print("ERRORE:", msg, file=sys.stderr)
    sys.exit(1)


def keep_last_n_dist(n, d):
    # Tieni le ultime n versioni (X.Y.Z) PER PIATTAFORMA dei distributivi
    # in dist/; rimuovi gli artefatti delle versioni piu' vecchie.
    if not os.path.isdir(d):
        return
    items = []
    for fn in os.listdir(d):
        # v6.0: accetta anche versioni a 2 parti (es. v6.0 oltre a X.Y.Z);
        # il patch mancante vale 0 ai fini dell'ordinamento.
        m = re.match(r"mandelf-python-v?(\d+)\.(\d+)(?:\.(\d+))?-(win64|arm64)\.", fn, re.IGNORECASE)
        if m:
            ver = (int(m.group(1)), int(m.group(2)), int(m.group(3) or 0))
            plat = m.group(4).lower()
            items.append((ver, fn, plat))
    if not items:
        print("cleanup dist/: nessun artefatto versionato")
        return
    keep = set()
    for plat in set(p for _, _, p in items):
        plat_items = sorted([(v, fn) for v, fn, p in items if p == plat],
                           key=lambda x: x[0], reverse=True)
        for _, fn in plat_items[:n]:
            keep.add(fn)
    removed = [fn for _, fn, _ in items if fn not in keep]
    for fn in removed:
        os.remove(os.path.join(d, fn))
    if removed:
        print("cleanup dist/: rimosse", ", ".join(sorted(removed)))
    else:
        print("cleanup dist/: ok (%d per piattaforma trattenute)" % n)


# 1) Icona (icon_src.png + mandelbrot.ico + mandelbrot.icns su macOS) via motore CPU di mandel.py
r = run([sys.executable, os.path.join(HERE, "make_icon.py")])
if r.returncode != 0:
    fail("make_icon.py non riuscita")
if not os.path.isfile(os.path.join(HERE, "mandelbrot.ico")):
    fail("mandelbrot.ico non generata")
if IS_DARWIN and not os.path.isfile(os.path.join(HERE, "mandelbrot.icns")):
    fail("mandelbrot.icns non generata (serve sips su macOS)")

# 2) PyInstaller (ricetta mandelbrot.spec) — workpath (build/) e distpath (app)
#    su disco di sistema; l'app NON finisce sul NAS/progetto
print("Workpath (build/):", WORKDIR, flush=True)
print("Distpath (app):  ", DISTDIR, flush=True)
r = run([sys.executable, "-m", "PyInstaller", "--noconfirm", "--clean",
         "--workpath", WORKDIR, "--distpath", DISTDIR,
         os.path.join(HERE, "mandelbrot.spec")])
if r.returncode != 0:
    fail("PyInstaller non riuscito")

# 3) Post-build
if IS_WIN32:
    app_dir = os.path.join(DISTDIR, "MandelF")
    exe = os.path.join(app_dir, "MandelF.exe")
    if not os.path.isfile(exe):
        fail("app non trovata dopo la build (distpath=%s)" % DISTDIR)
    # Zip sul progetto/NAS: l'app resta sul disco di sistema, sul NAS va solo lo zip
    out_dir = os.path.join(HERE, "..", "..", "windows-python", "dist")
    os.makedirs(out_dir, exist_ok=True)
    base = os.path.join(out_dir, "MandelF-python-%s-win64" % VERSION)
    if os.path.exists(base + ".zip"):
        os.remove(base + ".zip")
    zip_path = shutil.make_archive(base, "zip",
                                   root_dir=DISTDIR, base_dir="MandelF")
    print("OK: app =", app_dir, "(disco di sistema)")
    print("OK: exe =", exe)
    print("OK: zip =", zip_path, "(progetto/NAS)")
elif IS_DARWIN:
    app = os.path.join(DISTDIR, "MandelF.app")
    if not os.path.isdir(app):
        fail("app non trovata dopo la build (distpath=%s)" % DISTDIR)
    run(["codesign", "--force", "--deep", "--sign", "-", app])
    # DMG: staging in temp (app + link /Applications per il drag-and-drop),
    # poi .dmg sul progetto/NAS. L'app e le intermedie restano sul disco di sistema.
    if os.path.isdir(DMGDIR):
        shutil.rmtree(DMGDIR)
    os.makedirs(DMGDIR)
    shutil.copytree(app, os.path.join(DMGDIR, "MandelF.app"), symlinks=True)
    os.symlink("/Applications", os.path.join(DMGDIR, "Applications"))
    out_dir = os.path.join(HERE, "..", "..", "macos-python", "dist")
    os.makedirs(out_dir, exist_ok=True)
    dmg_name = "MandelF-python-%s-arm64.dmg" % VERSION
    # DMG nasce sul disco di sistema, sul NAS va solo la copia finale
    dmg_tmp = os.path.join(tempfile.gettempdir(), dmg_name)
    if os.path.exists(dmg_tmp):
        os.remove(dmg_tmp)
    run(["hdiutil", "create", "-volname", "MandelF-python", "-srcfolder", DMGDIR,
         "-ov", "-format", "UDZO", dmg_tmp])
    shutil.copyfile(dmg_tmp, os.path.join(out_dir, dmg_name))
    os.remove(dmg_tmp)
    if os.path.isdir(DMGDIR):
        shutil.rmtree(DMGDIR)
    print("OK: app =", app, "(disco di sistema)")
    print("OK: dmg =", os.path.join(out_dir, dmg_name), "(progetto/NAS)")
else:
    fail("piattaforma non supportata per la build: %s" % sys.platform)

# 4) Cleanup dist/ (progetto/NAS): regola generale, tenere solo le ultime KEEP_N versioni
keep_last_n_dist(KEEP_N, out_dir)
