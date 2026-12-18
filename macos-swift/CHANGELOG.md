# CHANGELOG — macos-swift

## v7.12.0

- Undo/Redo with image snapshots (SPEC §5.8): View menu Undo/Redo
  (Cmd+Z / Cmd+Shift+Z) alias Back/Forward; history entries keep a
  compressed PNG snapshot of the rendered image plus its
  engine/precision label (max 32, memory-only), restored instantly
  without re-rendering so CPU/GPU 64-bit renders of a zone can be
  compared side by side by toggling undo/redo.
- Fix: Back/Forward/Undo/Redo menu items stayed permanently disabled
  (SwiftUI commands read the model without observing it); commands now
  live in a dedicated Commands struct observing the model, and Cmd+Z /
  Cmd+Shift+Z are also handled by the global key monitor. Verified by
  accessibility automation: items enable after a history push and
  Undo/Redo toggle correctly. Every history push also registers with
  the window NSUndoManager, so the system Edit > Undo/Redo items work
  and enable correctly too. Undo/Redo live only in the Edit menu (no
  duplicates in View; Back/Forward stay in View).
- Verified: swift build 0 warnings, SelfCheck 51/51.

## v7.11.2

- UI parity alignment (root AGENTS §1.6): toolbar row 1 order now
  Engine → Precision → GPU; Home button stops a running back-to-set;
  iterations field disabled in Auto; Generate→Screenshot opens at
  Screen Proportions (preset 0); export sheet gains the
  engine/mode/palette/iterations info line and syncs precision from
  the main window; zoom-video sheet gains the precision picker and
  forwards Julia state; benchmark/log GPU precision texts fixed (were
  hardcoded 32-bit after DS); About lists the real ⌘[ / ⌘] history
  shortcuts; missing `st.favinside` translation added.
- Second parity round: Benchmark sheet gains the Start button (re-run
  in place, like windows-c); iterations stepper next to the field;
  zone/favorite/save errors now also show an alert; pinch zooms at the
  fingers, inverted (natural) wheel deltas handled, mouse-enter focus;
  Save PNG captures the displayed frame before re-rendering; GPU
  fallback note no longer overwritten in the status; Log shows open
  time and full saved settings at 9.75pt mono; window bounds/maximized
  restored from settings (§5.1); export/video precision pickers disabled
  when DS programs are unavailable; About menu renamed to MandelF with
  F1 shortcut and completed command list.
- Third parity round: extra Julia `c=` toolbar caption removed (Julia
  stays in the status bar per SPEC); export/video AA, frames and FPS
  pickers are now dropdowns like the SPEC combos; plain keys
  (R/S/+/-/arrows/Esc) handled form-level via a local event monitor
  (typing in text fields still works, arrows guarded for picker
  focus); zoom-video sheet gains the engine/mode/size info line; engine
  selector is two buttons so the GPU segment disables alone after a
  failed init.
- Engine selection is now filled accent on the active CPU/GPU button
  (obvious at a glance), and the 32/64 precision buttons share the same
  filled style (no more gray system segmented); benchmark sheet shows one always-visible
  Start/Cancel button like windows-c (Start idle, Cancel running),
  with Export CSV and a separate Close (disabled while running).
- Verified: swift build 0 warnings, SelfCheck 51/51.

## v7.11.1

- GPU 64-bit on Apple Silicon via double-single (DS) emulation in Metal:
  hi/lo float pairs with Dekker/Knuth error-free transformations, compiled
  with safe math (fast-math destroys the error terms; probed exact lo).
  The precision picker is now enabled for the GPU engine; the status
  reads GPU-double and `[beyond float!]` only shows in float mode.
  Measured on M1 at the standard workload: DS 1.42 MPixel/s vs CPU double
  0.67 (scalar+early-out) / 0.3 (SIMD4 bench).
- Verified: build 0 warnings, SelfCheck 51/51 (incl. DS vs CPU double).

## v7.11.0

- Catch-up to windows-c 7.11.0: export sheet always shows editable W×H
  fields in every preset (typing switches to Custom, strict 320...16384
  validation), remembers the last custom size (`CustomW`/`CustomH` in
  settings, seeded into the fields), adds portrait phone presets (Motorola
  Edge 50 Fusion 1080×2400, Motorola Edge 70 Pro 1272×2772, OnePlus 8 Pro
  1440×3168, OnePlus 5 1080×1920), and W/H fields mirror the resolved
  preset size (7.11.1 parity).
- View menu gains the Screenshot frame submenu (Off + export presets,
  dashed guide drawn inside the image view; Custom uses the remembered
  size).
- Export preset 0 label aligned across environments: "Screen Proportions"
  (already renamed in 7.9.1).
- Build number auto-increments at each packaging run (X.Y.Z.B scheme);
  About/log show the full version with build.
- Verified: debug build 0 warnings, SelfCheck 49/49, headless `--shot`
  smoke ok, DMG 7.11.0 (build 1) built on Mac 2026-12-18.

## v7.9.2

- Trackpad zoom fix: precise (continuous) scroll deltas scale the zoom
  factor (`0.7^(delta/120)`, deltas in pixels) and pinch applies
  incremental magnification instead of one full 0.7 step per event;
  mouse-wheel notches unchanged.
- Verified: build 0 warnings, SelfCheck 49/49, GUI scroll test.

## v7.9.1

- Catch-up to windows-c 7.9.1 (supersedes the unreleased 7.8.6 WIP):
  instant drag feedback — during a drag the current full-size frame
  shifts rigidly by the mouse delta (exposed strips black), then the
  throttled preview refines it (windows-c 7.9.0 intent; its 7.9.1
  TickCount fix is Windows-only, not present here).
