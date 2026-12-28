# Controller access at Plasma sign-in

SpatialHub starts in the signed-in desktop. The login screen and the lock screen have different input owners. Keep the viewer, store accounts, plugins and controller service in the user's session.

| Stage | Input owner | Integration |
| --- | --- | --- |
| Before authentication | Plasma Login Manager and its own KWin compositor | Check for a native virtual keyboard and the optional KWin game controller plugin. |
| Signed-in desktop | The user's KWin session | SpatialHub can provide its existing pointer and on-screen keyboard controls. Avoid duplicate pointer emulation. |
| Locked desktop | The system screen locker | Leave unlock input to the locker. An unlock must not trigger Console startup. |

## Check the installed components

Run `python3 tools/check_plasma_login.py` as the desktop user. This read-only inventory examines the display manager link, packaged compositor unit, executable locations, plugin and settings schema. It never connects to a greeter or reads input events, account data or authentication files. Unit overrides, compositor policy and actual device availability still need verification.

For a greeter that requests `--inputmethod plasma-keyboard`, check that the distribution provides the matching [Plasma Keyboard](https://kde.org/announcements/plasma/6/6.6.0/) executable. An installed Qt keyboard module alone does not supply that executable. For controller navigation, look for KDE's [game controller support](https://discuss.kde.org/t/looking-for-testers-game-controller-plugin-for-kwin/42845). Its presence and the schema default do not establish that the login compositor loads it. A setting in the signed-in user's profile does not prove the greeter uses the same setting.

## Validation before enabling any integration

1. Use a separate test machine or VM with a physical keyboard and mouse available. Check an ordinary wired controller first. Verify stick movement, neutral drift, a single click, cancel and controller reconnect without entering credentials.
2. Test the native keyboard's show, cursor movement and dismiss behavior. Verify keyboard layout, accessibility and focus manually. Do not log keystrokes or record sensitive fields.
3. Confirm that existing keyboard and mouse input still work. If the greeter lacks a supported per-session controller setting or device access, keep the desktop-only path and report the missing capability.
4. After normal sign-in, confirm a single pointer owner, the selected startup mode and the existing Steam Guide preference. Check lock and unlock separately and verify that Console stays closed after an explicit exit.

This version makes no system authentication changes, runs no pre-login plugin and never supplies credentials. The [Console startup preference](CONSOLE.md#startup-at-sign-in) applies after sign-in.
