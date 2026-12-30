# No More Waiting

An original AU / VST3 audio effect for Logic Pro: three delay chips that feed one another in a ring, from a usable lo-fi
delay to total collapse. Inspired by the Nonlinearcircuits Delay No More 3. It is not a copy, contains no Nonlinearcircuits
artwork, and is not affiliated with Nonlinearcircuits. The module is analogue electronics and delay chips; its published
build guide and schematic were used only to understand how it behaves.

In Logic: **Audio Units > particledots > No More Waiting** (an audio effect: put it in an Audio FX slot, mono, mono to
stereo, or stereo).

Status: **finished. 0.1.0 (milestone 1 of 1) tested in Logic on both Macs: works, sounds great** (reported 2026-12-29).

## Installing

Unzip the `NoMoreWaiting-macOS` package and double-click `Install-Unofficial-Plugin.command` (it asks for your Mac
password once and installs the AU). `INSTALL.txt` in the package has the manual steps too. Universal binary (Apple Silicon
and Intel), macOS 11 or newer, ad-hoc signed.

## What it does

```
track ─► Feed ─► In ─►(+)─► limiter ─► chip ─┬─► Level ─► Pan ─► leveller ─┐
                       ▲ ▲ ▲                 │                             ├─► Mix ─► Out ─► limiter ─► out
     stage before ─ Link │ └── next stage's  ├─► Feedback, into itself      │
                         │     Back          ├─► Back, into the stage before│
                         └── own Feedback    └─► the next stage's Link      │
track ────────────────────────────── dry ──────────────────────────────────┘
```

The three stages stand in a ring: 1 goes into 2, 2 into 3, 3 into 1.

