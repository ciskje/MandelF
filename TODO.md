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

- [ ] `generic`: trackpad zoom rate — continuous scroll/pinch deltas must scale the zoom factor (0.7^delta for precise scroll; incremental magnification for pinch) instead of a full 0.7 notch step per event (mouse wheel discrete steps unchanged, SPEC §5.5) — `win-c:[ ]` / `win-py:[ ]` / `mac-swift:[x]` (7.9.2) / `mac-py:[x]` (7.9.2) / `linux-c:[ ]` — mac envs fixed and released 7.9.2 on this Mac (tags `macos-swift-v7.9.2` + `macos-python-v7.9.2`), others on their machines

- [x] `linux-c`: catch up to 7.8.0 then 7.9.0 (lockstep join-the-leader): 7.8 = display4K preset, match aspect, tile progress, shot progress+cap+no-overwrite, export auto-close, ffmpeg timeout, render progress, EFIGS (all verified on Linux 2026-12-08) + 7.9 = instant drag feedback (shift_frame + 80 ms preview, user-tested daily; 7.9.1 TickCount wrap N/A — 64-bit clock) — released `linux-c-v7.8.0` + `linux-c-v7.9.0` (tag + `dist/` + GitHub releases; retention: last 2)

- [x] `macos-swift`/`macos-python`: macOS duplicate menus merged into the system menus — swift (single menu bar: File/View items in system File/View via `CommandGroup(after: .newItem/.toolbar)`, Generate stays `CommandMenu`; rides 7.9.1 catch-up) + python/Tk (already a single native menubar on macOS, verified source+bundled 7.8.2: remove double `_build_menu` at startup, Darwin-only Cmd bindings/labels in shared generic-python) — `win-c:[ ]` n/a / `win-py:[x]` (7.11.1 shared code; Darwin-only, Windows unaffected) / `mac-swift:[x]` (7.9.1) / `mac-py:[x]` (7.9.1) / `linux-c:[ ]` n/a — mac verified 2026-12-11 (GUI screenshots both apps; swift build+SelfCheck, python source run + check-i18n OK); released as 7.9.1 (tags `macos-swift-v7.9.1` + `macos-python-v7.9.1`); shared generic code also shipped in windows-python 7.11.1

