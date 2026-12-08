# TODO.md — change tracker

Every requested change is classified **first** by scope, then appended here
before implementing:

- `generic` — shared intent: implement in **every** environment (each on its own
  machine/build). The row is done only when all environments have it.
- `windows-c` / `windows-python` / `macos-swift` / `macos-python` / `linux-c` — environment-only: implement
  (and rebuild the app) only where relevant; others ignore the row.
- Implement only for the current platform, update the row; Done rows are
  archived (deleted here) at each release — history lives in tags and
  release notes, not in this file.
- Generic intents are also mirrored in `AGENTS.md` (§1–§8).

Legend per row: `win-c:[ ]` / `win-py:[ ]` / `mac-swift:[ ]` / `mac-py:[ ]` /
`linux-c:[ ]` = shipped in that environment.

## Pending

- [x] `linux-c`: menus trimmed of toolbar duplicates, then aligned to windows-c (File/View/Generate/Help per SPEC: Benchmark item, Julia mode with state, favorites, log dialog, separators; Generate = screenshot/video/back-to-set).
- [x] `linux-c`: heavy opts — symmetry mirror 2x when cy==0 (bit-identical, diag-checked AA1x+AA4x), fast t^0.35 via log2/exp2 (identical index, ~0 end-to-end: escape dominates), `make pgo` opt-in (no gain measured: chaotic branches).
- [x] `linux-c`: zoom video per §6.3 (`v` / Bench menu 120f/30fps/view AA + CLI `--video` with options; ease-out + per-frame auto-MI, ffmpeg H.264 or kept PNGs, worker job + status progress, Esc cancels).
- [x] `linux-c`: windows-c menu/function parity (File/View/Generate/Help per SPEC: Benchmark item, Julia mode with state label, favorites in zone dir via native pickers, log/diagnostics dialog with 200-line ring, separators, Generate = screenshot/video/back-to-set).
- [ ] `generic`: align all envs to `7.6.0` (linux-c already ships it): on its own machine each env verifies 7.6.0 parity (save/export at wallpaper sizes with progress + cancel, antialiased UI text, centered transient dialogs, dark readable text on light chrome), fixes gaps (record SPEC deviations in its QUESTIONS.md), bumps to 7.6.0 (CHANGELOG + version single-source + README) and publishes tag + `dist/` + GitHub release — `windows-c:[x]` / `windows-python:[x]` / `macos-swift:[ ]` / `macos-python:[x]` (generic-python `VERSION`+shim+spec bumped once, shared by both shells; macos-swift code gaps fixed 2026-12-07 and Core/CLI verified green via swiftly 6.4.2 toolchain (SelfCheck passed, `diag_gpu.txt` written); SwiftUI app-target rebuild still blocked — CLT 6.4.2 lacks the SwiftUIMacros plugin, full Xcode needed).
- [ ] `windows-python`: coherence audit 2026-12-06, fase 2 (ref windows-c, SPEC §5.3/§5.8/§6.3/§6.4) — View menu (Back/Forward + history 200/back-clear-forward, Julia mode Ctrl+J + click-set-c, favoriti save/list/delete in `zone/`, lingua già ok) + Generate menu (screenshot = export esistente, zoom-video MP4, back-to-set 120f) + log/diagnostics dialog; feature nuove = minor bump con intent SPEC (non silenziose). — implementato in shared generic-python 7.7.0 su Mac 2026-12-07 (test headless + smoke GUI green; DMG mac in build): resta la verifica/publish `windows-python-v7.7.0` su Windows (mac-side: DMG `macos-python-v7.7.0` pubblicato 2026-12-07).
- [ ] `generic`: aligned file naming (screenshots `mandelf-{w}x{h}-aa{k}x-{hash}.png`, video `mandelf-zoom.mp4`, temp `mandelf-video-{unique8}`; SPEC §5.7/§6.2/§6.3 updated) — `win-c:[x]` / `win-py:[x]` / `mac-swift:[ ]` / `mac-py:[x]` / `linux-c:[x]` (already compliant; mac-swift code done 2026-12-07, rebuild blocked — see 7.6.0 row)
- [ ] `macos-swift`: UI wording alignment — tooltips `Ctrl+B`/`Ctrl+Shift+R` → `Cmd+`, Julia mode checkmark, Generate item toggles to `Stop (Esc)`, 64-bit disabled in export/video with GPU, `diag_gpu.txt` output, window-bounds restore (or record as declared deviation) — on the Mac (code done 2026-12-07; Core/CLI verified green, app-target rebuild blocked: full Xcode needed)
- [ ] `macos-swift`: coherence audit 2026-12-06 (ref windows-c) — status hint SPEC wording (`Left/Right click: zoom | Wheel: zoom | Drag/arrows: pan | R: reset | S: save`), menu-item tooltips (AppKit feasibility or record deviation), export default name already covered by file-naming row — on the Mac (code done 2026-12-07 + deviation recorded in `macos-swift/AGENTS.md`; Core/CLI verified green, app-target rebuild blocked: full Xcode needed)
- [ ] `generic`: EFIGS UI (SPEC §5.13: View → Language submenu, auto+en/fr/it/de/es, live apply, `Language` setting) — `win-c:[x]` / `win-py:[x]` / `mac-swift:[ ]` / `mac-py:[x]` / `linux-c:[ ]`
- [ ] `macos-swift`: EFIGS UI (String catalog/menu/tooltips/dialogs/status/messages per SPEC §5.13, View → Language submenu, `Language` setting) + rebuild + verify all 5 languages — on the Mac (strings table 127×5 + setting + submenu + UI wiring done 2026-12-08, SelfCheck 46/46 green; app-target rebuild + live switch pending full Xcode)
- [x] `macos-python`: publish `macos-python-v7.7.0` (fase 2: Julia/View/Generate/log; tag + `dist/` + GitHub release) + smoke all 5 languages — on the Mac
- [x] `macos-python`: publish `macos-python-v7.6.0` (generic-python 7.6.0 parity; tag + `dist/` + GitHub release) + smoke all 5 languages — on the Mac
- [ ] `linux-c`: EFIGS UI (tabelle C per menu/toolbar/status/dialoghi/messaggi per SPEC §5.13, View → Language, `Language` in settings.json) + rebuild + verify all 5 languages — on the Linux machine
- [ ] `macos-swift`: apply aligned file naming (`Sheets.swift` screenshot ×2 + video name + temp prefix, `ViewModel.swift` screenshot) + rebuild + verify save dialogs (code done 2026-12-07; Core/CLI verified green, app-target rebuild blocked: full Xcode needed)
- [ ] `linux-c`: UI/SPEC alignment — third menu `Export` → `Generate` (About box says `Bench`: pick one name), save-zone dialog default `zone.json`, palette popup names `Fire,Ice,Thermal,Ocean,Violet,Desert,Forest`, drag preview 80 ms; deliberate deviations stay or align: reset scale 3.0 vs 9.36, back-to-set 60 vs 120 frames, `s/b/v/a/p/1-4` shortcuts (record the kept ones in `linux-c/AGENTS.md` + QUESTIONS) — on the Linux machine
- [ ] `linux-c`: coherence audit 2026-12-06 (ref windows-c) — `Ctrl+B` must trigger benchmark (label claims it, only `b` works: bug, not a deliberate deviation); back-to-set 60 vs SPEC 120 frames: align or record as deliberate in `linux-c/AGENTS.md` + QUESTIONS — on the Linux machine
- [x] `linux-c`: single-screen native save dialog (size + AA dropdowns, editable name with unique hash, worker render, progress bar + Cancel, Esc cancels) + `s` menu-close fix.
- [x] `linux-c`: modern look, zero new deps (Helvetica 12 sans + bold centered titles, light palette + hairline borders, blue primary buttons, dialogs centered transient over main window, main window centered at first run) + readable menu text + rounded buttons/entry.
- [x] `linux-c`: antialiased UI text via Xft dlopen (no build dep, DejaVu Sans, core fallback; `--diag-xft` invisible-pixmap smoke test).
- [x] `linux-c`: rendering speed optimizations (sqrt-free cardioid, SIMD vector escape loop for f64/f32, dynamic atomic row work-stealing, thread cap lifted).
- [x] `linux-c`: new env (native C11/X11/pthreads, v7.3.2): build clean on Linux/X11 (`gcc libx11-dev`), screenshots in `screenshots/`, tag `linux-c-v7.3.2`.
- [x] `linux-c`: click/zoom sempre preview 1/4 + definitivo (half-res AA1x mi-capped in `view_job`, poi bande full; generico da specchiare).
- [x] publish `macos-python-v7.3.2` (tag + `dist/` + GitHub release;
  README Download/title aligned to 7.3.2).
