# Screen tests of the lens

**Nobody has to calibrate anything**: the lens, its phase and the calibration of one unit come with the program and are used as they are. These
tests are for whoever sees a ghost, a double image or the depth the wrong way round, and wants to know why. They were made on 1 December 2026 to
measure the weave of 1.63; nothing here writes a setting.

```bash
spatialhub screentest bars
spatialhub screentest zones left
spatialhub screentest letters
spatialhub screentest hdr
```

Sit as always (60 to 70 cm is where it was measured). Each one turns the lens and the tracking on, ends by itself and gives the monitor back.
**Close an eye, do not cover it with the hand**: the camera has to see the face. At the end it says how much the head moved; if it says that it was not
tracked, or that it moved a lot, that run does not count.

| test | what it shows | what it should look like |
|---|---|---|
| `letters` | an L for the left eye and an R for the right one, in nine places | with the left eye open, only L; with the right one, only R. The other way round, the eyes are swapped: half a cycle of `fase` |
| `bars` | text and bars in fifteen cells: columns A to E are at +6, +3, 0, -4 and -9 points per eye, rows 1 to 3 are the top, the middle and the bottom | with one eye open, no second bar next to any. With both open, A and E are the deepest and may look double: that is depth that the eyes do not fuse, not an error |
| `zones left`, `zones right` | in each of nine zones (A to C across, 1 to 3 down), thirteen columns with a phase each, 0.04 cycles apart; the seventh is the one in use. That eye has to see black | the dark centred on 7 in the nine. «Dark from 5 to 10» is centred on 7.5 |
| `phase left`, `phase right` | the same thirteen columns over the whole screen | the dark centred on 7 |
| `colours left`, `colours right` | the same columns, in red at the top, green in the middle and blue at the bottom | the three dark in the same columns. If red is darker further to one side than the others, its phase is another one |
| `black left`, `black right` | that eye all black; for the other one, columns 1, 3 and 5 in red, green, blue and white, and 2 and 4 black as well | 2 and 4 are the black of the panel (and of the eyes: light goes through a closed eyelid, in red); what 1, 3 and 5 have besides is what leaks |
| `hdr` | with the screen in HDR: two rows, blue for one eye and black for the other, and two sides, 1 as the desktop does it and 2 with the colours converted before the weave | in the dark row, side 1 pinkish and side 2 not: *HDR without mixing the eyes* is for this monitor. Settings → Monitor offers it on the 3D monitors that are not in the table |
| `eye` | one eye white and the other black | the open eye sees a single tone all over the screen |

## Reading it

| what is seen | what it is | what to try |
|---|---|---|
| the same ghost everywhere with one eye, the other eye clean | the phase | `fase=` in steps of 0.02: with the left eye's ghost, more |
| the ghost goes away from the top and stays at the bottom (or the other way round) | the vertical slope | `rampa_y=0.00002` more or less, taking away half of what it adds in the middle: 1080 points times it |
| the ghost grows from left to right | the horizontal slope, or the distance | `rampa_x=` in steps of 0.00001 |
| a ghost that moves to the other eye when there is more `crosstalk_base` | it was not crosstalk: it is the phase | leave the crosstalk |
| dark red or pink where it should be black, with the screen in HDR | the desktop's conversion of colours, after the weave | Settings → *HDR without mixing the eyes* (1.66) |
| a faint even ghost everywhere, in both eyes | the panel's own crosstalk | `crosstalk_base=0.02` (0.0129 from the factory); with too much it turns dark |

Any of them can be tried without changing a setting:

```bash
spatialhub screentest bars fase=0.028 rampa_y=0.00003
```

What is left right goes in `~/.config/spatialhub/serve.conf` with the same words (`fase = 0,028`).

## How the default was measured

One G90XF, one person, at 62 to 67 cm, one eye at a time:

1. `letters`: the eyes were swapped with the corrected field. Half a cycle.
2. `phase` and `zones`: the dark was centred one column further than it should. 0.04 to 0.05 cycles.
3. `bars` with 0.045 more: the right eye clean, the left one clean at the top, almost in the middle and not yet at the bottom.
4. `bars` with 0.028 and `rampa_y` 0.00003 (0.04 at the top, 0.06 in the middle and 0.08 at the bottom): clean. That is what 1.63 carries.

Without the panel, `tools/check_lens_field.py` and `tools/check_eye_views.py` read a dump of the viewer and say if the field and the light that goes to each
eye are those of the lens's model. The pictures come from `tools/screen_pattern.py`.