- [ ] `generic`: screenshot custom W×H always editable + remembered, portrait phone presets, View screenshot-frame guide — `win-c:[x]` (7.11.4.8) / `win-py:[x]` (7.11.1) / `mac-swift:[x]` (7.11.0 build 1 built + SelfCheck 49/49 on Mac, released `macos-swift-v7.11.0.1`) / `mac-py:[x]` (shared generic code 7.11.2 build 2, DMG built + smoke ok, released `macos-python-v7.11.2.2`) / `linux-c:[x]` (code from Windows, UNBUILT - make + smoke, then bump 7.11.0 on Linux)
- [x] `generic`: instant drag feedback (shift current frame by mouse delta, then throttled preview refines; windows-c takes the lead with 7.9.0) — `win-c:[x]` (7.9.0) / `win-py:[x]` (7.9.1 shared code, shipped in windows-python 7.11.1) / `mac-swift:[x]` (7.9.1) / `mac-py:[x]` (7.9.1) / `linux-c:[x]` (shift_frame by mouse delta + quarter-res preview at 80 ms, SPEC §5.5 spirit) — done in every environment
- [ ] `generic`: export preset 0 label — aligned to "Screen Proportions" ("Proporzioni schermo", all 5 langs) in every env: windows-c `e.p0`, generic-python `p.current` (7.11.2), linux-c `d.disp4k`, macos-swift `ex.current`, SPEC §6.2; released on Mac (`macos-swift-v7.11.0.1` / `macos-python-v7.11.2.2`), Windows/Linux next build+release
- [x] `generic`: CPU throughput vs historical references — RESOLVED 2026-12-08: measured 21.32 MPixel/s (GUI 7.9.0) and 20.9 (CLI release) vs bar 21.3; the earlier 1.4/2.4 readings came from unoptimized Debug builds, identical on 7.7.1 (no regression). Machine OK. Drag stall had a different root cause (32-bit TickCount wrap after ~24.9 d uptime killed all pan previews; fixed in windows-c 7.9.1).
- [ ] `macos-swift`/`macos-python`: GPU 64-bit via double-single emulation in Metal (no FP64 on Apple Silicon): safe-math DS kernels (hi/lo pairs, Dekker error terms), precision picker enabled for GPU, `[beyond float!]` only when the GPU actually renders in float — `mac-swift:[x]` (7.11.1 source; swift build 0 warnings + SelfCheck 51/51 incl. DS near-identical to CPU double; DMG 7.11.1 build 2 built + release SelfCheck on Mac 2026-12-18) / `mac-py:[x]` (shared generic-python 7.11.3 source; Metal DS smoke vs CPU f64: gentle 0.000% / deep 0.023% pixels differ; DMG 7.11.3 build 3 built + packaged --shot smoke on Mac 2026-12-18) (Windows/Linux unaffected, true FP64 where available) — measured on M1 at the standard workload: DS 1.42 MPixel/s vs CPU double 0.67 (scalar+early-out) / 0.3 (SIMD4 app bench); release pending
- [ ] `generic`: version scheme X.Y.Z.B (build = artifact rebuild counter; same X.Y ⇒ same functions, same X.Y.Z ⇒ identical interface/functions/menus; tags `env-vX.Y.Z.B`; Display X.Y[.Z], About/log full; pre-scheme releases read as build 0 + grandfather clause) — `win-c:[x]` (AppVersion.Build infra + MSBuild counter + future-proof check-i18n) / `win-py:[ ]` (build_app.py counter/stamp in main; next Windows build) / `mac-swift:[x]` (AppVersion.build + make-app-dmg.sh counter; built 7.11.0 build 1, released `macos-swift-v7.11.0.1`) / `mac-py:[x]` (shared build_app.py counter/stamp; built 7.11.2 build 2 DMG, released `macos-python-v7.11.2.2`) / `linux-c:[x]` (BUILD 0 + VERSION_FULL in About/log/diag, title shows X.Y.Z; Makefile counter in main, UNBUILT on Linux) — remaining: win-py next Windows build; linux-c build on Linux
- [ ] `audit`: windows-c fixes — LUT cached by (palette,maxIter); DX serialization gate (CUDA parity); favorite check with trailing separator + wider catch; GoForward cap 200; CSV float label + overwrite prompt — `win-c:[x]` (7.7.1: verified Mac code + LUT/DX-gate/fav-sep/GoForward-cap/CSV + release) — on Windows: build 0 warnings + smoke, then Z-bump + release
- [x] `audit`: linux-c fixes — JPG `rc=0` on success; zenity fork+exec (no shell); NULL-check headless mallocs; CSV quoting; AaIndex default 0 + finite cast — `linux-c:[x]` — CODE IN MAIN (Mac, unbuilt, shell-escape variant instead of fork+exec — filters are multi-fragment shell strings); remaining (none — all applied) — verified on Linux 2026-12-08 (build + `--diag` PASS) + `linux-c-v7.7.1` tag + `dist/` + GitHub release (7.5.0 release pruned, tags kept)

- [x] `generic`: export preset 0 = 4K display (long side 3840 at the live screen aspect, wallpaper-ready; replaces Current view; SPEC §6.2 updated) — `mac-swift:[x]` (7.8.0: `Spec.display4K` + SelfCheck) / `win-c:[x]` (7.7.1) / `win-py:[x]` / `mac-py:[x]` (7.8.0 shared generic-python) / `linux-c:[x]` (verified on Linux: save dialog opens on `d.disp4k`, 3840×2158 PNG saved through tiles) — done everywhere (label rename tracked separately in the preset-0-label row)
- [x] `generic`: headless `--shot` render progress percent (stderr `shot N%`, like linux-c `--diag` per-band) — `mac-swift:[x]` (7.7.2) / `win-c:[x]` (7.8.5) / `win-py:[x]` (7.8.2) / `mac-py:[x]` (7.7.1) / `linux-c:[x]` (save dialog shows live `%` + tile progress via notify 9) — done everywhere

