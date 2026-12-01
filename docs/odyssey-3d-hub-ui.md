<!-- Local copy of the analysis of the official interface (from r/Odyssey3D posts and Samsung's documentation) -->
# Samsung Odyssey 3D Hub / Odyssey 3D G90XF monitor — analysis of the interface and technical data

Sources looked at: the web (searches through lite.duckduckgo.com), Samsung's official documentation (PDF manuals of the Download Center, IE support, Community EU), reviews (iXBT, Stuff, HardwareZone, Tom's Guide, PCMag, cybereality, 3dnews), Reddit r/Odyssey3D (PullPush API) and **real screenshots inspected pixel by pixel** (iXBT, cybereality, Stuff.tv). What does not appear in the sources is explicitly marked as *not documented*.

---

## 1) Where the interface appears during a film or a game

There are **three different layers** of interface, and they must not be confused with the monitor's OSD:

### A) The “Odyssey 3D Hub” app (fullscreen launcher)
A fullscreen window with an animated background. Real screenshot of its home (“RealityHub_Home”, cybereality.com):
- Top bar: a **“Search”** field with a magnifier (left); on the right a **“Game Scan”** pill button, a **gear** icon (settings), a **“?”** circle and **“X”** (close).
- A translucent central panel with rounded corners, with two sections: **“Registered”** (with an “i” icon) and **“Supported”** (with an “i” icon), each with a row of tiles with game covers.
- The panel's top right corner: **two view icons** (grid / list).
- Some tiles carry a **golden badge** (PCMag calls it *“gold ribbon”*) in the top right corner (e.g. The First Berserker: Khazan): they are the games co-developed with Samsung. PCMag: *“The Reality Hub displays compatible games in either a list or a grid for easy access”* and the scan works whatever the shop (*“whether you purchased it on Steam, the Epic Games Store, or somewhere else”*).
- The selected tile is highlighted with a **thick white/light border**. **The arrow cursor is visible** in the screenshot.
- The **“Register game”** dialog (real screenshot, blurred purple background, panel with a bright purple border): fields **“Game Installation Path”** + “?”, text *“Select the game file and add the setup path.”*, button **“Change”**; section **“About Game”** with **Platform: Steam**, **Developer**, **Publisher**, **Genre**, **App Rating**; buttons **“Unregister”**, **“Save”**, **“Close”**.
- Official manual: “In Odyssey 3D Hub, click a game to open its Steam page… select the installed path of the game from Odyssey 3D Hub”.

