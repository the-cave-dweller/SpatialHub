# Request support for a 3D display

If the monitor has a 3D menu, check which format it accepts. A manual mode can work even if the display does not advertise stereo to the computer. An unsupported display does not need a lens or camera test to qualify for a request.

## Pick the right screen

Open `spatialhub settings` and choose the display. If **Port this monitor's 3D** appears next to the bug report button, press it once and check the connector and model in the prompt. If they match, a second press within 12 seconds opens a GitHub draft. Check the draft before submitting.

SpatialHub 3.5.4 offers the button for candidate displays and active trials. If the selected screen is ineligible, it can suggest a different connected candidate. Let the prompt expire if that happens. You can use the manual form below for any screen.

**Before you open a draft**, decide what you want to share. The built-in button sends display and system information to GitHub in the URL as soon as the draft opens. It can include unrelated USB devices. In a synthetic test of 3.5.4, the report removed the serial number from the base EDID block but kept a second serial number in a DisplayID extension, even when the extension was incomplete.

Use the manual form below to choose the information you share before it leaves your computer. Avoid posting serial numbers, raw EDID data, calibration files, unfiltered logs or photos of your desktop.

## Test a known input

On Linux, SpatialHub recognizes some HDMI descriptors that advertise Half SBS. Check the actual input with a pattern at the resolution and refresh rate you intend to use.

If the manual names a supported side-by-side input, choose that timing and show the matching [test pattern](README.md#receiver-test-without-a-game). Use the display's own 3D menu or vendor software if required. Check the labels with one eye at a time. Look for a round ring, an aligned cross and four visible corners. Record any cropping, swapped eyes or double image. Skip this step if the receiver format is unknown.

## Manual form

[Search existing reports](https://github.com/the-cave-dweller/SpatialHub/issues?q=is%3Aissue) for the model. If you find no match, copy the relevant lines into a [new issue](https://github.com/the-cave-dweller/SpatialHub/issues/new). Include only what you observed. Mark untested items as unknown.

```text
Title — Display support for <manufacturer and model>

Display model and public manual link
Operating system and SpatialHub version
Connection and any adapter
Active resolution, refresh rate and HDR state
Advertised 3D input formats
Mode actually tested (Half SBS, Full SBS, top and bottom, other)
Where 3D is enabled (display menu, vendor application, other)
Any required glasses or tracking hardware
Left eye label and right eye label
Ring shape, centre alignment and missing corners
What works on this display elsewhere
What happened in SpatialHub and what you expected
```

The test describes the receiver's behavior. It cannot tell whether a game renders two independent views.
