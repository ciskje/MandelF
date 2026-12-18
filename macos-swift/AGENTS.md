# AGENTS.md — macos-swift (native SwiftUI, Apple Silicon)

Native SwiftUI port of the Mandelbrot viewer: Swift 6, macOS 14+, arm64.
Pure SwiftPM executable, no Xcode project (`import SwiftUI` for UI,
`import AppKit` only for the pixel-buffer bitmap).

## Build / run / test

```sh
cd macos-swift
export SCRATCH="$TMPDIR/mandel-swift-build"   # .build on SSD: repo lives on NAS
swift build --scratch-path "$SCRATCH"
swift run --scratch-path "$SCRATCH" SelfCheck  # SPEC spot checks (no Xcode needed)
swift run --scratch-path "$SCRATCH" MandelF    # opens the viewer window
```

## Versioning

- `7.12.0` (lockstep, see root AGENTS.md). Single source:
  `source/MandelCore/AppVersion.swift`.
- Tag `macos-swift-vX.Y.Z.B` + `MandelF-swift-X.Y.Z-arm64.dmg` (build
  stamped inside the app; `.app` bundle + Applications symlink, ad-hoc
  signed; Apple Developer ID needed for notarized distribution). Pre-scheme
  3-part tags read as build 0.
- Publish: `packaging/make-app-dmg.sh <version>` (release build on SSD
  scratch, bundle, sign, DMG; auto-increments the build number and stamps
  `AppVersion.build`).

## Scope notes (v0.3.0)

- Full SPEC CPU parity (§1–§3, §5–§8): 4 code paths (genuine SIMD4 lanes),
  LUT, SSAA, tiles, Julia, history, zones/favorites, settings, export,
  benchmark+CSV, zoom video (ffmpeg or kept PNGs), back-to-set, log,
  about, CLI subset.
- Metal GPU engine (§4.1): float render + float bench MSL, 88-byte params,
  LUT texture (linear), 32xN autotune with 1.5% margin, single gate,
  CPU fallback. No FP64 on Apple Silicon: the 64-bit GPU variant is a
  double-single (DS) emulation compiled with safe math (§2.6); ~48-bit
  mantissa, measured 1.42 MPixel/s at the standard workload on M1.
- UI: engine row CPU/GPU + device combo (Auto + adapters), GPU status
  (+ `[beyond float!]`), benchmark/export/video run on the active engine.
- CLI: `--diag-gpu` / `--bench-gpu` work headless; `--bench-cpu` unchanged.
- Measured (MacBookAir M1): CPU double 0.3 Mpixel/s, GPU float 9.3 Mpixel/s
  (pipelined 16 in-flight; chaotic-zone kernel is divergence-bound).
- Deviations: UI parity audit 2026-12-18 (root AGENTS §1.6) — fixed in
  7.11.2: toolbar row order (Engine → Precision → GPU), Home stops a
  running animation, iterations disabled in Auto + stepper, benchmark
  Start button, zone/favorite/save failure alerts, pinch at cursor,
  inverted wheel deltas, mouse-enter focus, Save PNG captures the
  displayed frame, GPU fallback status preserved, log open-time/full
  settings/9.75pt, Generate→Screenshot preset, export info line +
  precision sync + DS gating, zoom precision picker + Julia
  forwarding + info line, stale DS texts, `st.favinside` key,
  About=F1/MandelF with completed command list, window bounds
  restored, Julia toolbar caption removed, sheet AA/frames/FPS are
  dropdowns, form-level plain keys via a local event monitor, engine
  as two buttons so GPU disables alone after failed init. Remaining
  gaps: toolbar precision stays segmented (radio-equivalent);
  checkable menus faked with ✓ text (no SwiftUI checkmark API); no
  GPU realtime panel/16 ms dirty-timer (single image view). Alignment
  tracked in root TODO.md.
- Deviations: window bounds restored from settings when intersecting a
  screen (§5.1, default 1152x720 otherwise);
  benchmark chart shows session runs only (SPEC examples are other
  machines' values); no busy cursor (status text shows progress instead);
  menu items carry no tooltips (SwiftUI `commands` has no tooltip API —
  toolbar controls have the SPEC tooltips instead); File/View menu titles
  are the standard system menus (items follow the app language, titles
  the system localization) — our commands merge into them, so there is a
  single File/View (Generate stays a custom menu).
