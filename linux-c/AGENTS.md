# AGENTS.md — linux-c (native Linux/X11 env in C)

Linux side of the Mandelbrot viewer. Native C11 + X11 + pthreads, no runtime
beyond `libX11` (plus libc/libm). No code shared with `generic-python/`:
the math is ported 1:1 (same interior test, smooth, 256-LUT,
7 palettes, auto-MI; grid is pixel-centered, half-pixel shift vs
python's edge grid — invisible).

## Build / run (Linux, X11)

```sh
# one-time system deps (Ubuntu; libjpeg-dev only needed for JPG save):
sudo apt install gcc libx11-dev libjpeg-dev
# build + run:
cd linux-c/source && make && ./mandelf
# or simply (builds if needed, args pass through):
./linux-c/run.sh [--diag | --bench 8 | --shot shot.ppm 960x540]
# headless checks (no X needed):
./mandelf --diag && ./mandelf --bench 8 && ./mandelf --shot shot.ppm 960x540
# distributable tarball in dist/:
../packaging/build.sh 7.3.3
```

Render runs on a worker thread (UI never blocks): view renders are
progressive (band by band, live % in the status bar) and a new request
supersedes the in-flight one via a generation counter; Esc cancels an
active benchmark/animation. `shortcut: PPM not PNG, no GPU/video/zones —
upgrade when needed.`

## Versioning

`7.3.3` (lockstep, see root AGENTS.md). Single source:
`source/mandelf.c` (`#define VERSION`). HISTORY lives in `CHANGELOG.md`.

## Persistence

Settings in `~/.config/MandelF/settings.json` (XDG user config, tolerant
reader); zones are plain JSON files anywhere (native picker via zenity).

## Publish

Via `packaging/build.sh` (tarball `MandelF-c-X.Y.Z-linux-x64.tar.gz`).
Copy stays in `dist/` (gitignored, keep last 2). Tag `linux-c-vX.Y.Z`.
Release notes in English.
