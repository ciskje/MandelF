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
../packaging/build.sh 7.9.1
```

Render runs on a worker thread (UI never blocks): view renders are
progressive (band by band, live % in the status bar) and a new request
supersedes the in-flight one via a generation counter; Esc cancels an
active benchmark/animation. Export renders are tiled (512x512, pixel-identical
to whole-frame); `--shot` refuses >16 MPixel and existing files; ffmpeg is
wrapped in `timeout -k 10 -s TERM`. CPU only (no GPU backend by design).

## Versioning

`7.9.1` (lockstep, see root AGENTS.md). Single source:
`source/mandelf.c` (`#define VERSION`). HISTORY lives in `CHANGELOG.md`.

## UI language (EFIGS, SPEC §5.13)

Every user-visible string exists in English, Français, Italiano, Deutsch,
Español (C tables in `source/mandelf.c`, English fallback); system file
dialogs (zenity) always use the OS language. Selection: View → Language
picker (native radiolist with the checkmark on the current choice — same
pattern as favorites, raw X11 has no submenus); `auto` (default) follows
the system locale when EFIGS, else English; explicit codes `en|fr|it|de|es`
persist in the `Language` settings key and apply live. `--diag` verifies
the tables headlessly (key count × 5 langs, fallback, locale mapping).

## Deliberate SPEC deviations (kept, documented)

- Reset frames the whole set with margin for the current aspect
  (`fit_half()`, ~1.7+) instead of the fixed SPEC scale 9.36; AA resets to
  1x, Julia `c` resets too. Rationale: fills any window without chrome
  strips or letterboxing.
- Back-to-set runs SPEC 120 frames (7.9.0 lockstep join; was 60 pre-7.9.0).
- Single-key shortcuts `s/b/v/a/p/1-4` (+ `r`, arrows, `q`, `F1`,
  `Ctrl+O/S/J/D/B`, `Alt+Left/Right`) instead of SPEC `Ctrl+Shift+*`
  combos; `Ctrl+B` also opens the benchmark. Rationale: raw X11, no
  modifier gymnastics; listed in `--help`/About.
- Drag-pan shifts the current image and requests a quarter-res preview
  (80 ms throttle), one full render on release — no full preview renders
  mid-drag (SPEC §5.5 preview spirit, cheaper on CPU-only).
- Favorites and Language use native zenity radiolists instead of nested
  submenus (same behavior: files stay inside `zone/`, case-insensitive
  order); worker/terminal/log-dump lines stay English (diagnostic surface,
  like the CLI).
- UI parity audit 2026-12-18 (root AGENTS §1.6): further known gaps
  tracked in root TODO.md — no tooltips anywhere; no Zoom Video dialog
  (fixed 120f/30fps/view-AA via zenity picker); Log via zenity
  text-info (no LogForm window, missing Engine/GPU/settings sections);
  About is an in-window overlay without the SPEC command list; Export
  AA dropdown lacks 2x (has 16x) and has no precision radios; window
  title carries the build and flips format after first render; several
  hardcoded English titles/fragments outside the log exemption above.

## Persistence

Settings in `~/.config/MandelF/settings.json` (XDG user config, tolerant
reader); zones are plain JSON files anywhere (native picker via zenity).

## Publish

Via `packaging/build.sh` (tarball `MandelF-c-X.Y.Z-linux-x64.tar.gz`;
`make` auto-increments the local build counter and stamps `-DBUILD=n`
inside `mandelf`). Copy stays in `dist/` (gitignored, keep last 2). Tag
`linux-c-vX.Y.Z.B`.
Release notes in English.
