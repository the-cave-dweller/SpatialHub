# Desktop and Console in SpatialHub

[Español](CONSOLA.md) · [Back to the project](../README.md) · Version 4.0

**Console is a full-screen overlay for your existing KDE Plasma Wayland session.** Leave your applications
open, pick a game with a controller and return to the desktop. Plasma and KWin keep running. Switching
interfaces leaves your display layout and GPU selection in place.

## Enter and leave Console

1. On the desktop, open **SpatialHub** and choose **Console** in the top bar. On narrow panels the button
   may show just a controller icon. With the panel closed, hold **Guide** alone for 1.5 seconds to open Console directly.
   A short press opens the circular launcher. Select **Hub** to see the dashboard, then choose **Console** on Home.
   From the compact desktop dashboard, Back returns to the wheel. Back on the wheel dismisses it.
2. With games installed, the dashboard opens on **Games**. Pick a cover and confirm
   **Play**. Cancel the prompt to go back to the selection.
3. To leave, choose **Back to desktop**, press **B** or use **Esc** on the main dashboard.

On Linux you can switch modes in the same Wayland session from a terminal.

| Command | What happens |
| --- | --- |
| `spatialhub session status` | Prints `desktop`, `console` or `return-pending` while waiting for a game or store to finish. |
| `spatialhub session console` | Opens Console or switches an existing desktop panel, including a minimized one. The original `spatialhub settings --console` command still works. |
| `spatialhub session desktop` | Leaves Console or cancels a pending return. Open games, Steam and ordinary desktop windows stay open. |
| `spatialhub-panel` | Opens or toggles the regular desktop settings panel. |

Finish an active edit, calibration or confirmation before switching modes. Running a command does not
change your startup preference. Automatic sign-in requests leave a busy desktop alone.

On Linux, Guide requires controller support and ownership of Guide by SpatialHub. If you assigned Guide to Steam,
use the desktop button. While Steam has a pending change, let the client close normally to apply it.
A chord such as Guide + Y, plugging in a controller or reconnecting one does not open Console.
During games and managed video, the normal playback controls retain priority.

## Controller menus on Linux

In desktop menus, including Settings, move between controls with the D-pad or left stick.
Use left and right to adjust a focused slider. Scroll with the right stick. Click the left stick
to point or drag, then click it again or use the D-pad to return to focus navigation.
Game and video overlays keep their compact controls and direct pointer behavior.

The button in the header and the physical Back button follow the same route. Dismiss a dialog
or list first, then leave the section. Returning from a dashboard tile restores its page and focus.
Opening the same editor from the desktop keeps the desktop route.

| Detected layout | Select | Back | Steam Store in Games | List or Settings | Shoulders | Triggers | Move Hub or toggle guide |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Xbox or unknown | A | B | X | Y | LB / RB | LT / RT | View |
| DualShock 4 | × | ○ | □ | △ | L1 / R1 | L2 / R2 | Share |
| DualSense | × | ○ | □ | △ | L1 / R1 | L2 / R2 | Create |
| Nintendo | B | A | Y | X | L / R | ZL / ZR | − |

These are positional defaults. The menu follows your confirmation choice and button assignments.
The last active controller sets the prompts, including those on the side guide and on-screen keyboard.
SpatialHub uses the device exposed by Linux. Steam Input or a wireless adapter may present an Xbox device
even when the physical pad has PlayStation buttons. Changing layouts preserves saved profiles.

## Startup at sign-in

Use **Settings → Interface → Startup**. Keep the SpatialHub service enabled at sign-in.
A change applies the next time you sign in. It never switches a running game or restarts Plasma.

| Preference | Result |
| --- | --- |
| Desktop (default) | Keep the desktop visible. |
| Console | Open Console in the existing session if the desktop is free. |
| Remember last mode | Restore Console if you last entered it. Choosing Back to desktop, B or Esc on the dashboard records Desktop. |

A canceled confirmation, an editor, a game or Steam handoff, and a shutdown with Console open
preserve the last selection. Missing or invalid state falls back to Desktop.

In Linux, selecting Console or Remember last mode registers a per-user XDG login entry. Desktop removes
the entry managed by SpatialHub. The entry sends a short-lived request to the service in that Wayland session.
It cannot enable or start a second service. A restart alone or an unlock does not trigger it. If another
application already has focus or the desktop is busy, SpatialHub skips the request. You can always open Console
manually when ready. Set Desktop before moving or removing a portable build.

