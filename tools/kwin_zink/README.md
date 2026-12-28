# Optional KWin compositor experiment

This developer tool is separate from the SpatialHub installation. The viewer uses Vulkan and
Full 3D works with the existing compositor. Zink translates GL calls made by the session's
KWin process. Toggling Full 3D inside a running desktop cannot switch that compositor.

From this directory, run `bash plasma.sh` in Konsole for the user menu. The commands below
also work without KDialog. Never run the tool as root.

- `status` reports pending activation and the current KWin renderer on the tested stack.
- `effects` opens the installed SpatialHub desktop effects page.
- `check` queries active primary planes and allocates independent buffers. It checks format
  modifier negotiation, DMA-BUF export, import and pixel readback under both drivers.
- `once` repeats the check and requests one experimental Plasma Wayland login within 24 hours.
  Save all work before signing out. The tool does not end or restart a session.
- `cancel` removes a pending request for the current account. It does not stop a running KWin.

## Scope and recovery

Limited to the tested KWin 6.8.4 service and binaries, Mesa 26.3.2 build, NVIDIA 620.85.02
and RTX 5080 with all connected monitors on it. An idle RTX 4090 is permitted. AMD graphics,
mixed vendors, ambiguous adapters, custom service overrides or conflicting settings block the
trial. The checks run before arming and at startup. Changes after startup require a new session.
The optional profile is not intended for automatic distribution.

A per-account systemd drop-in adds a pre-start check and an optional environment file for
the stock wrapper. The request is consumed before the first trial. Only the wrapper's process
tree sees the temporary launcher directory. It passes the original sockets and arguments to
the packaged KWin, removes the three graphics overrides for Xwayland, and leaves subsequent
launch attempts native. The program does not edit system units, desktop entries or global
environment files. Other processes that KWin starts directly can inherit its graphics settings.

The nested compositor and offscreen tests cannot establish physical presentation, HDR quality,
VRR, click handling or recovery from a hang. XB30 failed to create a framebuffer on Zink in the
original run. Both tested screens were using AB4H, which passed. Direct scanout and performance
remain unverified. If the session stays black, switch to another terminal, sign in to the same
account, run `bash plasma.sh cancel` from this directory, then return to a fresh login after
saving work. The next login after a consumed trial uses the default configuration.

## Tests

Run each test file with `python3 -ISB`. They use temporary homes and simulated display devices.
The wrapper test runs the distribution wrapper in a private D-Bus session with a mock compositor
that deliberately exits once. It does not render on the physical desktop. Run the display check
separately in the intended Wayland session.
