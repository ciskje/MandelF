"""Mandelbrot v7.7.1 - pacchetto (ex mandel.py single-file).
STORICO completo: `git log --oneline`. Qui solo le ultime 10 voci
(lette da Help -> Novita` recenti...).
"""
VERSION = "7.8.0"

HISTORY = (
    ("7.8.0", "2026-12-08", "Export preset 0 = 4K con proporzioni dello schermo (lato lungo 3840, pronto per wallpaper; ex 'vista corrente'); _display_4k() da winfo_screenwidth/height."),
    ("7.7.1", "2026-12-08", "Headless --shot con progress shot N% su stderr (parita' macos-swift 7.7.2 / linux-c --diag): CPU f64, AA via box-filter come l'export; progress() in compute_cpu/engine.compute (False = cancella)."),
    ("7.7.0", "2026-12-07", "Fase 2 (coherence audit): Julia mode (z0=pixel, c fissa, mai early-out) su CPU/Numba/CUDA/Metal/Vulkan + menu View (Back/Forward history 200, Julia Ctrl+J + click-set-c, favoriti in zone/) + menu Generate (screenshot, zoom-video MP4, back-to-set 120f) + dialog log/diagnostics; zone/config con stato Julia; 25 nuove chiavi EFIGS."),
    ("7.6.0", "2026-12-06", "Parity/coerenza windows-c: toolbar ordine SPEC (Reset/Bench/Iter/Auto/Palette/AA + Motore/Precisione/GPU); spinner MI 50...50000 passo 50, +/- = ±50; radio precisione; export wallpaper; Benchmark in File; palette dropdown; ordine File; hint + tooltip; S/frecce/Ctrl+O/F1; drag 5px, wheel 0.7/1.43; deviazioni in QUESTIONS.md."),
    ("7.4.0", "2026-12-06", "EFIGS: interfaccia in 5 lingue (menu, toolbar, status, dialoghi, benchmark, verifica, help) con tabelle l10n.py, selettore Lingua nel menu Help, rilevamento lingua di sistema, chiave config language (default auto)."),
    ("7.3.2", "2026-10-17", "Palette allineate a SPEC §2.4 normativa (stessi 7x5 stop degli altri env + ocean/violet/desert/forest nuove) e smooth 1-based come SPEC §2.1 (it conta gli update); mapping t=(smooth/mi)^0.35 e LUT 256 invariati. Python-vs-Swift: 0.3 LSB medi."),
    ("7.3.1", "2026-10-17", "Refactor ponytail-audit: rimossi ~1266 righe/-1 dipendenza senza cambio comportamento (dead code, wrapper, duplicati, scalar tail condivise, dialog chrome condiviso, short-name/latch unificati)."),
    ("7.3.0", "2026-09-04", "Config in cartella nascosta ~/.mandelbrot/ (prima ~/mandelbrot/), con migrazione automatica one-shot della vecchia config.json (vecchia cartella non toccata)."),
    ("7.2.1", "2026-09-04", "Benchmark senza hang infinito: timeout Metal 30 s (completed-handler con deadline invece di waitUntilCompleted bloccante; i valori status() grezzi non sono stabili tra versioni macOS) + deadline per-rendering (Metal 35 s, CPU 180 s); esiti/ambiente del benchmark in bench.log (nella cartella config); Help Informazioni mostra l'OS."),
    ("7.2.0", "2026-09-04", "Benchmark GPU a 4x area (2x per lato) con rps normalizzato x4 + pre-warmup pre-finestra; CPU 1x invariato; storici GPU rimesurati col metodo 4x; 'codice di sicurezza' ora 'codice di autenticità'; modalità standard/esperta memorizzata in config."),
    ("7.1.6", "2026-09-04", "Diagnostica split onesta: 'parity mai eseguita' se mai calibrato, 'in corso' solo durante la calibrazione."),
    ("7.1.5", "2026-09-04", "Cursore wait su root+canvas (su macOS il solo root non si vedeva sul canvas e restava appeso fino al movimento del mouse)."),
)

# Compat: make_icon.py e vecchi `import mandel` usano questi nomi.
from .config import CX0, CY0, HALF0, MI0, auto_mi  # noqa: F401
from .state import apply_palette  # noqa: F401
from .cpu import compute_cpu  # noqa: F401
