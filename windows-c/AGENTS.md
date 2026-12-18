# AGENTS.md — Project instructions (MandelC)

File automatically read at each new session. Describes toolchain, conventions
and mandatory workflow for this project.

## Project

Interactive Mandelbrot set viewer in C# / WinForms (.NET 8).
Project root: `windows-c/` (repo MandelF). Code: `windows-c/source/`.

## Language (mandatory)

All code (comments, identifiers, enum names), UI strings, documentation
(AGENTS.md, TODO.md, CHANGELOG.md, SPECS.md), and commit messages
must be written in **English**.

## Toolchain .NET

- `dotnet` resolves via PATH (this machine: `C:\Program Files\dotnet`, SDK 8.0).
- If PATH ever loses it, use the full install path (always quote it, the project path contains `#`).
  `& "$env:USERPROFILE\.dotnet\dotnet.exe" <command>`
- Target: `net8.0-windows` + `UseWindowsForms`. Windows only.

## Commands

```powershell
# Build
dotnet build "source\MandelbrotViewer.csproj"
# Debug run
dotnet run --project "source"
# Debug exe (smoke): bin/obj are NOT under source/ — Directory.Build.props
# redirects them to %TEMP%\mandel-windows-c-build (NAS would be too slow):
#   %TEMP%\mandel-windows-c-build\bin\MandelbrotViewer\debug\MandelF.exe
# Smoke checklist (all must pass): `dotnet build` 0 warnings 0 errors;
# `<exe> --diag-gpu` exit 0 + `diag_gpu.txt` next to the exe says
# `Ready: True` (WinExe has no console: stdout is unreliable, the file is
# the signal); `<exe> --bogus` prints `unknown option` + `usage:` on
# stderr; GUI launch shows `Mandelbrot Set Viewer vX.Y[.Z]` in the title
# with CPU time advancing, then kill it. Installer content check (after
# setup.bat): silent test-install to a temp dir must contain only
# `MandelF.exe` + uninstaller (no `*.pdb`, no `diag_gpu.txt`, no `*.log`).
# Publish self-contained (regenerates published\, ~150 MB, no installed runtime required)
dotnet publish "source\MandelbrotViewer.csproj" -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -o "published"
# Installer (publishes first, then ISCC compiles packaging\*.iss -> dist\)
.\setup.bat   # -> dist\MandelF-Setup-<version>-win-x64.exe
# setup.bat deletes installer junk (*.pdb, diag_gpu.txt, *.log) from
# published\ before ISCC: the .iss Excludes line alone does NOT keep them
# out (verified 7.7.1: they were compressed anyway). Keep the last 2
# installers in dist\ (standing rule: 2 per platform); delete older ones
# before tagging.
```

- End-user launch: run the published file in `published\` if present;
  for development use the `dotnet run` command indicated above.

## Versioning (mandatory)

- The version lives in the source: `source/AppVersion.cs` (constants
  `Major`, `Minor`, `Patch`, `Build`) + `<Version>` in the `.csproj`. All three
  carry the full `X.Y.Z.B` (build 0 until the first rebuild); they must match.
- Format `X.Y.Z.B` (root AGENTS.md lockstep). The UI shows `AppVersion.Display`
  (`X.Y` if `Z` is 0, else `X.Y.Z` — build never shown); About/log show `Full`.
- Bump rules (repo policy: the version is the implemented spec intent set —
  bump only for intents the other envs do not have yet, new or catch-up):
  - `Z` (patch): small new behavior/tweak.
  - `Y` (minor): new backward-compatible features.
  - `X` (major): breaking change / rewrites.
- Never bump alone for: fixes, wording, refactors, docs, internal
  optimizations with identical output, build-only changes — they ride
  along with the next feature bump.
- Exception: `.md`/docs-only changes (README, TODO, SPECS, CHANGELOG,
  QUESTIONS) do NOT bump the version; they ride along with the next
  code version.
- On each bump: update `AppVersion.cs` + `.csproj` and add an entry in
  `CHANGELOG.md`.

## Workflow for each user request (mandatory)

1. Add the request at the top as a `pending` entry in `TODO.md`
   (tasks and bug reports only — never questions, see 5).
2. Execute it; mark `completed` (or `cancelled`) as soon as done, no batching.
3. Add a note in `SPECS.md` (what was done, files touched, version if bumped).
4. Verify with build (`dotnet build`) when C# code is touched.
5. Questions (anything the user asks to know, not to do) never go to
   `TODO.md`; they go directly to `QUESTIONS.md` with their answer, and the
   `TODO.md` history is left untouched.

## Git

- Commit scope: only files in `windows-c/`, plus the root tracking
  companions when they change with the work (`TODO.md` rows, root
  `AGENTS.md` `Current:` line, root `SPECS.md` if the SPEC wording needs it).
  Never commit secrets; never touch other envs' files or their pending work.
- Ignored via the root `.gitignore`: `bin/`, `obj/`, `published/` (regenerable).
- Concise commit messages in English starting with the version number
  (e.g. `v2.0.1: DirectX realtime, benchmark, ...`).
- Commit/push only on explicit user request.
- On every push: publish the self-contained exe, attach it to the GitHub
  Release of the current version, and update the README download section
  (version, asset name, size) plus the SPECS.md release line.
- Release order that works: bump (`AppVersion.cs` + `.csproj` + `CHANGELOG.md`)
  → `dotnet build` 0/0 → smoke checklist → `setup.bat` → silent test-install
  content check → commit + push → tag `windows-c-vX.Y.Z.B` → push tag →
  GitHub Release with the `dist\` asset. The tag must point at the pushed
  commit; the binary is built from the same tree (docs-only diffs after the
  build do not change it).
- No CI workflows in this repo (removed 2026-12-08): the conformance gate
  (`Lang.cs` 5-tuple placeholders + root `AGENTS.md` `Current:` line vs tags)
  is run manually from the repo root with `python tools/check-i18n.py`.

## Gotchas (learned the hard way)

- WinExe has no console: `Console.Write/WriteLine` output is unreliable when
  launched from a shell. CLI diagnostics must always print to a file too
  (`diag_gpu.txt` next to the exe is the smoke signal, not stdout).
- `Screen.FromControl(ActiveForm)` warns CS8604 (`ActiveForm` may be null):
  use `ActiveForm is Control c ? Screen.FromControl(c) : ...` instead.
- `lock` (Monitor) is reentrant on the same thread: a public gated method may
  call another gated helper (e.g. `Dispose` → `EndBenchmarkOffscreen`)
  without deadlocking. Gate whole public GPU operations for CUDA parity.
- `Stack<T>` enumerates top-first: to drop the oldest entries, materialize
  `Take(n).Reverse().ToList()` first (lazy enumeration + `Clear()`), then
  push oldest-first so the newest stays on top.
- Build numbers auto-increment: the `IncrementBuildCounter` MSBuild target
  bumps the gitignored `source/.build-counter` at every compilation and
  stamps it into the assembly versions (read back by `AppVersion.Build`).
  Every `dotnet build`/`publish` therefore dirties nothing tracked but
  produces a new `X.Y.Z.B`; don't hand-edit the counter back.