Windows has a separate **Start with Windows** switch for the local viewer. The global Guide shortcut
is Linux-only. The VM provider stays in the background. See [controller access at Plasma sign-in](PLASMA-LOGIN.md)
for the separate pre-login accessibility check.

## Find your way around

| Tab | What you can do |
| --- | --- |
| Home | Reopen a recent game, go to Steam or select Library to enter Games on the same dashboard. |
| Games | Browse the carousel, switch to a list or open Stores. The current letter and title stay visible as the covers turn. |
| Picture | Open effects, display settings and picture controls available for your hardware and current content. |
| Tools | Manage plugins, open diagnostics or use available KDE actions. |
| Settings | Open Controller, Interface, Background (when available) or Program directly. |

The header identifies the display and shows the time. Refresh rate and FPS appear when readings are available.
Hz refers to the display's refresh rate. FPS refers to the frame rate of the content.

| Action | Controller | Keyboard |
| --- | --- | --- |
| Move the selection | D-pad or left stick | Arrow keys |
| Open or confirm | A | Enter or Space |
| Cancel or return to the desktop | B | Esc or Backspace |
| Switch tabs | LB and RB | Shift + Tab and Tab |
| Jump to the previous or next letter in Games | LT and RT | Page Up and Page Down |
| Open the Steam store | X | X |
| Browse stores and filters | Right stick click | F7 |
| Switch between carousel and list | Y | Y |
| Find a game in the list | Left stick click (L3) | Ctrl + F |
| Go to Settings outside the library | Y or Menu | Y |
| Choose a screen for the Hub | View | F6 |

Follow the button prompts if your controller uses different labels. Click the tabs, letter index,
covers, shortcuts or footer with a mouse. The desktop dashboard also accepts pointer input inside
its frame. The radial launcher, game and video overlays keep their existing input policies. Scroll
the wheel to browse. Click a neighbouring jacket to select it, then the focused one to request
launch confirmation. A single step turns every cover in the row, from the centre outwards. The
dashboard expands to full screen in Console. The exit tile takes the position of the Console tile.

On the desktop Games page, a direction on the controller opens Console, as Confirm or Menu do on any page.
After you have used the controller there, move the mouse to return to the desktop library. It reopens on the
same display with the same game selected.
Console opened with its button keeps the pointer for its own controls until a controller is used.

In list view use **Search** to jump to a title in the active store filter. Enter a title or part of
one on the local keyboard. Menu accepts the selection and Y cancels it. Search never starts a game.
Desktop Settings keeps a separate page for each category and the side icon strip switches pages.

**Direct settings.** Settings opens a category in one step. The controller shows only the selected
editor and its own controls. Back returns to that category. The next Back returns to your previous
selection if you used the shortcut. While on Settings, Y and Menu leave the selection in place.
In Games, Y changes the view and Menu opens Settings. L3 toggles the pointer in detailed editors.
View folds the guide there. Find Camera in Picture and Integrations in Stores.

**Now Playing.** When you open Games during a game, the launch card returns with the current title.
Confirm to return to play. The grey covers are decorative. A missing title or cover never makes
another game selectable. During video playback the dashboard keeps its video controls.

**Browse games.** Move left or right through individual games and up or down through initials.
List view swaps those directions. Scroll through up to six visible rows. Each row pairs a
small cover and the title. The large cover on the left follows the selection. Only letters with visible, installed games appear. Numbers and
other scripts share the final # group. Switching views keeps the selected game. The featured title
on Home stays in recent order. The controller reads existing Home shortcuts and leaves them unchanged.

**Move Hub.** From a dashboard, press View (Share, Create or minus) or click Move Hub in the header.
Choose a connected display with the arrows or triggers. Confirm to move or use Back to cancel. Outside
the library, either trigger can also open the selector when several displays are connected. The choice
lasts for this visit. Display arrangement, game output and rendering settings stay unchanged.
During game or video playback, the compact controls stay on the current display.

**Exclude from 3D** shows the application ID captured when the launcher opened. It saves a 2D rule
for that application across windows. **Include in 3D** removes that rule. If there is no eligible application,
the action stays hidden. Changing focus while the menu is open cannot change the target.

## Steam and other stores

