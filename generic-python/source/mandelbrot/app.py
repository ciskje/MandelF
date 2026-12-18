"""UI Tkinter: MandelbrotApp + main (pipeline, file, foto, benchmark)."""
import tkinter as tk
import tkinter.filedialog
import tkinter.messagebox
import tkinter.font as tkfont
import tkinter.ttk as ttk
import threading
import queue
import math
import os
import sys
import json
import io
import tempfile
import time
import csv
from datetime import datetime, timezone
import numpy as np
from PIL import Image, ImageTk
from . import state as S
from . import VERSION, HISTORY
try:
    from ._buildnum import BUILD
except Exception:
    BUILD = 0
from .l10n import _, set_lang, get_code, CODES, NAMES
from .config import (INIT_W, INIT_H, CX0, CY0, HALF0, MI0,
    MIN_HALF, MIN_DIM, CONFIG_PATH, BENCH, BENCH_REF,
    BENCH_GPU_SCALE, METAL_TIMEOUT_S, BENCH_RENDER_LIMIT_S, ERR_FG,
    auto_mi)
from .palette import PALETTES
from .state import apply_palette
from .mem import _photo_mem_ok
from .engine import (backend, hw_name, compute, _backend_ok,
    _default_backend, _backend_fg, _gpu_supports_f64, set_prec,
    _warmup_active_gpu)
from .cuda import (set_cuda_device, set_cuda_split,
    _cuda_split_ready, _cuda_calibrate_split, _cuda_split_diag,
    _cuda_short_name, _cuda_label)
from .vulkan import set_vulkan_adapter, _vulkan_short_name, _vulkan_label
from .cpu import _numba_diag
from .expert import make_code, verify_code, fmt_code


class CancelledExport(Exception):
    """Internal: the export worker was cancelled (or superseded) and its
    partial result must be discarded, like a stale photo frame."""


def parse_custom_size(wtxt, htxt):
    """(W, H) for strict custom export sizes (SPEC §6.2: integers
    320..16384 on both sides), or None when invalid."""
    try:
        w, h = int(str(wtxt).strip()), int(str(htxt).strip())
    except (ValueError, TypeError):
        return None
    if 320 <= w <= 16384 and 320 <= h <= 16384:
        return w, h
    return None