- Export preset 0 renamed to "Proporzioni schermo" (was "Schermo 4K"),
  all 5 languages; pixel size still shown live.
- macOS menus merged into the single system menu bar: File/View commands
  now sit in the standard File/View menus (`CommandGroup(after: .newItem/
  .toolbar)`) instead of duplicate `CommandMenu` File/View (Help pattern,
  v7.7.1); Generate unchanged.
- Verified: build 0 warnings, SelfCheck 49/49, GUI check 2026-12-11
  (single File/View; File = New/zone/image/benchmark/Close, View =
  tabs/back-forward/Julia/aspect/favorites/language/full screen;
  drag pan+preview end-to-end in GUI).

## v7.8.5

- View menu gains "Match Screen Aspect" (Cmd+T): one-shot window resize
  to the current screen aspect, so the view frames exactly what export
  preset 0 will contain (WYSIWYG wallpaper framing).
- Verified: build 0 warnings, SelfCheck 49/49.

## v7.8.4

- Export sheet closes itself after a successful save (stays open on
  failure or panel cancel, so settings can be retried).
- Verified: build 0 warnings, SelfCheck 49/49.

## v7.8.3

- Export sheet shows live tile progress (`Rendering … 42%`), on CPU and
  GPU alike (long 4K AA8x exports are no longer a fixed label).
- Verified: build 0 warnings, SelfCheck 49/49.

## v7.8.2

- Audit minors: ffmpeg stderr race fixed (Locked), SIGTERM escalated to
  SIGKILL after ~2 s (single process, documented); back-to-set renders
  off the main thread (Esc responsive) and no longer clobbers a
  mid-animation AA change; `requestRenderNow` deleted.
- Verified: build 0 warnings, SelfCheck 49/49.

## v7.8.1

- Audit fixes: video keeps PNGs and reports failure instead of false
  "Saved" (kept-dir path preserved); favorites confined with
  standardized path + trailing separator; `--shot` validates
  dimensions/scale like the GUI dialog; Cancel never lands on a stale
  flag; superseded CPU renders abort via token mirror.
- Verified: build 0 warnings, SelfCheck 49/49.

## v7.8.0

- Export preset 0 is now 4K at the live screen aspect (long side 3840,
  wallpaper-ready; replaces Current view). Label shows live pixel size
  (e.g. "Schermo 4K (3840×2400)") in all 5 languages; `Spec.display4K`
  covered by SelfCheck.
- Verified: build 0 warnings, SelfCheck 49/49.

## v7.7.3

- View renders now show live progress in the status bar
  (`Computing … 42%`, CPU path only; GPU frames stay on the base text).
  Stale renders never touch the status (token guard).
- Verified: build 0 warnings, SelfCheck 46/46.

## v7.7.2

- Headless `--shot` now prints render progress (`shot N%` on stderr,
  per completed rows; mirrors the linux-c `--diag` per-band percent);
  `Fractal.render` gains an optional `progress` callback (cancel on false,
  default nil = old behavior).
- Export Size preset 0 shows the live view resolution
  (e.g. "Vista corrente (1280×720)" per language).
- Verified: build 0 warnings, SelfCheck 46/46, seal OK.

## v7.7.1

- Fix: the Help menu was duplicated (custom `CommandMenu` alongside the
  system one) — now replaces the system group (`CommandGroup(replacing:
  .help)`), single menu as SPEC requires.
- Verified: build 0 warnings, SelfCheck 46/46, seal OK.

## v7.7.0

- Joins the lockstep lead (windows-c / generic-python 7.7.0): 7.6.0 parity
  (aligned file naming, UI wording, status hint, GPU float-only picker
  gating, `diag_gpu.txt`, window-bounds/menu-tooltip deviations recorded)
  plus EFIGS UI (SPEC §5.13: 127 strings x en/fr/it/de/es, View → Language
  submenu with autonyms, `Language` setting, live apply).
- Verified on Apple Silicon with Xcode 27.2: build 0 warnings,
  SelfCheck 46/46 (incl. naming format, Julia, L10n table + spot checks).

## v7.3.1

- Ponytail-audit refactor, no behavior change: padded SIMD4 rows (tail
  merged into the vector loop), merged CPU/GPU benchmark sheets, shared
  `Video.frames` interpolation, removed dead state.
  (Mac build verification pending on this machine.)

## v2.24.2

- Version alignment (lockstep): same SPEC intent set as windows-c 2.24.2.
  No behavior change since 0.3.3.

## v0.3.1

- Benchmark chart: windows-c reference bars (CUDA/DirectX/CPU) + no-overlap
  layout (label gutter, values inside long bars, gridlines).
- CLI `--shot` headless PNG renderer; README with screenshots.

## v0.3.0

- Metal GPU engine (§4.1): float render + bench MSL, 88-byte params,
  LUT texture, autotune, single gate, CPU fallback.
- Genuine SIMD4 vector cores (bit-identical to scalar double).
- UI: engine CPU/GPU + device combo, GPU status, bench/export/video/log/CLI wired.
- Measured (MacBookAir M1): CPU double 0.3, GPU float 9.3 Mpixel/s.

## v0.2.1

- Fix pan direction; render at the view size (square pixels).

## v0.2.0

- Full SPEC CPU parity: 4 paths, LUT, SSAA, tiles, Julia, history,
  zones/favorites, settings, export, benchmark+CSV, video, back-to-set,
  log, about, CLI subset.

## v0.1.0

- Native SwiftUI viewer: CPU scalar renderer, drag pan, pinch zoom,
  iteration stepper, SelfCheck.
