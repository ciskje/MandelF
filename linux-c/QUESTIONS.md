# QUESTIONS — linux-c

- Q: Root SPEC §5.13 shows View → Language submenu. linux-c
  uses a native zenity radiolist entry instead — is that accepted?
  A (pending owner confirmation): proposed accepted as is. Same behavior
  (System default + 5 autonyms, checkmark persisted in `Language`,
  live apply); raw-X11 nested submenus add paint/hit-test code
  for no behavioral gain — same accepted pattern as favorite zones.
- Q: SPEC §5.3/§5.8/§6.3/§6.4 menu labels claim `Ctrl+B`/`Ctrl+Shift+*`
  combos while linux-c keeps single-key shortcuts (`b`, `s`, `v`) plus
  `Ctrl+B` for the benchmark — is that accepted?
  A (pending owner confirmation): proposed accepted as is. All actions
  are reachable (menu, single key, and `Ctrl+B` for benchmark); raw X11
  with no modifier gymnastics; the kept shortcuts are listed in
  `--help`, the About box and `AGENTS.md`.
- Q: SPEC §5.11 runs back-to-set at 120 frames while linux-c runs 60 —
  is that accepted?
  A (pending owner confirmation): proposed accepted as is. Same ease-out
  path and AA-1x-during rule, half the CPU-only render time; `Esc`
  cancels either way.
- Q: Worker/terminal/log-dump lines (bench:/save:/video: results, `--help`,
  log file body) stay English in every language — is that accepted?
  A (pending owner confirmation): proposed accepted as is. They mirror
  the terminal/CLI surface, which SPEC keeps language-neutral (settings
  keys, CLI flags, CSV format unaffected); all interactive UI strings
  are translated.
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