- [x] publish `windows-python-v7.3.2` (tag + `dist/` + GitHub release;
  README Download/title aligned to 7.3.2; smoke-tested 15 s).

## Done

- [x] `macos-swift`: 7.3.1 build verified on this Mac — 0 warnings (one-line
  `var`→`let` fix in `GpuEngine.swift`), SelfCheck 27/27, `MandelCLI --shot`
  ok. Screenshots already fresh (`screenshots/`, today).
- [x] `macos-python`: 7.3.1 version coherence (`VERSION` + shim header),
  headless CPU render smoke ok, `auto_mi` spot values 1011/10915 exact.
- [x] publish `macos-swift-v7.3.1` / `macos-python-v7.3.1` (tags + `dist/` + GitHub releases 2026-10-17;
  swift DMG rebuilt once to include the GPU float-only picker fix).
- [x] `generic-python`: SPEC palette + smooth parity with Swift
  (7x5 SPEC stops incl. 4 new palettes, 1-based smooth; python-vs-swift
  0.3 LSB mean, black 100%).
- [x] `generic`: bump `7.3.0` → `7.3.1` (ponytail-audit refactor, lockstep all envs) — shipped in all envs (windows-c / macos-swift / windows-python / macos-python 7.3.1 releases 2026-10-17).
- [x] `macos-python`: publish `macos-python-v7.3.0` (DMG built on this Mac,
  release with asset on GitHub).
- [x] `macos-swift`: benchmark chart with windows-c reference bars
  (Risultato + CUDA/DirectX/CPU, no-overlap layout).
- [x] `macos-swift`: full SPEC CPU parity + Metal GPU v0.3.0 (MSL float
  render+bench, params 88, LUT texture, autotune, gate, fallback; UI engine
  row, bench/export/video/log/CLI wired; SelfCheck incl. GPU smoke test).
- [x] `macos-swift`: full SPEC CPU parity v0.2.0 (4 paths, LUT, SSAA, tiles,
  Julia, history, zones/favorites, settings, export, benchmark+CSV, video,
  back-to-set, log, about, CLI subset; SelfCheck green).
- [x] `generic`: monorepo bootstrap — `windows-c` imported from MandelC
  (history preserved), root
  AGENTS/TODO/README/LICENSE/gitignore/gitattributes plus SPEC to root.
- [x] `macos-swift`: native SwiftUI port v0.1.0 (CPU scalar, pan/zoom/iter,
  SelfCheck green, release artifact in `macos-swift/dist/`).
