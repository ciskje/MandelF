# TODO — linux-c

- [x] `linux-c`: rendering speed optimizations (sqrt-free cardioid, SIMD vector escape loop for f64/f32, dynamic atomic row work-stealing, thread cap lifted).
- [x] `linux-c`: status bar + benchmark feedback (standard 960x540 zone, live progress, Esc cancel, view preserved) + SPEC §5.4 status text.
- [x] `linux-c`: SPEC convergence — toolbar row (Home/Reset/Benchmark buttons + iterations/palette/AA controls) per §5.2 (+AA 8x, Home back-to-set animation).
- [x] `linux-c`: Julia mode (render f32+f64, click sets c, R resets c, status, toolbar, View menu, zone round-trip).
- [x] `linux-c`: history (200, Alt+Left/Right, View Back/Forward) + zone JSON via zenity + settings persistence + busy cursor.
- [x] `linux-c`: SPEC convergence — benchmark dialog (colored preview, progress, result, CSV) per §6.1 (Cancel/CSV/Close, file `~/.config/MandelF/bench.csv`, best-per-engine chart).
- [ ] `linux-c`: SPEC convergence — tiled hi-res PNG export + zoom video (ffmpeg) per §6.2–§6.3 (now PPM only, no extra dep by design).
- [x] `linux-c`: PNG save (built-in writer) + JPG via libjpeg (optional at build time); `s`/`j` keys + File menu + `--shot` by extension.
- [x] `linux-c`: non-blocking render (worker thread + generation counter, like generic-python) — view/bench/anim off the UI thread, progressive display, Esc cancel.
- [ ] `linux-c`: first screenshots (`s` save → convert PPM→PNG into `screenshots/`) + visual check on this X11 box after `apt install gcc libx11-dev`.
