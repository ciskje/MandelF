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
