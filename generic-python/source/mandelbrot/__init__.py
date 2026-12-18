"""Mandelbrot v7.12.2 - pacchetto (ex mandel.py single-file).
STORICO completo: `git log --oneline`. Qui solo le ultime 10 voci
(lette da Help -> Novita` recenti...).
"""
VERSION = "7.12.2"

HISTORY = (
    ("7.12.2", "2026-12-18", "Frame screenshot Custom: la voce Custom del menu View chiede direttamente W×H (interi 320..16384, validazione come l'export) invece di riusare solo l'ultimo custom esportato; il valore inserito e' ricordato/persistito come dimensione custom. Serve a prendere le misure prima dello scatto."),
    ("7.12.1", "2026-12-18", "Zoom trackpad su Windows/Linux (SPEC §5.5): i delta continui dei touchpad di precisione scalano il fattore 0.7^(delta/120) invece di uno step pieno per evento; step discreti della rotella invariati, ramo Darwin invariato (throttle 90 ms). Pinch: Tk non espone i gesture Win32, resta la rotella continua."),
    ("7.12.0", "2026-12-18", "Undo/Redo con snapshot immagine (SPEC §5.8): Ctrl+Z/Ctrl+Shift+Z e voci menu Undo/Redo sugli stessi stack Back/Forward; ogni entry conserva PNG compresso (max 32, solo memoria) + label motore/precisione, ripristinato senza re-render per confrontare CPU/GPU 64-bit."),
    ("7.11.4", "2026-12-18", "Parita' UI SPEC §5 (audit 2026-12-18): pulsante Home, voce Match aspect (Ctrl+T), acceleratori menu e shortcut Alt+Left/Right, Ctrl+D, Ctrl+Shift+S/E/V/R (Ctrl+S torna Save zone); default CPU/f64/Auto off (MI 256), reset solo vista, titolo e status in formato SPEC, cursore a croce, log a sezioni. Round 2: export con precisione+info line e Save image diretto, zoom video con precisione/progress/Open, dropdown GPU con Auto sempre visibile con GPU, preview meta + throttle drag 80ms, zoom destro al rilascio, bounds finestra persistiti, log 720x480 centrato, benchmark con Start/CSV/MPixel. Round 3: export tiled 512 pixel-identico al full e finestra benchmark SPEC (auto-start, preview, progress live, chart MPixel/s, Start=cancel)."),
    ("7.11.3", "2026-12-18", "Metal: 64-bit anche su GPU via emulazione double-single (DS, hi/lo + termini d'errore di Dekker, compilazione senza fast-math); bottone f64 abilitato col motore Metal, parita' macos-swift."),
    ("7.11.2", "2026-12-18", "Allineamento etichette in tutti gli env: preset export 0 'Screen Proportions' / 'Proporzioni schermo' (era '4K display' / 'Schermo 4K'), parita' macos-swift."),
    ("7.11.1", "2026-12-17", "Dialog export: le caselle WxH riflettono sempre la dimensione risolta del preset selezionato (prima mostravano l'ultimo custom mentre il preset veniva renderizzato); digitando si passa a Custom come prima."),
    ("7.11.0", "2026-12-17", "Screenshot: dimensioni custom ricordate (ultimo WxH tra le sessioni) + preset telefoni in verticale (Edge 50 Fusion 1080x2400, Edge 70 Pro 1272x2772, OnePlus 8 Pro 1440x3168, OnePlus 5 1080x1920) + frame di inquadratura nel menu View (stesse dimensioni/orientamenti del dialog di export, rettangolo tratteggiato sulla vista)."),
    ("7.10.0", "2026-12-10", "Screenshot custom W×H sempre editabile nel dialog di export (campi larghezza×altezza attivi in ogni preset: digitando si passa a Custom; validazione rigorosa 320...16384 con messaggio in dialog; parita' windows-c)."),
    ("7.9.2", "2026-12-11", "Fix zoom trackpad troppo veloce: su Darwin on_wheel accetta al massimo uno step ogni 90 ms (i trackpad floodano eventi MouseWheel continui in Tk/Aqua; passo discreto rotella invariato altrove)."),
    ("7.9.1", "2026-12-11", "Allineamento Mac a windows-c 7.9.1: instant drag feedback (a ogni move l'immagine canvas e' spostata del delta mouse, poi la preview raffina; intent 7.9.0, il fix TickCount 7.9.1 e' solo windows-c) + macOS menu a singola barra senza duplicati (via il secondo _build_menu all'avvio) e bind/label Cmd+ solo Darwin (codice condiviso, Windows invariato)."),
    ("7.8.2", "2026-12-08", "Audit minori: backend GPU logga invece di inghiottire (set_cuda_device false in errore); verify case-insensitive; self-test Numba + caso Julia; --shot invariato."),
    ("7.8.1", "2026-12-08", "Audit fixes: lock sul render CPU condiviso (niente bande miste), zone rifiuta NaN/Inf, favorite con realpath + O_NOFOLLOW, --shot con tetto 16Mpx + no-overwrite + jcx/jcy finiti, ffmpeg killato a timeout."),
    ("7.8.0", "2026-12-08", "Export preset 0 = 4K con proporzioni dello schermo (lato lungo 3840, pronto per wallpaper; ex 'vista corrente'); _display_4k() da winfo_screenwidth/height."),
    ("7.7.1", "2026-12-08", "Headless --shot con progress shot N% su stderr (parita' macos-swift 7.7.2 / linux-c --diag): CPU f64, AA via box-filter come l'export; progress() in compute_cpu/engine.compute (False = cancella)."),
    ("7.7.0", "2026-12-07", "Fase 2 (coherence audit): Julia mode (z0=pixel, c fissa, mai early-out) su CPU/Numba/CUDA/Metal/Vulkan + menu View (Back/Forward history 200, Julia Ctrl+J + click-set-c, favoriti in zone/) + menu Generate (screenshot, zoom-video MP4, back-to-set 120f) + dialog log/diagnostics; zone/config con stato Julia; 25 nuove chiavi EFIGS."),
    ("7.6.0", "2026-12-06", "Parity/coerenza windows-c: toolbar ordine SPEC (Reset/Bench/Iter/Auto/Palette/AA + Motore/Precisione/GPU); spinner MI 50...50000 passo 50, +/- = ±50; radio precisione; export wallpaper; Benchmark in File; palette dropdown; ordine File; hint + tooltip; S/frecce/Ctrl+O/F1; drag 5px, wheel 0.7/1.43; deviazioni in QUESTIONS.md."),
    ("7.4.0", "2026-12-06", "EFIGS: interfaccia in 5 lingue (menu, toolbar, status, dialoghi, benchmark, verifica, help) con tabelle l10n.py, selettore Lingua nel menu Help, rilevamento lingua di sistema, chiave config language (default auto)."),
    ("7.3.2", "2026-10-17", "Palette allineate a SPEC §2.4 normativa (stessi 7x5 stop degli altri env + ocean/violet/desert/forest nuove) e smooth 1-based come SPEC §2.1 (it conta gli update); mapping t=(smooth/mi)^0.35 e LUT 256 invariati. Python-vs-Swift: 0.3 LSB medi."),
    ("7.3.1", "2026-10-17", "Refactor ponytail-audit: rimossi ~1266 righe/-1 dipendenza senza cambio comportamento (dead code, wrapper, duplicati, scalar tail condivise, dialog chrome condiviso, short-name/latch unificati)."),
)

# Compat: make_icon.py e vecchi `import mandel` usano questi nomi.
from .config import CX0, CY0, HALF0, MI0, auto_mi  # noqa: F401
from .state import apply_palette  # noqa: F401
from .cpu import compute_cpu  # noqa: F401
