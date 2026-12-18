# MandelF

![windows-c: deep zoom, Thermal palette, CUDA-double on RTX 4070 SUPER](windows-c/screenshots/dialog-benchmarkV2.png)

Interactive Mandelbrot set viewer — **one repo, one native build per
hardware platform**, all implementing the same app.

| Hardware | Environment | Stack |
|---|---|---|
| Windows x86-64 | `windows-c/` | C# / WinForms / .NET 8 |
| Windows x86-64 | `windows-python/` (+ `generic-python/`) | Python / Tkinter, CPU+CUDA+Vulkan |
| macOS arm64 | `macos-swift/` | native SwiftUI / Swift 6, macOS 14+ |
| macOS arm64 | `macos-python/` (+ `generic-python/`) | Python / Tkinter, CPU+Metal |
| Linux x86-64 | `linux-c/` | C11 / X11 + pthreads, CPU f64+f32 |

What is shared: the math, the behavior and the constants — the full
normative contract lives in `AGENTS.md` §1–§8 (rendering model, CPU/GPU
engines, main window, benchmark, export, video, settings). UI toolkit, GPU
API and packaging are per-environment choices; what binds them is the
intent set, the lockstep version (`X.Y.Z`, artifact build `X.Y.Z.B`) and
the release process.

## Repo scheme

Every environment folder follows the same layout:

```text
<env>/
  AGENTS.md README.md CHANGELOG.md TODO.md   // docs
  source/          // code (source.tests/ for C# tests)
  packaging/      // Info.plist/.iss + make script (reproducible artifacts)
  dist/           // final artifacts (.app+dmg / setup.exe), regenerable
  screenshots/    // README images
```

Rules: build only for the local platform (`windows-c` builds on Windows,
`macos-*` on Mac); build outputs (`bin/`, `obj/`, `.build/`, `published/`,
`dist/`) are gitignored and regenerated; tags carry the env prefix and full
build number (`windows-c-vX.Y.Z.B`, `macos-swift-vX.Y.Z.B`,
`windows-python-vX.Y.Z.B`, `macos-python-vX.Y.Z.B`, `linux-c-vX.Y.Z.B`;
pre-scheme 3-part tags read as build 0); release notes in English. Details
in `AGENTS.md`.

## Build

```powershell
# windows-c (Windows, .NET 8 SDK)
dotnet build "windows-c\source\MandelbrotViewer.csproj"
```

```sh
# macos-swift (macOS, Xcode CLT Swift 6)
cd macos-swift
export SCRATCH="$TMPDIR/mandel-swift-build"   # SSD: repo lives on NAS
swift build --scratch-path "$SCRATCH"
swift run --scratch-path "$SCRATCH" SelfCheck  # SPEC assertions
swift run --scratch-path "$SCRATCH" MandelF # viewer window
./packaging/make-app-dmg.sh <version>   # .app + DMG in dist/
```

```sh
# linux-c (Linux, gcc + libX11-dev; libjpeg-dev optional, for JPG save)
sudo apt install gcc libx11-dev libjpeg-dev
./linux-c/run.sh                        # builds if needed, runs the viewer
./linux-c/run.sh --diag                 # headless self-checks
./linux-c/packaging/build.sh <version>  # tarball in dist/
```

## Releases

One channel per environment (see `AGENTS.md` Tags & releases); keep the
last 2 per environment:

- `windows-c-vX.Y.Z.B` + `MandelF-Setup-X.Y.Z.B-win-x64.exe` (or `.X.Y.Z.` when B is 0)
- `macos-swift-vX.Y.Z.B` + `MandelF-swift-X.Y.Z-arm64.dmg`
- `windows-python-vX.Y.Z.B` + `MandelF-python-X.Y.Z-win64.zip`
- `macos-python-vX.Y.Z.B` + `MandelF-python-X.Y.Z-arm64.dmg`
- `linux-c-vX.Y.Z.B` + `MandelF-c-X.Y.Z-linux-x64.tar.gz`

## License

MIT — see `LICENSE`.
