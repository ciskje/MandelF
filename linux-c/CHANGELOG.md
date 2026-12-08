# CHANGELOG — linux-c

## 7.9.1 - 2026-12-08

- Audit fixes: `save_ppm` now writes tmp+rename (was truncate-on-write,
  could leave corrupt files on disk-full); `--shot` opens with
  `O_CREAT|O_EXCL` (race-free no-overwrite); `jfind` skips over string
  values so a key name inside a value is not mistaken for the key;
  favorites list uses `qsort` instead of bubble sort; file header and
  AGENTS.md updated to match reality (7.9.x, non-blocking, PNG/JPG,
  zones/favorites, tiling).
- Verified: make clean, `--diag` PASS (137 keys), `--shot` fresh/refuse/
  no-tmp-leftovers, GUI export 3840×2158 PNG via tiles saved OK.

## 7.9.0 - 2026-12-08

- Lockstep join with windows-c 7.9.x (same instant-drag intent): the view
  already pans immediately — the displayed frame shifts by the mouse delta
  on every move (80 ms throttled quarter-res preview refines it, exposed
  strips stay black) — daily user-tested, no code change needed. The
  7.9.1 TickCount-wrap fix does not apply (64-bit `now_ms`, immune by
  construction). Verified on Linux: make clean, `--diag` PASS.

## 7.8.0 - 2026-12-08

- Lockstep catch-up with macos-swift/generic-python 7.8.x (same intent
  set, no new behavior): 4K display export preset, match screen aspect,
  live tile progress in the save dialog, headless `--shot` progress +
  16 MP cap + no-overwrite, export auto-close after save, ffmpeg under
  `timeout -k 10 -s TERM` (120+2s/frame budget), live render % in the
  status bar, EFIGS UI. All verified on Linux (make clean,
  `--diag`/`--bench`/`--shot`/`--video` incl. refusal and ffmpeg-failure
  paths with PNGs kept).

## 7.7.6 - 2026-12-08

- Toolbar gains the visible `Auto` checkbox (SPEC §5.2): the automatic
  iteration toggle lived hidden behind clicking the value box (`T_MIVAL`)
  and the `a` key; now it is a real checkbox with checkmark, same state.

## 7.7.5 - 2026-12-08

- Robustness catch-up (parity with windows-c 7.8.x): ffmpeg encode runs
  under `timeout -k 10 -s TERM` with a generous `120 + 2*frames` s budget
  (a hung encode used to wedge the worker forever; PNGs are kept and the
  timeout reported); the export sheet closes itself after a successful
  save (failures stay open for retry); headless `--shot` refuses >16 MP
  and existing files instead of writing blindly.
- Verified: make clean, `--diag`/`--bench`/`--shot` PASS (incl. refusal
  paths), `--video` smoke through the timeout wrapper, fresh screenshots.

## 7.7.4 - 2026-12-08

- Fix: `Esc`/`q` with a menu, popup or the About box open quit the app
  instead of just dismissing. Now the first press only closes what is
  open; quitting (or cancelling a job) takes a second press.
- Headless `--shot` prints render progress percent on stderr
  (`shot N%` per band, like the other envs).

## 7.7.3 - 2026-12-08

- Fix: Home (back-to-set) followed the wrong trajectory — center moved
  linearly in eased time, rushing to the target while still deeply
  zoomed. Center now follows the scale (parity with windows-c §5.11):
  zoom out first, pan during the last decades. Verified live (4×
  "home: done", full set restored).

## 7.7.2 - 2026-12-08

- Tiled hi-res PNG export (SPEC §6.2): the save path renders 512×512
  working tiles, row-major, copied row-by-row into the result bitmap;
  subsample positions stay on the global grid (pixel-identical to a
  whole-image render, `--diag` proves it incl. mirror tiles and AA2x).
  Mirror now happens at tile level (conjugate row copies).
- Window title shows only `MandelF linux-c v7.7.2` (SPEC §5.1): the live
  status bar already carries center/width/iterations/palette/AA/engine.

## 7.7.1 - 2026-12-08

- Match Screen Aspect (parity macos-swift 7.8.5 / windows-c 7.7.2,
  verified on Linux): View menu `Match screen aspect  (t)` + `t` key
  resizes the window to the screen aspect (3840 long side, clamped);
  save dialog preset 0 = 4K display (EFIGS `d.disp4k` in 5 langs).
- Back-to-set runs 120 frames (SPEC §6.2/§5.11, was 60); menu renamed
  `Export` → `Generate`, benchmark on `Ctrl+B`, SPEC status hint.
- Verified audit fixes: JPG `rc = 0` on success (valid JPEG with
  libjpeg-turbo; GUI names the missing package without libjpeg),
  menu closes (and repaints) BEFORE blocking dialogs, Makefile JPG
  probe needs `<stdio.h>` before `<jpeglib.h>` with libjpeg-turbo 3.x.
