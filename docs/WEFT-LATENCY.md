# Weft Latency

This experimental option adjusts when the local game viewer presents each image in a Weft batch. It is off by default. It needs no driver changes.

## When to try it

Set `SPATIALHUB_WEFT_LATENCY=1` in the viewer's environment before launch. Use Weft over a game with FIFO presentation on the local GPU. Restart the viewer without the variable to return to the usual schedule. Keep resolution, refresh rate, multiplier and scene fixed when comparing runs. Disable any other frame generator for this comparison.

The trial skips Mailbox, remote composition, ShaderBeam, fill mode, video and batches with explicit sample times. A missing or low refresh estimate (30 Hz or less) also keeps the default timing.

## Why an original can be lost

A 165 Hz display refreshes every 6.06 ms. At 25 original frames per second, each source period lasts 6.6 refreshes. For a six-image batch, spreading the five intermediates and the original over that period can push the last image onto the same refresh as the next batch. The viewer can then replace the original before showing it.

`fgpacing::latencyInterval` schedules one image per refresh when the estimated period fits all N images with less than one extra refresh to spare. The original occupies the last slot and can remain visible until the next batch arrives. A repeated original can make motion less even. Outside that range the normal schedule applies. The change leaves the source estimate, interpolation fractions and multiplier intact.

## Which latency this addresses

[Reflex](https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideReflex.md) runs inside the game and can time its wait before input sampling and simulation. [DLSS Frame Generation](https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS_G.md#121-frame-latency-waitable-objects) coordinates that wait with the presentation queue. An external viewer receives an already rendered frame. Its scheduler can reduce the wait after capture. It has no control over the input sample used for that frame.

## Validation

Run `weft_test latency` for CPU deadline checks, then `weft_test adaptive` and `weft_test pacing` for cadence regressions. Include exactly N and N + 1 refresh intervals at several rates. Check for out-of-order frames, missing originals, repeated images and changes in the tail of the interval distribution.

For a display test, correlate each captured frame ID with actual presentation feedback and compare the median and 95th percentile capture-to-display times. Report generated and original frames separately. A CPU replay or a successful API presentation does not measure the interval between user input and light reaching the screen.
