# SpatialHub features

Every feature in some depth: how it works, what it does and what was measured. Back to the [README](../README.md) · [Full reference](REFERENCE.md).

## How it works

<p align="center"><img src="img/readme/how.svg" width="960" alt="Game or video, depth, two views, woven for the lens, your eyes"></p>

Put a game or a video in fullscreen and the rest happens by itself. When you leave, everything turns off again.

## The depth comes from the game itself

<p align="center"><img src="img/readme/depth.svg" width="960" alt="Time per depth map: the game's own depth 6 to 8 ms, a neural network 11 to 13 ms, the picture alone 8.5 to 14 ms"></p>

Most 2D-to-3D converters guess the depth from the picture. This one reads the depth the game already draws: the real
geometry, steady, with no AI model to load. Nothing in it is tied to DLSS or to one GPU brand. When a game doesn't
give it, and for videos, the network takes over by itself.

<p align="center"><img src="img/readme/game-and-depth.png" width="960" alt="A game frame and the depth read from it"></p>
<p align="center"><sub>Cyberpunk 2077 and the depth read from it. Bright is near: the car's cabin; the street is far.</sub></p>

<p align="center"><img src="img/readme/dlss-and-use.png" width="960" alt="The depth DLSS receives and the one read without DLSS, side by side"></p>
<p align="center"><sub>Raji: the depth the game hands to DLSS (left) and the one read without DLSS (right). They differ by 0.02 %.</sub></p>

The game's depth leaves the game before its picture does, so the viewer pairs each picture with its own map, up to two
frames back. [How it is read and what was measured](PROFUNDIDAD-FSR.md)

## OEM mode: like Samsung's, in games

<p align="center"><img src="img/readme/oem.svg" width="960" alt="OEM mode: Samsung's rule over the game's own depth, almost all of it behind the screen; it follows what is on screen; it works in a similar way to Samsung's, in games only"></p>

It works in a similar way to Samsung's own 3D, but only in games: it needs the depth a game draws. Videos go on with the
network.

## Smooth edges in motion

<p align="center"><img src="img/readme/edges-motion.png" width="960" alt="A moving post as one eye sees it: before, its edges in teeth; now, smooth"></p>
<p align="center"><sub>A moving post as one eye sees it (a test scene, enlarged twice). The depth now follows the game's pace and takes the colours of the
image on screen: next to the edge, 3 % of the points are wrong instead of 27 %.</sub></p>

At a sharp silhouette, the gap that opens beside it is filled with the background next to it, not with the object's own
colour stretched across.

## Both eyes clean

<p align="center"><img src="img/readme/hdr.svg" width="960" alt="With the monitor in HDR the desktop mixes the colours after the weave and one eye's light lights the other's subpixels: the eye in black sees dark red. Now each eye's colours are converted before the weave and it sees black"></p>

With the monitor in HDR, the desktop mixes the colours after the two eyes share each point. A switch (Settings → *HDR without mixing
the eyes*) converts each eye's colours beforehand, so the black of one eye stays black. It only comes out on the monitors it is for; on another
glasses-free one, a quick test by eye tells.

<p align="center"><img src="img/readme/corners.svg" width="960" alt="The weave follows your eyes from the four corners of the screen: before, two of them were wrong and the lower part looked double; now the four are right. By the lens's model the light that reaches the wrong eye goes from 85 % to 0.7 %"></p>

The double image at the bottom of the screen had a cause too: two of the four corners the weave follows your eyes from.

## Videos and frame generation

<p align="center"><img src="img/readme/videos.svg" width="960" alt="Videos get FSR 1 upscaling, frame generation up to x4, ShaderBeam and ReShade effects"></p>

Any fullscreen video, in the browser or a player: nothing to set up, and each piece has its own switch. YouTube has its
own profile for depth, upscaling and frame generation. From the pill you switch between conversion and side-by-side 3D,
open Effects with a live preview or change the frame generation while it plays.

The frame generation menu asks first **where the frames are made**:

- **In the viewer · Weft.** It turns on and off live, however the game was opened, and also works on videos without
  MAKO installed. Pick the multiplier, the output pace and the presentation: FIFO, Mailbox or *Just in time*, which
  waits for the last safe moment before each refresh to take the newest frame and head position. ShaderBeam still puts
  each frame on its refresh.
