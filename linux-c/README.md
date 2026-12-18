# MandelF linux-c — v7.9.1

Native Linux/X11 Mandelbrot viewer in a single C file. Same math as the
Python viewer, multi-core CPU rendering, no Python/NumPy/GPU needed.

## Run

```sh
sudo apt install gcc libx11-dev
cd linux-c/source && make && ./mandelf
```

Keys: wheel zoom at cursor · left/right click 2x in/out (Julia: click sets
`c`) · drag pan · `+`/`-` iterations · `a` auto · `p` palette · `1-4` AA ·
`s` save dialog (single screen: size + AA + editable file name with unique hash, progress window with cancel) · `b` benchmark dialog ·
`v` zoom video (120f/30fps/view AA, status progress, Esc cancels) ·
`r` reset (`c` too in Julia) · `q` quit · Ctrl+O/S zones · Ctrl+J Julia ·
Alt+Left/Right history.
A menu bar on top (File / View / Generate / Help, raw X11, no extra deps)
with zone dialogs via the native file picker; below it a toolbar (SPEC
§5.2) with Home/Reset/Benchmark, iterations stepper, palette and AA
dropdowns, engine/precision radios, Julia toggle; a status bar at the bottom
shows SPEC §5.4 text (incl. Julia state). Settings persist in
`~/.config/MandelF/settings.json`; history keeps the last 200 views.
Benchmark runs the standard 960×540 zone with live progress (Esc cancels,
view preserved). Long renders run on a worker thread: the UI stays
responsive, the image appears progressively, and any new action supersedes
the in-flight render. Dragging pans the current image with the mouse
(quarter-res previews while moving, full render after 300 ms still or on
release).

Headless: `./mandelf --diag`, `./mandelf --bench 8`,
`./mandelf --shot out.png|.jpg|.ppm 960x540` (format by extension; JPG
needs a build with libjpeg: `sudo apt install libjpeg-dev`),
`./mandelf --video out.mp4 [frames] [fps] [aa] [WxH] [cx cy half]`
(zoom video from the given zone — default the benchmark zone — to the
full set, H.264 via ffmpeg or kept PNG sequence).

## Screenshot

![MandelF linux-c v7.9.1, menu bar + toolbar + status bar](screenshots/main-window-gui.png)

Headless render at 1280×720 for comparison (no window chrome in file
output): ![initial view](screenshots/main-window.png)
In the app, `s` opens a single Save image dialog: size dropdown (Screen Proportions,
Laptop 1366×768, Full HD, 2K QHD, 4K UHD, Double 4K 7680×2160),
AA dropdown (Come vista, 1x/2x/4x/8x) and an editable file name box
(prefilled `mandelf-{w}x{h}-aa{k}x-{hash}.png`, format from the extension,
Browse button for folder + name).
The same view is freshly rendered full-bleed on the worker thread (512×512
tiled, pixel-identical to a whole-image render); the
window turns into a progress bar with Cancel (Esc also cancels).
