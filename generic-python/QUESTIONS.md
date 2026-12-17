# QUESTIONS — generic-python

- Q: Root SPEC §2.4 mandates a single 4096-entry palette LUT with linear
  interpolation, but generic-python (and its linux-c port) builds a
  256-entry truncated LUT (`make_lut` + `(t*255).astype(uint8)`). Is this
  an accepted deviation, or should the shared code move to 4096+lerp?
  A (pending owner confirmation): proposed accepted as is. Measured
  worst case vs the SPEC form is ~4.2/255 per channel (<2%, steep palette
  segments only) — visible at most as marginally coarser banding on
  smooth gradients; file recorded here per AGENTS.md (record
  discrepancies instead of tweaking shared constants).
- Q (v7.6.0 parity): root SPEC §6.2 offers custom export dimensions
  320...16384 and §6.3 a zoom-video MP4 flow. generic-python 7.6.0 ships
  neither: the export dialog offers the current view + 5 wallpaper presets
  (1366x768 ... 7680x2160), and there is no zoom-video/Generate menu.
  A: recorded deviation (7.6.0). The presets cover the SPEC §6.2 resolutions;
  the save dialog still accepts any name. UPDATE v7.7.0: zoom video IS now
  implemented (Generate menu: frames/fps/AA, ease-out + per-frame auto MI,
  PNG `f%04d.png` in `mandelf-video-*`, MP4 `mandelf-zoom.mp4` via ffmpeg
  H.264 or kept PNGs) — this entry's video half is closed; the §6.2 custom
  dimensions half stayed a recorded deviation until v7.10.0 (custom W×H
  boxes, always editable, strict 320...16384 validation) — closed.
- Q (v7.6.0 parity): the 7.6.0 row asks for "antialiased UI text" and "dark
  readable text on light chrome" (linux-c had to dlopen Xft and fix
  border-gray custom-drawn text).
  A: fulfilled by the toolkit, no code needed. Tkinter uses native widgets
  with OS antialiasing (`_setup_fonts` bumps TkDefaultFont/TkTextFont/
  TkMenuFont to 13 pt); text is dark-on-light by platform theme, errors in
  `ERR_FG` red — no custom-drawn gray text exists in this codebase.
- Q (v7.6.0 parity): "centered transient dialogs".
  A: already satisfied by `_modal` (transient + grab + centered over the
  main window, Esc/X handling); the v7.6.0 export flow reuses `_dialog`
  for the options and a centered transient (grab-less, so the view stays
  interactive) progress dialog.
- Q (v7.6.0 coherence): tooltips on menu items?
  A: not possible with Tk — menus accept no tooltip/balloon; toolbar
  controls have hover tooltips (`Tooltip`, keys `t.*`, SPEC texts).
  Recorded deviation (the reference implements menu tooltips, this
  toolkit cannot).
- Q (coerenza windows-c): le radio di precisione restano etichettate
  `f32`/`f64` invece di `32`/`64` (SPEC §5.2)?
  A: deviazione intenzionale e registrata. `backend()`, config, benchmark,
  codici di autenticità e doc usano `f32`/`f64` ovunque in questo env;
  rinominare solo le label della toolbar creerebbe incoerenza interna
  peggiore. Widget allineato (radio vere a gruppo unico), label di lignaggio.
- Q (v7.6.0 coherence): arrow keys pan but SPEC pushes every navigation
  to the view history — this env has no history (no View menu, no
  Back/Forward, no Julia/favorites yet).
  A: arrows/zoom/pan move without history for now; history + View menu +
  Julia + favorites are a future row (with version bump), not silent
  behavior.