- **In the game · MAKO FG or LSFG.** SpatialHub writes the game's launch line so the right pieces go in, and tells you
  when a choice only applies the next time you open the game.

Hover over any option and a card explains what it does and when it helps. The FPS counter shows real, generated and
on-screen frames, for Weft as for MAKO.

### Effects, in the viewer or in the game

On a standard display, **ShaderHub** hands depth maps to the shaders that need them, and **CRT Beam** follows the
refresh rate of fixed-refresh displays. *Where they run* is remembered per game:

- **In the viewer (recommended):** on every captured frame, with depth from the network or DLSS, after frame generation.
- **Injected into the game:** vkDaedalus (or vkBasalt) applies the same list with the same values inside the game, so
  they are seen when you share only the game window. They go without depth, and ShaderBeam stays in the viewer.

Effects that read depth (MXAO, depth of field) now get the refined depth of the frame they draw, not the one before.

### Neural rendering

The **Neural rendering** section in Effects drives Neural Forge from the hub, for all games or for one: the model, where
it acts (Auto, before DLSS, after DLSS or the finished frame), the full or small network, strength, style, resolution,
masks, sharpness and clarity. **Compare** shows the difference side by side or as a curtain, and in 3D both eyes see
the same halves. *Now* says what the running game is really doing. The model is the one you extracted from your own
`nvngx_dlssnr.dll`; SpatialHub neither ships nor downloads it.

**SpatialHub's own neural rendering** is the [SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural)
plugin: choose it in the first-run picker or in **Settings › Plugins**, or install it per user, without root:

```sh
curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh | SPATIALHUB_PLUGIN_HOST_QUERY=1 sh
```

It runs the network before DLSS inside the game (*In the game · SpatialHub* under *Where it runs*) and on the finished
frame in the viewer, for the desktop, videos and any game, and switches live with Neural Forge while the game runs.
With it, Effects › Neural rendering gains:

- **Detail where you look**: full detail around your head's aim, the movement or the centre, lighter towards the
  sides. In Raji at 4K on an RTX 4090 the network drops from 30.6 ms to 15.5 ms with *Intense*, and the game from 24
  to 37 fps. **Faces with detail** gives up to three faces full detail wherever they are.
- **Passes of the model** (1 to 3), each on its own line with *Edit*: resolution, look, strength and, with the area on,
  whether it covers the area or the whole picture. Later passes fade out to the screen's edge, so the area never shows
  as a box.
- **Compare with**: the original, another installed model or one of your looks on the other side of the line, and
  *Swap sides*. Each model runs only on its own side.
- **Models**: your own `nvngx_dlssnr.dll` left in Downloads is extracted by the plugin itself; the Neural Re-Detailer
  downloads from its author's page and needs no official extraction.

## Two graphics cards

With two dedicated cards, **Settings → Offload** gives each one its job (everything starts off):

- **Rendering card:** your games draw on the other card and the whole viewer (weave, ShaderBeam, Weft) stays on the
  monitor's card. Each game frame crosses once and nothing comes back. It goes in each game's launch line, and a game
  that fails on the other card can stay on the monitor's from its own settings.
- **Weft's analysis on the other card:** the motion analysis, three quarters of Weft's cost, runs there; no frame
  crosses, only the brightness goes and the motion comes back. Measured without a window on an RTX 4090 and an RTX
  5080: the generated frames are identical to those made on one card.
- **ShaderBeam: the viewer on the other card:** each finished image crosses once to the monitor's card. That adds the
  crossing time to every image, so for ShaderBeam the rendering card is usually the better choice.

Each row shows the card, its PCIe link and what the crossing costs, and warns when the link is x4 or narrower.

In **Integrations → Graphics card**, *Neural Forge runs on* offers **Automatic** (the default: it tries both cards and
keeps the faster), the game's card, the second card with a round trip, or the second card showing the frame itself.
What your Neural Forge can't do comes out greyed, with the reason.

If KWin composes on one card and the 3D monitor hangs from the other, the viewer can't import the desktop's frames and
the capture falls back to memory. Settings warns you and, on KDE, gives the exact `KWIN_DRM_DEVICES` line for your
computer with a button to copy it; or turn on the 3D monitor before logging in.

## Full 3D on the desktop

<p align="center"><img src="img/readme/new.svg" width="960" alt="Since 2.0: Full 3D mode, every store in one list, controller mode, and ultrawide"></p>

