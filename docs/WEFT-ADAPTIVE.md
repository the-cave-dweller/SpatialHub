# Weft's adaptive target

SpatialHub 3.0.12 adds a fourth output target to Weft, SpatialHub's own frame generation: **Adaptive** («Adaptativo» in
the interface). The other three targets stay as they were:

- **Multiplier.** A fixed number of frames for each real frame.
- **Refresh.** The Filler makes a frame for each refresh.
- **Half refresh.** The Filler makes a frame for one refresh in two.

With **Adaptive**, the multiplier the user chose becomes a ceiling. Each real frame's batch then gets as many generated
frames as that moment needs to reach the target rate. The target is the screen's refresh unless a rate is given.

The policy is `fgpacing::Adaptive` in `src/fg_pacing.h`. `FgVideo::adaptive()` in `src/fgvideo.h` drives it, and
`fgpacing::route()` turns it on when `target == 3`. It is pure and deterministic: every moment comes in through `taken()`,
and nothing reads a clock. Because of that, a recorded trace replays the same decisions every time.

## Credit

The ideas come from lsfg-vk-experimental's adaptive scheduler by Eugenio Segala: commit
[93323a4](https://github.com/eugeniosegala/lsfg-vk-experimental/commit/93323a4408fbbfd4ae32a69ee96149b1df94611d),
«refactor: extract deterministic adaptive scheduler», and its `docs/Adaptive-Validation.md`. That project is GPL-3.0 and
SpatialHub is under a noncommercial license (CC BY-NC-SA when this was written), so **no code was copied**. Only the list of behaviours it validates was read and reimplemented
from scratch against Weft's own pacing.

## What was taken, and how it maps onto Weft

| lsfg-vk-experimental idea | In Weft | Adopted |
|---|---|---|
| Three-frame temporal-history warm-up | After opening and after a long discontinuity, the first 3 real frames generate nothing. Weft still analyses them, so its flow history is whole before anything is generated from it. | yes |
| Ramp toward a target rate, validating the multiplier | A new multiplier must hold for 8 frames to step up, one step at a time, or 4 frames to step down. | yes |
| Real frames only when native already exceeds the target | Real frames only at ≥ 97 % of the target, and back to generating under 92 %. | yes |
| Freeze the policy during generated-image acquire backoff | No equivalent: Weft does not acquire generated images from a swapchain. When the flow from the other card is late, FgVideo already shows the held frame (2.6.31). | no |
| Short-hitch recovery vs conservative recovery after menu or focus | A hitch (an interval longer than 2.5 times the rate, up to 0.25 s) shows the next frame real and keeps the multiplier. A gap of 0.25 s or more warms up again, relearns the rate and ramps up from real frames. | yes |
| Reject counterproductive load probes | If the source drops more than 8 % within 1 s of a step up, the step is undone and step-ups pause for 10 s. If the source stays low after the step is undone, the scene slowed down, not the step, so the cool-down is lifted. | yes, plus the lift |
| Exclude impossible fast-present bursts | An interval under 0.35 of the rate is not counted as a rate, and nothing is generated between two frames that close. | yes |
| «Smooth Cadence» near integer output ratios | In FIFO and just in time, when refresh / native is within 6 % of a whole k ≤ ceiling, the multiplier is k. Every frame gets its own refresh and the real frames are shown as real. | yes |
| Deterministic trace-replay tests | `weft_test adaptive` runs synthetic traces twice and compares every decision. `weft_test adaptive FILE` replays a file of arrival moments. | yes |
| Policy matrix reporting the generated-frame share | Each run reports the generated share of the pictures shown. `Adaptive::share()` and `FgVideo::generatedShare()` give it live for the FPS box. | yes |

One finding goes against intuition. In FIFO, when no whole multiple is near, the policy takes the least multiplier that
reaches the refresh (ceil), not the most that fits under it (floor). A refresh that repeats a picture judders more than a
generated frame the screen drops. At 40–90 fps on 165 Hz, floor measured 95 pictures/s with judder 1.07, and ceil measured
155 pictures/s with judder 0.36.

## Measured

Simulated with no card, 20 s per trace, 165 Hz and 75 Hz, x4 as the ceiling. The full table is in
`/var/tmp/spatialhub-weft-adaptive/after-adaptive.txt`. Column definitions:

- **Judder:** as in `weft_test pacing`, the RMS of how far each refresh's step is from one refresh of source time
  (0 = even). The jump of a hitch itself and menu pauses are left out of judder and delay for every way.
- **Gen:** the generated share of the pictures shown.
- **Across hitch:** frames generated across a hitch.

| Trace | Screen | Way | Pictures/s | Judder | Delay ms | Gen | Across hitch |
|---|---|---|---|---|---|---|---|
| game 40–90 varying | 165 FIFO | fixed x2 | 132.7 | 0.59 | 18.0 | 51 % | 0 |
| | | fixed x4 | 161.3 | 0.33 | 19.5 | 68 % | 0 |
| | | Refresco | 158.8 | 0.42 | 28.6 | 84 % | 0 |
| | | **adaptive** | 154.8 | 0.36 | 19.2 | 61 % | 0 |
| | 165 Mailbox | fixed x4 | 271.6 | 0.28 | 14.9 | 74 % | 0 |
| | | **adaptive** | 180.1 | 0.35 | 14.2 | 62 % | 0 |
| game 60, hitches 100–200 ms | 165 FIFO | fixed x2 | 113.8 | 0.66 | 20.7 | 51 % | 6 |
| | | fixed x4 | 157.5 | 0.50 | 23.7 | 74 % | 18 |
| | | Refresco | 158.9 | 0.39 | 38.6 | 86 % | 0 |
| | | **adaptive** | 154.8 | 0.37 | 23.4 | 73 % | **0** |
| game 55, menu pauses 0.5–3 s | 165 FIFO | fixed x4 | 127.8 | 0.41 | 24.8 | 67 % | 9 across pauses |
| | | **adaptive** | 122.2 | 0.36 | 24.5 | 65 % | **0** |
| game 50, fast-present bursts | 165 FIFO | fixed x4 | 147.3 | 0.60 | 24.3 | 69 % | 33 |
| | | **adaptive** | 144.9 | 0.50 | 24.2 | 67 % | **0** |
| game 82.5 (half of 165) | 165 Mailbox | fixed x4 | 328.9 | 0.29 | 11.7 | 78 % | 0 |
| | | **adaptive** | 164.1 | 0.04 | 10.0 | 50 % | 0 |
| video 25 | 75 FIFO | fixed x4 | 74.7 | 0.35 | 42.7 | 67 % | 0 |
| | | Refresco | 74.5 | 0.01 | 69.4 | 67 % | 0 |
| | | **adaptive** (smooth cadence x3) | 73.3 | **0.01** | **42.7** | 66 % | 0 |

**Load probe.** In this closed loop, x3 costs the game's card enough to drop the source from 70 to 60 real frames
(Mailbox, 165 Hz):

| Way | Pictures/s | Real frames/s |
|---|---|---|
| Fixed x3 | 180 | 60.0 |
| Fixed x2 | 139.6 | 69.8 |
| Adaptive | 139.6 | 69.8 |

Adaptive tried x3, rejected it twice in 20 s (once per cool-down) and kept the 70 real frames.

Reading of the numbers:

- **Pacing.** Adaptive matches the best fixed multiplier and never generates across a hitch, a pause or a burst.
- **Integer ratios.** Near an integer ratio it is as even as «Refresco» with a third less delay: 25 fps on 75 Hz is
  42.7 ms against 69.4 ms. «Refresco» stays the evenest choice for any other ratio, at the Filler's extra delay.
- **Mailbox.** Mailbox stays real × N: 64 fps asks for x3, not x4.
- **Below the target.** When x4 cannot reach the target (24 or 25 fps on 165 Hz), adaptive behaves as fixed x4.
- **Menu pauses.** After a pause the conservative recovery costs a little evenness on 75 Hz: judder 0.52 against 0.39.
  These are the warm-up frames and the ramp back up.

## Tests

`weft_test adaptive` covers the following:

- It replays every trace with FIFO, just in time and Mailbox, twice each.
- It fails on any of these:
  - non-determinism;
  - a picture going back in time;
  - generation over the ceiling;
  - generation during warm-up or across a pause;
  - Mailbox not presenting real × N.
- It runs the load-probe loop.
- It runs each idea's own check:
  - warm-up;
  - a one-step ramp;
  - short-hitch recovery;
  - conservative recovery after a menu;
  - real only above the target;
  - smooth cadence;
  - least-that-reaches in FIFO and Mailbox;
  - the burst kept out of the rate;
  - relearning a real rate change;
  - no flapping on an edge.

`weft_test route` checks target 3:

- adaptive in FIFO, just in time and Mailbox;
- never capped;
- a CRT still fills;
- ShaderBeam keeps its own places;
- Weft only.

## Not covered

This is policy, not runtime. The simulator does not model:

- the capture's own timing;
- Weft's GPU cost (except the load-probe loop);
- KWin's latch.

A live check on the screens with a real game is still needed, as for every pacing change.
