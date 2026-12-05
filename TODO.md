# TODO.md — change tracker

Every requested change is classified **first** by scope, then appended here
before implementing:

- `generic` — shared intent: implement in **every** environment (each on its own
  machine/build). The row is done only when all environments have it.
- `windows-c` / `macos-avalonia` / `macos-swift` — environment-only: implement
  (and rebuild the app) only where relevant; others ignore the row.
- Implement only for the current platform, update the row; Done rows are
  archived (deleted here) at each release — history lives in tags and
  release notes, not in this file.
- Generic intents are also mirrored in `AGENTS.md` (§1–§8).

Legend per row: `win-c:[x]` / `mac-avalonia:[x]` / `mac-swift:[x]` = shipped
in that environment.

## Pending

- [x] `linux-c`: menus trimmed of toolbar duplicates, then aligned to windows-c (File/View/Generate/Help per SPEC: Benchmark item, Julia mode with state, favorites, log dialog, separators; Generate = screenshot/video/back-to-set).
- [x] `linux-c`: heavy opts — symmetry mirror 2x when cy==0 (bit-identical, diag-checked AA1x+AA4x), fast t^0.35 via log2/exp2 (identical index, ~0 end-to-end: escape dominates), `make pgo` opt-in (no gain measured: chaotic branches).
- [x] `linux-c`: zoom video per §6.3 (`v` / Bench menu 120f/30fps/view AA + CLI `--video` with options; ease-out + per-frame auto-MI, ffmpeg H.264 or kept PNGs, worker job + status progress, Esc cancels).
- [x] `linux-c`: windows-c menu/function parity (File/View/Generate/Help per SPEC: Benchmark item, Julia mode with state label, favorites in zone dir via native pickers, log/diagnostics dialog with 200-line ring, separators, Generate = screenshot/video/back-to-set).
- [ ] `generic`: align all envs to `7.6.0` (linux-c already ships it): on its own machine each env verifies 7.6.0 parity (save/export at wallpaper sizes with progress + cancel, antialiased UI text, centered transient dialogs, dark readable text on light chrome), fixes gaps (record SPEC deviations in its QUESTIONS.md), bumps to 7.4.0 (CHANGELOG + version single-source + README) and publishes tag + `dist/` + GitHub release — `windows-c:[ ]` / `windows-python:[ ]` / `macos-avalonia:[ ]` / `macos-swift:[ ]` / `macos-python:[ ]` (generic-python `VERSION`+shim+spec bumped once, shared by both shells; windows-c includes its open MandelC# rename row).
- [x] `linux-c`: single-screen native save dialog (size + AA dropdowns, editable name with unique hash, worker render, progress bar + Cancel, Esc cancels) + `s` menu-close fix.
- [x] `linux-c`: modern look, zero new deps (Helvetica 12 sans + bold centered titles, light palette + hairline borders, blue primary buttons, dialogs centered transient over main window, main window centered at first run) + readable menu text + rounded buttons/entry.
- [x] `linux-c`: antialiased UI text via Xft dlopen (no build dep, DejaVu Sans, core fallback; `--diag-xft` invisible-pixmap smoke test).
- [x] `linux-c`: rendering speed optimizations (sqrt-free cardioid, SIMD vector escape loop for f64/f32, dynamic atomic row work-stealing, thread cap lifted).
- [x] `linux-c`: new env (native C11/X11/pthreads, v7.3.2): build clean on Linux/X11 (`gcc libx11-dev`), screenshots in `screenshots/`, tag `linux-c-v7.3.2`.
- [x] `linux-c`: click/zoom sempre preview 1/4 + definitivo (half-res AA1x mi-capped in `view_job`, poi bande full; generico da specchiare).
- [ ] `macos-avalonia`: fresh screenshots (main window + benchmark; no
  `screenshots/` in the repo) + manual visual checks (tooltip, chart,
  video MP4 — `ffmpeg` present at `~/.local/bin/ffmpeg`). Requires a GUI session.
- [x] publish `macos-python-v7.3.2` (tag + `dist/` + GitHub release;
  README Download/title aligned to 7.3.2).
- [x] publish `windows-python-v7.3.2` (tag + `dist/` + GitHub release;
  README Download/title aligned to 7.3.2; smoke-tested 15 s).

## Done

- [x] `macos-avalonia`: v7.3.1 intent parity verified on this Mac —
  `dotnet build` 0 warnings, `dotnet test` 19/19, `--diag-gpu` GPU-ready
  (Apple M1, test render ok), `--bench-cpu` 0.3 Mpixel/s (= documented M1
  value), §1.3 file map complete. Known gaps: AVX512 N/A on ARM (by
  design, `Vector<T>` uses AdvSIMD); manual UI checks still pending (above).
- [x] `macos-swift`: 7.3.1 build verified on this Mac — 0 warnings (one-line
  `var`→`let` fix in `GpuEngine.swift`), SelfCheck 27/27, `MandelCLI --shot`
  ok. Screenshots already fresh (`screenshots/`, today).
- [x] `macos-python`: 7.3.1 version coherence (`VERSION` + shim header),
  headless CPU render smoke ok, `auto_mi` spot values 1011/10915 exact.
- [x] publish `macos-avalonia-v7.3.1` / `macos-swift-v7.3.1` /
  `macos-python-v7.3.1` (tags + `dist/` + GitHub releases 2026-10-17;
  swift DMG rebuilt once to include the GPU float-only picker fix).
- [x] `generic-python`: SPEC palette + smooth parity with Swift
  (7x5 SPEC stops incl. 4 new palettes, 1-based smooth; python-vs-swift
  0.3 LSB mean, black 100%).

## Done

- [x] `generic`: bump `7.3.0` → `7.3.1` (ponytail-audit refactor, lockstep all envs) — shipped in all envs (windows-c / macos-avalonia / macos-swift / windows-python / macos-python 7.3.1 releases 2026-10-17).
- [x] `windows-c`: publish `windows-c-v7.3.0` GitHub release with setup exe
  (`dist/MandelF-Setup-7.3.0-win-x64.exe`, 47 MB, built + install-compiled
  on Windows; tag moved to release commit).
- [x] `windows-python`: publish `windows-python-v7.3.0` (win64 zip
  `MandelF-python-7.3.0-win64.zip`, 139 MB: fixed `base_dir` pre-rename bug
  + win32 anti-bloat slim in `.spec`; smoke-tested 15 s; tag moved to
  release commit).

## Done

- [x] `windows-c`: adopt the repo layout scheme (`packaging/` + `dist/`
  for the setup exe, scripts updated; built on Windows:
  `dist/MandelF-Setup-7.3.0-win-x64.exe`, 3-part name via .iss strip).
- [x] `windows-python`: CUDA backend detection verified on Windows (CuPy
  14.2 `is_available=True`, 1 device RTX 4070 SUPER, f32+f64 kernels
  compile, 320x200 render OK; ex-MandelPy issue #4 not reproduced —
  no code change).

- [x] `macos-python`: publish `macos-python-v7.3.0` (DMG built on this Mac,
  release with asset on GitHub).

- [x] `macos-swift`: benchmark chart with windows-c reference bars
  (Risultato + CUDA/DirectX/CPU, no-overlap layout).
- [x] `macos-swift`: full SPEC CPU parity + Metal GPU v0.3.0 (MSL float
  render+bench, params 88, LUT texture, autotune, gate, fallback; UI engine
  row, bench/export/video/log/CLI wired; SelfCheck incl. GPU smoke test).
- [x] `macos-avalonia`: .NET 8 SDK installed, `dotnet build` 0 warnings,
  `dotnet test` 19/19.
- [x] `macos-swift`: full SPEC CPU parity v0.2.0 (4 paths, LUT, SSAA, tiles,
  Julia, history, zones/favorites, settings, export, benchmark+CSV, video,
  back-to-set, log, about, CLI subset; SelfCheck green).
- [x] `generic`: monorepo bootstrap — `windows-c` imported from MandelC
  (history preserved), `macos-avalonia` copied from MandelMET, root
  AGENTS/TODO/README/LICENSE/gitignore/gitattributes plus SPEC to root.
- [x] `macos-swift`: native SwiftUI port v0.1.0 (CPU scalar, pan/zoom/iter,
  SelfCheck green, release artifact in `macos-swift/dist/`).