- Version scheme X.Y.Z.B (build 0): window title shows `7.7.1`,
  About/log/`--diag` show the full `7.7.1.0`.
- EFIGS merged with upstream (136 keys × 5 langs, `--diag` PASS).

## 7.7.0 - 2026-12-06

- EFIGS UI (SPEC §5.13): every user-visible string in English, Français,
  Italiano, Deutsch, Español (C tables, English fallback); View → Language
  picker (native radiolist, same pattern as favorites: raw X11 has no
  submenus), checkmark persisted in the `Language` setting, applied live
  without restart (`auto` follows the system locale when EFIGS, else
  English). Verified with `--diag` (133 keys × 5 langs, fallback + locale
  mapping PASS).
- SPEC alignment: third menu `Export` → `Generate` (About box follows),
  save-zone dialog defaults to `zone.json`, palette popup shows the SPEC
  names (`Fire,Ice,Thermal,Ocean,Violet,Desert,Forest`), drag preview
  throttled to 80 ms (SPEC §5.5).
- Fix: `Ctrl+B` opens the benchmark (the label claimed it, only `b` worked).
- Diagnostics now verify the language tables headlessly (`--diag`).

## 7.6.0 - 2026-12-05

- Symmetry shortcut: full-frame renders centered on the real axis
  (cy==0, and real c for Julia) render the top half and mirror it —
  2.0x measured, output bit-identical (`--diag` checks direct-vs-mirror
  at AA1x+AA4x); view/preview/animation keep the direct render because
  chrome strips move the symmetry center off the image middle.
- Fast `t^0.35` via log2/exp2 (same LUT index, `--diag` checks max diff 0);
  coloring is dwarfed by the escape loop, so end-to-end gain is ~0 — kept
  because it is provably identical and never slower in steady state.
- `make pgo`: profile-guided build (diag + bench + shot as training);
  measured no gain on this CPU (escape branches are chaotic and
  unpredictable), kept as opt-in — measure on your machine.

## 7.5.0 - 2026-12-05

- Zoom video (`v` / Generate menu, fixed 120f/30fps/view AA; CLI `--video`
  with options): ease-out frames from the current zone to the full set
  with per-frame auto iterations, PNG sequence in a temp dir, H.264 MP4
  assembly via ffmpeg (even-size pad for yuv420p, PNGs kept when ffmpeg
  is missing or fails), worker job with status-bar progress, Esc cancels.
- Menus/functions aligned to windows-c per SPEC §5.3/§5.9: File has
  Benchmark item, View has Julia mode (with on/off state), Save favorite
  (Ctrl+D) + open/delete pickers in ~/.config/MandelF/zone, log/diagnostics
  dialog (Help menu, 200-line in-memory ring), separator rules, Generate =
  screenshot / zoom video / back-to-set; favorites use native dialogs
  instead of submenus (same pattern as zone load/save); toolbar-duplicate
  entries removed from the menus.

## 7.4.0 - 2026-12-05

- Save image (`s` / File menu) is a single native dialog: size dropdown
  (Vista corrente, Portatile 1366x768, Full HD 1920x1080, 2K QHD 2560x1440,
  4K UHD 3840x2160, Doppio 4K 7680x2160), AA dropdown (Come vista,
  1x/2x/4x/8x) and an editable file name box prefilled with a unique hash
  (`mandelf-{w}x{h}-aa{k}x-{hash}.png`, format from the extension, so
  repeated saves never overwrite) and a Browse button for folder + name; the File menu is closed first so it
  does not look stuck. The same view is freshly rendered full-bleed at the
  chosen size/AA (the on-screen frame carries black chrome strips, wrong
  for wallpapers), on the worker thread; the window turns into a progress
  bar (Cancel, Esc cancels, view stays interactive).
- Fix: save progress bar started at stale 100% (counters now reset on
  start) and had no visible track (light-gray track + blue fill).
- Fix: radio dots off-center (7px dot in 12px ring); ring now centered on
  the real font middle, dot perfectly centered 6px.
- Antialiased UI text via Xft loaded at runtime with dlopen (zero new build
  dependencies; DejaVu Sans, automatic fallback to bitmap core fonts when
  libXft is missing): all menus, buttons, dialogs and status bar render
  smooth; `--diag-xft` smoke-tests the path on an invisible pixmap.
- Readability + rounded controls: fixed menu/dropdown/status text drawn in
  border-gray (now dark), Helvetica 12 UI font (fallback clean/mixed-fixed/fixed),
  pill-style rounded buttons and entry (radius 6, raw X11 arcs) in toolbar
  and dialogs.
- Modernized look with zero new dependencies: bitmap sans UI font
  (Helvetica 12, fallback clean/misc-fixed/fixed) + bold centered dialog
  titles, light Adwaita-ish palette with hairline borders, blue primary
  action (Save/Start), dialogs open centered over the main window
  (transient hint), main window centered on screen at first run.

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