- [x] `linux-c`: menus trimmed of toolbar duplicates, then aligned to windows-c (File/View/Generate/Help per SPEC: Benchmark item, Julia mode with state, favorites, log dialog, separators; Generate = screenshot/video/back-to-set).
- [x] `linux-c`: heavy opts — symmetry mirror 2x when cy==0 (bit-identical, diag-checked AA1x+AA4x), fast t^0.35 via log2/exp2 (identical index, ~0 end-to-end: escape dominates), `make pgo` opt-in (no gain measured: chaotic branches).
- [x] `linux-c`: zoom video per §6.3 (`v` / Bench menu 120f/30fps/view AA + CLI `--video` with options; ease-out + per-frame auto-MI, ffmpeg H.264 or kept PNGs, worker job + status progress, Esc cancels).
- [x] `linux-c`: windows-c menu/function parity (File/View/Generate/Help per SPEC: Benchmark item, Julia mode with state label, favorites in zone dir via native pickers, log/diagnostics dialog with 200-line ring, separators, Generate = screenshot/video/back-to-set).
- [x] `generic`: align all envs to `7.6.0` — `windows-c:[x]` / `windows-python:[x]` / `macos-swift:[x]` (via 7.7.0, includes EFIGS + parity) / `macos-python:[x]`; macos-swift 7.7.0 released 2026-12-08 with Xcode 27.2.
- [ ] `windows-python`: coherence audit 2026-12-06, fase 2 (ref windows-c, SPEC §5.3/§5.8/§6.3/§6.4) — View menu (Back/Forward + history 200/back-clear-forward, Julia mode Ctrl+J + click-set-c, favoriti save/list/delete in `zone/`, lingua già ok) + Generate menu (screenshot = export esistente, zoom-video MP4, back-to-set 120f) + log/diagnostics dialog; feature nuove = minor bump con intent SPEC (non silenziose). — implementato in shared generic-python 7.7.0 su Mac 2026-12-07 (mac-side: DMG `macos-python-v7.7.0` pubblicato); verificato su Windows 2026-12-08 (menu View/Generate/log, Julia toggle, zone round-trip, `--shot`, `--shot` Julia, preset 4K, check-i18n): publish `windows-python-v7.8.2` (7.7.x superate prima del publish Windows).
- [x] `generic`: aligned file naming (screenshots `mandelf-{w}x{h}-aa{k}x-{hash}.png`, video `mandelf-zoom.mp4`, temp `mandelf-video-{unique8}`; SPEC §5.7/§6.2/§6.3 updated) — `win-c:[x]` / `win-py:[x]` / `mac-swift:[x]` / `mac-py:[x]` / `linux-c:[x]` (all compliant)
- [x] `macos-swift`: UI wording alignment — tooltips `Ctrl+B`/`Ctrl+Shift+R` → `Cmd+`, Julia mode checkmark, Generate item toggles to `Stop (Esc)`, 64-bit disabled in export/video with GPU, `diag_gpu.txt` output, window-bounds restore (or record as declared deviation) — on the Mac (7.7.0 released 2026-12-08)
- [x] `macos-swift`: coherence audit 2026-12-06 (ref windows-c) — status hint SPEC wording (`Left/Right click: zoom | Wheel: zoom | Drag/arrows: pan | R: reset | S: save`), menu-item tooltips (AppKit feasibility or record deviation), export default name already covered by file-naming row — on the Mac (7.7.0 released 2026-12-08; deviation recorded in `macos-swift/AGENTS.md`)
- [x] `generic`: EFIGS UI (SPEC §5.13: View → Language submenu, auto+en/fr/it/de/es, live apply, `Language` setting) — `win-c:[x]` / `win-py:[x]` / `mac-swift:[x]` / `mac-py:[x]` / `linux-c:[x]`
- [x] `macos-swift`: EFIGS UI (String catalog/menu/tooltips/dialogs/status/messages per SPEC §5.13, View → Language submenu, `Language` setting) + rebuild + verify all 5 languages — on the Mac (7.7.0 released 2026-12-08: 127 keys ×5, SelfCheck 46/46, Xcode 27.2)
- [x] `macos-python`: publish `macos-python-v7.7.0` (fase 2: Julia/View/Generate/log; tag + `dist/` + GitHub release) + smoke all 5 languages — on the Mac
- [x] `macos-python`: publish `macos-python-v7.6.0` (generic-python 7.6.0 parity; tag + `dist/` + GitHub release) + smoke all 5 languages — on the Mac
- [x] `linux-c`: EFIGS UI (tabelle C per menu/toolbar/status/dialoghi/messaggi per SPEC §5.13, View → Language, `Language` in settings.json) + rebuild + verify all 5 languages — on the Linux machine
- [x] `macos-swift`: apply aligned file naming (`Sheets.swift` screenshot ×2 + video name + temp prefix, `ViewModel.swift` screenshot) + rebuild + verify save dialogs (7.7.0 released 2026-12-08)
- [x] `linux-c`: UI/SPEC alignment — third menu `Export` → `Generate` (About box says `Bench`: pick one name), save-zone dialog default `zone.json`, palette popup names `Fire,Ice,Thermal,Ocean,Violet,Desert,Forest`, drag preview 80 ms; deliberate deviations stay or align: reset scale 3.0 vs 9.36, back-to-set 60 vs 120 frames, `s/b/v/a/p/1-4` shortcuts (record the kept ones in `linux-c/AGENTS.md` + QUESTIONS) — on the Linux machine
- [x] `linux-c`: coherence audit 2026-12-06 (ref windows-c) — `Ctrl+B` must trigger benchmark (label claims it, only `b` works: bug, not a deliberate deviation); back-to-set 60 vs SPEC 120 frames: align or record as deliberate in `linux-c/AGENTS.md` + QUESTIONS — on the Linux machine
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
