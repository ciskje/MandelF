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
# Publish self-contained (regenerates published\, ~150 MB, no installed runtime required)
dotnet publish "source\MandelbrotViewer.csproj" -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -o "published"
# Installer (publishes first, then ISCC compiles packaging\*.iss -> dist\)
.\setup.bat   # -> dist\MandelF-Setup-<version>-win-x64.exe
```

- End-user launch: run the published file in `published\` if present;
  for development use the `dotnet run` command indicated above.

## Versioning (mandatory)

- The version lives in the source: `source/AppVersion.cs` (constants
  `Major`, `Minor`, `Patch`) + `<Version>` in the `.csproj`. The two must match.
- Format `X.Y.Z`. The UI shows `AppVersion.Display`: if `Z` is 0 use the
  short notation `X.Y`.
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

- Commit scope: only files in `windows-c/`. Never commit secrets.
- Ignored via the root `.gitignore`: `bin/`, `obj/`, `published/` (regenerable).
- Concise commit messages in English starting with the version number
  (e.g. `v2.0.1: DirectX realtime, benchmark, ...`).
- Commit/push only on explicit user request.
- On every push: publish the self-contained exe, attach it to the GitHub
  Release of the current version, and update the README download section
  (version, asset name, size) plus the SPECS.md release line.
