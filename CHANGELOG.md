# Changelog

## 0.1.0 — milestone 1 of 1, finished (tested in Logic on both Macs, reported 2026-12-29: works, sounds great)

- First build. AU (`aufx` / `Nmwt` / `Pdot`) and VST3, universal binary (Apple Silicon and Intel), macOS 11 or newer, ad-hoc
  signed. In Logic: Audio Units > particledots > No More Waiting.
- Three delay chips in a ring: each with In, Link from the stage before, Feedback into itself, Back into the stage before,
  Level and Pan. A lamp cuts each stage loose. Paths, link strength and tone filters follow the module's schematic and parts list.
- Delay 30 ms to 3 s, or a note of Logic's tempo. Movement for every delay: two LFOs with tempo sync and Spread, an input
  follower, or the loudness of the stage before, all through a slow-light Lag.
- Breakdown: slips, stalls, zippers, stutters and lost bits, more in longer delays.
- Keep going (off on first load). Off: every tail ends. On: the ring can sound by itself.
- A limiter in front of every chip, a limit on what can go round, a leveller, and an always-on output limiter.
- Bounces with the same settings are identical, sample for sample.
- 13 presets, level matched.
- The complete control list (49 controls), stored in `check/golden/layout-0.1.0.txt`.
- The panel as approved (draft 1, 2026-12-26), 1000 x 712 units, Zoom 75% to 200%.
