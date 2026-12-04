# CHANGELOG — linux-c

## 7.3.3 - 2026-12-04

- Rendering speed optimizations (~2.5x on AVX): sqrt-free polynomial
  cardioid test, 256-bit SIMD escape cores (4-lane f64 / 8-lane f32 with
  `_mm256_testz` early-exit and periodic lane masking, bit-identical to
  scalar verified in `--diag`), dynamic atomic 4-row work-stealing across
  threads, and thread cap raised from 16 to 256.
- PNG save (built-in writer) and JPG quality 90 via libjpeg (optional at
  build time, graceful fallback); --shot picks format by extension.
- Single Save image dialog (native file picker, `s` / File menu): PNG /
  JPG / PPM filter list, format follows the chosen extension
  (.jpg/.jpeg = JPG, .ppm/.pgm = PPM, anything else = PNG).
- Fix: preview used the capped mi also as color divisor (wrong colors);
  the loop cap stays for speed but the mapping now uses the final mi,
  so fast pixels match the final render exactly.
- Fix: menu dropdowns painted under the toolbar; chrome now draws
  menus first, popups last.
- Fix: unchecked realloc on window resize (could crash); window size now
  capped like headless --shot (7680x4320), old buffer kept on OOM.
- Fix: torn screenshots (worker could copy a finished frame mid-save);
  saves now snapshot the frame under lock first.
- Fix: crash-safe saves (PNG, JPG, settings, zones) via write-tmp+rename.
- Fix: no more shell for mkdir (small mkpath instead; odd $HOME safe).
- Fix: single-thread fallback when thread/buffer allocation fails.
- Fix: wheel-zoom mid-drag rebases the pan origin (no more jump).
- Fix: cancel latency scales with iterations (more slices at deep zoom).
- Removed write-only VIEW_ACTIVE state.
- Docs: recorded the 256-vs-4096 LUT deviation (QUESTIONS.md, measured
  worst case ~4.2/255 per channel).

## 7.3.2 - 2026-12-04

- Initial Linux port: single-file C11 + X11 + pthreads viewer (`source/mandelf.c`).
- Math ported 1:1 from `generic-python`: view mapping, cardioid+bulb skip,
  smooth `it+1-log2(0.5*ln(mag))`, `t=(nu/mi)^0.35`, 256-entry truncated LUT,
  7 SPEC palettes, auto-MI `2000*(1+log10(1.5/half))` clamp 50..50000.
- Interactions: wheel zoom at cursor (0.7/1.43), click 2x, drag pan, arrows,
  auto/MI/palette/AA, PPM save, 8 s benchmark, `--diag/--bench/--shot`.
- Minimal menu bar (File/View/Bench/Help) drawn with raw X11, no extra deps.
- Status bar with save/bench feedback; benchmark on the standard 960x540
  zone (SPEC 6.1) with live progress, Esc cancel, view preserved.
- Status text after each render follows SPEC §5.4
  (Center/width/iter/palette/engine CPU-double).
- Toolbar (SPEC §5.2): Home/Reset/Benchmark, iterations stepper, palette
  and AA (1x/2x/4x/8x) dropdowns, engine/precision radios; Home runs a
  60-frame back-to-set animation (Esc stops it).
- 32-bit float render path (mapping + interior in double, escape in float,
  SPEC §2.5–§2.6); `--diag` checks f32-vs-f64 parity and Julia smoke.
- Julia mode (Ctrl+J, View menu, toolbar): `z(0)=pixel`, default
  `c=-0.7+0.27015i`, click sets `c`, `R` resets it; zones round-trip it.
- View history (200 entries, Alt+Left/Right, View menu Back/Forward).
- Zone JSON via native file dialogs (zenity) + settings persistence
  (`~/.config/MandelF/settings.json`).
- Busy cursor during worker renders, restored by the latest render.
- Render worker thread: UI stays responsive during long renders (instant
  quarter-res preview, then the full frame swaps in at once; progress %
  only, no row-by-row build-up; supersede on new request, Esc cancels).
- Save PNG (built-in writer, `s`) and JPG quality 90 via libjpeg (`j`,
  optional at build time with graceful fallback message).
- Benchmark dialog (SPEC §6.1): colored preview of the standard zone,
  live progress, history chart with windows-c reference bars + local
  bests from bench.csv + always-visible current result, CSV export
  (UTC timestamp); dialog text is ASCII-only (core X11 fonts).
- Drag-pan with zero renders in flight: the current image follows the mouse
  (throttled repaints), one full render on release; rapid zooms wipe
  progressively over the old image instead of flashing.
- Flicker-free presentation: everything composes on an offscreen pixmap,
  one XCopyArea to the window; Expose only re-presents.
- Menu dropdowns and toolbar popups paint above all chrome (were covered
  by the toolbar).
- View maps onto the visible area between menu/toolbar and status bar
  (was: full window, image looked off-center); headless shots keep the
  full frame.
- Reset (and Home target, and fresh startup) frames the whole set with
  margin for the current aspect (`max(1.7, 1.25*W/Hvis)`); Reset also
  restores AA 1x.
- previews while dragging (SPEC §2.7, bilinear upscale): after
  300 ms of stillness the full render starts automatically. Previews use
  1 pixel in 4 (half width and height) with the FULL iteration budget,
  so colors and interior match the final (only sharpness fills in).