### B) Conversion popup — **bottom right corner**
It appears when the application (player, browser, game) **goes fullscreen**. Samsung describes it officially: *“From the bottom right of the screen of the running app, select the desired screen mode (available mode options: 2D mode and side-by-side mode)”*. Two wordings documented, depending on the software's version:
- The variant captured by cybereality (it matches Samsung IE's official how-to): title **“Would you like to convert the current video to 3D? [Select] the type of video playing.”** with two numbered tiles, **“2D Video”** and **“Side by Side Video”** (icons of two heads labelled **L** and **R**), and at the top right **“?”** and **“✕”**.
- The variant captured by iXBT: title **“What type of video are you watching? Select the right option for 3D conversion.”** with the tiles **“Standard Video”** / **“Split Video”**, a **“?”**, a **“✕”** and a checkbox **“Save video type and don't show again”**.

### C) The 3D settings HUD — **TOP right corner** (during the film/game already in 3D)
Real screenshot analysed (iXBT, photo of the screen at 3840×2160). It is a **floating pill, not a side panel or a side menu**. Exact labels read in the image:

| Block | Exact text | Control | Range / value seen |
|---|---|---|---|
| Button 1 | **3D Off** | button with its shortcut printed, **Ctrl+Shift+1** | — |
| Button 2 | **Overlay Off** | button with its shortcut printed, **Ctrl+Shift+2** | — |
| Slider 1 | **3D Depth** | “−” [slider] “+” + shortcuts **Ctrl+Shift+3 / Ctrl+Shift+4** | ends **0 – 100**, current value **50** |
| Slider 2 | **3D Popout** | “−” [slider] “+” + shortcuts **Ctrl+Shift+5 / Ctrl+Shift+6** | ends **−50 – +50**, current value **0** |

Independent confirmation in text: PCMag — *“a small 3D overlay will appear at the **top right corner** of the screen with shortcuts to change the intensity of the **3D Pop-Out** and **3D Depth** features”*; iXBT says that the conversion's settings are in the top right corner; Community EU — *“another 3D settings overlay appears top right … you can turn it off”*.

In that overlay there is **NO** control of **brightness, contrast, “view angle”, screen size/distance or an eye tracking toggle**: they appear in no screenshot nor in the documentation. The distance (55–95 cm) and the angle (±25°) are **physical recommendations**, not software settings. HardwareZone states that the Hub *“offers options to adjust 3D depth, convergence, and toggles for eye-tracking”*: it is the only source that mentions “convergence” and eye tracking switches; **it could not be verified** in screenshots or in official documentation.

Brightness/contrast/screen size are in the **monitor's OSD** (joystick): Stuff.tv's screenshot shows the OSD with the tabs **Game / Picture / PIP / OnScreen Display / System / Support / Exit**, a row of circular widgets (Black Equalizer, Response Time, Adaptive-Sync, EdgeSync, Virtual Aim Point) and, inside Game: **3D PC Selection** (HDMI1), Response Time, Adaptive-Sync, Ultrawide Game View, Black Equalizer, Virtual Aim Point, Edge Lighting, **Screen Size**. It is the OSD's only 3D setting (it matches the manual: *“Menu path: Game → 3D PC Selection → Select Input Source”* and Stuff: only the OSD says which input is the 3D one).

---

## 2) Order, grouping and ranges

Top right overlay, from top to bottom:
1. A row of two actions: **3D Off** · **Overlay Off** (with its shortcut printed below each one).
2. **3D Depth**: label, a row with the “−” button, a sliding bar with its fill and the **numeric value in the centre**, the “+” button; below, a line with the shortcuts **Ctrl+Shift+3 / Ctrl+Shift+4**. Range **0–100**, default value seen **50**.
3. **3D Popout**: same structure, shortcuts **Ctrl+Shift+5 / Ctrl+Shift+6**. Range **−50 to +50**, value seen **0**.

That is: **2 buttons + 2 sliders** (there are no spinners, drop-down menus or checkboxes in the overlay). The values go with their numeric reading in the centre of the slider.

Bottom right popup: title (1–2 lines) → two large tiles side by side (with a 1/2 number and a label below) → “Save video type and don't show again” checkbox (in iXBT's variant) → “?” and “✕” icons.

Typical values used by people (Reddit r/Odyssey3D): **Depth ~30–50**, **Popout ~50**.

---

## 3) Looks: colour, typeface, cursor, hiding the panel

