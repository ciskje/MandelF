# CHANGELOG — linux-c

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
- Render worker thread: UI stays responsive during long renders (progressive
  display, supersede on new request, Esc cancels bench/anim).
- Benchmark dialog (SPEC §6.1): colored preview of the standard zone,
  live progress, history chart with windows-c reference bars + local
  bests from bench.csv + always-visible current result, CSV export
  (UTC timestamp); dialog text is ASCII-only (core X11 fonts).
- Drag-pan with zero renders in flight: the current image follows the mouse
  (throttled repaints), one full render on release; rapid zooms wipe
  progressively over the old image instead of flashing.
- Flicker-free presentation: everything composes on an offscreen pixmap,
  one XCopyArea to the window; Expose only re-presents.
- View maps onto the visible area between menu/toolbar and status bar
  (was: full window, image looked off-center); headless shots keep the
  full frame.
- Reset (and Home target, and fresh startup) frames the whole set with
  margin for the current aspect (`max(1.7, 1.25*W/Hvis)`); Reset also
  restores AA 1x.
- Quarter-res previews while dragging (SPEC §2.7, bilinear upscale): after
  300 ms of stillness the full render starts automatically. Preview
  iterations capped at 2000 (shortcut: deep-zoom previews stay under
  ~0.1 s; colors/detail differ from the final render).