| Control | What it does |
|---|---|
| FROM 3, FROM 1, FROM 2 (lamps) | The stage takes the one before it. Off: it is cut loose. Only the link goes; Feedback and Back stay, as on the module. |
| In | How much of the track goes into this stage. |
| Link | How much of the stage before comes in. 100% loses nothing (the module's own); the knob goes on to 120%. |
| Delay | 30 ms to 3 s. With **Sync**, a note of Logic's tempo from 1/32 to 1 bar; one longer than 3 s falls back to the longest that fits. |
| Move and its menu | Moves the delay time, up to 2 octaves each way (always between 10 ms and 6 s): LFO 1, LFO 2, the Follower (the track's loudness) or the stage before (its loudness). To the minus side a louder sound shortens it, as positive CV does on the module. |
| Feedback | Into itself. 100% loses nothing. |
| Back to 3, 1, 2 | Into the stage before. 100% loses nothing. |
| Level, Pan | Each stage's level in the mix (0 dB at about 2:00, +12 dB at full) and place. They change nothing in the ring. |
| Feed | **Sum**: every In gets left + right. **Split**: stage 1 gets the left, stage 2 both, stage 3 the right. |
| Keep going | **Off** (first load): every tail dies away, whatever the knobs say. **On**: the ring may feed itself, and starts to sound even without a track. It then also sounds while Logic is stopped, until it is switched off. |
| Breakdown | How badly the chips give up: the clock slips, stalls or falls in steps (zipper), scraps of memory stutter, bits get lost. The longer a delay, the more goes wrong in it. 0: only the chip's own grain. |
| Lag | How slowly the delay times settle: shorter quickly, longer four times slower, like the module's light sensors. |
| LFO 1, LFO 2 | Rate 0.01 to 20 Hz, or a length from 8 bars to 1/32 with Sync (locked to the bar while Logic plays). Seven shapes. **Spread** sets the stages apart, up to a third of a turn each. The random shapes repeat with the song when synced. |
| Follower | Gain and Speed of the loudness reading. |
| Mix | Dry and stages, both at full in the middle. 0: only the dry sound. 100%: only the stages, as the module. |
| Out | Output level. The last limiter is always on: untouched below -3 dB, never above -0.2 dB. |
| Zoom | Window size 75% to 200% (saved with the project). |

**Three separate delays**: all three FROM lamps off, Back at 0, In up on each (preset *Three Alone*).
**One long delay**: the track into stage 1, FROM 1 and FROM 2 on; FROM 3 closes the ring.

### Never too loud

- Every sound passes a limiter on its way into a chip, so every way round the ring has at least one.
- The engine works out the most that one trip round all the paths can give back. With Keep going off it is held at 100% or
  less, and turned down from 4 seconds after the track goes silent (closed after 45). With it on it is held at 240%.
- A leveller holds long, loud sound from the stages at about -14 dB RMS. The last limiter cannot be switched off.

With one kind of return turned up, its knob is useful over most of its travel. With all nine up together the total reaches
its limit at about 40%; above that the knobs mostly change the balance.

### Factory presets

In Logic's preset menu and on the panel, from a usable dirty delay to total collapse. They never change Zoom. All except
Init are level matched: averaged over pink noise, a drum loop and a bass line they come out as loud as the dry sound,
within 1 dB (checked on every build). Only the last two switch Keep going on.

Init, Dirty Echo, Dotted Chain, Three Alone, Long Way Round, Back and Forth, Seasick Loop, Drum Smear, Chasing Its Tail,
Zipper Weather, Bad Connection, Runs by Itself, Total Collapse.

## The panel

The gold "sections" look of the particledots plugins: colours, fonts and drawing helpers copied unchanged from Anamnesis
0.3.1's `Style.h` (through Disperson Delayed) under this plugin's own namespace. 1000 x 712 units at 100%.

- Each stage shows the sound inside its delay (newest on the left), how long the delay really is at this moment, and what is
  going wrong in it (SLIP, STALL, ZIPPER, STUTTER).
- The little lights beside In, Link, Feedback and Back show how much is really going through each path.
- The gold lines are the true signal path. A stage that is cut loose has no line from the stage before it.
- A control that does nothing at the moment is dimmed. Blue lamps are the only colour and mean "on" or "chosen".
- The fixed artwork is drawn once into a stored picture, and again only when something in it changes. 30 times a second only
  the live parts are redrawn. Nothing is drawn while the window is closed.

## From the module to the plugin

| Module | Plugin |
|---|---|
| IN1, IN2, IN3 | In on each stage, and Feed |
| IN1(3), IN2(1), IN3(2) (the stage before, unless something is plugged in) | the FROM lamps and Link |
| DELAY | Delay |
| CV and CV1-3 | Move and its menu |
| FEEDBACK | Feedback |
| FB-1 | Back to 3, 1, 2 |
| OUT1-3 | each stage's Level and Pan |
| the optional "$" resistors | Breakdown |

**Confirmed from the schematic** (page 4 of the build guide): every path and where it goes; feedback taken straight after the
chip and put in straight before it; FEEDBACK and FB-1 at full returning the whole signal and no more; plugging into the
second row cutting only the link; a 15.9 kHz low-pass before and after each chip, its second smoothing filter unused; positive
CV making the delay shorter; no dry sound and no control over the links.

**Where the build guide disagrees with itself**: the drawing (Rev 1.0) makes the links 1 to 2 and 2 to 3 almost twice as
strong as 3 to 1. The parts list and the board photo ("vers3") fit three equal links. This version follows the parts list
and the board: all three are equal and lose nothing at 100%.

**This version's choices, not the module's**: trimming the bass of what goes round (without it the ring sinks into a dull
rumble; the module has no such trim); even knob travel (the module's feedback pots do most of their work near the top);
120% at the top; Link as a knob; In, Level, Pan, Mix and Split; everything under Movement, and Lag's times; tempo sync;
clockwise Delay being longer (the drawing does not say); Breakdown and what it does; Keep going, the limiters and the
leveller. How the module sounds could not be checked against a recording.

Pitch Snap and the scales are not included: nothing here has a pitch to snap.

## Controls and codes

All 49 controls were fixed in 0.1.0 (ids, order, ranges, menus), so automation and saved projects never break. They are
listed in `check/golden/layout-0.1.0.txt`, which every build checks. Anything new is added at the end.

AU type `aufx`, plugin code `Nmwt` (used by no other public particledots plugin), manufacturer `Pdot`, bundle id
`com.particledots.nomorewaiting`, internal name `NoMoreWaiting`.

## Later (ideas, not built unless asked)

- A side chain for the Follower or the stages.
- Two chips per stage, for true stereo.
- Separate outputs to Logic for the three stages.
- A clean mode without the chip's grain.
- A tone control for what goes round.
- A Quality menu.

## How it is built and checked

GitHub Actions builds everything; nothing is compiled on a Mac by hand. Every push runs:

1. **Engine self-test** (`engine/tests`, plain C++; on Linux and on the Mac runner): delay times at 44.1 to 192 kHz, free and
   synced; the chip's grain; each of the nine paths on its own, where it leads and how strong it is; cutting loose; Feed, Pan,
   Level; Mix 0 as the exact dry sound; tails for every kind of return, and for random settings, that all end; Keep going from
   silence and switched off again; two minutes of full-scale noise with everything at full; breakdowns and recovery; bounces
   identical sample for sample; the LFOs, Follower, Lag and Move from the stage before; every switch and knob thrown without
   clicks; block sizes; random automation of everything at seven sample rates; bad numbers in the input; the first-load
   sound; the presets' levels. **CPU, with a hard limit for the heaviest setting at 48 kHz: under 12% of one core.**
2. **Plugin-layer check** (`check/`, `NoMoreWaitingCheck`): the control list, saved projects, hosting like Logic, the real
   latency, two bounces, Logic's tempo and bar, the panel at five zoom sizes (the title in the drawn pixels, every text, every
   value and menu entry, no overlaps, dimming, the flow lines in all eight ways of cutting loose, the path lights, the stored
   artwork, the live areas, the drawing cost), the presets, heavy automation, and every read-out (no number with more than
   2 decimals or 4 digits). It also draws the `panel-pictures` download.
3. **macOS build** on an Intel Mac: AU and VST3, universal, ad-hoc signed, packed with the shared installer and INSTALL.txt;
   the engine test, Apple's **auval** and **pluginval** (strictness 5, AU and VST3) as Intel code.
4. **Apple Silicon check**: the same package unpacked on an Apple Silicon Mac; the engine test, auval and pluginval again. Any
   failure makes the run red. The package goes into the private draft release only when everything has passed.

Layout: `engine/` (the sound: plain C++17, no JUCE, reusable), `plugin/` (the AU / VST3 wrapper, controls, panel), `check/`,
`tools/install/` (the shared installer, unchanged).

## Reused code (all from particledots repos)

- **Disperson Delayed** (the template): the one-bit chip and three of its breakdowns, the slow-light movement with Spread,
  the follower, the last limiters, the preset system with level matching, the panel's drawing in two layers, the check
  program, the workflow. Through it: the repo layout, installer, `Style.h` and fonts of **Anamnesis**; the oversampling, LFO
  shapes, tempo lengths, knobs and menus of **MODUQUAD**; the loop limiter of **Mimic-Phon**; the auval and pluginval gates of
  **Fourarea**.
- **New**: the ring of three with its nine paths, the limit on the total, tails that always end, Keep going, the leveller,
  the bass trim, the zipper breakdown, movement from the stage before, identical bounces, the presets and the panel layout.

Fonts: Space Grotesk and Marcellus (SIL Open Font License, licences in `plugin/Fonts/`), both built into the plugin.

## Test results

**Milestone 1 (0.1.0)**: tested in Logic by Bryn on both Macs (M4 Mac mini and Intel Mac), reported 2026-12-29: "tested and sounds great".