Windows can sit in front of the glass, on it or behind it, and as you move your head the layers travel at different
speeds. With **Gaze and head tilt**, the active window tilts with your posture. The resting posture follows how you
sit, so the tilt levels itself after you settle, and a look at another screen leaves it in place. **Recenter head
position** takes a new reading from the hub at once. The Plasma panel keeps its plane.

### The depth debug view

<p align="center"><img src="img/readme/depth-debug.png" width="960" alt="The depth debug view over a desktop with three windows: the picture on the left, the depth map on the right with the picture showing through, a window in front of the screen in orange and one on the screen plane in cyan; the panel in a column on the left with the Divider and Show image sliders"></p>
<p align="center"><sub>The debug view on a desktop: orange is in front of the screen, cyan on its plane, white is near. (Interface in Spanish.)</sub></p>

Turn it on from the hub, from the controller's wheel or with Ctrl+Shift+9, on the desktop, in Full 3D, in videos and
in games. The hub stays open in a column on the left: *Divider* moves the line and *Show image* sets how much of the
picture shows through the map. Drag the line with the mouse, with the left stick and A, or with LT and RT; B closes it.

## The hub, to your measure

<p align="center"><img src="img/readme/panel.svg" width="960" alt="The panel at three widths: narrow, with icons that open; normal, each tab with its name; wide, with its settings in two columns. The options at the bottom are dragged"></p>

It starts as wide as your monitor asks for. Drag its edges and that monitor remembers it. The tray icon and
Ctrl+Shift+Space open it on the display you are using.

<p align="center"><img src="img/readme/rest.svg" width="960" alt="Left alone, the panel gives way to your games' covers; inside a game, to the one you are playing"></p>

Leave it alone and your games take over; inside one, the one you are playing. Games open on the display you picked for
play.

<p align="center"><img src="img/readme/wide.svg" width="960" alt="On an ultrawide monitor, 21:9 or 32:9, your games are always in sight in one half of the hub and the other tabs go in the other half; left alone, 9 covers at 16:9, 11 at 21:9 and 15 at 32:9; resolutions in your screen's shape, and the preview stays whole"></p>

An ultrawide monitor? Your games stay in sight in one half and everything else goes in the other, without changing tabs.

<p align="center"><img src="img/readme/ultrawide-2.6.webp" width="960" alt="A 21:9 SpatialHub preview with game covers on the left and the selected display settings on the right"></p>

### Move the on-screen controls

Open **Settings → Interface → On-screen elements → Edit**. Drag the control bar, FPS counter,
frame generation menu, GPU menu, notifications, control hints or diagnostics. Select an item
by name to reach it even when another item covers it. The nine dots align it with a corner,
the middle of an edge or the centre. The angle buttons rotate it by 15° or set it to 0° or 90°.

**Save** applies the arrangement across games, videos and the desktop. The preview uses sample
widgets. Each keeps its own visibility setting. When the controls are hidden, approach the
marked edge to bring them back. **Reset item** restores the selected element's default behaviour.
Use **Cancel** to discard the draft, including resets.

When you start a game or video, the edge lights show where to bring back the bar and any
available menus. At a corner, rotate the control to switch between adjacent edges. Controls
on the same edge have separate lit areas.

## Screen savers in 3D, and wallpapers that move

<p align="center"><img src="img/readme/screensavers-windows.png" width="960" alt="The dancing skeletons over a desktop with two windows: one dances on top of a window, the rows dance below at different depths, a big one peeks in from the edge, notes float along the top and an owl blinks on its tree against the moon"></p>

Each monitor has its own screen saver, picked in *Wallpapers*. On the Odyssey 3D every plane sits at its own depth.

- **Solids that fly at you:** flying toasters, and gears, superquadrics, polyhedra, spiky balls and knots. They are
  our own shapes, made by maths, after the best 3D ones of XScreenSaver.

  <p align="center"><img src="img/readme/toasters-windows.png" width="900" alt="Chrome toasters with wings and slices of toast fly at you over a desktop, and a window has stepped aside to let them pass"></p>

- **Your desktop stays behind:** what flies comes at you and your windows step out of its way. With *Who dodges* you can
  have them stay put instead, and the solids go around them.
