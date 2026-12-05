# QUESTIONS — linux-c

- Q: SPEC §5.3/§5.9 shows submenus for favorite zones (open/delete). linux-c
  uses native zenity radiolist dialogs instead — is that accepted?
  A (pending owner confirmation): proposed accepted as is. Same behavior
  (save/open/delete, files stay inside the zone dir, case-insensitive
  order), different presentation consistent with linux-c's native-picker
  pattern for zones; raw-X11 nested submenus add paint/hit-test code
  for no behavioral gain.
- Q: Root SPEC §2.4 mandates a single 4096-entry palette LUT with linear
  interpolation, but linux-c builds a 256-entry truncated LUT (inherited
  1:1 from generic-python for cross-env parity). Is this an accepted
  deviation, or should linux-c (and generic-python) move to 4096+lerp?
  A (pending owner confirmation): proposed accepted as is. Measured
  worst case vs the SPEC form is ~4.2/255 per channel (<2%, steep
  palette segments only) — visible at most as marginally coarser banding
  on smooth gradients; all engines agree with each other bit-for-bit at
  the 256-entry level. Porting would change every rendered pixel for no
  visible gain.