def wheel_zoom_in_factor(delta):
    """Zoom-in factor for a wheel delta (SPEC §5.5; f multiplies zoom-in,
    i.e. half /= f, so wheel up (delta > 0) gives f > 1).

    Discrete wheel steps (multiples of 120) keep the historical
    1.43 / 0.7 per notch. Continuous deltas from precision trackpads
    scale smoothly: the scale factor is 0.7^(delta/120), i.e. the
    zoom-in factor is 0.7^(-delta/120) - a flood of small deltas sums
    to the same total zoom instead of one full notch per event."""
    if delta == 0:
        return 1.0
    if delta % 120 == 0:
        return (1.43 if delta > 0 else 0.7) ** abs(delta // 120)
    return 0.7 ** (-delta / 120.0)


class Tooltip:
    """Minimal hover tooltip (Tk has no native tooltips; menu items cannot
    carry them — recorded SPEC deviation). The text is resolved live through
    l10n so language switches apply."""

    def __init__(self, owner, widget, key, delay=400):
        self.owner = owner
        self.widget = widget
        self.key = key
        self.delay = delay
        self.tip = None
        self._after = None
        widget.bind("<Enter>", self._schedule, add="+")
        widget.bind("<Leave>", self._hide, add="+")
        widget.bind("<ButtonPress>", self._hide, add="+")

    def _schedule(self, _e=None):
        self._hide()
        try:
            self._after = self.owner.root.after(self.delay, self._show)
        except Exception:
            pass

    def _show(self):
        self._hide()
        try:
            x, y = self.widget.winfo_pointerxy()
            self.tip = tk.Toplevel(self.owner.root)
            self.tip.wm_overrideredirect(True)
            self.tip.wm_geometry(f"+{x + 14}+{y + 10}")
            tk.Label(self.tip, text=_(self.key), background="#ffffe1",
                     relief="solid", borderwidth=1,
                     font=("TkDefaultFont", 9)).pack()
        except Exception:
            self.tip = None

    def _hide(self, _e=None):
        if self._after is not None:
            try:
                self.owner.root.after_cancel(self._after)
            except Exception:
                pass
            self._after = None
        if self.tip is not None:
            try:
                self.tip.destroy()
            except Exception:
                pass
            self.tip = None


class MandelbrotApp:
    # ---------------- Costruzione UI ----------------
    def __init__(self, root):
        self.root = root
        self._setup_fonts()
        self.language = "auto"
        set_lang("auto")
        self._i18n = []
        self._tips = []
        self.cx, self.cy, self.half = CX0, CY0, HALF0
        self.mi = MI0
        self.mi_auto = False
        self.view_file = None
        self._exp_custom_w = self._exp_custom_h = 0  # last custom export size (persisted)
        self._frame_w = self._frame_h = 0  # screenshot frame guide size, 0 = off
        self._frame_rect = None
        self._frame_var = tk.StringVar(value="")
        self.bench = dict(BENCH)
        # v7.7.0 fase 2: history viste (Back/Forward, max 200,
        # push azzera forward) + animazione back-to-set in corso.
        self._back = []
        self._fwd = []
        self._anim = None
        self._build_toolbar()
        self._build_canvas_status()
        self._bind_events()
        self._start_pipeline()
        self._refresh_title()
        if self.load_config():
            self.request_render(_("q.config"))
        else:
            self.request_render(_("q.init"))
        self._apply_static_texts()

    # i18n: register a widget whose text follows the language (SPEC 5.13).
    def _T(self, cls, parent, key, **kw):
        w = cls(parent, text=_(key), **kw)
        self._i18n.append((w, key))
        return w

    def _tip(self, widget, key):
        """Register a hover tooltip (kept alive with the widget)."""
        self._tips.append(Tooltip(self, widget, key))
        return widget

    def _apply_static_texts(self):
        for w, key in self._i18n:
            try:
                w.config(text=_(key))
            except Exception:
                pass
        self._refresh_palette_menu()
        self._build_menu()
        self._refresh_gpu_menu()
        self._refresh_title()

    def apply_language(self, code):
        self.language = code if code in ("auto",) + tuple(CODES) else "auto"
        set_lang(self.language)
        self.save_config()
        self._apply_static_texts()
        self.request_render(_("q.lang"))

    def _setup_fonts(self):
        # UI piu leggibile: ingrandisce il font default di tutti i widget
        # (checkbutton, etichette, pulsanti, menu) preservando la famiglia nativa
        for _fn in ("TkDefaultFont", "TkTextFont", "TkMenuFont"):
            try:
                tkfont.nametofont(_fn).config(size=13)
            except Exception:
                pass

    def _build_toolbar(self):
        self.canvas = tk.Canvas(self.root, width=INIT_W, height=INIT_H, bg="black", highlightthickness=0, cursor="crosshair")
        # --- riga 0 (ordine SPEC §5.2) ---
        self.ctl = tk.Frame(self.root)
        self.ctl.pack(fill="x")
        self.home_btn = self._T(tk.Button, self.ctl, "m.home", command=self.back_to_set)
        self.home_btn.pack(side="left", padx=(8, 2), pady=3)
        self._tip(self.home_btn, "t.home")
        self.reset_btn = self._T(tk.Button, self.ctl, "m.reset", command=self.reset)
        self.reset_btn.pack(side="left", padx=(8, 2), pady=3)
        self._tip(self.reset_btn, "t.reset")
        self.bench_btn = self._T(tk.Button, self.ctl, "m.bench", command=self.run_benchmark)
        self.bench_btn.pack(side="left", padx=2, pady=3)
        self._tip(self.bench_btn, "t.bench")
        mif = tk.Frame(self.ctl)
        mif.pack(side="left", padx=12)
        self._T(tk.Label, mif, "m.iter").pack(side="left")
        # v7.6.0: spinner SPEC §5.2 (50...50000 passo 50; prima entry +
        # ±1000). Frecce integrate + Invio/FocusOut; vedi _commit_mi_entry.
        self.mi_entry = tk.Spinbox(mif, from_=50, to=50000, increment=50,
                                   width=7, justify="right",
                                   command=self._commit_mi_entry)
        self.mi_entry.pack(side="left", padx=2, pady=3)
        self._tip(self.mi_entry, "t.iter")
        self.mi_entry.bind("<Return>", self._commit_mi_entry)
        self.mi_entry.bind("<FocusOut>", self._commit_mi_entry)
        self.mi_auto_var = tk.BooleanVar(value=False)
        self.auto_btn = self._T(tk.Checkbutton, mif, "m.auto", variable=self.mi_auto_var,
                                 command=self.toggle_auto_mi)
        self.auto_btn.pack(side="left", padx=2, pady=3)
        self._tip(self.auto_btn, "t.auto")
        self._update_mi_label()
        pl = tk.Frame(self.ctl)
        pl.pack(side="left", padx=12)
        self._T(tk.Label, pl, "m.palette").pack(side="left")
        # v7.6.0: dropdown dal registro PALETTES (ordine = indice kernel),
        # parita' SPEC §5.2 con windows-c (prima un pulsante per palette).
        # Voci ricostruite a ogni lingua (nomi interni stabili).
        self.pal_var = tk.StringVar()
        self.pal_menu = tk.OptionMenu(pl, self.pal_var, "")
        self.pal_menu.pack(side="left", padx=2, pady=3)
        self._tip(self.pal_menu, "t.palette")
        self._refresh_palette_menu()
        # v7.6.0: dropdown AA stile SPEC §5.2 (label "AA:", valori
        # 1x/2x/4x/8x; prima scala "1x1..8x8"): il comportamento resta la
        # scala persistente (NxN = antialiasing di tutti i full successivi).
        self._T(tk.Label, self.ctl, "m.aa").pack(side="left", padx=(12, 2), pady=3)
        self.recalc_var = tk.StringVar(value="1x")
        self.recalc_menu = tk.OptionMenu(self.ctl, self.recalc_var,
                                         "1x", "2x", "4x", "8x")
        self.recalc_menu.pack(side="left", padx=2, pady=3)
        self._tip(self.recalc_menu, "t.scale")
        self.recalc_btn = self._T(tk.Button, self.ctl, "m.ricalcola", command=self.recalc_scaled)
        self.recalc_btn.pack(side="left", padx=2, pady=3)
        self._tip(self.recalc_btn, "t.recalc")
        self.recalc_var.trace_add("write", lambda *_: self.recalc_scaled())
        # --- riga 1: motore / precisione / GPU ---
        self.btns = tk.Frame(self.root)
        self.btns.pack(fill="x")
        bk = tk.Frame(self.btns)
        bk.pack(side="left", padx=(8, 12))
        self._T(tk.Label, bk, "m.motore").pack(side="left")
        # v5.6.0: 4 radio (CPU/CUDA/Metal/Vulkan) nel MESSIMO frame = gruppo
        # radio unico (Tkinter li raggruppa da solo, senza 'variable'). I
        # backend non disponibili restano visibili ma DISABILITATI (grigi).
        self.backend_btns = {}
        for _be in ("cpu", "cuda", "metal", "vulkan"):
            _b = tk.Radiobutton(bk, text=_be.capitalize(), value=_be,
                               command=lambda b=_be: self.set_backend(b))
            _b.pack(side="left", padx=2, pady=3)
            self._tip(_b, f"t.{_be}")
            self.backend_btns[_be] = _b
        for _be, _b in self.backend_btns.items():
            if not _backend_ok(_be):
                _b.config(state="disabled")
        self.backend_btns[S._ACTIVE].select()
        pc = tk.Frame(self.btns)
        pc.pack(side="left", padx=12)
        self._T(tk.Label, pc, "m.prec").pack(side="left")
        # v7.6.0: radio vere a gruppo unico (prima checkbutton con mutua
        # esclusione manuale); label 32/64 come SPEC §5.2 (i valori
        # interni restano f32/f64 per backend()/config/bench).
        self.prec_var = tk.StringVar(value=S._PREC)
        self.f32_btn = tk.Radiobutton(pc, text="32", value="f32",
                                      variable=self.prec_var,
                                      command=lambda: self.set_precision("f32"))
        self.f32_btn.pack(side="left", padx=2, pady=3)
        self._tip(self.f32_btn, "t.32")
        self.f64_btn = tk.Radiobutton(pc, text="64", value="f64",
                                      variable=self.prec_var,
                                      command=lambda: self.set_precision("f64"))
        self.f64_btn.pack(side="left", padx=2, pady=3)
        self._tip(self.f64_btn, "t.64")
        # v5.4.0: la disponibilita' di f64 dipende dallo slot GPU corrente
        # (Metal fa f64 via DS; CUDA senza kernel f64 no). Stato dinamico: si
        # aggiorna a ogni cambio di motore (vedi _sync_precision_buttons).
        self._sync_precision_buttons()
        # v5.9.0/v5.9.2: dropdown scelta GPU: contenuto per motore attivo
        # (device CUDA / adapter Vulkan), visibile solo se > 1.
        self.gpu_var = None
        self.gpu_menu = None
        self.gpu_cal_btn = None
        self.gpu_frame = tk.Frame(self.btns)
        self._T(tk.Label, self.gpu_frame, "m.gpu").pack(side="left")
        self._refresh_gpu_menu()

    def _build_canvas_status(self):
        # --- barra accento, canvas al centro, status in fondo ---
        self.accent = tk.Frame(self.root, height=3, bg=_backend_fg())
        self.accent.pack(fill="x")
        self.canvas.pack(fill="both", expand=True)
        sframe = tk.Frame(self.root)
        sframe.pack(fill="x")
        self.status = tk.Label(sframe, text=_("m.status0"))
        self.status.pack(side="left", fill="x", expand=True)
        # v7.6.0: hint statico (parita' SPEC §5.2 con windows-c).
        self._T(tk.Label, sframe, "m.hint",
                foreground="#6e6e6e", font=("TkDefaultFont", 8)).pack(side="right")

    def _build_menu(self):
        # macOS (SPEC §1.6): Cmd stands for Ctrl in shortcut labels.
        def L(key):
            txt = _(key)
            if sys.platform == "darwin":
                txt = txt.replace("Ctrl+", "Cmd+").replace("Strg+", "Cmd+")
            return txt
        def ACC(s):
            return ("Cmd+" + s[5:]) if sys.platform == "darwin" else s
        if getattr(self, "menu", None) is not None:
            try:
                self.menu.destroy()
            except Exception:
                pass
        self.menu = tk.Menu(self.root)
        self.mfile = tk.Menu(self.menu, tearoff=0)
        self.mfile.add_command(label=L("m.loadzone"), command=self.load_zone_as, accelerator=ACC("Ctrl+O"))
        self.mfile.add_command(label=L("m.savezone"), command=self.save_zone, accelerator=ACC("Ctrl+S"))
        self.save_zone_entry = self.mfile.index(tk.END)
        self.mfile.add_command(label=L("m.savezoneas"), command=self.save_zone_as)
        self.mfile.add_separator()
        self.mfile.add_command(label=L("m.saveimg"), command=self.save_image_direct, accelerator=ACC("Ctrl+Shift+S"))
        self.mfile.add_separator()
        self.mfile.add_command(label=L("m.benchmark"), command=self.run_benchmark, accelerator=ACC("Ctrl+B"))
        self.mfile.add_separator()
        self.mfile.add_command(label=L("m.exit"), command=self.on_exit)
        self.menu.add_cascade(label=L("m.file"), menu=self.mfile)
        # Menu Edit uniforme tra piattaforme (SPEC §5.3): Undo/Redo qui,
        # mai duplicati anche in View (Back/Forward restano in View).
        self.medit = tk.Menu(self.menu, tearoff=0)
        self.medit.add_command(label=L("m.undo"), command=self.go_back, accelerator=ACC("Ctrl+Z"))
        self.medit.add_command(label=L("m.redo"), command=self.go_forward, accelerator=ACC("Ctrl+Shift+Z"))
        self.medit.add_separator()
        self.medit.add_command(label=L("m.cut"), command=lambda: self._edit_virtual("<<Cut>>"))
        self.medit.add_command(label=L("m.copy"), command=lambda: self._edit_virtual("<<Copy>>"))
        self.medit.add_command(label=L("m.paste"), command=lambda: self._edit_virtual("<<Paste>>"))
        self.medit.add_command(label=L("m.selectall"), command=lambda: self._edit_virtual("<<SelectAll>>"))
        self.menu.add_cascade(label=L("m.edit"), menu=self.medit)
        # v7.7.0 fase 2: View (history + Julia + favorites) e Generate
        # (screenshot + back-to-set). Ricostruite a ogni lingua in
        # _apply_static_texts via _build_menu.
        self.mview = tk.Menu(self.menu, tearoff=0)
        self.mview.add_command(label=L("m.back"), command=self.go_back, accelerator="Alt+Left")
        self.mview.add_command(label=L("m.forward"), command=self.go_forward, accelerator="Alt+Right")
        self.mview.add_separator()
        self.julia_var = tk.BooleanVar(value=S._JULIA)
        self.mview.add_checkbutton(label=L("m.julia"), variable=self.julia_var,
                                   command=self.toggle_julia, accelerator=ACC("Ctrl+J"))
        self.mview.add_command(label=L("m.aspect"), command=self.match_screen_aspect,
                               accelerator=ACC("Ctrl+T"))
        self.mview.add_separator()
        self.mframe = tk.Menu(self.mview, tearoff=0)
        self.mframe.add_radiobutton(label=L("m.frameoff"), variable=self._frame_var,
                                    value="",
                                    command=lambda: self._set_frame_choice(""))
        for _lab, _fw, _fh in self._size_choices():
            self.mframe.add_radiobutton(label=_lab, variable=self._frame_var,
                                        value=_lab,
                                        command=lambda l=_lab: self._set_frame_choice(l))
        self.mview.add_cascade(label=L("m.frame"), menu=self.mframe)
        self.mview.add_separator()
        self.mview.add_command(label=L("m.savefav"), command=self.save_favorite, accelerator=ACC("Ctrl+D"))
        self.mfav = tk.Menu(self.mview, tearoff=0)
        self.mview.add_cascade(label=L("m.favzones"), menu=self.mfav)
        self.mdelfav = tk.Menu(self.mview, tearoff=0)
        self.mview.add_cascade(label=L("m.delfav"), menu=self.mdelfav)
        self.mfav.configure(postcommand=self._rebuild_fav)
        self.mdelfav.configure(postcommand=self._rebuild_fav)
        self.menu.add_cascade(label=L("m.view"), menu=self.mview)
        self.mgen = tk.Menu(self.menu, tearoff=0)
        self.mgen.add_command(label=L("m.shot"), command=self.save_png, accelerator=ACC("Ctrl+Shift+E"))
        self.mgen.add_command(label=L("m.video"), command=self.zoom_video, accelerator=ACC("Ctrl+Shift+V"))
        self.mgen.add_separator()
        self.mgen.add_command(label=L("m.backset"), command=self.back_to_set, accelerator=ACC("Ctrl+Shift+R"))
        self.menu.add_cascade(label=L("m.generate"), menu=self.mgen)
        self.mhelp = tk.Menu(self.menu, tearoff=0)
        self.mhelp.add_command(label=L("m.instr"), command=self.show_help)
        self.mhelp.add_command(label=L("m.recent"), command=self.show_recent)
        self.mhelp.add_command(label=L("m.verify"), command=self.show_verify)
        self.mhelp.add_command(label=L("m.log"), command=self.show_log)
        self.mlang = tk.Menu(self.mhelp, tearoff=0)
        self.lang_var = tk.StringVar(value=get_code())
        self.mlang.add_command(label=L("m.langsys"), command=lambda: self.apply_language("auto"))
        for _code, _name in zip(CODES, NAMES):
            self.mlang.add_radiobutton(label=_name, variable=self.lang_var, value=_code,
                                       command=lambda c=_code: self.apply_language(c))
        self.mhelp.add_cascade(label=L("m.lingua"), menu=self.mlang)
        self.mhelp.add_separator()
        self.mhelp.add_command(label=L("m.about"), command=self.show_about, accelerator="F1")
        self.menu.add_cascade(label=L("m.help"), menu=self.mhelp)
        self.root.config(menu=self.menu)
        self.root.protocol("WM_DELETE_WINDOW", self.on_exit)
        self._update_save_zone_state()
        self._refresh_nav_state()

    def _update_save_zone_state(self):
        # "Salva zona" e' disponibile solo se esiste gia' un nome/file di zona
        # (view_file); altrimenti va prima definito con "Salva zona con nome..."
        # o con "Carica zona...".
        state = "normal" if self.view_file else "disabled"
        self.mfile.entryconfig(self.save_zone_entry, state=state)
        self._refresh_nav_state()

    # ---------------- History / Julia / favorites / back-to-set / log (v7.7.0, fase 2)
    def _zone(self):
        return dict(cx=self.cx, cy=self.cy, half=self.half, mi=self.mi,
                    mi_auto=self.mi_auto, julia=S._JULIA, jcx=S._JCX,
                    jcy=S._JCY)

    def _apply_zone(self, z, msg):
        try:
            self.cx = float(z["cx"])
            self.cy = float(z["cy"])
            self.half = max(float(z["half"]), MIN_HALF)
            self.mi = min(50000, max(50, int(z.get("mi", self.mi))))
            self.mi_auto = bool(z.get("mi_auto", self.mi_auto))
            S._JULIA = bool(z.get("julia", False))
            S._JCX = float(z.get("jcx", -0.7))
            S._JCY = float(z.get("jcy", 0.27015))
        except (TypeError, ValueError, KeyError) as ex:
            self._err(_("st.zloaderr") + str(ex))
            return
        S._GEN[0] += 1
        try:
            self.julia_var.set(S._JULIA)
        except Exception:
            pass
        self.mi_auto_var.set(self.mi_auto)
        self._update_mi_label()
        self._refresh_nav_state()
        self.request_render(msg)

    def _capture_snapshot(self, z):
        # Snapshot PNG dell'immagine mostrata dentro l'entry di cronologia
        # (cap 32 totali, solo memoria): Undo/Redo e Back/Forward la
        # ripristinano senza re-render, utile per confrontare
        # motori/precisioni a parita' di zona. Mai serializzato su file
        # zona (_write_zone scrive solo i campi espliciti).
        img = getattr(self, "pil", None)
        if img is None:
            return
        try:
            buf = io.BytesIO()
            img.save(buf, "PNG")
        except Exception:
            return
        z["_png"] = buf.getvalue()
        z["_label"] = backend()

    def _prune_snapshots(self):
        def _n():
            return (sum(1 for e in self._back if e.get("_png"))
                    + sum(1 for e in self._fwd if e.get("_png")))
        for _stack in (self._back, self._fwd):
            for _e in _stack:
                if _n() <= 32:
                    return
                _e.pop("_png", None)
                _e.pop("_label", None)

    def _restore_snapshot(self, z):
        png = z.get("_png")
        if not png:
            return False
        label = z.get("_label", "")
        if self._full_timer is not None:
            try:
                self.root.after_cancel(self._full_timer)
            except Exception:
                pass
            self._full_timer = None
        self._gen += 1
        S._GEN[0] = self._gen
        try:
            img = Image.open(io.BytesIO(png)).convert("RGB")
        except Exception:
            return False
        self._show(img, _("q.back"))
        self.status.config(text=self.status.cget("text") + f" \u00b7 {label}")
        return True

    def push_history(self):
        _z = self._zone()
        self._capture_snapshot(_z)
        self._back.append(_z)
        if len(self._back) > 200:
            del self._back[0]
        self._fwd.clear()
        self._prune_snapshots()
        self._refresh_nav_state()

    def go_back(self):
        if not self._back:
            return
        _cur = self._zone()
        self._capture_snapshot(_cur)
        self._fwd.append(_cur)
        _z = self._back.pop()
        self._prune_snapshots()
        self._apply_zone(_z, _("q.back"))
        self._restore_snapshot(_z)

    def go_forward(self):
        if not self._fwd:
            return
        _cur = self._zone()
        self._capture_snapshot(_cur)
        self._back.append(_cur)
        _z = self._fwd.pop()
        self._prune_snapshots()
        self._apply_zone(_z, _("q.fwd"))
        self._restore_snapshot(_z)

    def _edit_virtual(self, ev):
        # Cut/Copy/Paste/Select All del menu Edit: evento virtuale sul
        # widget col focus (Entry/Text lo gestiscono, altrove no-op).
        try:
            w = self.root.focus_get()
            if w is not None:
                w.event_generate(ev)
        except Exception:
            pass

    def match_screen_aspect(self):
        # SPEC §5.3 (Ctrl+T): ridimensiona la finestra all'aspect dello
        # schermo corrente (WYSIWYG per l'export 4K), area invariata.
        w, h = self.root.winfo_width(), self.root.winfo_height()
        sw, sh = self.root.winfo_screenwidth(), self.root.winfo_screenheight()
        if w <= 1 or h <= 1 or sw <= 0 or sh <= 0:
            return
        area = w * h
        nw = max(64, min(sw, int((area * sw / sh) ** 0.5)))
        nh = max(64, min(sh, int(area / nw)))
        self.root.geometry(f"{nw}x{nh}")
        self.status.config(text=_("s.aspect"))

    def _refresh_nav_state(self):
        try:
            self.mview.entryconfig(0, state="normal" if self._back else "disabled")
            self.mview.entryconfig(1, state="normal" if self._fwd else "disabled")
            self.medit.entryconfig(0, state="normal" if self._back else "disabled")
            self.medit.entryconfig(1, state="normal" if self._fwd else "disabled")
        except Exception:
            pass

    def toggle_julia(self):
        self.set_julia(not S._JULIA)

    def set_julia(self, on):
        if bool(on) == S._JULIA:
            try:
                self.julia_var.set(S._JULIA)
            except Exception:
                pass
            return
        self.push_history()
        S._JULIA = bool(on)
        S._GEN[0] += 1
        try:
            self.julia_var.set(S._JULIA)
        except Exception:
            pass
        self._refresh_title()
        self.request_render(_("q.julia"))

    @staticmethod
    def zone_dir():
        d = os.path.join(os.path.dirname(CONFIG_PATH), "zone")
        try:
            os.makedirs(d, exist_ok=True)
        except OSError:
            pass
        return d

    def save_favorite(self):
        d = self.zone_dir()
        path = tk.filedialog.asksaveasfilename(
            parent=self.root, title=_("m.savefav"), defaultextension=".json",
            initialdir=d, initialfile="favorite.json",
            filetypes=[(_("ft.json"), "*.json"), (_("ft.all"), "*.*")])
        if not path:
            return
        try:
            # realpath: risolve symlink (niente escape via link) e il
            # commonpath su percorsi reali rifiuta anche `zone-evil/…`.
            base = os.path.realpath(d)
            if os.path.commonpath([base, os.path.realpath(path)]) != base:
                self._err(_("st.favoutside"))
                return
        except Exception as ex:
            self._err(_("st.favoutside") + str(ex))
            return
        if not self._write_zone(path):
            return
        self.status.config(text=_("st.zsaved") + path)

    def _fav_files(self):
        try:
            fs = [f for f in os.listdir(self.zone_dir())
                  if f.lower().endswith(".json")]
            fs.sort(key=str.lower)
            return [os.path.join(self.zone_dir(), f) for f in fs]
        except OSError:
            return []

    def _rebuild_fav(self):
        for m, dele in ((self.mfav, False), (self.mdelfav, True)):
            try:
                m.delete(0, "end")
            except Exception:
                pass
            fs = self._fav_files()
            if not fs:
                try:
                    m.add_command(label=_("m.none"), state="disabled")
                except Exception:
                    pass
                continue
            for p in fs:
                nm = os.path.splitext(os.path.basename(p))[0]
                if dele:
                    m.add_command(label=nm,
                                  command=lambda p=p: self._delete_favorite(p))
                else:
                    m.add_command(label=nm,
                                  command=lambda p=p: self._load_favorite(p))

    def _load_favorite(self, path):
        self._load_zone_from(path)

    def _delete_favorite(self, path):
        try:
            os.remove(path)
        except OSError as ex:
            self._err(_("st.favdelerr") + str(ex))

    def back_to_set(self):
        # Ritorno all'insieme intero in 120 frame @~30fps (SPEC §5.11:
        # scala logaritmica, centro lineare nella scala). Esc interrompe.
        if HALF0 / self.half < 2.0:
            self.status.config(text=_("st.alreadyfull"))
            return
        if self._anim is not None:
            return
        n = 120
        h0, x0, y0 = self.half, self.cx, self.cy
        frames = []
        for i in range(n):
            t = i / (n - 1)
            te = 1.0 - (1.0 - t) ** 3
            h = h0 * (HALF0 / h0) ** te
            f = (h0 - h) / (h0 - HALF0) if h0 != HALF0 else 1.0
            frames.append((h, x0 + (CX0 - x0) * f, y0 + (CY0 - y0) * f))
        self._anim = {"frames": frames, "i": 0}
        self._anim_step()

    def _anim_step(self):
        a = self._anim
        if a is None:
            return
        i = a["i"]
        n = len(a["frames"])
        if i >= n:
            self._anim = None
            self.request_render(_("q.backdone"))
            return
        h, x, y = a["frames"][i]
        self.half, self.cx, self.cy = h, x, y
        a["i"] = i + 1
        self.status.config(text=_("st.backprog").format(i + 1, n))
        self.request_render(_("q.backframe"))
        self._anim_after = self.root.after(33, self._anim_step)

    def _anim_cancel(self):
        if self._anim is None:
            return False
        try:
            self.root.after_cancel(self._anim_after)
        except Exception:
            pass
        self._anim = None
        self.request_render(_("q.backcancel"))
        return True

    # ---------------- Zoom video (§6.3, v7.7.0 fase 2)
    def zoom_video(self):
        # Transizione vista corrente -> insieme intero, N frame con
        # ease-out + MI auto per frame; MP4 via ffmpeg o PNG mantenuti.
        if HALF0 / self.half < 2.0:
            self.status.config(text=_("st.alreadyfull"))
            return
        opts = self._video_ask()
        if opts is None:
            return
        n, fps, k, out, prec = opts
        W, H = self.canvas_size()
        W, H = max(320, W), max(240, H)
        try:
            tmp = tempfile.mkdtemp(prefix="mandelf-video-")
        except Exception as ex:
            self._err("video: %s" % ex)
            return
        prog = tk.Toplevel(self.root)
        prog.title(_("vid.title"))
        prog.resizable(False, False)
        lab = tk.Label(prog, text=_("vid.prog").format(0, n), padx=26, pady=18)
        lab.pack()
        bar = ttk.Progressbar(prog, mode="determinate", maximum=n, length=320)
        bar.pack(padx=26, pady=(0, 10))
        self._video_bar = bar

        def cancel(_e=None):
            self._video_cancel = True
            self._video_prog = None
            try:
                prog.destroy()
            except Exception:
                pass

        prog.bind("<Escape>", cancel)
        prog.protocol("WM_DELETE_WINDOW", cancel)
        tk.Button(prog, text=_("b.cancel"), command=cancel).pack(pady=(0, 14))
        prog.transient(self.root)
        self._video_prog = prog
        self._video_prog_lab = lab
        self._video_cancel = False
        self._video_result = None
        self._video_finished = False
        S.log("video: %d frames %dx%d fps=%d aa=%d -> %s" % (n, W, H, fps, k, tmp))
        threading.Thread(target=self._video_worker,
                         args=(self.cx, self.cy, self.half, W, H, n, fps, k,
                               tmp, out, prec),
                         daemon=True).start()
        self._video_poll()

    def _video_ask(self):
        win, body = self._dialog(_("vid.title"), _("vid.title"))
        row1 = tk.Frame(body)
        row1.pack(fill="x", pady=(2, 8))
        tk.Label(row1, text=_("vid.frames")).pack(side="left")
        f_var = tk.StringVar(value="120")
        tk.OptionMenu(row1, f_var, "60", "120", "240", "480").pack(side="left", padx=(10, 0))
        row2 = tk.Frame(body)
        row2.pack(fill="x", pady=(0, 8))
        tk.Label(row2, text=_("vid.fps")).pack(side="left")
        fps_var = tk.StringVar(value="30")
        tk.OptionMenu(row2, fps_var, "24", "30", "60").pack(side="left", padx=(10, 0))
        row3 = tk.Frame(body)
        row3.pack(fill="x", pady=(0, 12))
        tk.Label(row3, text=_("p.aa")).pack(side="left")
        aa_var = tk.StringVar(value=_("p.asview"))
        tk.OptionMenu(row3, aa_var, _("p.asview"),
                      "1x", "2x", "4x", "8x").pack(side="left", padx=(10, 0))
        row4 = tk.Frame(body)
        row4.pack(fill="x", pady=(0, 12))
        self._T(tk.Label, row4, "m.prec").pack(side="left")
        prec_var = tk.StringVar(value=S._PREC)
        tk.Radiobutton(row4, text="32", value="f32", variable=prec_var).pack(side="left", padx=(10, 2))
        _f64r = tk.Radiobutton(row4, text="64", value="f64", variable=prec_var)
        _f64r.pack(side="left", padx=2)
        if not _gpu_supports_f64():
            _f64r.config(state="disabled")
            if prec_var.get() == "f64":
                prec_var.set("f32")
        btns = tk.Frame(win)
        btns.pack(fill="x", padx=26, pady=(0, 18))

        def go(_e=None):
            win._annullato = False
            win.destroy()

        def cancel(_e=None):
            win._annullato = True
            win.destroy()

        tk.Button(btns, text=_("b.cancel"), command=cancel).pack(side="right")
        exp = tk.Button(btns, text=_("b.go"), command=go)
        exp.pack(side="right", padx=(0, 10))
        win.bind("<Return>", go)
        exp.focus_set()
        if not self._modal(win):
            return None
        try:
            n = int(f_var.get())
            fps = int(fps_var.get())
        except ValueError:
            return None
        if n not in (60, 120, 240, 480) or fps not in (24, 30, 60):
            return None
        a = aa_var.get()
        k = self._recalc_n() if a == _("p.asview") else max(1, min(8, int(a[0])))
        # Path MP4 chiesto subito (main thread: i dialog non vanno nel worker).
        import shutil
        out = None
        if shutil.which("ffmpeg") is not None:
            out = tk.filedialog.asksaveasfilename(
                parent=self.root, title=_("vid.title"),
                defaultextension=".mp4", initialfile="mandelf-zoom.mp4",
                filetypes=[("MP4", "*.mp4"), (_("ft.all"), "*.*")])
            if not out:
                return None
        return n, fps, k, out, prec_var.get()

    def _video_worker(self, cx0, cy0, h0, W, H, n, fps, k, tmp, out, prec=None):
        import shutil
        import subprocess

        try:
            for i in range(n):
                if self._video_cancel:
                    raise CancelledExport()
                t = i / (n - 1)
                te = 1.0 - (1.0 - t) ** 3
                h = h0 * (HALF0 / h0) ** te
                f = (h0 - h) / (h0 - HALF0) if h0 != HALF0 else 1.0
                cx = cx0 + (CX0 - cx0) * f
                cy = cy0 + (CY0 - cy0) * f
                mi = auto_mi(h) if self.mi_auto else self.mi
                img = compute(cx, cy, h, k * W, k * H, mi, prec=prec)
                if k > 1:
                    if img.size != (k * W, k * H):
                        img = img.resize((k * W, k * H), Image.BILINEAR)
                    a = np.asarray(img)
                    small = (a.reshape(H, k, W, k, 3).mean(axis=(1, 3)) + 0.5).astype(np.uint8)
                    img = Image.fromarray(small, "RGB")
                elif img.size != (W, H):
                    img = img.resize((W, H), Image.BILINEAR)
                img.save(os.path.join(tmp, "f%04d.png" % i), "PNG")
                self._video_last = (i + 1, n)
            if out is None:
                self._video_result = ("kept", tmp)
            else:
                ff = shutil.which("ffmpeg")
                if ff is None:
                    self._video_result = ("kept", tmp)
                else:
                    cmd = [ff, "-y", "-framerate", str(fps), "-i",
                           os.path.join(tmp, "f%04d.png"), "-frames:v", str(n),
                           "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2",
                           "-c:v", "libx264", "-pix_fmt", "yuv420p",
                           "-crf", "18", out]
                    # Popen + communicate: a timeout scaduto il figlio va
                    # killato, run() lo abbandonerebbe in background.
                    p = subprocess.Popen(cmd, stdout=subprocess.DEVNULL,
                                         stderr=subprocess.PIPE)
                    try:
                        _, err = p.communicate(timeout=900)
                    except subprocess.TimeoutExpired:
                        p.kill()
                        p.wait()
                        raise RuntimeError("ffmpeg timed out, killed")
                    if p.returncode != 0:
                        tail = err.decode("utf-8", "replace").strip().splitlines()[-10:]
                        raise RuntimeError("ffmpeg: " + " | ".join(tail))
                    shutil.rmtree(tmp, ignore_errors=True)
                    self._video_result = ("done", out)
        except CancelledExport:
            shutil.rmtree(tmp, ignore_errors=True)
            self._video_result = ("cancelled", None)
        except Exception as ex:
            shutil.rmtree(tmp, ignore_errors=True)
            S.log("video: %r" % (ex,))
            self._video_result = ("err", "%s" % ex)
        finally:
            self._video_finished = True

    def _open_folder(self, path):
        try:
            import subprocess
            if sys.platform == "darwin":
                subprocess.Popen(["open", path])
            elif sys.platform.startswith("win"):
                os.startfile(path)  # noqa: S606 - cartella scelta dall'utente
            else:
                subprocess.Popen(["xdg-open", path])
        except Exception:
            pass

    def _video_poll(self):
        try:
            if getattr(self, "_video_prog", None) is None:
                return
        except Exception:
            return
        try:
            i, n = getattr(self, "_video_last", (0, 0))
            if n:
                self._video_prog_lab.config(text=_("vid.prog").format(i, n))
                if getattr(self, "_video_bar", None) is not None:
                    self._video_bar["value"] = i
        except Exception:
            pass
        if not getattr(self, "_video_finished", False):
            try:
                self.root.after(100, self._video_poll)
            except Exception:
                pass
            return
        prog, self._video_prog = self._video_prog, None
        kind, payload = self._video_result or ("cancelled", None)
        if kind == "kept":
            # Sequenza PNG tenuta (niente ffmpeg): la finestra resta con
            # il pulsante Open (SPEC §6.3), Cancel/X la chiude.
            self.status.config(text=_("vid.kept") + payload)
            self._video_prog = prog
            try:
                self._video_prog_lab.config(text=_("vid.kept") + payload)
                tk.Button(prog, text=_("vid.open"),
                          command=lambda p=payload: (self._open_folder(p),
                                                     prog.destroy())).pack(pady=(0, 14))
            except Exception:
                pass
            return
        try:
            prog.destroy()
        except Exception:
            pass
        if kind == "done":
            self.status.config(text=_("vid.done") + payload)
        elif kind == "err":
            self._err("video: %s" % payload)
        else:
            self.status.config(text=_("p.cancelled"))

    def show_log(self):
        # Log/diagnostics (§6.4): header ambiente + ring 200 righe.
        import platform
        head = [
            "MandelF v%s - %s" % (VERSION, _("app.name")),
            "opened: " + time.strftime("%Y-%m-%d %H:%M:%S"),
            "os: " + platform.platform(),
            "runtime: Python " + sys.version.split()[0],
            "=== Engine ===",
            "selected/in use: %s (%s)  prec: %s" % (
                backend(), hw_name(), S._PREC),
            "=== GPU selection ===",
            "backend: %s  device: %s" % (S._ACTIVE, hw_name()),
            "=== Saved settings ===",
            "palette: %s  mi: %s%s  julia: %s%s" % (
                S._PALETTE,
                self.eff_mi(), " (auto)" if self.mi_auto else "",
                S._JULIA,
                (" c=%.4f %.4fi" % (S._JCX, S._JCY)) if S._JULIA else ""),
            "zone: %s" % (self.view_file or "-"),
            "config: %s" % CONFIG_PATH,
            "---",
        ]
        body = "\n".join(head + (S.log_lines() or [_("m.none")]))
        win = tk.Toplevel(self.root)
        win.title(_("m.log"))
        win.geometry("720x480")
        win.minsize(440, 320)
        txt = tk.Text(win, width=90, height=28, wrap="none", font=("Consolas", 10))
        txt.insert("1.0", body)
        txt.config(state="disabled")
        txt.pack(fill="both", expand=True, padx=8, pady=8)
        win.update_idletasks()
        _lx = max(0, self.root.winfo_rootx() + (self.root.winfo_width() - 720) // 2)
        _ly = max(0, self.root.winfo_rooty() + (self.root.winfo_height() - 480) // 3)
        win.geometry(f"720x480+{_lx}+{_ly}")
        bar = tk.Frame(win)
        bar.pack(fill="x", padx=8, pady=(0, 8))
        tk.Button(bar, text=_("m.copy"),
                  command=lambda: (self.root.clipboard_clear(),
                                   self.root.clipboard_append(body))).pack(side="left")
        tk.Button(bar, text=_("m.close"),
                  command=win.destroy).pack(side="right")

    def _err(self, msg):
        # Errore visibile + traccia nel ring (dialog log).
        S.log(msg)
        try:
            self.status.config(text=msg, foreground=ERR_FG)
        except Exception:
            pass

    def _dialog(self, title, heading, fg=None, padx=26, pady=20):
        win = tk.Toplevel(self.root)
        win.title(title)
        win.resizable(False, False)
        body = tk.Frame(win, padx=padx, pady=pady)
        body.pack(fill="both", expand=True)
        lbl = tk.Label(body, text=heading, font=("Segoe UI", 14, "bold"))
        if fg:
            lbl.config(foreground=fg)
        lbl.pack(anchor="w")
        return win, body

    def _run_close_dialog(self, win):
        def chiudi(_e=None):
            win._annullato = False
            win.destroy()
        tk.Button(win, text=_("d.chiudi"), command=chiudi).pack(pady=(18, 20))
        win.bind("<Return>", chiudi)
        self._modal(win)

    def show_help(self):
        win, body = self._dialog(_("h.title"), _("h.head"), fg=_backend_fg())
        text = _("h.body")
        tk.Label(body, text=text, wraplength=460, justify="left").pack(anchor="w", pady=(8, 0))
        self._run_close_dialog(win)

    def show_recent(self):
        win, body = self._dialog(_("r.title"), _("r.head"), fg=_backend_fg())
        rows = tk.Frame(body)
        rows.pack(fill="x", pady=(8, 0))
        for i, (ver, date, desc) in enumerate(HISTORY[:10]):
            tk.Label(rows, text=f"v{ver} ({date})", width=18, anchor="w",
                     font=("Consolas", 11, "bold")).grid(row=i, column=0, sticky="nw", pady=2)
            tk.Label(rows, text=desc, wraplength=340, justify="left",
                     anchor="w").grid(row=i, column=1, sticky="nw", pady=2)
        self._run_close_dialog(win)

    def show_about(self):
        win, body = self._dialog(_("a.title"), _("a.head"), fg=_backend_fg())
        tk.Label(body, text=_("a.version").format("%s.%d" % (VERSION, BUILD))).pack(anchor="w", pady=(6, 0))
        tk.Label(body, text=f"{backend()} ({hw_name()})").pack(anchor="w")
        import platform
        tk.Label(body, text="OS: %s" % platform.platform()).pack(anchor="w")
        tk.Label(body, text=_("a.author")).pack(anchor="w", pady=(10, 0))
        tk.Label(body, text="Email: occhiobello@gmail.com").pack(anchor="w")
        tk.Label(body, text="CPU: " + _numba_diag(), wraplength=460,
                 justify="left").pack(anchor="w", pady=(10, 0))
        if S._CUDA_OK and len(S._CUDA_DEVICES) >= 2:
            tk.Label(body, text="Split: " + _cuda_split_diag(), wraplength=460,
                     justify="left").pack(anchor="w")
        self._run_close_dialog(win)

    def show_verify(self):
        win, body = self._dialog(_("v.title"),
                                 _("v.head"),
                                 fg=_backend_fg())
        tk.Label(body, text=_("v.prompt"),
                 wraplength=460, justify="left").pack(anchor="w", pady=(6, 10))
        b = self.bench
        fields = {}
        grid = tk.Frame(body)
        grid.pack(fill="x")
        def _row(i, label, default, width=34):
            tk.Label(grid, text=label, width=16, anchor="w").grid(
                row=i, column=0, sticky="w", pady=3)
            e = tk.Entry(grid, width=width, font=("Consolas", 11))
            e.insert(0, default)
            e.grid(row=i, column=1, sticky="w", padx=(10, 0), pady=3)
            fields[label] = e
        _row(0, _("v.code"), "")
        _row(1, _("v.hw"), hw_name(), width=34)
        _row(2, _("v.engine"), backend())
        _row(3, _("v.prec"), S._PREC, width=10)
        _row(4, _("v.ver"), VERSION, width=10)
        _row(5, _("v.iter"), str(auto_mi(b["half"])), width=10)
        _row(6, _("v.secs"), str(float(b["secs"])), width=10)
        out = tk.Label(body, text="", wraplength=460, justify="left",
                       font=("Segoe UI", 12, "bold"))
        out.pack(anchor="w", pady=(14, 0))
        det = tk.Label(body, text="", wraplength=460, justify="left")
        det.pack(anchor="w")
        def verifica(_e=None):
            v, rps, msg = verify_code(fields[_("v.code")].get(),
                                      fields[_("v.hw")].get(),
                                      fields[_("v.engine")].get(),
                                      fields[_("v.prec")].get(),
                                      fields[_("v.ver")].get(),
                                      fields[_("v.iter")].get(),
                                      fields[_("v.secs")].get())
            col = {"OK": "#2ea44f", "HW DIVERSO": "#d97706",
                   "MANOMESSO": "#e5534b",
                   "FORMATO INVALIDO": "#e5534b"}.get(v, "#e5534b")
            vd = {"OK": _("v.ok"), "HW DIVERSO": _("v.hwdiv"),
                  "MANOMESSO": _("v.tamper"),
                  "FORMATO INVALIDO": _("v.badfmt")}.get(v, v)
            if rps is None:
                out.config(text=vd, foreground=col)
            else:
                out.config(text=f"{vd} — {rps:.2f} {_('b.rps')}", foreground=col)
            det.config(text=msg)
        btns = tk.Frame(win)
        btns.pack(fill="x", padx=26, pady=(16, 20))
        tk.Button(btns, text=_("v.verify"), command=verifica).pack(side="right")
        tk.Button(btns, text=_("d.chiudi"),
                  command=lambda: (setattr(win, "_annullato", False),
                                   win.destroy())).pack(side="right", padx=(0, 10))
        win.bind("<Return>", verifica)
        self._modal(win)

    def _bind_events(self):
        self.press_pos = None
        self.down_pos = None
        self.dragged = False
        self._size = (0, 0)
        self.root.bind("<Control-s>", lambda e: self.save_zone())
        self.root.bind("<Control-b>", lambda e: self.run_benchmark())
        self.root.bind("<Control-o>", lambda e: self.load_zone_as())
        self.root.bind("<Control-t>", lambda e: self.match_screen_aspect())
        self.root.bind("<Control-d>", lambda e: self.save_favorite())
        self.root.bind("<Control-z>", lambda e: self.go_back())
        self.root.bind("<Control-Shift-z>", lambda e: self.go_forward())
        self.root.bind("<Alt-Left>", lambda e: self.go_back())
        self.root.bind("<Alt-Right>", lambda e: self.go_forward())
        self.root.bind("<Control-Shift-s>", lambda e: self.save_image_direct())
        self.root.bind("<Control-Shift-e>", lambda e: self.save_png())
        self.root.bind("<Control-Shift-v>", lambda e: self.zoom_video())
        self.root.bind("<Control-Shift-r>", lambda e: self.back_to_set())
        if sys.platform == "darwin":
            # macOS (SPEC §1.6): Cmd = Ctrl; Aqua ignores <Control-*>.
            self.root.bind("<Command-s>", lambda e: self.save_zone())
            self.root.bind("<Command-b>", lambda e: self.run_benchmark())
            self.root.bind("<Command-o>", lambda e: self.load_zone_as())
            self.root.bind("<Command-j>", lambda e: self.toggle_julia())
            self.root.bind("<Command-t>", lambda e: self.match_screen_aspect())
            self.root.bind("<Command-d>", lambda e: self.save_favorite())
            self.root.bind("<Command-z>", lambda e: self.go_back())
            self.root.bind("<Command-Shift-z>", lambda e: self.go_forward())
            self.root.bind("<Command-Shift-s>", lambda e: self.save_image_direct())
            self.root.bind("<Command-Shift-e>", lambda e: self.save_png())
            self.root.bind("<Command-Shift-v>", lambda e: self.zoom_video())
            self.root.bind("<Command-Shift-r>", lambda e: self.back_to_set())
        self.root.bind("<F1>", lambda e: self.show_about())
        self.root.bind("<Key-s>", lambda e: self._key_save())
        self.root.bind("<Left>", lambda e: self._key_pan(-1, 0, e))
        self.root.bind("<Right>", lambda e: self._key_pan(+1, 0, e))
        self.root.bind("<Up>", lambda e: self._key_pan(0, +1, e))
        self.root.bind("<Down>", lambda e: self._key_pan(0, -1, e))
        # v5.9.8: tasti zoom/reset legati alla FINESTRA (non al canvas):
        # prima valevano solo col focus sul canvas, dopo un click su
        # bottoni/caselle sembravano morti (tipico su macOS). La guardia
        # in _typing evita di rubare i tasti mentre si scrive in entry.
        self.root.bind("<Key-r>", lambda e: self._key_reset())
        self.root.bind("<Control-j>", lambda e: self.toggle_julia())
        self.root.bind("<Escape>", lambda e: self._anim_cancel())
        self.root.bind("<Key-plus>", lambda e: self._key_step_mi(+50))
        self.root.bind("<Key-minus>", lambda e: self._key_step_mi(-50))
        # SPEC §5.5: tutti i bottoni condividono press/drag/release;
        # il click (sotto soglia) decide al rilascio (sinistro zoom in,
        # destro/medio zoom out) — niente zoom allo press.
        for _n in (1, 2, 3):
            self.canvas.bind(f"<ButtonPress-{_n}>", self.on_press)
            self.canvas.bind(f"<B{_n}-Motion>", self.on_drag)
            self.canvas.bind(f"<ButtonRelease-{_n}>", self.on_release)
        self.canvas.bind("<MouseWheel>", self.on_wheel)
        self.canvas.bind("<Configure>", self.on_configure)

    def _typing(self):
        """True while the focus is on a text entry: single-key shortcuts
        (R/S/arrows/+/-) must not fire while typing (SPEC §5.6)."""
        try:
            return isinstance(self.root.focus_get(), tk.Entry)
        except Exception:
            return False

    def _key_save(self):
        if self._typing():
            return
        self.save_image_direct()

    def _key_pan(self, dx, dy, e=None):
        """Arrow pan by 1/10 of the view (Shift: 1/100), SPEC §5.6."""
        if self._typing():
            return
        self.push_history()
        div = 100 if (e is not None and (e.state & 0x1)) else 10
        w, h = self.canvas_size()
        self.cx += dx * (2 * self.half) / div
        self.cy += dy * (2 * self.half * (h / w)) / div
        self.request_render(_("q.pan"))

    def _key_step_mi(self, d):
        if self._typing():
            return
        self.change_mi(d)

    def _key_reset(self):
        try:
            if isinstance(self.root.focus_get(), tk.Entry):
                return
        except Exception:
            pass
        self.reset()

    # ---------------- Helper UI ----------------
    def _refresh_title(self):
        # SPEC §5.1: titolo fisso con Display (X.Y se Z=0, mai il build).
        _p = VERSION.split(".")
        _disp = ".".join(_p[:2]) if len(_p) == 3 and _p[2] == "0" else VERSION
        self.root.title(f"Mandelbrot Set Viewer v{_disp}")

    def _refresh_palette_menu(self):
        """Rebuild the palette dropdown entries in the current language,
        preserving the selection (internal names are stable)."""
        try:
            self.pal_menu["menu"].delete(0, "end")
        except Exception:
            pass
        for _name in PALETTES:
            _label = _(f"pal.{_name}")
            self.pal_menu["menu"].add_command(
                label=_label,
                command=lambda n=_name: self.choose_palette(n))
        self.pal_var.set(_(f"pal.{S._PALETTE}"))

    def _select_palette(self, name):
        apply_palette(name)
        self.pal_var.set(_(f"pal.{S._PALETTE}"))

    def _select_backend(self, be):
        # v5.6.0: 4 backend (cpu/cuda/metal/vulkan); selezionabile solo se
        # disponibile all'avvio (gli altri restano grigi/disabilitati).
        if not _backend_ok(be):
            return False
        S._ACTIVE = be
        for b in self.backend_btns.values():
            b.deselect()
        self.backend_btns[be].select()
        if getattr(self, "accent", None) is not None:
            self.accent.config(bg=_backend_fg())
        return True

    def _select_precision(self, p):
        # Snapshot del render corrente prima del cambio precisione:
        # Undo confronta float/double sulla stessa zona (§5.8).
        if p != S._PREC and getattr(self, "pil", None) is not None and \
                not (p == "f64" and S._ACTIVE != "cpu"
                     and not _gpu_supports_f64()):
            self.push_history()
        if not set_prec(p):
            return False
        self.prec_var.set(S._PREC)
        return True

    def _sync_precision_buttons(self):
        # v5.4.0: la disponibilita' di f64 dipende dallo slot GPU corrente:
        # Metal fa f64 via DS, CUDA senza kernel f64 non fa f64. Con CPU f32/f64
        # sono sempre selezionabili. Se la precisione corrente non e' piu'
        # disponibile si torna a f32; il bottone selezionato riflette S._PREC.
        f64_ok = (S._ACTIVE == "cpu") or _gpu_supports_f64()
        if not f64_ok and S._PREC == "f64":
            set_prec("f32")
        self.f64_btn.config(state="normal" if f64_ok else "disabled")
        self.prec_var.set(S._PREC)

    def _update_mi_label(self):
        # ATTENZIONE: in Tkinter delete/insert su widget disabilitato sono
        # no-op silenziosi -> riabilitare PRIMA di scrivere, poi disabilitare
        # di nuovo (vale per Entry e Spinbox).
        self.mi_entry.config(state="normal")
        self.mi_entry.delete(0, "end")
        self.mi_entry.insert(0, str(self.eff_mi()))
        if self.mi_auto:
            self.mi_entry.config(state="disabled")

    # ---------------- Vista e interazione (geometria + mouse/tastiera) ----------------
    def canvas_size(self):
        w = self.canvas.winfo_width()
        h = self.canvas.winfo_height()
        if w < MIN_DIM or h < MIN_DIM:
            w, h = INIT_W, INIT_H
        return w, h

    def p2c(self, px, py):
        w, h = self.canvas_size()
        return (self.cx + (px - w / 2) / (w / 2) * self.half,
                self.cy + (py - h / 2) / (h / 2) * self.half * (h / w))

    def zoom_at(self, ux, uy, f):
        self.push_history()
        self.cx += (ux - self.cx) * (1 - 1 / f)
        self.cy += (uy - self.cy) * (1 - 1 / f)
        self.half = max(self.half / f, MIN_HALF)
        self.request_render(_("q.zoom"))

    def on_press(self, e):
        try:
            self.canvas.focus_set()
        except Exception:
            pass
        self.press_pos = (e.x, e.y)
        self.down_pos = (e.x, e.y)
        self.down_button = getattr(e, "num", 1)
        self.dragged = False

    def on_drag(self, e):
        if self.press_pos is None or self.down_pos is None:
            return
        x0, y0 = self.press_pos
        # SPEC §5.5: drag vs click threshold 5 px (Euclidean from down).
        _ddx, _ddy = e.x - self.down_pos[0], e.y - self.down_pos[1]
        if _ddx * _ddx + _ddy * _ddy < 25:
            return
        if not self.dragged:
            # Commit del pan: la zona di partenza va in history (SPEC §5.8).
            self.push_history()
        w, h = self.canvas_size()
        self.cx -= (e.x - x0) / (w / 2) * self.half
        self.cy -= (e.y - y0) / (h / 2) * self.half * (h / w)
        self.press_pos = (e.x, e.y)
        self.dragged = True
        # Instant drag feedback (v7.9.0 parity with windows-c): shift the
        # displayed frame by the mouse delta so it follows the cursor now;
        # exposed strips show the black canvas until the render replaces
        # the item (_show recreates it centered).
        _item = getattr(self, "_img_item", None)
        if _item is not None:
            try:
                self.canvas.move(_item, e.x - x0, e.y - y0)
            except tk.TclError:
                pass
        # SPEC §5.5: preview throttle 80 ms durante il drag.
        _now = time.monotonic()
        if _now - getattr(self, "_drag_last", 0.0) >= 0.08:
            self._drag_last = _now
            self.request_render(_("q.pan"))

    def on_release(self, e):
        if self.press_pos is not None and not self.dragged:
            _btn = getattr(self, "down_button", 1)
            if S._JULIA and _btn == 1:
                # Julia + click sinistro: fissa c sul punto (SPEC §5.5).
                self.push_history()
                S._JCX, S._JCY = self.p2c(e.x, e.y)
                S._GEN[0] += 1
                self.request_render(_("q.juliaset"))
            else:
                # Click (sotto soglia): sinistro zoom in 2x, destro/medio
                # zoom out 2x al rilascio, come SPEC §5.5.
                self.zoom_at(*self.p2c(e.x, e.y), 2.0 if _btn == 1 else 0.5)
        self.press_pos = None

    def on_wheel(self, e):
        # SPEC §5.5: zoom at cursor, 0.7 (up) / 1.43 (down) on the complex
        # width; here f is the zoom-IN factor (half /= f), so mirrored.
        # macOS trackpads flood MouseWheel events: on Darwin accept at most
        # one step per 90 ms (discrete mouse wheel elsewhere unchanged).
        # Elsewhere continuous (precision-trackpad) deltas scale the zoom
        # factor instead of taking a full notch step per event (SPEC §5.5).
        if sys.platform == "darwin":
            now = time.monotonic()
            if now - getattr(self, "_wheel_last", 0.0) < 0.09:
                return
            self._wheel_last = now
        f = wheel_zoom_in_factor(e.delta)
        if f == 1.0:
            return
        self.zoom_at(*self.p2c(e.x, e.y), f)

    def on_configure(self, e):
        if (e.width, e.height) == self._size:
            return
        self._size = (e.width, e.height)
        if e.width < MIN_DIM or e.height < MIN_DIM:
            return
        self.request_render(_("q.resize"))
        self._draw_frame()  # keep the screenshot frame aligned while resizing

    # ---------------- Controlli (MI, motore, palette, precisione, reset) ----------------
    def eff_mi(self):
        if not self.mi_auto:
            return self.mi
        return auto_mi(self.half)

    def toggle_auto_mi(self):
        new_auto = self.mi_auto_var.get()
        if new_auto:
            self.mi_auto = True
        else:
            # Disattivando l'auto: congela self.mi sul valore auto corrente
            # (eff_mi calcolato con mi_auto ancora True), invece di mostrare
            # il valore fisso iniziale (stale).
            self.mi = self.eff_mi()
            self.mi_auto = False
        self._update_mi_label()
        self.request_render(_("q.miauto") if self.mi_auto else _("q.mifix"))

    def change_mi(self, d):
        # SPEC §5.6: +/- step di 50 con clamp 50...50000; se l'auto e'
        # attiva si congela prima sul valore corrente (passaggio a manuale).
        if self.mi_auto:
            self.mi_auto_var.set(False)
            self.mi_auto = False
        self.mi = min(50000, max(50, self.mi + d))
        self._update_mi_label()
        self.request_render(_("q.michg"))

    def _commit_mi_entry(self, e=None):
        # Vale per digitazione (Invio/FocusOut) e frecce dello Spinbox:
        # clamp SPEC 50...50000 come lo spinner di windows-c (solo il testo
        # non numerico e' errore + ripristino). Un valore diverso in auto
        # passa a manuale (congelando prima il valore corrente).
        txt = self.mi_entry.get().strip()
        try:
            v = min(50000, max(50, int(txt)))
        except ValueError:
            self.status.config(text=_("mi.invalid"),
                                   foreground=ERR_FG)
            self._update_mi_label()
            return
        if self.mi_auto:
            if v == self.eff_mi():
                self._update_mi_label()
                return
            self.mi_auto_var.set(False)
            self.mi_auto = False
        if v == self.mi:
            return
        self.mi = v
        self._update_mi_label()
        self.request_render(_("q.michg"))

    def set_backend(self, b):
        # Snapshot del render corrente prima del cambio motore: Undo
        # confronta CPU/GPU sulla stessa zona (§5.8).
        if b != S._ACTIVE and _backend_ok(b) \
                and getattr(self, "pil", None) is not None:
            self.push_history()
        if not self._select_backend(b):
            return
        # v7.1.4: il cambio motore riporta l'antialias a 1x (via trace
        # parte un ricalcolo intermedio, poi collassa sul request_render
        # finale come nel reset).
        if self._recalc_n() != 1:
            self.recalc_var.set("1x")
        self._refresh_gpu_menu()
        self._sync_precision_buttons()
        self._refresh_title()
        self.request_render(_("q.engine").format(b.upper()))

    def _gpu_labels(self):
        # SPEC §5.2: con GPU attiva il dropdown e' visibile con Auto
        # (device di default) + nomi device ordinati; vuoto solo su CPU.
        # v6.2: con 2+ CUDA c'e' anche "Entrambe (split)" con le quote
        # calibrate (dropdown gpu1/gpu2/both).
        if S._ACTIVE == "cpu":
            return []
        labs = [_("m.gpuauto")]
        if S._ACTIVE == "cuda":
            labs += [_cuda_label(i) for i in range(len(S._CUDA_DEVICES))]
            if len(S._CUDA_DEVICES) > 1:
                labs.append(_("m.split"))
        elif S._ACTIVE == "vulkan":
            labs += [_vulkan_label(i) for i in range(len(S._VULKAN_ADAPTERS))]
        elif S._ACTIVE == "metal":
            labs.append(hw_name())
        return labs

    def _gpu_pos(self, labels):
        if not labels:
            return -1
        if S._ACTIVE == "cuda" and S._CUDA_SPLIT_ON:
            return len(labels) - 1
        if S._ACTIVE == "metal":
            return 0
        _idx = S._VULKAN_DEV if S._ACTIVE == "vulkan" else S._CUDA_DEV
        return _idx + 1 if _idx > 0 else 0

    def _refresh_gpu_menu(self):
        # v5.9.2: ricostruisce il dropdown per il motore attivo (set_backend,
        # load config, reset); nascosto se il motore ha <= 1 GPU.
        if self.gpu_menu is not None:
            self.gpu_menu.destroy()
            self.gpu_menu = None
            self.gpu_var = None
        # v6.2.5: rimuovi eventuali widget split (li ricreo se servono).
        if getattr(self, "gpu_cal_btn", None) is not None:
            self.gpu_cal_btn.destroy()
            self.gpu_cal_btn = None
        if getattr(self, "gpu_ratio_menu", None) is not None:
            self.gpu_ratio_menu.destroy()
            self.gpu_ratio_menu = None
        if getattr(self, "gpu_ratio_lbl", None) is not None:
            self.gpu_ratio_lbl.destroy()
            self.gpu_ratio_lbl = None
        if getattr(self, "gpu_ratio_var", None) is not None:
            self.gpu_ratio_var = None
        labels = self._gpu_labels()
        if not labels:
            self.gpu_frame.pack_forget()
            return
        self.gpu_frame.pack(side="left", padx=(10, 0))
        self.gpu_var = tk.StringVar(value=labels[self._gpu_pos(labels)])
        self.gpu_menu = tk.OptionMenu(self.gpu_frame, self.gpu_var, *labels,
                                      command=self.choose_gpu_device)
        self.gpu_menu.pack(side="left", padx=2, pady=3)
        self._tips = [t for t in self._tips if t.widget.winfo_exists()]
        self._tip(self.gpu_menu, "t.gpu")
        # Bottone ricampiona le GPU + dropdown ratio + label ratio (solo CUDA + 2+).
        # v6.2.5: visibili solo quando "Entrambe" e' selezionata.
        if S._ACTIVE == "cuda" and len(S._CUDA_DEVICES) >= 2:
            self.gpu_ratio_var = tk.StringVar(
                value=self._ratio_label())
            self.gpu_ratio_menu = tk.OptionMenu(
                self.gpu_frame, self.gpu_ratio_var,
                "33/66", "40/60", "50/50", "60/40", "66/33",
                command=self._set_split_ratio)
            self.gpu_ratio_lbl = tk.Label(self.gpu_frame, text=self._ratio_pct())
            self.gpu_cal_btn = tk.Button(
                self.gpu_frame, text="\u21bb", width=2,
                command=self._recalibrate_split)
            self._sync_split_widgets()

    def _ratio_pct(self):
        """Stringa percentuale corrente es. '33/66'."""
        r = min(0.9, max(0.1, S._CUDA_SPLIT_RATIO))
        p1 = round(r * 100)
        return "%d/%d" % (p1, 100 - p1)

    def _update_ratio_lbl(self):
        if getattr(self, "gpu_ratio_lbl", None) is not None:
            self.gpu_ratio_lbl.config(text=self._ratio_pct())

    def _ratio_label(self):
        """Label corrente dal S._CUDA_SPLIT_RATIO."""
        p = round(S._CUDA_SPLIT_RATIO * 100)
        return "%d/%d" % (p, 100 - p)

    def _set_split_ratio(self, label):
        """Imposta il rapporto split dal dropdown."""
        _p = int(label.split("/")[0])
        S._CUDA_SPLIT_RATIO = _p / 100.0
        self._update_ratio_lbl()
        self._refresh_title()
        self.request_render(_("st.splitratio").format(label))

    def _recalibrate_split(self):
        """Ricalibra il rapporto split + parity (background)."""
        if S._CUDA_SPLIT_CALIBRATING:
            self.status.config(text=_("st.calib"))
            return
        self.status.config(text=_("st.recalib"))
        threading.Thread(target=self._recalibrate_split_worker,
                         daemon=True).start()

    def _recalibrate_split_worker(self):
        _cuda_calibrate_split()
        def _ui():
            self.status.config(text="split: " + _cuda_split_diag())
            self._update_ratio_lbl()
            self._refresh_title()
            self._sync_gpu_menu()
            self.request_render(_("q.split"))
        self.root.after(0, _ui)

    def _sync_gpu_menu(self):
        # v5.9.0: allinea il valore senza ricostruire (dopo una selezione).
        labels = self._gpu_labels()
        if self.gpu_var is not None and labels:
            self.gpu_var.set(labels[self._gpu_pos(labels)])

    def _select_cuda_device(self, i):
        if not set_cuda_device(i):
            return False
        self._sync_gpu_menu()
        return True

    def _select_vulkan_adapter(self, i):
        # v5.9.2: come sopra per l'adapter Vulkan.
        if not set_vulkan_adapter(i):
            return False
        self._sync_gpu_menu()
        return True

    def choose_gpu_device(self, label):
        # v5.9.0/v5.9.2: cambio GPU dal dropdown ("<id>: <nome>").
        # v6.2: "Entrambe (split...)" attiva lo split sulle prime 2 CUDA
        # (il benchmark resta comunque sul device singolo S._CUDA_DEV).
        if str(label) == _("m.gpuauto"):
            if S._ACTIVE == "cuda":
                if S._CUDA_SPLIT_ON:
                    set_cuda_split(False)
                self._select_cuda_device(0)
                self._sync_split_widgets()
            elif S._ACTIVE == "vulkan":
                self._select_vulkan_adapter(0)
            else:
                self._sync_gpu_menu()
            self._refresh_title()
            self.request_render(_("q.gpu").format(_("m.gpuauto")))
            return
        if S._ACTIVE == "cuda" and str(label) == _("m.split"):
            # v6.2.1: se la parity ha bocciato lo split, rifiuto esplicito.
            if S._CUDA_SPLIT_PARITY_OK is False:
                self._sync_gpu_menu()
                self.status.config(
                    text=(_("st.splitparity").format(
                        "%.1f" % (S._CUDA_SPLIT_PARITY_DIFF * 100.0),
                        S._CUDA_SPLIT_PARITY_INFO)),
                    foreground=ERR_FG)
                return
            if set_cuda_split(True):
                self._refresh_title()
                self._sync_gpu_menu()
                self._sync_split_widgets()
                self.request_render(_("q.gpu").format(_("m.split")))
            else:
                self._sync_gpu_menu()
            return
        try:
            _id = int(str(label).split(":", 1)[0])
        except (TypeError, ValueError):
            self._sync_gpu_menu()
            return
        if S._ACTIVE == "vulkan":
            if 0 <= _id < len(S._VULKAN_ADAPTERS) and _id != S._VULKAN_DEV:
                self._select_vulkan_adapter(_id)
                self._refresh_title()
                threading.Thread(target=_warmup_active_gpu,
                                 daemon=True).start()
                self.request_render(_("q.gpu").format(_vulkan_short_name(
                    S._VULKAN_ADAPTERS[S._VULKAN_DEV][1])))
            else:
                self._sync_gpu_menu()
            return
        _pos = next((k for k, (d, _n) in enumerate(S._CUDA_DEVICES) if d == _id),
                    None)
        if _pos is None or (_pos == S._CUDA_DEV and not S._CUDA_SPLIT_ON):
            self._sync_gpu_menu()
            return
        self._select_cuda_device(_pos)
        self._refresh_title()
        self._sync_split_widgets()
        threading.Thread(target=_warmup_active_gpu, daemon=True).start()
        self.request_render(_("q.gpu").format(_cuda_short_name(S._CUDA_DEVICES[S._CUDA_DEV][1])))

    def _sync_split_widgets(self):
        """Mostra/nasconde ratio+calibra in base a 'Entrambe' selezionata."""
        _split = S._ACTIVE == "cuda" and len(S._CUDA_DEVICES) >= 2 and S._CUDA_SPLIT_ON
        if getattr(self, "gpu_ratio_menu", None) is not None:
            if _split:
                self.gpu_ratio_menu.pack(side="left", padx=(4, 0), pady=3)
                self.gpu_ratio_lbl.pack(side="left", padx=(4, 0), pady=3)
                self.gpu_cal_btn.pack(side="left", padx=(2, 0), pady=3)
            else:
                self.gpu_ratio_menu.pack_forget()
                self.gpu_ratio_lbl.pack_forget()
                self.gpu_cal_btn.pack_forget()

    def choose_palette(self, name):
        self._select_palette(name)
        self.request_render(_("q.pal").format(S._PALETTE))

    def set_precision(self, p):
        if not self._select_precision(p):
            return
        self._refresh_title()
        self.request_render(_("q.prec").format(p))

    def reset(self):
        # SPEC §5.7: reset = sola vista iniziale (+ c Julia al default);
        # palette/backend/precisione/AA/Auto NON vengono toccati.
        self.push_history()
        self.cx, self.cy, self.half = CX0, CY0, HALF0
        self.mi = MI0
        # Julia reset: il modo resta, c torna al default (SPEC §2.1/§5.7).
        S._JCX, S._JCY = -0.7, 0.27015
        S._GEN[0] += 1
        self._cfg_dirty = True
        self._update_mi_label()
        self.request_render(_("q.reset"))

    # ---------------- Pipeline rendering (asincrona latest-wins) ----------------
    def _start_pipeline(self):
        # pipeline asincrona latest-wins (worker + Condition, niente blocco UI)
        self._cv = threading.Condition()
        self._job = None
        self._gen = 0
        self._frames = queue.Queue()
        self._last_msg = ""
        self._full_timer = None
        self._worker = threading.Thread(target=self._worker_loop, daemon=True)
        self._worker.start()
        self._cfg_dirty = False
        self._bench_running = False
        self._bench_result = None
        self._bench_finished = False
        self._bench_after_photo = False
        self._photo_running = False
        self._photo_result = None
        self._photo_finished = False
        self._photo_pending = False
        self.root.after(30, self._poll)
        self.root.after(1000, self._flush_config)

    def request_render(self, msg):
        self._last_msg = msg
        self._cfg_dirty = True
        self._update_mi_label()
        if self._full_timer is not None:
            self.root.after_cancel(self._full_timer)
            self._full_timer = None
        w, h = self.canvas_size()
        view = (self.cx, self.cy, self.half, self.eff_mi())
        # SPEC §2.7: preview a meta per lato (AA off), poi full.
        div = 2
        self._submit(view, max(w // div, 16), max(h // div, 16))
        self._full_timer = self.root.after(500, lambda: self._maybe_full(view))

    def _recalc_n(self):
        # v6.0: scala persistente dal dropdown (1 = interattivo, N>1 =
        # antialiasing NxN per tutti i calcoli successivi).
        try:
            return max(1, min(8, int(self.recalc_var.get().split("x")[0])))
        except Exception:
            return 1

    def _maybe_full(self, view):
        self._full_timer = None
        if (self.cx, self.cy, self.half, self.eff_mi()) == view:
            # v6.1.1: durante il benchmark niente full (ne' 1x1 ne' NxN):
            # la GPU e' del bench; al termine _bench_done rinfresca.
            if getattr(self, "_bench_running", False):
                return
            # v6.0: con scala NxN persistente il full va in antialiasing
            # (la preview draft resta leggera per l'interazione).
            if self._recalc_n() > 1:
                self.take_photo(self._recalc_n())
            else:
                w, h = self.canvas_size()
                self._submit(view, w, h)

    def _submit(self, view, w, h):
        # v5.0.0: ogni nuovo job e' una nuova "generazione"; il render CPU in
        # corso (se obsoleto) se ne accorge a fine riga e si ferma (il frame
        # verra' scartato dal worker).
        self._gen += 1
        S._GEN[0] = self._gen
        with self._cv:
            self._job = (view, w, h, self._gen)
            self._cv.notify()

    def _busy_on(self):
        # v7.1.5: il watch va messo ANCHE sul canvas: su macOS il cursore
        # del toplevel non si propaga al canvas sotto il puntatore (resta
        # la freccia durante il render, o la clessidra resta appesa fino
        # al primo movimento del mouse). Sul canvas invece vale subito,
        # in entrambe le direzioni (verificato via NSCursor).
        self.root.config(cursor="watch")
        self.canvas.config(cursor="watch")

    def _busy_off(self):
        # vedi _busy_on (il clear sul solo root restava appeso).
        self.root.config(cursor="")
        self.canvas.config(cursor="crosshair")

    def _worker_loop(self):
        while True:
            with self._cv:
                while self._job is None:
                    self._cv.wait()
                job = self._job
                self._job = None
            # v5.9.1: durante il benchmark i render interattivi sono sospesi
            # (niente contesa col thread bench sullo stesso device: su una
            # GPU display, kernel pesante in vista + benchmark insieme
            # rischiava TDR/reset -> cudaErrorDevicesUnavailable).
            if self._bench_running:
                continue
            view, w, h, gen = job
            try:
                self.root.after(0, self._busy_on)
                t0 = time.perf_counter()
                img = compute(view[0], view[1], view[2], w, h, view[3], my_gen=gen)
                rt = time.perf_counter() - t0
            except Exception as ex:
                S.log("render: %r" % (ex,))
                self.root.after(0, self._busy_off)
                continue
            if S._GEN[0] != gen:
                # obsoleto (vista cambiata): scarto il frame parziale.
                # v7.1.4: se non c'e' lavoro piu' nuovo in coda, tolgo il
                # watch (prima restava appeso: solo _show lo toglieva, ma
                # i frame scartati non arrivano mai a _show).
                with self._cv:
                    _pending = self._job is not None
                if not _pending:
                    self.root.after(0, self._busy_off)
                continue  # obsoleto (vista cambiata): scarto il frame parziale
            self._frames.put((img, self._last_msg, rt, gen))

    def _poll(self):
        frame = None
        try:
            while True:
                frame = self._frames.get_nowait()
        except queue.Empty:
            pass
        if frame is not None and (len(frame) < 4 or frame[3] == S._GEN[0]):
            self._show(frame[0], frame[1], frame[2])
        if self._bench_finished:
            self._bench_finished = False
            count, secs, err, factor = self._bench_result
            self._bench_done(count, secs, err, factor)
        if self._photo_finished:
            self._photo_finished = False
            img, view, n, rt, err = self._photo_result
            self._photo_done(img, view, n, rt, err)
        self.root.after(30, self._poll)

    def _show(self, img, msg, rt=0.0):
        self._busy_off()
        w, h = self.canvas_size()
        if img.size != (w, h):
            img = img.resize((w, h), Image.BILINEAR if img.size[0] < w else Image.NEAREST)
        self.pil = img
        self.photo = ImageTk.PhotoImage(img)
        self.canvas.delete("all")
        self._img_item = self.canvas.create_image(w // 2, h // 2, image=self.photo)
        self._frame_rect = None  # deleted with "all": redrawn below if a frame is on
        self._draw_frame()
        # v5.9.5: se la CPU resta in single-core, avviso persistente (rosso)
        # col rimando al motivo (si auto-cancella al passaggio a multi-core).
        _single = (S._ACTIVE == "cpu" and not S._NUMBA_OK.get(S._PREC))
        _suffix = (_("st.single").format(_("m.help"), _("m.about"))
                   if _single else "")
        # SPEC §5.4: formato status canonico (center/width/iter/palette/
        # engine) — il token 'msg' resta solo per i percorsi transitori.
        _prec = "double" if S._PREC == "f64" else "float"
        _eng = (f"CPU-{_prec}" if S._ACTIVE == "cpu"
                else f"{S._ACTIVE.upper()}-{_prec} {hw_name()}")
        try:
            _k = int(str(self.recalc_var.get()).rstrip("x"))
        except Exception:
            _k = 1
        _beyond = (" [beyond float!]" if S._ACTIVE != "cpu"
                   and S._PREC == "f32" and 2 * self.half < 1e-3 else "")
        _julia = f" | Julia c={S._JCX} {S._JCY}i" if S._JULIA else ""
        _text = (f"Center {self.cx:+.6f} {self.cy:+.6f}i | width {2 * self.half:.2E} | "
                 f"iter {self.eff_mi()}{' (auto)' if self.mi_auto else ''} | "
                 f"{_(f'pal.{S._PALETTE}')}{f' AA{_k}x' if _k > 1 else ''} | "
                 f"engine {_eng}{_beyond}{_julia}{_suffix}")
        self.status.config(text=_text,
                           foreground=ERR_FG if _single else _backend_fg())
        # v5.8.10: il titolo segue il warmup Numba (single->multi a warmup
        # concluso); backend() e' ricalcolato a ogni frame, il titolo no.
        self._refresh_title()

    # ---------------- File: PNG, zona (JSON), config ----------------
    # Wallpaper-size presets for the export dialog (v7.6.0 parity with
    # linux-c save dialog / windows-c ExportForm; phone presets portrait,
    # v7.10.0; custom W×H boxes always editable, see _export_ask).
    # (name-or-None, W, H); None labels render as plain "WxH".
    _EXPORT_PRESETS = (
        (None, 1366, 768), (None, 1920, 1080), (None, 2560, 1440),
        (None, 3840, 2160), (None, 7680, 2160),
        ("Motorola Edge 50 Fusion", 1080, 2400),
        ("Motorola Edge 70 Pro", 1272, 2772),
        ("OnePlus 8 Pro", 1440, 3168),
        ("OnePlus 5", 1080, 1920))

    def save_png(self):
        """Save image (File menu / Ctrl+S): wallpaper-size export dialog
        (v7.6.0 parity). Options dialog, worker render with progress +
        Cancel/Esc, then the save dialog. The CPU render aborts between
        bands on cancel (generation bump); GPU renders are discarded
        post-render, like take_photo staleness."""
        if getattr(self, "_export_running", False):
            return
        opt = self._export_ask()
        if opt is None:
            return
        W, H, k, prec = opt
        ok, why = _photo_mem_ok(k, W, H)
        if not ok:
            self.status.config(text=why, foreground=ERR_FG)
            return
        view = (self.cx, self.cy, self.half, self.eff_mi(),
                S._PALETTE, S._ACTIVE, prec, W, H, k)
        self._gen += 1
        S._GEN[0] = self._gen
        gen = self._gen
        self._export_running = True
        self._export_cancel = False
        self._export_result = None
        self._export_finished = False
        if self._full_timer is not None:
            self.root.after_cancel(self._full_timer)
            self._full_timer = None
        self._busy_on()
        self.status.config(text=_("p.busy").format(W, H, k))
        prog = tk.Toplevel(self.root)
        prog.title(_("p.title"))
        prog_lab = tk.Label(prog, text=_("p.busy").format(W, H, k),
                            padx=26, pady=(18, 6))
        prog_lab.pack()
        self._export_prog_lab = prog_lab
        self._export_prog_info = (W, H, k)
        _total = ((W + 511) // 512) * ((H + 511) // 512)
        bar = ttk.Progressbar(prog, mode="determinate", maximum=max(1, _total), length=320)
        bar.pack(padx=26, pady=(0, 6))
        self._export_bar = bar
        btns = tk.Frame(prog)
        btns.pack(pady=(0, 16))

        def cancel(_e=None):
            self._export_cancel = True
            self._gen += 1
            S._GEN[0] = self._gen

        tk.Button(btns, text=_("b.cancel"), command=cancel).pack()
        prog.protocol("WM_DELETE_WINDOW", cancel)
        prog.bind("<Escape>", cancel)
        prog.transient(self.root)
        prog.update_idletasks()
        pw, ph = prog.winfo_width(), prog.winfo_height()
        px = self.root.winfo_rootx() + (self.root.winfo_width() - pw) // 2
        py = self.root.winfo_rooty() + max((self.root.winfo_height() - ph) // 3, 0)
        prog.geometry(f"+{max(px, 0)}+{max(py, 0)}")
        self._export_prog = prog
        threading.Thread(target=self._export_worker,
                         args=(view, W, H, k, gen), daemon=True).start()
        self._export_poll()

    def _display_4k(self):
        """Preset 0 (v7.8.0, ex 'vista corrente'): 4K sul lato lungo con le
        proporzioni dello schermo (pronto per wallpaper; punti-vs-pixel su
        macOS cambiano solo la densita', mai le proporzioni)."""
        sw = max(1, self.root.winfo_screenwidth())
        sh = max(1, self.root.winfo_screenheight())
        if sw >= sh:
            return 3840, max(1, round(3840 * sh / sw))
        return max(1, round(3840 * sw / sh)), 3840

    def _size_choices(self):
        """Export size choices as (label, W, H); the Custom row is (label, 0, 0).
        Shared by the export dialog and the View screenshot-frame menu."""
        dw, dh = self._display_4k()
        out = [(_("p.current").format(dw, dh), dw, dh)]
        out += [(f"{n} ({w}x{h})" if n else f"{w}x{h}", w, h)
                for n, w, h in self._EXPORT_PRESETS]
        out.append((_("p.custom"), 0, 0))
        return out

    def _ask_frame_custom(self):
        """Prompt the W×H for the Custom frame (integers 320..16384).

        The frame exists to take measures BEFORE the shot, so the Custom
        entry must accept the size directly instead of only reusing the
        last export size. Returns (w, h) or None (cancelled); an accepted
        size is remembered (and persisted) like an export custom size."""
        cw, ch = self.canvas_size()
        dw = self._exp_custom_w or max(320, cw)
        dh = self._exp_custom_h or max(320, ch)
        win, body = self._dialog(_("m.frame"), _("p.custom"))
        row = tk.Frame(body)
        row.pack(fill="x", pady=(8, 0))
        tk.Label(row, text=_("p.size")).pack(side="left")
        we = tk.Entry(row, width=8)
        we.pack(side="left")
        tk.Label(row, text="\u00d7").pack(side="left")
        he = tk.Entry(row, width=8)
        he.pack(side="left")
        we.insert(0, str(dw))
        he.insert(0, str(dh))
        we.select_range(0, "end")
        hint = tk.Label(body, text="")
        hint.pack(fill="x", pady=(4, 0))
        btns = tk.Frame(win)
        btns.pack(fill="x", padx=26, pady=(0, 18))
        out = {}

        def go(_e=None):
            parsed = parse_custom_size(we.get(), he.get())
            if parsed is None:
                hint.config(text=_("p.custommsg"), foreground=ERR_FG)
                return
            out["wh"] = parsed
            win.destroy()

        def cancel(_e=None):
            win.destroy()

        tk.Button(btns, text=_("b.cancel"), command=cancel).pack(side="right")
        tk.Button(btns, text=_("b.apply"), command=go).pack(side="right", padx=(0, 10))
        win.bind("<Return>", go)
        we.focus_set()
        self._modal(win)
        return out.get("wh")

    def _set_frame_choice(self, label):
        """Screenshot frame guide (View menu): same sizes/orientations as
        the export presets, drawn over the view for precise framing."""
        if not label:
            self._frame_w = self._frame_h = 0
        elif label == _("p.custom"):
            asked = self._ask_frame_custom()
            if asked is None:
                return  # cancelled: keep the previous frame
            self._exp_custom_w, self._exp_custom_h = asked
            self._cfg_dirty = True  # remembered like an export custom size
            self._frame_w, self._frame_h = asked
        else:
            for lab, w, h in self._size_choices():
                if lab == label:
                    self._frame_w, self._frame_h = w, h
                    break
        self._draw_frame()

    def _draw_frame(self):
        if self._frame_rect is not None:
            try:
                self.canvas.delete(self._frame_rect)
            except Exception:
                pass
            self._frame_rect = None
        if not self._frame_w or not self._frame_h:
            return
        w, h = self.canvas_size()
        aspect = self._frame_h / self._frame_w
        rw, rh = float(w), w * aspect
        if rh > h:
            rh, rw = float(h), h / aspect
        x = (w - rw) / 2
        y = (h - rh) / 2
        self._frame_rect = self.canvas.create_rectangle(
            x, y, x + rw, y + rh, outline="#ffffff", dash=(6, 4),
            width=2, fill="")

    def _export_ask(self):
        """Modal export options: (W, H, k) with the size presets and the
        AA choice (As view = the persistent recalc scale), or None.
        The custom W×H boxes are always editable: typing in them switches
        the preset to Custom (parity with windows-c)."""
        dw, dh = self._display_4k()
        win, body = self._dialog(_("p.title"), _("p.title"))
        row1 = tk.Frame(body)
        row1.pack(fill="x", pady=(2, 8))
        tk.Label(row1, text=_("p.size")).pack(side="left")
        choices = self._size_choices()
        labels = [c[0] for c in choices]
        custom_label = labels[-1]
        size_var = tk.StringVar(value=labels[0])

        def _sync_entries(_choice=None):
            # The boxes always show the currently resolved size: picking a
            # fixed preset copies its dimensions; picking Custom restores
            # the remembered custom size (or preset 0 when none was used).
            # w_entry/h_entry are bound by the time this runs (menu pick).
            if size_var.get() == custom_label:
                sw = self._exp_custom_w or dw
                sh = self._exp_custom_h or dh
            else:
                try:
                    sw, sh = choices[labels.index(size_var.get())][1:]
                except ValueError:
                    sw, sh = dw, dh
            for _e, _v in ((w_entry, sw), (h_entry, sh)):
                _e.delete(0, "end")
                _e.insert(0, str(_v))
            try:
                _upd_info()
            except NameError:
                pass

        preset_menu = tk.OptionMenu(row1, size_var, *labels, command=_sync_entries)
        preset_menu.pack(side="left", padx=(10, 0))
        rowc = tk.Frame(body)
        rowc.pack(fill="x", pady=(0, 8))
        tk.Label(rowc, text=_("p.wxh")).pack(side="left")
        w_entry = tk.Entry(rowc, width=7, justify="right")
        w_entry.pack(side="left", padx=(10, 2))
        w_entry.insert(0, str(self._exp_custom_w or dw))
        tk.Label(rowc, text="×").pack(side="left")
        h_entry = tk.Entry(rowc, width=7, justify="right")
        h_entry.pack(side="left", padx=2)
        h_entry.insert(0, str(self._exp_custom_h or dh))

        def _to_custom(_e=None):
            if size_var.get() != custom_label:
                size_var.set(custom_label)
            _upd_info()

        w_entry.bind("<KeyRelease>", _to_custom)
        h_entry.bind("<KeyRelease>", _to_custom)
        _sync_entries()
        row2 = tk.Frame(body)
        row2.pack(fill="x", pady=(0, 4))
        tk.Label(row2, text=_("p.aa")).pack(side="left")
        aa_var = tk.StringVar(value=_("p.asview"))
        tk.OptionMenu(row2, aa_var, _("p.asview"),
                      "1x", "2x", "4x", "8x").pack(side="left", padx=(10, 0))
        rowp = tk.Frame(body)
        rowp.pack(fill="x", pady=(0, 4))
        self._T(tk.Label, rowp, "m.prec").pack(side="left")
        prec_var = tk.StringVar(value=S._PREC)
        tk.Radiobutton(rowp, text="32", value="f32", variable=prec_var).pack(side="left", padx=(10, 2))
        _f64r = tk.Radiobutton(rowp, text="64", value="f64", variable=prec_var)
        _f64r.pack(side="left", padx=2)
        if not _gpu_supports_f64():
            _f64r.config(state="disabled")
            if prec_var.get() == "f64":
                prec_var.set("f32")
        info_lab = tk.Label(body, text="")
        info_lab.pack(fill="x", pady=(0, 4))

        def _upd_info():
            if size_var.get() == custom_label:
                _wh = parse_custom_size(w_entry.get(), h_entry.get()) or (dw, dh)
            else:
                try:
                    _wh = choices[labels.index(size_var.get())][1:]
                except ValueError:
                    _wh = (dw, dh)
            _a = aa_var.get()
            _k = self._recalc_n() if _a == _("p.asview") else max(1, min(8, int(_a[0])))
            _mode = f"Julia c={S._JCX} {S._JCY}i" if S._JULIA else "Mandelbrot"
            info_lab.config(text=_("p.info").format(
                engine=backend(), mode=_mode, palette=_(f"pal.{S._PALETTE}"),
                iter=self.eff_mi(), W=_wh[0], H=_wh[1],
                mp=f"{_wh[0] * _wh[1] / 1e6:.1f}", k=_k,
                samples=f"{_wh[0] * _k * _wh[1] * _k / 1e6:.1f}"))

        aa_var.trace_add("write", lambda *_: _upd_info())
        _upd_info()
        hint = tk.Label(body, text="")
        hint.pack(fill="x", pady=(0, 8))
        btns = tk.Frame(win)
        btns.pack(fill="x", padx=26, pady=(0, 18))
        chosen = {}

        def go(_e=None):
            if size_var.get() == custom_label:
                parsed = parse_custom_size(w_entry.get(), h_entry.get())
                if parsed is None:
                    hint.config(text=_("p.custommsg"), foreground=ERR_FG)
                    return
                chosen["wh"] = parsed
                self._exp_custom_w, self._exp_custom_h = parsed
                self._cfg_dirty = True
            chosen["prec"] = prec_var.get()
            win._annullato = False
            win.destroy()

        def cancel(_e=None):
            win._annullato = True
            win.destroy()

        tk.Button(btns, text=_("b.cancel"), command=cancel).pack(side="right")
        exp = tk.Button(btns, text=_("b.go"), command=go)
        exp.pack(side="right", padx=(0, 10))
        win.bind("<Return>", go)
        exp.focus_set()
        if not self._modal(win):
            return None
        a = aa_var.get()
        k = self._recalc_n() if a == _("p.asview") else int(a[0])
        if size_var.get() == custom_label:
            W, H = chosen.get("wh") or (dw, dh)
            return W, H, max(1, min(8, k)), chosen.get("prec", S._PREC)
        try:
            i = labels.index(size_var.get())
        except ValueError:
            i = 0
        W, H = choices[i][1], choices[i][2]
        # v7.8.0: preset 0 e' 4K schermo (sempre valido, niente clamp).
        return W, H, max(1, min(8, k)), chosen.get("prec", S._PREC)

    def _export_worker(self, view, W, H, k, gen):
        # Same box-filter code-path as take_photo (all backends color on
        # RGB); the CPU render aborts between bands when the generation
        # moves (cancel or newer job), the GPU result is discarded below.
        t0 = time.perf_counter()
        try:
            # SPEC §6.2: tile 512x512 row-major, pixel-identiche al full
            # (griglia globale k-times; convenzione edge (2col-w)/w
            # condivisa CPU/CUDA/Metal/Vulkan: cx_t/cy_t/half_t derivati).
            tile = 512
            out = np.zeros((H, W, 3), dtype=np.uint8)
            total = ((W + tile - 1) // tile) * ((H + tile - 1) // tile)
            done = 0
            self._export_tiles_done = 0
            self._export_tiles_total = total
            for ty in range(0, H, tile):
                for tx in range(0, W, tile):
                    if self._export_cancel or S._GEN[0] != gen:
                        raise CancelledExport()
                    tw = min(tile, W - tx)
                    th = min(tile, H - ty)
                    cx_t = view[0] + view[2] * (2 * tx + tw - W) / W
                    cy_t = view[1] + view[2] * (2 * ty + th - H) / W
                    half_t = view[2] * tw / W
                    big = compute(cx_t, cy_t, half_t, k * tw, k * th, view[3],
                                  prec=view[7], my_gen=gen)
                    if k > 1:
                        if big.size != (k * tw, k * th):
                            big = big.resize((k * tw, k * th), Image.BILINEAR)
                        a = np.asarray(big)
                        small = (a.reshape(th, k, tw, k, 3).mean(axis=(1, 3)) + 0.5).astype(np.uint8)
                    else:
                        small = np.asarray(big if big.size == (tw, th)
                                           else big.resize((tw, th), Image.BILINEAR))
                    out[ty:ty + th, tx:tx + tw] = small
                    done += 1
                    self._export_tiles_done = done
            if self._export_cancel or S._GEN[0] != gen:
                raise CancelledExport()
            img = Image.fromarray(out, "RGB")
            self._export_result = (img, view, W, H, k, time.perf_counter() - t0, None)
        except CancelledExport:
            self._export_result = (None, view, W, H, k, 0.0, None)
        except MemoryError:
            self._export_result = (None, view, W, H, k, 0.0,
                                   "memoria insufficiente: riduci la dimensione o l'AA")
        except Exception as ex:
            self._export_result = (None, view, W, H, k, 0.0, str(ex))
        finally:
            try:
                S._CPU_WS.pop((k * W, k * H, "f32"), None)
                S._CPU_WS.pop((k * W, k * H, "f64"), None)
            except Exception:
                pass
        self._export_finished = True

    def _export_poll(self):
        try:
            if not getattr(self, "_export_running", False):
                return
        except Exception:
            return
        if not getattr(self, "_export_finished", False):
            try:
                if getattr(self, "_export_bar", None) is not None:
                    self._export_bar["value"] = getattr(self, "_export_tiles_done", 0)
                _pi = getattr(self, "_export_prog_info", None)
                _pl = getattr(self, "_export_prog_lab", None)
                if _pi and _pl is not None:
                    _pl.config(text=_("p.busy").format(*_pi)
                               + " %d/%d" % (getattr(self, "_export_tiles_done", 0),
                                             getattr(self, "_export_tiles_total", 0)))
            except Exception:
                pass
            try:
                self.root.after(100, self._export_poll)
            except Exception:
                pass
            return
        self._export_running = False
        prog = getattr(self, "_export_prog", None)
        self._export_prog = None
        if prog is not None:
            try:
                prog.destroy()
            except Exception:
                pass
        self._busy_off()
        img, view, W, H, k, rt, err = self._export_result
        self._export_result = None
        if img is None and err is None:
            self.status.config(text=_("p.cancelled"))
            return
        if err:
            S.log("export: %s" % err)
            self.status.config(text=_("p.fail") + err, foreground=ERR_FG)
            return
        if (self.cx, self.cy, self.half, self.eff_mi(),
                S._PALETTE, S._ACTIVE, view[7], W, H, k) != view:
            self.status.config(text=_("st.photostale"))
            return
        uniq = "%08x" % (int(time.time() * 1000) & 0xFFFFFFFF)
        default = f"mandelf-{W}x{H}-aa{k}x-{uniq}.png"
        try:
            path = tk.filedialog.asksaveasfilename(
                parent=self.root, defaultextension=".png", initialfile=default,
                filetypes=[(_("ft.png"), "*.png")])
        except Exception:
            return
        if not path:
            return
        try:
            img.save(path, "PNG")
            self.status.config(text=_("st.saved") + path)
        except Exception as ex:
            self.status.config(text=_("st.saveerr") + str(ex),
                               foreground=ERR_FG)

    def save_image_direct(self):
        # SPEC §5.7: cattura il frame corrente (ultimo render), senza
        # dialog opzioni (il dialog export resta su Generate > Screenshot).
        img = getattr(self, "pil", None)
        if img is None:
            return
        w, h = img.size
        uniq = "%08x" % (int(time.time() * 1000) & 0xFFFFFFFF)
        default = f"mandelf-{w}x{h}-aa{self._recalc_n()}x-{uniq}.png"
        path = tk.filedialog.asksaveasfilename(
            parent=self.root, defaultextension=".png", initialfile=default,
            filetypes=[(_("ft.png"), "*.png")])
        if not path:
            return
        try:
            img.save(path, "PNG")
            self.status.config(text=_("st.saved") + path)
        except Exception as ex:
            self.status.config(text=_("st.saveerr") + str(ex),
                               foreground=ERR_FG)

    def save_zone(self):
        if self.view_file:
            self._save_zone_to(self.view_file)
        else:
            self.save_zone_as()

    def save_zone_as(self):
        default = "zone.json"
        path = tk.filedialog.asksaveasfilename(
            parent=self.root, defaultextension=".json", initialfile=default,
            filetypes=[(_("ft.json"), "*.json"), (_("ft.all"), "*.*")])
        if not path:
            return
        self._save_zone_to(path)

    def _write_zone(self, path):
        # Scrive il file zona (con stato Julia); False in errore.
        # Non tocca view_file: lo fa il chiamante se appropriato.
        c = {
            "app": "mandelbrot",
            "versione": VERSION,
            "cx": self.cx,
            "cy": self.cy,
            "half": self.half,
            "mi": self.mi,
            "mi_auto": self.mi_auto,
            "julia": S._JULIA,
            "jcx": S._JCX,
            "jcy": S._JCY,
        }
        try:
            # O_NOFOLLOW: se il path finale e' un symlink, fallisce invece di
            # troncare il bersaglio (check-then-use ravvicinato al realpath).
            fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC
                         | getattr(os, "O_NOFOLLOW", 0), 0o644)
            with os.fdopen(fd, "w", encoding="utf-8") as f:
                json.dump(c, f, indent=2, ensure_ascii=False)
                f.write("\n")
            return True
        except Exception as ex:
            self._err(_("st.zsaveerr") + str(ex))
            return False

    def _save_zone_to(self, path):
        if not self._write_zone(path):
            return
        self.view_file = path
        self._refresh_title()
        self._update_save_zone_state()
        self.status.config(text=_("st.zsaved") + path)

    def load_zone_as(self):
        path = tk.filedialog.askopenfilename(
            parent=self.root, title=_("st.loadtitle"),
            filetypes=[(_("ft.json"), "*.json"), (_("ft.all"), "*.*")])
        if not path:
            return
        self._load_zone_from(path)

    def _load_zone_from(self, path):
        try:
            with open(path, "r", encoding="utf-8") as f:
                c = json.load(f)
            self.cx = float(c["cx"])
            self.cy = float(c["cy"])
            self.half = float(c["half"])
            self.mi = c.get("mi", self.mi)
            self.mi_auto = bool(c.get("mi_auto", self.mi_auto))
            S._JULIA = bool(c.get("julia", False))
            S._JCX = float(c.get("jcx", -0.7))
            S._JCY = float(c.get("jcy", 0.27015))
            # NaN/Inf avvelenano vista e Julia senza errori: rifiuta tutto.
            if not (math.isfinite(self.cx) and math.isfinite(self.cy)
                    and math.isfinite(self.half) and self.half > 0
                    and math.isfinite(S._JCX) and math.isfinite(S._JCY)):
                raise ValueError("non-finite zone")
            self.mi = min(50000, max(50, int(self.mi)))
        except Exception as ex:
            self._err(_("st.zloaderr") + str(ex))
            return
        self.push_history()
        S._GEN[0] += 1
        try:
            self.julia_var.set(S._JULIA)
        except Exception:
            pass
        self.mi_auto_var.set(self.mi_auto)
        self._update_mi_label()
        self.view_file = path
        self._refresh_title()
        self._update_save_zone_state()
        self.request_render("zona caricata: " + os.path.basename(path))

    def save_config(self):
        # v5.1.2: la VISTA (cx/cy/half/mi) non e' piu' persistita in config:
        # l'app parte sempre con la configurazione di default (intero insieme,
        # MI auto); la vista si salva solo col file zona ('Salva zona').
        # NB: view_file NON e' persistito (v5.1.1): 'Salva zona' chiede sempre
        # il nome finche' non si carica/salva una zona in quella sessione.
        # v5.6.0: salvo il backend ATTIVO per nome (cpu/cuda/metal/vulkan).
        try:
            _wx, _wy = self.root.winfo_rootx(), self.root.winfo_rooty()
            _ww, _wh = self.root.winfo_width(), self.root.winfo_height()
            _wmax = self.root.state() == "zoomed"
        except Exception:
            _wx = _wy = _ww = _wh = 0
            _wmax = False
        c = dict(precision=S._PREC, palette=S._PALETTE,
                 backend=S._ACTIVE, language=getattr(self, "language", "auto"),
                 julia=S._JULIA, jcx=S._JCX, jcy=S._JCY,
                 cuda_device=S._CUDA_DEV,
                 cuda_split=S._CUDA_SPLIT_ON,
                 cuda_split_ratio=S._CUDA_SPLIT_RATIO,
                 vulkan_adapter=S._VULKAN_DEV,
                 bench_mode=getattr(self, "_bench_mode", "standard"),
                 exp_custom_w=getattr(self, "_exp_custom_w", 0),
                 exp_custom_h=getattr(self, "_exp_custom_h", 0),
                 bench=dict(self.bench),
                 win_x=_wx, win_y=_wy, win_w=_ww, win_h=_wh, win_max=_wmax)
        try:
            d = os.path.dirname(CONFIG_PATH)
            if d:
                os.makedirs(d, exist_ok=True)
            # crash-safe come linux-c: tmp + rename atomica, mai config troncata
            _tmp = CONFIG_PATH + ".tmp"
            with open(_tmp, "w", encoding="utf-8") as f:
                json.dump(c, f, indent=2)
            os.replace(_tmp, CONFIG_PATH)
        except Exception:
            pass

    def load_config(self):
        if not os.path.exists(CONFIG_PATH):
            return False
        try:
            with open(CONFIG_PATH, "r", encoding="utf-8") as f:
                c = json.load(f)
        except Exception:
            return False
        # v5.1.2: la vista (cx, cy, half, mi, mi_auto) NON viene ripristinata:
        # l'app parte SEMPRE con la configurazione di default (intero insieme,
        # MI auto, come la prima volta). I vecchi valori in config sono
        # ignorati; la vista si recupera solo con 'Carica zona...'.
        # v5.1.1: view_file non viene ripristinato: 'Salva zona' chiede sempre
        # il nome finche' non si carica/salva una zona in questa sessione.
        # EFIGS (SPEC 5.13): la lingua invece viene ripristinata.
        self.language = c.get("language", "auto")
        if self.language not in ("auto",) + tuple(CODES):
            self.language = "auto"
        set_lang(self.language)
        self._load_bench(c.get("bench"))
        # v7.7.0: Julia persistita (modo + costante).
        S._JULIA = bool(c.get("julia", False))
        try:
            S._JCX = float(c.get("jcx", -0.7))
            S._JCY = float(c.get("jcy", 0.27015))
        except (TypeError, ValueError):
            S._JCX, S._JCY = -0.7, 0.27015
        try:
            self.julia_var.set(S._JULIA)
        except Exception:
            pass
        self._refresh_title()
        # v7.2.0: modalita' benchmark memorizzata (solo standard/esperto).
        bm = c.get("bench_mode", "standard")
        self._bench_mode = bm if bm in ("standard", "esperto") else "standard"
        # v7.10.1: ultima dimensione custom dello screenshot (320...16384).
        _cw, _ch = c.get("exp_custom_w", 0), c.get("exp_custom_h", 0)
        if isinstance(_cw, int) and isinstance(_ch, int) \
                and 320 <= _cw <= 16384 and 320 <= _ch <= 16384:
            self._exp_custom_w, self._exp_custom_h = _cw, _ch
        self._select_palette(c.get("palette", "fuoco"))
        # v5.6.0: il backend e' per nome (cpu/cuda/metal/vulkan); i vecchi
        # valori "gpu" (v5.4.x/5.5.0) migrano al default GPU. _select_backend
        # scarta (restituendo False) i backend non disponibili, restando sul
        # default di avvio (che e' sempre disponibile).
        be = c.get("backend", _default_backend())
        if be == "gpu":
            be = _default_backend()
        self._select_backend(be)
        # v5.9.0: device CUDA persistito (set_cuda_device clamp-a il range).
        self._select_cuda_device(c.get("cuda_device", 0))
        # v6.2: split + rapporto persistiti (solo con 2+ CUDA e motore cuda).
        try:
            S._CUDA_SPLIT_RATIO = min(0.9, max(0.1,
                                             float(c.get("cuda_split_ratio", 0.5))))
        except (TypeError, ValueError):
            S._CUDA_SPLIT_RATIO = 0.5
        if c.get("cuda_split", False) and S._ACTIVE == "cuda":
            set_cuda_split(True)
        # v5.9.2: adapter Vulkan persistito (idem); poi il dropdown segue il
        # motore attivo (potrebbe cambiare contenuto rispetto all'avvio).
        self._select_vulkan_adapter(c.get("vulkan_adapter", 0))
        self._refresh_gpu_menu()
        # la precisione va DOPO il motore: la disponibilita' di f64 dipende
        # dallo slot GPU corrente (set_prec la rifiuta se lo slot non la fa).
        self._select_precision(c.get("precision", "f64"))
        self._sync_precision_buttons()
        self._refresh_title()
        self._update_mi_label()
        # SPEC §5.1: ripristino bounds/maximized se intersecano lo schermo.
        try:
            _ww, _wh = int(c.get("win_w", 0)), int(c.get("win_h", 0))
            if _ww >= 200 and _wh >= 200:
                _wx, _wy = int(c.get("win_x", 0)), int(c.get("win_y", 0))
                _sw = self.root.winfo_screenwidth()
                _sh = self.root.winfo_screenheight()
                if _wx < _sw and _wy < _sh and _wx + _ww > 0 and _wy + _wh > 0:
                    self.root.geometry(f"{_ww}x{_wh}+{_wx}+{_wy}")
                if c.get("win_max"):
                    try:
                        self.root.state("zoomed")
                    except Exception:
                        pass
        except Exception:
            pass
        return True

    def _load_bench(self, b):
        if not isinstance(b, dict):
            return
        # v7.1.1: clamp di robustezza (un valore spurio in config — es. secs
        # scritto da una sessione di test — non deve piu' accorciare o
        # rompere il benchmark; ogni campo malformato ricade sul default).
        def _f(key, lo, hi):
            try:
                v = float(b.get(key, BENCH[key]))
            except (TypeError, ValueError):
                return BENCH[key]
            if not math.isfinite(v):
                return BENCH[key]
            return min(hi, max(lo, v))
        def _i(key, lo, hi):
            try:
                v = int(b.get(key, BENCH[key]))
            except (TypeError, ValueError):
                return BENCH[key]
            return min(hi, max(lo, v))
        self.bench = dict(BENCH)
        self.bench["cx"] = _f("cx", -2.0, 2.0)
        self.bench["cy"] = _f("cy", -2.0, 2.0)
        self.bench["half"] = _f("half", 1e-12, 2.0)
        # 'mi' non si carica piu': e' derivato da auto_mi(bench['half'])
        self.bench["w"] = _i("w", 64, 7680)
        self.bench["h"] = _i("h", 64, 7680)
        self.bench["secs"] = _f("secs", 1.0, 120.0)

    def _flush_config(self):
        if self._cfg_dirty:
            self._cfg_dirty = False
            self.save_config()
        self.root.after(1000, self._flush_config)

    def on_exit(self):
        self._cfg_dirty = False
        try:
            self.save_config()
        except Exception:
            pass
        self.root.destroy()

    # ---------------- Benchmark ----------------
    def _bench_export_csv(self, count, secs, factor=1.0):
        # SPEC §6.1: appende una riga CSV standard (MPixel/s) via dialog.
        frames = int(round(count * factor))
        mpix = frames * self.bench["w"] * self.bench["h"] / max(secs, 1e-9) / 1e6
        path = tk.filedialog.asksaveasfilename(
            parent=self.root, title=_("b.csv"), defaultextension=".csv",
            initialfile="benchmark.csv",
            filetypes=[("CSV (*.csv)", "*.csv")])
        if not path:
            return
        _eng = {"cpu": "CPU", "cuda": "CUDA", "metal": "Metal",
                "vulkan": "Vulkan"}.get(S._ACTIVE, S._ACTIVE.upper())
        _prec = "64-bit" if S._PREC == "f64" else "32-bit"
        _mp = ("%.1f" % mpix).rstrip("0").rstrip(".")
        ts = datetime.now(timezone.utc).isoformat()
        new = not os.path.exists(path)
        try:
            with open(path, "a", newline="", encoding="utf-8") as f:
                wcsv = csv.writer(f)
                if new:
                    wcsv.writerow(["timestamp", "engine", "device",
                                   "precision", "run", "frames", "seconds",
                                   "mpixel_s"])
                wcsv.writerow([ts, _eng, hw_name(), _prec, 1, frames,
                               "%.2f" % secs, _mp])
            self.status.config(text=_("st.saved") + os.path.basename(path))
        except Exception as ex:
            self._err("bench csv: %s" % ex)

    def _fmt_rate(self, samples):
        # Formato rate SPEC §6.1 (come windows-c FormatPixels).
        if samples >= 1e9:
            return f"{samples / 1e9:.2f} Gpixel/s"
        if samples >= 1e6:
            return f"{samples / 1e6:.2f} Mpixel/s"
        if samples >= 1e3:
            return f"{samples / 1e3:.1f} kpixel/s"
        return f"{samples:.0f} pixel/s"

    def _bench_chart_spec(self, parent, mpix):
        # Grafico SPEC §6.1: MPixel/s, L132/R56/T22/B24, max x1.15,
        # barre ordinate desc, altezza min(22, row*0.62), colori
        # current (36,113,163) / GPU (226,126,34) / CPU (112,128,144).
        Wd, Ht = 616, 216
        L, R, T, B = 132, 56, 22, 24
        pw, ph = Wd - L - R, Ht - T - B
        conv = self.bench["w"] * self.bench["h"] / 1e6
        bars = [(name, v * conv, any(t in name for t in
                  ("CUDA", "Vulkan", "4070", "5070", "Radeon")))
                for name, v in BENCH_REF]
        bars.append((backend() + " \u2014 " + _("b.thisrun"), mpix, True))
        cur_lab = bars[-1][0]
        bars.sort(key=lambda kv: -kv[1])
        mx = max(v for _, v, _ in bars) * 1.15
        cv = tk.Canvas(parent, width=Wd, height=Ht, highlightthickness=0, bg="white")
        cv.create_text(L, 10, text="Confronto prestazioni (MPixel/s)",
                       anchor="w", font=("Segoe UI", 9, "bold"))
        for step in range(3):
            x = L + pw * step / 2
            cv.create_line(x, T, x, T + ph, fill="#dcdcdc")
            _v = mx * step / 2
            cv.create_text(x, T + ph + 12,
                           text=("%d" % _v if _v == int(_v) else "%.1f" % _v),
                           font=("Segoe UI", 8))
        cv.create_line(L, T, L, T + ph, fill="#808080")
        n = len(bars)
        row_h = ph / n
        bar_h = min(22.0, row_h * 0.62)
        for i, (name, v, is_gpu) in enumerate(bars):
            y = T + row_h * i + (row_h - bar_h) / 2
            cur = name == cur_lab
            col = "#2463a3" if cur else ("#e27e22" if is_gpu else "#708090")
            xe = L + pw * v / mx
            cv.create_text(L - 10, y + bar_h / 2, text=name, anchor="e",
                           font=("Segoe UI", 8))
            cv.create_rectangle(L, y, xe, y + bar_h, fill=col, outline="")
            _vt = "%d" % v if v == int(v) else "%.1f" % v
            cv.create_text(min(xe + 4, Wd - R + 4), y + bar_h / 2, text=_vt,
                           anchor="w", font=("Segoe UI", 8))
        return cv

    def _open_bench_win(self):
        if getattr(self, "_bench_win", None) is not None:
            try:
                if self._bench_win.winfo_exists():
                    self._bench_win.lift()
                    return
            except Exception:
                pass
        b = self.bench
        mi = auto_mi(b["half"])
        win = tk.Toplevel(self.root)
        win.title(_("b.title"))
        win.resizable(False, False)
        info = tk.Label(win, justify="left", anchor="w", wraplength=612,
                        text=f"{backend()} \u2014 {b['w']}x{b['h']} 1x AA = "
                             f"{b['w']}x{b['h']} elementary samples without averaging, "
                             f"{mi} max iterations, scale {2 * b['half']:.16e}, "
                             f"precision {S._PREC} \u2014 minimum duration {b['secs']:.0f} seconds.")
        info.pack(fill="x", padx=12, pady=(10, 6))
        mid = tk.Frame(win)
        mid.pack(fill="x", padx=12)
        self._bench_preview_lab = tk.Label(mid, width=320, height=180, bg="black")
        self._bench_preview_lab.pack(side="left")
        right = tk.Frame(mid)
        right.pack(side="left", fill="y", padx=(12, 0))
        self._bench_live_lab = tk.Label(right, text="0%  |  \u2014")
        self._bench_live_lab.pack(anchor="w")
        self._bench_result_lab = tk.Label(right, text="\u2014",
                                          font=("Segoe UI", 20, "bold"))
        self._bench_result_lab.pack(anchor="w", pady=(8, 0))
        self._bench_detail_lab = tk.Label(right, text="", wraplength=260, justify="left")
        self._bench_detail_lab.pack(anchor="w")
        tk.Label(right, text=_("b.auth")).pack(anchor="w", pady=(10, 2))
        crow = tk.Frame(right)
        crow.pack(anchor="w")
        self._bench_code_entry = tk.Entry(crow, font=("Consolas", 14, "bold"), width=19)
        self._bench_code_entry.config(state="readonly")
        self._bench_code_entry.pack(side="left")

        def _copia():
            self.root.clipboard_clear()
            self.root.clipboard_append(self._bench_code_entry.get())
            self._bench_copied_lab.config(text=_("v.copied"))

        tk.Button(crow, text=_("v.copy"), command=_copia).pack(side="left", padx=(8, 0))
        self._bench_copied_lab = tk.Label(crow, text="", foreground="#2ea44f")
        self._bench_copied_lab.pack(side="left", padx=(8, 0))
        self._bench_chart_holder = tk.Frame(win)
        self._bench_chart_holder.pack(padx=12, pady=(8, 0))
        self._bench_chart_spec(self._bench_chart_holder, 0.0).pack()
        btns = tk.Frame(win)
        btns.pack(fill="x", padx=12, pady=(10, 12))
        self._bench_expert_var = tk.BooleanVar(
            value=getattr(self, "_bench_mode", "standard") == "esperto")
        tk.Checkbutton(btns, text=_("b.modeExp"),
                       variable=self._bench_expert_var).pack(side="left")
        self._bench_close_btn = tk.Button(btns, text=_("d.chiudi"),
                                          command=self._bench_win_close)
        self._bench_close_btn.pack(side="right")
        self._bench_csv_btn = tk.Button(
            btns, text=_("b.csv"),
            command=lambda: self._bench_export_csv(*self._bench_win_last[:3]))
        self._bench_csv_btn.pack(side="right", padx=(0, 8))
        self._bench_start_btn = tk.Button(btns, text=_("b.go"),
                                          command=self._bench_win_toggle)
        self._bench_start_btn.pack(side="right", padx=(0, 8))
        self._bench_win = win
        self._bench_win_running = False
        self._bench_win_has_result = False
        win.protocol("WM_DELETE_WINDOW", self._bench_win_close)
        win.update_idletasks()
        _x = max(0, self.root.winfo_rootx() + (self.root.winfo_width() - win.winfo_width()) // 2)
        _y = max(0, self.root.winfo_rooty() + (self.root.winfo_height() - win.winfo_height()) // 3)
        win.geometry(f"+{_x}+{_y}")
        self._bench_win_sync_buttons()
        self._bench_win_poll()

    def _bench_win_sync_buttons(self):
        if getattr(self, "_bench_win", None) is None:
            return
        _run = getattr(self, "_bench_win_running", False)
        self._bench_start_btn.config(
            text=_("b.cancel") if _run else _("b.go"))
        self._bench_close_btn.config(state="disabled" if _run else "normal")
        self._bench_csv_btn.config(
            state="normal" if (not _run and getattr(self, "_bench_win_has_result", False))
            else "disabled")

    def _bench_win_toggle(self):
        if getattr(self, "_bench_win_running", False):
            self._bench_cancel = True
            return
        if getattr(self, "_bench_running", False):
            return
        self._bench_result_lab.config(text="\u2026")
        self._bench_detail_lab.config(text="")
        self._bench_live_lab.config(text="0%  |  \u2014")
        self._bench_code_entry.config(state="normal")
        self._bench_code_entry.delete(0, "end")
        self._bench_code_entry.config(state="readonly")
        self._launch_bench_worker()

    def _bench_win_close(self):
        if getattr(self, "_bench_win_running", False):
            return
        _after = getattr(self, "_bench_win_after", None)
        if _after is not None:
            try:
                self.root.after_cancel(_after)
            except Exception:
                pass
            self._bench_win_after = None
        win, self._bench_win = getattr(self, "_bench_win", None), None
        if win is not None:
            try:
                win.destroy()
            except Exception:
                pass

    def _bench_win_poll(self):
        win = getattr(self, "_bench_win", None)
        if win is None:
            return
        try:
            if not win.winfo_exists():
                self._bench_win = None
                return
        except Exception:
            self._bench_win = None
            return
        # preview (primo frame del worker, mostrata una volta)
        _prev = getattr(self, "_bench_preview", None)
        if _prev is not None and getattr(self, "_bench_preview_photo", None) is None:
            try:
                _ph = ImageTk.PhotoImage(_prev)
                self._bench_preview_lab.config(image=_ph)
                self._bench_preview_photo = _ph
            except Exception:
                pass
        # progress live (max 1/s)
        _now = time.monotonic()
        if getattr(self, "_bench_final", None) is None and \
                _now - getattr(self, "_bench_live_last", 0.0) >= 1.0:
            self._bench_live_last = _now
            _run, _el, _count = getattr(self, "_bench_progress", (0, 0.0, 0))
            _secs = max(self.bench["secs"], 1e-9)
            _runs = 3 if getattr(self, "_bench_mode", "standard") == "esperto" else 1
            _pct = min(100, int((_run + _el / _secs) / _runs * 100))
            _factor = getattr(self, "_bench_factor", 1.0)
            _rate = (_count * _factor * self.bench["w"] * self.bench["h"]
                     / max(_el, 0.2)) if _el > 0 else 0.0
            self._bench_live_lab.config(
                text=f"{_pct}%  |  {self._fmt_rate(_rate) if _el > 0.2 else '\u2014'}")
        # esito
        _fin = getattr(self, "_bench_final", None)
        if _fin is not None:
            self._bench_final = None
            self._bench_win_running = False
            self._bench_win_has_result = False
            count, secs, err, factor, cancelled = _fin
            if cancelled:
                self._bench_live_lab.config(text=_("st.bcancel"))
                self._bench_result_lab.config(text="\u2014")
                self._bench_detail_lab.config(text="")
            elif err or count == 0:
                self._bench_live_lab.config(text="")
                self._bench_result_lab.config(text=_("b.failed"))
                self._bench_detail_lab.config(text=str(err or ""))
                S.log("bench: %s" % (err,))
            else:
                _rps = count / secs * factor
                _mpix = _rps * self.bench["w"] * self.bench["h"] / 1e6
                _frames_eq = int(round(count * factor))
                self._bench_live_lab.config(text="")
                self._bench_result_lab.config(text=f"{_mpix:.1f} MPixel/s")
                self._bench_detail_lab.config(
                    text=f"{_frames_eq} frame ({_frames_eq / secs:.1f} frame/s) "
                         f"{self.bench['w']}x{self.bench['h']} AA1x in {secs:.1f} s on {hw_name()}")
                _code = make_code(_rps, hw_name(), backend(), S._PREC, VERSION,
                                  auto_mi(self.bench["half"]), self.bench["secs"])
                self._bench_code_entry.config(state="normal")
                self._bench_code_entry.delete(0, "end")
                self._bench_code_entry.insert(0, fmt_code(_code))
                self._bench_code_entry.config(state="readonly")
                for _ch in self._bench_chart_holder.winfo_children():
                    _ch.destroy()
                self._bench_chart_spec(self._bench_chart_holder, _mpix).pack()
                self._bench_win_last = (count, secs, factor)
                self._bench_win_has_result = True
            self._bench_win_sync_buttons()
        self._bench_win_after = win.after(100, self._bench_win_poll)

    def run_benchmark(self):
        if getattr(self, "_bench_running", False):
            self.status.config(text=_("st.bbusy"))
            return
        # v7.2.0: modalita' scelta memorizzata (flush config entro 1 s / exit).
        self._cfg_dirty = True
        # v6.1.1: mai in contesa col ricalcolo NxN sullo stesso device
        # (un kernel gigante in parallelo al bench crollava il conteggio).
        # Se una foto e' in corso, il bench parte accodato a fine ricalcolo.
        if getattr(self, "_photo_running", False):
            self._bench_after_photo = True
            self._photo_pending = False
            self.status.config(text=_("st.bphoto"))
            return
        self._start_bench()

    def _start_bench(self):
        self._bench_after_photo = False
        self._photo_pending = False
        if self._full_timer is not None:
            self.root.after_cancel(self._full_timer)
            self._full_timer = None
        self._open_bench_win()
        self._launch_bench_worker()

    def _launch_bench_worker(self):
        self._bench_running = True
        self._bench_cancel = False
        self._bench_cancelled = False
        self._bench_final = None
        self._bench_preview = None
        self._bench_preview_photo = None
        self._bench_progress = (0, 0.0, 0)
        self._bench_live_last = 0.0
        _ev = getattr(self, "_bench_expert_var", None)
        if _ev is not None:
            self._bench_mode = "esperto" if _ev.get() else "standard"
        self._busy_on()
        _n = 3 if getattr(self, "_bench_mode", "standard") == "esperto" else 1
        self.status.config(text=f"{_('st.brun')} ({self.bench['secs']:.0f} s"
                                + (f" × {_n}..." if _n > 1 else "...") + ")")
        self._bench_win_running = True
        self._bench_win_sync_buttons()
        threading.Thread(target=self._bench_worker, daemon=True).start()

    def _bench_worker(self):
        b = self.bench
        mi = auto_mi(b["half"])
        # v7.2.0: diluizione GPU — 2x per lato (4x area): l'overhead fisso
        # per-iterazione (Python/launch/sync) si ammortizza x4 e l'rps
        # riportato = misurato x4 (kernel e copie restano nella misura:
        # scalano col'area). La CPU resta 1x (a 4x area sarebbe troppo lenta).
        scale = BENCH_GPU_SCALE if S._ACTIVE != "cpu" else 1
        bw = min(b["w"] * scale, 7680)
        bh = min(b["h"] * scale, 7680)
        factor = (bw * bh) / (b["w"] * b["h"])
        self._bench_factor = factor
        need = bw * bh * 3
        bench_buf = None
        # v5.6.0: il buffer di lavoro serve solo al percorso CUDA (Metal/Vulkan
        # usano il proprio buffer, CPU la memoria numpy).
        # v6.2.3: se lo split e' attivo, non passo buf (lo split alloca i
        # propri buffer per-device; passare buf=... forzo il single).
        if S._ACTIVE == "cuda" and not _cuda_split_ready(b["h"]):
            try:
                import cupy as cp
                _dev = S._CUDA_DEVICES[S._CUDA_DEV][0] if S._CUDA_DEVICES else 0
                with cp.cuda.Device(_dev):
                    bench_buf = cp.empty((need,), dtype=cp.uint8)
            except Exception:
                bench_buf = None
        def render():
            # Benchmark sempre in Mandelbrot (workload fisso SPEC §6.1),
            # anche se la vista interattiva e' in Julia mode.
            return compute(b["cx"], b["cy"], b["half"], bw, bh, mi,
                           buf=bench_buf, julia=False)
        # v7.2.1: deadline PER RENDERING (pre-warmup e finestra di misura):
        # un singolo render bloccato deve dare un errore, non un hang
        # infinito del benchmark (niente da fare col cap di 0.7 s / b['secs']
        # se il blocco e' DENTRO un render). Metal ha gia' il proprio timeout
        # (METAL_TIMEOUT_S, qui +5 s di margine); CPU: single-core numpy
        # puo' essere davvero lento -> limite generoso.
        rlimit = (METAL_TIMEOUT_S + 5) if S._ACTIVE == "metal" \
            else BENCH_RENDER_LIMIT_S
        def render_dl():
            t0 = time.perf_counter()
            r = render()
            if time.perf_counter() - t0 > rlimit:
                raise RuntimeError(_("b.renderlimit") % rlimit)
            return r
        # v7.2.0: pre-warmup PRIMA della finestra di misura (bounded: <=50
        # rendering e <=0.7 s): clock GPU, buffer pinned, kernel esatto —
        # tutti fuori dalla misura. Errore qui = benchmark fallito.
        t_w = time.perf_counter()
        self._bench_preview = None
        try:
            for _ in range(50):
                if getattr(self, "_bench_cancel", False):
                    self._bench_cancelled = True
                    self._bench_result = (0, b["secs"], None, factor)
                    self._bench_finished = True
                    return
                if time.perf_counter() - t_w > 0.7:
                    break
                _img = render_dl()
                if self._bench_preview is None and _img is not None:
                    try:
                        self._bench_preview = _img.resize((320, 180))
                    except Exception:
                        pass
        except Exception as ex:
            self._bench_log("pre-warmup fallito", ex)
            self._bench_result = (0, b["secs"], str(ex), factor)
            self._bench_finished = True
            return
        # v7.1.0 (esperto): N prove da b['secs'] s, vale la migliore tra
        # quelle completate; errore -> stop (il device e' probabilmente
        # occupato/in reset, riprovare non serve).
        runs = 3 if getattr(self, "_bench_mode", "standard") == "esperto" else 1
        best = 0
        err = None
        for run in range(runs):
            if runs > 1:
                self.root.after(0, lambda r=run: self.status.config(
                    text=_("st.bexp").format(r + 1, runs)))
            _t0run = time.perf_counter()
            t_end = _t0run + b["secs"]
            count = 0
            ok = True
            while time.perf_counter() < t_end:
                if getattr(self, "_bench_cancel", False):
                    self._bench_cancelled = True
                    ok = False
                    break
                try:
                    render_dl()
                    count += 1
                    self._bench_progress = (run, time.perf_counter() - _t0run, count)
                except Exception as ex:
                    self._bench_log("misura fallita (prova %d/%d)"
                                    % (run + 1, runs), ex)
                    err = str(ex)
                    ok = False
                    break
            if count > best:
                best = count  # anche parziale (come prima: il dialog mostra
                # il risultato se count > 0, l'errore solo se tutto fallito)
            if not ok:
                break
        count = best
        if count == 0 and err is None:
            err = _("b.norender")
        if count == 0:
            self._bench_log("benchmark completato a 0 rendering "
                            "(err=%r)" % (err,))
        # thread-safe: il thread principale (in _poll) rileva il flag e mostra il risultato
        self._bench_result = (count, b["secs"], err, factor)
        self._bench_finished = True

    def _bench_log(self, ctx, ex=None):
        # v7.2.1: esito/ambiente del benchmark in ~/mandelbrot/bench.log —
        # per diagnosticare hang/crash su hardware non collaudato (l'utente
        # puo' inviarci il file). Troncato a ~200 righe per restare piccolo.
        # Silenzioso: un errore qui non deve mai rompere il benchmark.
        import platform
        import sys
        import traceback
        p = os.path.join(os.path.dirname(CONFIG_PATH), "bench.log")
        try:
            os.makedirs(os.path.dirname(p), exist_ok=True)
            old = []
            if os.path.exists(p):
                with open(p, "r", encoding="utf-8", errors="replace") as f:
                    old = f.readlines()
            e = [
                "=" * 62 + "\n",
                "%s  %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S"), ctx),
                "versione : %s\n" % VERSION,
                "motore   : %s\n" % backend(),
                "hw       : %s\n" % hw_name(),
                "os       : %s\n" % platform.platform(),
                "python   : %s\n" % sys.version.split()[0],
                "numba    : %s\n" % (S._NUMBA_OK,),
                "bench    : cx=%s cy=%s half=%s w=%s h=%s secs=%s mode=%s\n"
                    % (self.bench["cx"], self.bench["cy"], self.bench["half"],
                       self.bench["w"], self.bench["h"], self.bench["secs"],
                       getattr(self, "_bench_mode", "standard")),
            ]
            if ex is not None:
                e.append("errore   : %r\n" % (ex,))
                e.append("".join(traceback.format_exception(
                    type(ex), ex, ex.__traceback__)))
            with open(p, "w", encoding="utf-8") as f:
                f.write("".join(old[-150:] + e))
        except Exception:
            pass
        S.log("bench: %s%s" % (ctx, (" (%r)" % (ex,)) if ex is not None else ""))

    def _bench_done(self, count, secs, err, factor=1.0):
        self._bench_running = False
        self._busy_off()
        self.status.config(text=_("st.bdone"))
        # La finestra benchmark (se aperta) mostra il risultato dal poll;
        # senza finestra (chiusa a run finita) resta solo lo status.
        self._bench_final = (count, secs, err, factor,
                             getattr(self, "_bench_cancelled", False))
        self.recalc_scaled()

    def recalc_scaled(self):
        n = self._recalc_n()
        if n <= 1:
            self.request_render(_("q.manual"))
        else:
            self.take_photo(n)

    def take_photo(self, n=2):
        # v5.9.6: foto antialiasing: ricalcola la vista corrente a NxN per
        # lato e mostra la media NxN dei pixel vicini. Eseguita
        # in background (come il benchmark): cursore hourglass, UI viva.
        # Per vedere la foto bisogna aspettare senza toccare: se vista,
        # palette, motore o precisione cambiano durante il calcolo, la
        # foto stantia viene scartata.
        # v5.9.7: all'avvio invalida i render interattivi in volo/pendenti
        # (stessa vista): bump di S._GEN (ferma le bande CPU, fa scartare il
        # frame al worker) + cancella il full-render ritardato di
        # request_render, altrimenti sovrascriverebbero la foto con la
        # versione non antialiased.
        # v5.10.0: fattore N parametrico (2 = Ricalcola 2x2, 4 = Ricalcola 4x4):
        # 4x4 = 16x pixel, molto piu' lento e pesante in memoria.
        # v5.11.0: scala 1x1/2x2/4x4/8x8 dal dropdown unico + guardia memoria
        # (rifiuto prima di allocare) + w,h nello snapshot stantio (un resize
        # durante il calcolo scarta invece di mostrare uno stirato NEAREST).
        # v6.0: se un ricalcolo e' gia' in corso, la richiesta non si perde
        # (pending latest-wins: _photo_done rilancia sulla vista corrente).
        # v6.1.1: durante il benchmark niente foto (GPU in esclusiva al bench).
        if getattr(self, "_bench_running", False):
            self.status.config(text=_("st.bphotoff"))
            return
        if getattr(self, "_photo_running", False):
            self._photo_pending = True
            self.status.config(text=_("st.photoq"))
            return
        try:
            n = int(n)
        except Exception:
            n = 2
        n = max(2, min(8, n))
        w, h = self.canvas_size()
        # v6.1: niente tetto statico: rifiuto solo se la stima supera la
        # memoria davvero disponibile (VRAM + RAM).
        ok, why = _photo_mem_ok(n, w, h)
        if not ok:
            self.status.config(text=why, foreground=ERR_FG)
            return
        view = (self.cx, self.cy, self.half, self.eff_mi(),
                S._PALETTE, S._ACTIVE, S._PREC, w, h)
        if self._full_timer is not None:
            self.root.after_cancel(self._full_timer)
            self._full_timer = None
        self._gen += 1
        S._GEN[0] = self._gen
        self._photo_running = True
        self.recalc_btn.config(state="disabled")
        self._busy_on()
        self.status.config(text=_("st.photobusy").format(n, n))
        threading.Thread(target=self._photo_worker, args=(view, w, h, n),
                         daemon=True).start()

    def _photo_worker(self, view, w, h, n):
        # Box-filter NxN sullo spazio RGB: unico code-path per tutti i
        # backend (la GPU colora in-kernel, nessun it/mag su host).
        # Nessuna cancellazione durante il calcolo (il risultato stantio
        # e' scartato in _photo_done, non qui).
        # v5.11.0: MemoryError -> errore pulito (mostrato in _photo_done);
        # workspace CPU gigante non inquinato in cache (pop dopo l'uso).
        t0 = time.perf_counter()
        try:
            big = compute(view[0], view[1], view[2], n * w, n * h, view[3])
            if big.size != (n * w, n * h):
                big = big.resize((n * w, n * h), Image.BILINEAR)
            a = np.asarray(big)
            small = (a.reshape(h, n, w, n, 3).mean(axis=(1, 3)) + 0.5).astype(np.uint8)
            img = Image.fromarray(small, "RGB")
            self._photo_result = (img, view, n, time.perf_counter() - t0, None)
        except MemoryError:
            self._photo_result = (None, view, n, 0.0,
                                  "memoria insufficiente: riduci la finestra o usa N minore")
        except Exception as ex:
            self._photo_result = (None, view, n, 0.0, str(ex))
        finally:
            try:
                S._CPU_WS.pop((n * w, n * h, "f32"), None)
                S._CPU_WS.pop((n * w, n * h, "f64"), None)
            except Exception:
                pass
        self._photo_finished = True

    def _photo_done(self, img, view, n, rt, err):
        # Unico punto di uscita (anche in errore): ripristina sempre
        # cursore e pulsanti, come _bench_done.
        # v6.0: se durante il calcolo e' arrivata un'altra richiesta
        # (pending), rilancia sulla vista corrente con la scala persistente.
        # v6.1.1: ma il benchmark accodato ha precedenza (esclusiva GPU).
        self._photo_result = None
        self._photo_running = False
        self.recalc_btn.config(state="normal")
        self._busy_off()
        if getattr(self, "_bench_after_photo", False):
            self._photo_pending = False
            self._start_bench()
            return
        if self._photo_pending:
            self._photo_pending = False
            self.recalc_scaled()
            return
        if err:
            self.status.config(text=_("st.photofail") + err)
        elif (self.cx, self.cy, self.half, self.eff_mi(),
                S._PALETTE, S._ACTIVE, S._PREC, *self.canvas_size()) != view:
            self.status.config(text=_("st.photostale"))
        else:
            self._show(img, _("q.aaphoto").format(n, n), rt)
def _shot(argv):
    """Headless PNG render (v7.7.1, parita' macos-swift 7.7.2 / linux-c --diag):
    cpu f64, AA via box-filter (stesso code-path dell'export), progress
    `shot N%` su stderr. Nessun Tk coinvolto."""
    a = argv

    def usage():
        print("usage: mandel.py --shot out.png W H cx cy scale maxIter palette aa"
              " [julia [jcx jcy]]", file=sys.stderr)
        return 2

    if len(a) < 8:
        return usage()
    try:
        out, w, h = a[0], int(a[1]), int(a[2])
        cx, cy, scale = float(a[3]), float(a[4]), float(a[5])
        mi, pal = int(a[6]), int(a[7])
        aa = int(a[8]) if len(a) > 8 else 1
    except (ValueError, IndexError):
        return usage()
    if not (math.isfinite(cx) and math.isfinite(cy)
            and math.isfinite(scale) and scale > 0):
        return usage()
    # v7.8.1: limiti anti-OOM (il workspace f64 e' ~150B/px: 16Mpx ~= 2.5GB
    # di picco) + mai sovrascrivere in silenzio + jcx/jcy finiti.
    if not (1 <= w <= 7680 and 1 <= h <= 7680):
        return usage()
    if pal not in range(len(PALETTES)) or aa not in (1, 2, 4, 8):
        return usage()
    if aa * w * aa * h > 16 * 1024 * 1024:
        print("shot too big: AA·W·AA·H over 16 Mpx", file=sys.stderr)
        return 2
    if os.path.exists(out):
        print("file exists, not overwriting: %s" % out, file=sys.stderr)
        return 2
    julia = len(a) > 9 and a[9] == "julia"
    try:
        jcx = float(a[10]) if len(a) > 10 else -0.7
        jcy = float(a[11]) if len(a) > 11 else 0.27015
    except ValueError:
        return usage()
    if not (math.isfinite(jcx) and math.isfinite(jcy)):
        return usage()
    mi = max(50, min(50000, mi))  # SPEC clamp iterazioni
    S._ACTIVE = "cpu"
    apply_palette(list(PALETTES)[pal])
    total = aa * h
    last = [0]

    def progress(done):
        pct = done * 100 // max(1, total)
        if pct != last[0]:
            last[0] = pct
            sys.stderr.write("\rshot %d%%" % pct)
            sys.stderr.flush()
        return True

    big = compute(cx, cy, scale / 2.0, aa * w, total, mi, prec="f64",
                  julia=julia, jcx=jcx, jcy=jcy, progress=progress)
    if aa > 1:
        arr = np.asarray(big)
        small = (arr.reshape(h, aa, w, aa, 3).mean(axis=(1, 3)) + 0.5).astype(np.uint8)
        img = Image.fromarray(small, "RGB")
    else:
        img = big if big.size == (w, h) else big.resize((w, h), Image.BILINEAR)
    img.save(out)
    sys.stderr.write("\n")
    print("saved %s" % out)
    return 0


def main(argv=None):
    args = sys.argv[1:] if argv is None else list(argv)
    if args[:1] == ["--shot"]:
        return _shot(args[1:])
    root = tk.Tk()
    root.geometry("1152x720")
    MandelbrotApp(root)
    root.mainloop()

if __name__ == "__main__":
    main()