- **Game/video HUD**: a **translucent light grey** pill (frosted effect), rounded corners; labels in grey/white; a **GREEN accent** in the slider's filled bar and in the number of the current value. Official patch note (v1.2.2): *“Overlay UI Visibility Improvement: **Adjusted background transparency and font style**”* — it confirms that the transparency of the background and the typeface of the overlay were retouched; there is also a Samsung support thread about the **“Overlay Off”** option (a bug in v1.2.2).
- **Hub app / popups**: a **PURPLE/violet accent** (gradients in the tiles and in the dialog's border, an animated purple 3D background with dunes and a sphere). Samsung (Stuff) warns that the animated background may distract. The popup's panel is almost **black, translucent**, with white text.
- **The monitor's OSD** (not to be confused): outline and letters in **neon cyan/blue** on translucent black.
- **Typeface**: sans-serif in every element; **the font's name is not published** in any source.
- **Cursor**: visible (the system's arrow) in the screenshots of the Hub and of the game's registration. Whether the cursor stays hidden during the game in 3D: **not documented**.
- **Hiding the panel**: **“Overlay Off” with Ctrl+Shift+2**; turning the 3D off with **Ctrl+Shift+1**. The shortcuts **can be reassigned inside the Hub** (PCMag: *“you can change the shortcuts in Reality Hub”*). A user's testimony: pressing **ESC** turns the 3D off and it does not come back until restarting (a reported fault; no customisable hotkeys in old versions).

---

## 4) How the 3D is turned on from the software and what it shows with a fullscreen app

1. Install **Samsung Odyssey 3D Hub** (Samsung.com/support or the Microsoft Store) and **restart** the PC. In older documents and in several reviews the same software is called **“Samsung Reality Hub”** (the official quick guide distributed by B&H: *“install it by searching for 'Samsung Reality Hub' in the Microsoft Store”*).
2. Connect **USB** (cable included; USB-B→USB-A): it feeds the **stereo camera**; without USB there is no 3D. The app **only starts if the Odyssey 3D monitor is connected** (3dnews). On opening it, **a red light comes on at the top edge** (camera + IR LED). Check in Device Manager that the “stereo camera” is enabled.
3. Windows: **HDR OFF**; resolution **3840×2160**; in the OSD: **DisplayPort Ver. 1.4** and **Input Port Ver. 2.0↑**; and **Game → 3D PC Selection** to say which input is the PC's.
4. **Games**: the Hub scans (“Game Scan”) and the game is registered (“Register game” dialog); the game is launched from the Hub (or with a special key without registering it, according to iXBT). The games **co-developed** with Samsung carry the 3D settings **inside the game's own menu** (Display/Graphics); PCMag confirms it and users add that in those games the overlay does **not** work. Cyberpunk 2077: it needs 4K, goes fullscreen by itself, Chromatic Aberration/Film Grain off, no Frame Generation, and the depth is adjusted with the in-game **“Motion Comfort”** setting.
5. **Video/any app**: with the Hub open, put the app **fullscreen** (F11 in Chrome, Alt+Enter/F11 in players/games). **It does detect the window when it goes fullscreen**: that is what triggers the popup of the bottom right corner, which **asks the kind of video** (“2D Video”/“Side by Side Video” or “Standard Video”/“Split Video”). After choosing, the conversion is applied and the **overlay at the top right** appears. A delay of **5–10 s** is reported on changing to fullscreen, and latency in the 2D→3D conversion (recognised in the manual: *“There may be some latency during conversion from 2D videos to 3D videos”*). The conversion stays on when browsing/changing quality **as long as one does not leave fullscreen** (cybereality). There is an **“Auto Convert”** option since v1.1.7 (it converts without asking).
6. Limits: AI conversion **only on Nvidia** (RTX 3080/4070 or better); SBS with AMD (RX 6900XT+) and Intel too; **no DRM**; **no HDR**; **4K only**; **one viewer only**; **horizontal stereo pair only** (no top-bottom, critical for iXBT).

---

## 5) Public technical data

**Panel/modes**
- 26.9", IPS WLED, **3840×2160**, **165 Hz**, 1 ms GtG, 1000:1, 10 bit, HDR10+, ~163 ppi; **pixel pitch 0.1554 mm (iXBT's calculation)**. Measured brightness 350 cd/m² full white / ~380 cd/m² in a 10% window.
- Input signal in 3D: still **3840×2160@165 Hz**. No source documents a change of resolution or refresh of the signal on turning the 3D on; the loss of definition is **internal** (interlacing of points of view).
- In 3D: **without HDR**; brightness **the same** as in 2D; full refresh, **165 Hz** (r/Odyssey3D's megathread). Resolution **per eye 1920×2160** (megathread; consistent with the 1:1 alternation iXBT observed).

**Optics**
- **Cylindrical micro lenses / lenticular lens** in front of the LCD panel + **eye tracking** + **view mapping** (Samsung, Display Daily, iXBT, Tom's Guide).
- Official diagram reproduced by iXBT: columns of subpixels alternating **L / R** under the lenticular lenses; iXBT observes that the micro lenses **alternate 1:1 like a chessboard**, so the stereoscopic resolution is lower than the native one; at large angles a **fine diagonal grid** can be seen even in 2D (that is, the lenticular layer is permanent and visible, not optically “switchable”). Reddit's claim of a “switchable/polarised lenticular” **is not backed** by the technical sources.
- **Pitch of the lenticular lens (µm or in pixels): NOT PUBLISHED** in any source looked at (neither the EU sheet, nor manuals, nor technical reviews). The only hard datum: pixel pitch 0.1554 mm and 1:1 alternation → our own (not official) inference: each point of view would take ~2 pixels of width, that is ≈**0.31 mm** of period per pair of views. To be treated as an estimate, not as a specification.

**Eye tracking**
- **Stereo camera** in the top bezel + **IR lighting** + **red indicator**; it centres on the viewer (a single user). The manual warns of a **momentary flicker of the screen** during face recognition and not to expose the camera to direct light nor cover one's face.

**The software's official requirements** (manual / quick guide)
- Install: Windows 10 64-bit 22H2+ or Windows 11; 4 GB free (installed ~2.9 GB); 2 GB RAM.
- 3D conversion (AI): i7 / Ryzen7 1700X+, **RTX 3080** (30 series) or **RTX 4070** (40 series); DDR5-5600 32 GB ×2; PCIe 5.0. AMD/Intel: **not supported** for AI conversion.
- Side-by-Side: Nvidia RTX 3080/4070+ **or** AMD RX 6900XT / RTX 7900; **Intel supported too**; same RAM/PCIe requirements. Mac and Intel laptop graphics: not supported.
- Games: “depends on the game” (complexity), with an official list in PDF (“List of 3D-Supported Games”, L35, January 2026: Khazan, Lies of P, Stray, Palworld, Silent Hill 2, Black Myth: Wukong, Hogwarts Legacy, GTA Definitive Edition, Stalker 2, etc.).

**Relevant versions/bugs documented**
- v1.1.7: **Auto Convert** for video. v1.2.2: **Overlay UI Visibility** (background transparency and font style). Notes of “Fix 3D Shortcut”, “Fix Game Launch”, “SR Hub Service Crash”. PCMag: **shortcuts that can be reassigned** in the Hub.

---

## URLs used (main ones)
- Samsung IE (official 3D how-to): https://www.samsung.com/ie/support/displays/how-to-use-3d-on-the-odyssey-3d-gaming-monitor/
- Official user manual (Download Center, S27FG900XW): https://org.downloadcenter.samsung.com/downloadfile/ContentsFile.aspx?CDSite=UNI_IN&OriginYN=N&ModelType=N&ModelName=S27FG900XW&CttFileID=10646167&CDCttType=UM&VPath=UM%2F202507%2F20250711130417435%2FBN81-28065G-01_WUG_G60SD_G61SD_G60SF_G81SF_G90XF_ASIA_MENA_AFRICA_ENG_250605.0.pdf
- EU manual, revision 2026-08 (same family): https://org.downloadcenter.samsung.com/downloadfile/ContentsFile.aspx?CDSite=UNI_DE&OriginYN=N&ModelType=N&ModelName=S27FG900XU&CttFileID=11613829&CDCttType=UM&VPath=UM%2F202608%2F20260805114526001%2FBN81-28255A-02_WUG_Gaming-Series-Y25_EU_ENG_260728.0.pdf
- Official quick guide with the name “Reality Hub”: https://www.bhphotovideo.com/lit_files/1221746.pdf
- Official list of 3D games (PDF): https://org.downloadcenter.samsung.com/downloadfile/ContentsFile.aspx?CDSite=UNI_DE&OriginYN=N&ModelType=N&ModelName=S27FG900XU&CttFileID=10533934&CDCttType=SW&VPath=SW%2F202601%2F20260116092236220%2F03_G90XF_3D_Game_List_WW_L35_260115.0.pdf
- EU sheet (datasheet): https://cdn.e-misija.si/pdf/S27FG900XU.pdf
- Samsung support (Overlay Off): https://www.samsung.com/us/support/troubleshoot/TSG10010571/
- Samsung Community EU (top right overlay, delay): https://eu.community.samsung.com/t5/computers-it/samsung-odyssey-3d-g90xf/td-p/12751531
- iXBT (technical review; screenshots of the HUD and of the popup, optics, measurements): https://www.ixbt.com/3dv/samsung-odyssey-3d-g90xf-review.html (lenticular diagram: https://www.ixbt.com/img/r30/00/02/86/67/3dtech01.png)
- PCMag (overlay at the top right, reassignable shortcuts, Reality Hub): https://www.pcmag.com/reviews/samsung-odyssey-3d-g90xf
- Stuff.tv (only 3D PC Selection in the OSD, popup with 2 options): https://www.stuff.tv/review/samsung-odyssey-3d-g90xf-review/ (OSD screenshot: https://www.stuff.tv/wp-content/uploads/sites/2/2025/03/Samsung-Odyssey-3D-review-OSD.jpg)
- HardwareZone (dual IR camera, “depth, convergence, eye-tracking”): https://www.hardwarezone.com.sg/pc/accessories/samsung-odyssey-3d-g90xf-review-no-3d-glasses-required-what-cost
- Tom's Guide (Eye Tracking + View Mapping): https://www.tomsguide.com/computing/monitors/samsung-odyssey-3d-g90xf-review
- cybereality (the Hub's home, “2D Video / Side by Side Video” popup, use with fullscreen/F11): https://cybereality.com/odyssey-3d-review-samsung-pulled-it-off-what-3d-always-should-have-been/ (img: https://cybereality.com/wp-content/uploads/2025/05/RealityHub_Home-1024x576.png , https://cybereality.com/wp-content/uploads/2025/05/Enable3D_Btn-1024x576.png)
- 3dnews.ru (the app only starts with the monitor connected, two cameras): https://3dnews.ru/1129794
- Display Daily (lenticular + eye tracking + view mapping): https://displaydaily.com/samsung-joins-the-glasses-free-3d-monitor-game/
- Cyberpunk 2077 Odyssey 3D support (Motion Comfort): https://support.cdprojektred.com/en/cyberpunk/pc/gameplay/issue/3018/samsung-odyssey-3d-support-how-to
- Reddit r/Odyssey3D (megathread: 1920×2160/eye, 165 Hz, no HDR; popup in fullscreen; Ctrl+Shift+2 shortcuts; patch notes): https://www.reddit.com/r/Odyssey3D/comments/1klthtn/samsung_odyssey_3d_g90xf_megathread/ , https://www.reddit.com/r/Odyssey3D/comments/1vir0yn/ , https://www.reddit.com/r/Odyssey3D/comments/1rh1v00/ , https://www.reddit.com/r/Odyssey3D/comments/1txznr3/ , https://www.reddit.com/r/Odyssey3D/comments/1nd45al/ , https://www.reddit.com/r/Odyssey3D/comments/1pn8o6x/
- Microsoft Store (Odyssey 3D Hub): https://apps.microsoft.com/detail/xp8lx6slrzb813 (JS page; no useful text to extract)
- PCMag/Wired/RTINGS: https://www.pcmag.com/reviews/samsung-odyssey-3d-g90xf (403 through fetch, read with curl), https://www.wired.com/review/samsung-odyssey-3d-27-inch-g90xf/ (truncated content), https://www.rtings.com/monitor/reviews/samsung/odyssey-3d-g90xf-s27fg900x (blocked)
- notebookcheck.net: no review of its own of the G90XF found (URLs tried → 404)