- **Pipes** grow in five planes and go around your windows.
- **The dancing skeletons, redone after the 1929 film:**
  - two play a xylophone on a friend's backbone;
  - the rows dance nine different steps;
  - big ones peek in only from the screen's edges or from behind a real window, never bigger than it, and one climbs
    onto a window to dance;
  - notes float through every plane, and an owl blinks on its tree against the moon.

  <p align="center"><img src="img/readme/screensavers.png" width="900" alt="Over a desktop: two play the xylophone on a friend's backbone, the others dance in rows, a big one peeks in from below and the owl sits on its tree"></p>

- **Kittens and penguins walk on your windows**, and some peek over their edges:

  <p align="center"><img src="img/readme/kittens-windows.png" width="900" alt="Kittens walking along the tops of two windows, and a grey one peeking over an edge"></p>

- Also: bubbles, snow, stars, lights, and more. [Scenes and credits](SCREENSAVERS-3D.md)

Or a video, any video you have:
- **As your wallpaper**, looped or not, on any monitor. It is a Plasma wallpaper, so your icons, widgets and panels stay on
  top. In Full 3D it gets relief that follows the video and moves with your head.
- **As your screen saver**, alone or **behind a scene**: with a video wallpaper, *Your wallpaper (the video)* plays that
  same video behind the figures, keeping its relief in Full 3D without ever reaching them.
- **On the lock screen**: one choice for every monitor, a video or one of the built-in scenes. Plasma draws it, so there
  it stays flat.

*Wallpapers* has three tabs, Wallpaper, Screen saver and Lock, switched with LB and RB on the controller, with the
monitors as buttons below. Each tab has one list of your videos with thumbnails; choosing one applies it, and the one
under the pointer plays muted in a big preview beside the panel. *What is shown* always offers *The screen's*, *In
relief* and *A video* in the same places; where relief can't be, it stays greyed and says why. Lock and screen-off times
are the same values as KDE's.

A side-by-side 3D video becomes a 3D wallpaper in Full 3D mode, and the system's wallpaper can get depth too. A
fullscreen video pauses the wallpaper on its display; a visible game pauses them all.

## The controller, on the whole desktop

<p align="center"><img src="img/readme/gamepad-2.6.png" width="960" alt="The game wheel highlighting the Steam overlay beside the Gamepad tab with live inputs, rumble and remapping for desktop, video and games"></p>

When no game holds it, your controller is the desktop's mouse: the left stick moves the pointer, A clicks (hold it to
drag), the D-pad selects and the right stick scrolls; LB and RB set the volume. Pick a text box and a keyboard like a
phone's slides in.

The central button opens the **wheel** on the desktop, in videos and in games: aim with the left stick and each button
glows as you get near it; the right stick moves the wheel around, and each monitor remembers where. From it you reach the
hub, Effects, the debug view, the desktop and, in a Steam game, the Steam overlay.