**Steam Big Picture** opens Steam's controller interface. **Steam Store** opens the catalogue.
**Steam Friends** opens your friends list. The desktop Store button goes directly to Steam.
From the controller, SpatialHub opens Big Picture when needed and waits for its window before asking for
the catalogue. If window tracking is unavailable, SpatialHub sends the ordinary store link once.

On Linux, SpatialHub releases input and closes the panel before requesting the store. Native Steam,
Flatpak and the desktop protocol handler are supported. Complete sign-in and checkout in Steam.
When KWin identifies Big Picture, SpatialHub can restore your selection after you exit it. If you switch
tasks, minimize the game or leave a checkout dialog open, SpatialHub leaves focus with that window.
If the client cannot be identified in time, reopen Console manually.

On the regular desktop choose **Games → Not installed** to see available account entries.
When the local Steam v42 catalogue is readable, this includes named games in the current
account's play history without an installed entry. History can include shared games or expired
trials and can omit purchases you have never played. Select a title and choose **Install in Steam**
to send the request to the client. Use **Steam Library** to browse everything in Steam.

On Linux, open **Games → Stores**. A store with a game count filters the current collection.
Choose **All games** to remove the filter. **Accounts and downloads** opens the controller-enabled
account editor. A supported account with no visible installations can also open its editor directly.
**Steam Store** explicitly hands off to Steam. Opening the Stores grid never initiates sign-in. **Heroic, Lutris and Faugus** contribute recognized installed
games and keep their own launch methods. For **Epic Games, GOG and Amazon Games**, the stores page keeps the
browser sign-in and panel confirmation flows through Legendary, gogdl and Nile respectively. Each integration
depends on the installed tools and support for the title. Quick access shows installed games that are not
hidden. A store's library can include other titles you own.

## Picture settings and two GPUs

**Weft is included** and generates intermediate frames for compatible games. You can save per-game settings
and combine available effects with your chosen presentation mode. The neural rendering plugin is optional.
SpatialHub detects Neural Forge only when it is already installed separately.

If one GPU renders the game and another drives the display, check **Picture → Offload** in Console
or **Settings → Offload** on the desktop. Opening Console
preserves those settings. The actual transfer of frames and depth depends on the game, GPUs and capture
path. Some games do not expose native depth.

## Windows

The native Windows viewer and VirtualHub provider remain in testing. This 4.0 release is for Linux.

## Guesthouse games

Open [Windows Support](WINDOWS-SUPPORT.md) to set up App Windows. Start a published shortcut from **Games**. Console follows the selected guest window and returns when it closes. Keep the store open while signing in or completing a purchase. Automatic controller handoff also requires the optional device bridge.

## Troubleshooting

- **Console is missing.** Return to the desktop, check `spatialhub service status` and run
  `spatialhub environment` to see which desktop integrations are available.
- **A game is missing.** Open Games → Stores → Accounts and downloads, check that it is installed and visible, and check the store sign-in.
- **Steam does not open.** Launch the client directly and check that you are signed in and the system
  recognizes Steam links.

[Linux guide](GUIDE.md) · [Settings and integrations](REFERENCE.md) · [Features](FEATURES.md)

[Interface guidelines](RUNTIME-UI.md#desktop-and-console) · [Validation checklist](RUNTIME-UI.md#desktop-and-console-checks)


## Share the Hub on Plasma

Full 3D keeps the controller and desktop panels out of screen captures to avoid rendering a
delayed copy underneath them. To record or share the interface, close the panel and the wheel
on an idle desktop. Run `spatialhub ctl present-ui` from a terminal using the same build as the
service. Wait for Ready, reopen the Hub and start your own recorder. The command leaves recording
and sharing to you. It temporarily pauses the Full 3D desktop without editing preferences.

Stop sharing, close the panel and press Enter in the terminal. The service resumes its normal
desktop policy. If the command exits unexpectedly its lock is released. A game or video that
starts during presentation still uses the usual viewer and capture protections.


For opt-in automatic presentation, run `spatialhub ctl present-ui --spectacle` in a terminal.
Start a screen recording with native Spectacle on an idle desktop, wait for Ready, and reopen the
Hub. The command watches the active system tray item belonging to the installed Spectacle executable.
It releases presentation when the item disappears after recording or export, when a game or video
takes over, or when the command exits. Press Enter to stop watching. If the indicator is unavailable
or another recorder is used, use the manual command above.
