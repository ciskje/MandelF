# TODO — linux-c

- [ ] match screen aspect (parity macos-swift 7.8.5 / windows-c 7.7.2, code from Windows, UNBUILT): View menu "Match screen aspect  (t)" + `t` key + `do_match_aspect()` (XResizeWindow to screen aspect 3840-long-side, clamped, ConfigureNotify renders) + save preset 0 = 4K display + `Ctrl+B` opens bench + menu `Generate` + SPEC hint + back-to-set 120f — on Linux: `make` clean + smoke, then Z-bump + CHANGELOG + release
- [ ] audit fixes (code in main from Mac, UNVERIFIED): JPG rc=0; zenity shell_escape for ' in $HOME; headless malloc NULL checks; cpu_name comma strip; jgeti finite clamp + AaIndex default 0; --bench budget 1…60 + --video finite zone; XBUF free() (not XFree) + resize-leak fix; min height 130 (chrome 92 + status 22 + 16) — on Linux: build + `--diag`, then Z-bump + CHANGELOG + release

- [x] `linux-c`: heavy opts — symmetry mirror 2x when cy==0 (bit-identical, diag-checked AA1x+AA4x), fast t^0.35 via log2/exp2 (identical index, ~0 end-to-end: escape dominates), `make pgo` opt-in (no gain measured: chaotic branches).
- [x] `linux-c`: menus trimmed of toolbar duplicates, then aligned to windows-c (File/View/Generate/Help per SPEC: Benchmark item, Julia mode with state, favorites, log dialog, separators; Generate = screenshot/video/back-to-set).
- [x] `linux-c`: windows-c menu/function parity (File/View/Generate/Help per SPEC: Benchmark item, Julia mode with state label, favorites save/open/delete in ~/.config/MandelF/zone via native pickers, log/diagnostics dialog with 200-line ring, separators, Generate = screenshot/video/back-to-set).
- [x] `linux-c`: single-screen native save dialog (size + AA dropdowns, editable name with unique hash, worker render, progress bar + Cancel, Esc cancels) + `s` menu-close fix.
- [x] `linux-c`: modern look, zero new deps (Helvetica 12 sans + bold centered titles, light palette + hairline borders, blue primary buttons, dialogs centered transient over main window, main window centered at first run) + readable menu text + rounded buttons/entry.
- [x] `linux-c`: antialiased UI text via Xft dlopen (no build dep, DejaVu Sans, core fallback; `--diag-xft` invisible-pixmap smoke test).
- [x] `linux-c`: rendering speed optimizations (sqrt-free cardioid, SIMD vector escape loop for f64/f32, dynamic atomic row work-stealing, thread cap lifted).
- [x] `linux-c`: status bar + benchmark feedback (standard 960x540 zone, live progress, Esc cancel, view preserved) + SPEC §5.4 status text.
- [x] `linux-c`: SPEC convergence — toolbar row (Home/Reset/Benchmark buttons + iterations/palette/AA controls) per §5.2 (+AA 8x, Home back-to-set animation).
- [x] `linux-c`: Julia mode (render f32+f64, click sets c, R resets c, status, toolbar, View menu, zone round-trip).
- [x] `linux-c`: history (200, Alt+Left/Right, View Back/Forward) + zone JSON via zenity + settings persistence + busy cursor.
- [x] `linux-c`: SPEC convergence — benchmark dialog (colored preview, progress, result, CSV) per §6.1 (Cancel/CSV/Close, file `~/.config/MandelF/bench.csv`, best-per-engine chart).
- [ ] `linux-c`: SPEC convergence — tiled hi-res PNG export per §6.2 (save renders direct full-frame; tiling only matters for low-mem 8K).
- [x] `linux-c`: zoom video per §6.3 (`v` / Bench menu 120f/30fps/view AA + CLI `--video` with frames/fps/aa/size/zone options; ease-out + per-frame auto-MI, ffmpeg H.264 or kept PNGs, worker job + status progress, Esc cancels).
- [x] `linux-c`: PNG save (built-in writer) + JPG via libjpeg (optional at build time); `s`/`j` keys + File menu + `--shot` by extension.
- [x] `linux-c`: non-blocking render (worker thread + generation counter, like generic-python) — view/bench/anim off the UI thread, progressive display, Esc cancel.
- [ ] `linux-c`: first screenshots (`s` save → convert PPM→PNG into `screenshots/`) + visual check on this X11 box after `apt install gcc libx11-dev`.