- **Desktop:** the wheel moves and resizes windows; Start toggles a window between maximized and its size.
- **Video:** in YouTube the triggers skip back and forward.
- **Game:** one View press stays in the game; two open the side guide and hand the controller to the hub.
- **Windows in a Guesthouse VM:** with [vm-device-bridge](https://github.com/the-cave-dweller/vm-device-bridge), a separate
  program, your controllers also play in the VM's games while its window is in front, and stay on Linux. The wheel then
  has Windows' Xbox button, and the Gamepad tab the *Controllers in Windows* row.

The **Gamepad** tab tests buttons, axes and rumble and saves your controls per mode. With *Interface animations* off in
Settings, everything changes at once.

## Head tracking, lighter

Following your head used to keep ten CPU cores busy; now it takes about half of one. The face finder runs in two threads
instead of one per core, each camera view is shrunk while it is still grey, and the finder only looks where its answer
is used. It follows you just as closely, and with Full 3D mode on the whole runtime goes from about ten cores to about two.

Games no longer wait for the camera either: they enter 3D in one or two seconds with the default position, and head
tracking joins as soon as the camera answers.

## Two faces, one program

<p align="center"><img src="img/readme/faces.svg" width="960" alt="SpatialHub on the Odyssey 3D, ShaderHub on any other display"></p>

The panel knows which display it is on: blue with the 3D controls on the Odyssey, red without them anywhere else.

<p align="center"><img src="img/readme/panel-spatialhub.png" width="960" alt="The panel on the 3D monitor"></p>
<p align="center"><img src="img/readme/panel-shaderhub.png" width="960" alt="The panel on a normal display"></p>

Over a game, a small pill gives you the switches without taking the game's focus:

<p align="center">
  <img src="img/readme/pill-spatialhub.png" width="470" alt="The pill on the 3D monitor, over a game, with the OEM mode's purple pill off">
  <img src="img/readme/pill-oem.png" width="470" alt="The same pill with the OEM mode on, in purple">
  <img src="img/readme/pill-shaderhub.png" width="470" alt="The pill on a normal display, with performance mode on">
</p>

Also: a panel in 7 languages, settings per game, Steam launch options written for you, and updates from this repository.

## Plugins

<img align="right" src="img/readme/first-run-picker.png" width="400" alt="The first-run plugin picker: the essentials (depth network, Neural Re-Detailer, official DLSS model) and the plugins by group, each with its size and state">

The first time you open the hub on the desktop, a window asks what to install. **The essentials** come first, with
their size and state: the depth network for 3D (50 MB, ticked), the **Neural Re-Detailer** (from its author's page,
after you accept their notice) and the official DLSS model, which you provide yourself from your own
`nvngx_dlssnr.dll`. Below them, the plugins by group: neural rendering, shader effects, upscaling, frame generation,
and desktop and tools.

- **Ours** say *Built in* or have a **Download** box.
- **gamescope** (upscaling, HDR and the Steam overlay) is found with its version; if it is missing, **Install** runs
  your distribution's package manager, which asks for your password, and the exact command is there to copy.
- **Weft**, SpatialHub's own frame generation, is listed as *Built in*: you already have it.
- **Other authors'** tools that cannot be downloaded reliably (Neural Forge, lsfg-vk, vkBasalt) are only **detected**,
  with a link to their developer's page.
- It works with the controller, downloads everything at once with a progress bar, and **Not now** skips it.
  Everything stays in **Settings › Plugins**, where any plugin can be switched off or removed.
- **Updates** (3.0.2, 3.0.8): once a day and when the panel opens, SpatialHub looks for new plugin versions. **Apply
  automatically** (the default) installs one right away and keeps the previous one for **Go back**; **Ask** offers it with
  **Update**; **Don't check** never looks. If the Full 3D viewer is using the plugin, SpatialHub closes it, installs the
  update and opens it again at once, showing **Updating…**; if a game is using it, it is installed when the game closes.
  Tools from a distribution package (gamescope, MAKO's `mako-render`) get **Update** too: it runs the package manager
  through pkexec, which asks for your password. Packages from the AUR show the helper's command (`yay -S mako-render`)
  instead, and a version your distribution does not ship yet is only mentioned.

```bash
spatialhub plugin list                 # every plugin and its state
spatialhub plugin enable neural        # or disable, remove
spatialhub plugin essentials           # the depth network and the models
spatialhub plugin updates              # look for new versions and list them
spatialhub plugin update neural        # or --all; `plugin rollback neural` goes back
```

**Our plugins live in their own repositories:**

| | |
| --- | --- |
| [**spatialhub-neural**](https://github.com/the-cave-dweller/spatialhub-neural) | Neural rendering inside the game and in the viewer, with foveation, faces, model comparison and our own DLSS model extractor. |
| [**spatialhub-plugins**](https://github.com/the-cave-dweller/spatialhub-plugins) | The plugin interface (`include/spatialhub/plugin.h`), an example plugin, and the **Backgrounds** plugin with the screen saver scenes. |

<br clear="right">

## Upgrading from 2.6.x

- Your settings, effects, ReShade folders, downloaded scenes and launch options stay as they are. The hidden
  `odysseyvk` link is still in 3.0, so old Steam, Heroic, Lutris and Faugus lines keep starting games, and the service
  rewrites them to `spatialhub game`.
- The 2.6.29 updater installs only the main package, so the Qt workshop goes missing. If you used it, Settings opens
  with «The workshop is now a separate package» and an **Install** button (your package manager asks for the
  password), or run `spatialhub plugin install-workshop`. From 3.0 on, the updater brings it along when you have it.
- The plugin picker opens once on the first start; **Not now** closes it for good.
- An installed SpatialHub Neural 0.2.0 keeps working in games; update it to 0.5.2 for the viewer pass, faces,
  comparing models and the DLL from Downloads.
