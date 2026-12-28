#pragma once
/* weft.h — Weft (prototype): our own frame interpolator, as Vulkan compute shaders inside the viewer.

   Why: the frame generation there is comes from others (MAKO's layer inside the game, with its model or Lossless Scaling's,
   and mako-fg-host for the videos), all Linux only and, for the games, injected. This one works on CAPTURED frames (no motion
   vectors and no depth from the game), needs nothing but Vulkan 1.1 compute and carries no network weights, so the same
   code can run on the Windows port.

   How (shaders/weft_*.comp):
     once per real frame
       1. weft_luma     the newest frame to luminance at the analysis size (about 540 rows whatever the frame's size)
       2. weft_down     its pyramid, each level half the one before, down to about 16 rows (the previous frame keeps its own)
       3. weft_search   from the coarsest level to the finest: block matching in both directions at once, seeded by the level
                        before, with a fraction of a texel from a parabola through the costs
       4. weft_median   3x3 median of each level's flow
       5. weft_fill     where the two directions do not answer each other (what one frame hides), the flow of the answered
                        texels of the same surface, around it and on the level before
                        (3.2.22: with a depth map of each real frame, passes 3, 5 and 6 tell one surface from another by it)
       5c. weft_region  (3.2.16, after each level but the finest) what each part of the picture does as a whole, for the
                        next level's pass 3 to settle what the picture alone cannot
     once per generated frame, for its moment t
       5b. weft_scene   (3.0.22, before the pair's first generated frame) one group over a coarse grid of the flow: are
                        the two real frames one scene? Across a cut
                        or a flash the flow is not followed and the nearer real frame is shown as it is
       6. weft_project  the flow seen from t: where to read each real frame and how much each one counts (what is hidden in
                        one frame is read from the other; where the flow is not to be trusted, nothing)
       7. weft_compose  the frame, at full size: both real frames read through those offsets and mixed, or a plain blend
   Luminance in R16F, flow and offsets in RGBA16F, weights and frames in RGBA8: all formats every Vulkan card can write from
   a compute shader except R16F, which needs shaderStorageImageExtendedFormats on the device (every desktop card has it).

   Optional, for a caller that has a depth map of each real frame (the viewer's network, or the game's own depth): `depth`
   in init. Then «the same surface» of pass 5 is told by depth instead of luminance, and each generated frame also gets
   its depth map, the two real ones read through the same offsets as the picture (depthOutput). (3.2.22) And passes 3 and
   6 go by it too, and the viewer gives it the game's own depth: see 3.2.22 below.
   (2.6.17) The viewer did NOT use that, on purpose (until 3.2.22, and still not the generated frame's own map): FgVideo gives Weft no depth maps and takes none back, so a generated
   frame is drawn with the depth map the weave holds, the last real frame's (the network's, the game's buffer or performance
   mode's estimator alike). MEASURED in weft_test synth (WEFT_DEPTH=1): the generated frame's own map is 30.0 dB against the
   true one, where the nearest real frame's is 25.65. Wiring it is not a small step: FgVideo has no depth input (it would
   need each real frame's map as a card image, in step with its colour), and the weave holds one depth map for whatever it
   draws, not one per generated frame. Left for when it is worth its cost.

   (2.6.17) ON A SECOND CARD? Asked by Rodolfo (two NVIDIA cards: the game and the 3D monitor on one, near 95 % in games; the
   other at 11-22 %), with his rule: only the card the monitor hangs from presents, the other one only computes and hands its
   result over once, and nothing goes back. Verdict: NO, not for Weft alone, on any link. What decides:
     - what there is to win is only Weft's own share of the display card, and no link makes it bigger: 0.65 ms per generated
       frame at 3840x2160 on the RTX 4090. x2 from 60 real frames is 39 ms each second, 3.9 % of the card; filling 165 Hz
       from 60, 105 frames, 6.8 %; from 41, 124 frames, 8 %. The weave and the presenting stay on the display card whatever
       is moved, so the viewer waits its turn behind the game there just the same;
     - what it costs is the link. Two NVIDIA cards share no image (an opaque handle needs the same device; the viewer already
       asks for frames in plain memory when the compositor's card is not its own), so a crossing is a read-back on one card's
       link and an upload on the other's. One 3840x2160 RGBA8 frame is 33.2 MB; by the links' own arithmetic (128b/130b,
       taking 85 % of it as payload, which is an assumption), each of the two steps takes
           PCIe 3.0 x4   10 ms        PCIe 4.0 x4   5.0 ms       PCIe 5.0 x4 or 4.0 x8   2.5 ms       PCIe 5.0 x8 or 4.0 x16   1.2 ms
       and the flow alone (960x540 RGBA16F, 4.1 MB) an eighth of that. So every generated frame arrives later by: 6.2 ms on
       this machine as it is (READ on 5 Dec from /sys/bus/pci: the RTX 5080 at 16 GT/s x4, the RTX 4090 at 16 GT/s x16),
       more than a whole refresh at 165 Hz; about 2.5 ms plus the waiting with both cards at PCIe 5.0 x8, close to half a
       refresh at 165 Hz. And an RTX 4090 is a PCIe 4.0 card: in an x8 slot it links at 4.0 x8, so the pair would be 3.7 ms;
     - carrying every shown frame one way at 165 Hz is 5.5 GB/s: more than a 3.0 x4 link has, 82 % of a 4.0 x4 one, a fifth
       of a 5.0 x8 one. Both ways it is twice that.
   So, with the best links, 4 to 8 % of the display card for 2.5 to 3 ms on every generated frame; with an x4 link, of any
   generation, a loss outright: A SECOND CARD ON AN x4 LINK IS NOT TO BE USED FOR THIS. The one design that fits the rule, if
   it is ever built: the analysis (the pyramid and the flow) on the card where the captured frame already is, the flow handed once to
   the display card with the real frame, which already crosses once, and the generated frame made, woven and presented
   there. It saves only the analysis's part of those 0.65 ms.
   NOT MEASURED: the copy between the two cards itself (a Full 3D session was running, and no test goes on the cards then);
   the times above are the links' arithmetic, and Neural Forge's measured 4.6 to 14 ms there and back is of that order.
   (2.6.20) BUILT, as an option that comes off (the Offload section: offload.h, weft_remote.h), in the shape that verdict
   left open: the analysis on the other card and nothing but its flow handed to the display card. With the frame on the
   display card (where the game is drawn since 2.6.12) the luminance goes out first, 1 MB. Measured since: the analysis is
   0.49 of the 0.65 ms, and the flow is back 3 to 4 ms after the frame is taken.
   The depth network has its own choice of card already (depth.h, `tarjeta`).

   Where it runs, and what that spares it. Only in the viewer's process, on the viewer's own Vulkan device, and only on
   frames that are already captured. It is never loaded into the game, wraps none of the game's Vulkan calls and never sees
   the game's swapchain, its semaphores or its explicit-sync timeline. So the trouble MAKO's and Lossless Scaling's
   generation have inside a game under gamescope (gamescope's WSI layer failing to import the layer's semaphores, «timeline:
   SyncobjFdToHandle failed», the GPU faults after turning generation on, with or without DISABLE_GAMESCOPE_WSI or
   __NV_DISABLE_EXPLICIT_SYNC) has nowhere to happen: for Weft a game under gamescope's WSI, under Xwayland or native is the
   same captured picture. And when Weft is a game's model the launcher keeps MAKO out of that game altogether
   (weftprofile::makoStaysOut), so MAKO's side of that clash does not come along either.

   (2.7.5) x5 and x6 (fgvideo.h, fg_pacing.h). Each generated frame is passes 6 and 7 at its own t, so a sixth of the way
   costs and looks like a half: MEASURED in weft_test multi (RTX 4090, 3840x2160, the card busy with a Full 3D session),
   about 0.11 ms more per generated frame in a batch, and 35.8 dB over the 15 frames of x2 to x6 (37.0 at t = 1/6, 35.3 at
   1/2; the plain blend 27.0), 32.5 with twice the motion. What it misses at x6 it misses at x2: the drawn scene's small
   square, which moves more than its own size between real frames and has the luminance of the ground, is found at no
   level of the pyramid, and both of its places show. TRIED for it, and left out because none moved the mean by 0.2 dB: a
   search radius of 2 to 8 texels at the middle levels, a step of 2 texels there, no median at the coarse levels, a share of
   red against blue in the luminance (worse: 32.5 to 29.8 dB with twice the motion), six rounds instead of three in pass 6,
   and a blend that leans to the nearer frame where the flow is not trusted.

   (2.7.15) A ribbed sweater ghosted at x2 and up (Rodolfo's video, a close-up of a knit and fast hands). MEASURED in
   weft_test ribs (vertical ribs drifting 1.6 px a frame, a hand crossing at up to 72 px with fingers flexing, 24 fps):
   the flow over the ribs took the wrong rib in 23 % of the texels (ribs 13 texels apart at the analysis size) and in 98 %
   (7 texels apart), the generated ribs were 19.6 and 11.7 dB against the true ones where the plain blend is 38.7 and 34.6,
   and all around the hand they were read half a rib off. Three causes, three changes, each measured on its own:
     - the pyramid (pass 2) was a 2x2 box, not the tent its comment said: the fine ribs reached the coarse levels as a
       moire with a motion of its own, and every finer level started from it. Now a [1 3 3 1] tent;
     - a repeating pattern matches itself one period away about as well as in place (pass 3): among the seeds that cost
       about as little as the best, the smallest motion is taken;
     - what one frame hides was filled with an average of the hand's motion and the ground's (pass 5): across a motion
       boundary only the slower surface fills it.
   Together: the ribs 46.5 and 48.8 dB, none of their texels on the wrong rib; the hand 17.5 dB (16.9 before, the blend
   16.6), its pixels off by more than 40 down from 23 to 20 %. The drawn scene of weft_test multi loses 1.1 dB (35.5 to 34.3;
   its textured ground moves faster than its flat parts can tell). Cost, MEASURED on the RTX 5080 at 3840x2160 (weft_test
   multi, three rounds each): the analysis of each real frame 0.59 to 0.75 ms (the tent nothing, the seeds 0.06, the
   filling 0.10); the generated frames the same as before. At 25 real frames a second, 4 ms more of that card each second.

   (3.0.22) NINJA GAIDEN 2 Black's intro and a fight, recorded from the game's window (tools/weft_record.cpp, 3700 frames at
   30 a second) and replayed with every other real frame held out (weft_test replay). What it missed, by kind:
     - fades and flashes: block matching compared raw luminance, and with the whole picture getting darker every vector
       cost about the same; the Team Ninja logo fading out came out 34 to 35 dB where the plain blend is 48. Now each
       patch's mean is taken out of the comparison (pass 3): 45 to 48 dB; the sunburst over the peak 28.7 to 31.1, the storm
       28.8 to 29.3;
     - cuts and lightning: two unrelated frames still got a flow, and the frame made from it was a mosaic of blocks. Now pass
       5b tells it from the whole flow at once and the nearer real frame is shown as it is;
     - left as they were: the HUD (its zero seed already holds it still), the chapter card's text, the fight (37.7 dB, the
       blend 37.2: what is still missed there is the game's own uneven timing, a creature that does not move halfway
       between two frames, and motion blur, which no flow can undo), dark loading screens (above 47 dB).
   Over all 1850 held-out frames 40.29 to 40.48 dB (SSIM 0.9601 to 0.9623); at x3 to x6 over the intro +0.6 dB, over the
   fight +0.03. The drawn scene of weft_test multi loses 0.5 dB (34.3 to 33.9) and 0.8 with twice the motion (its flat
   square on a ground of nearly its luminance); the ribs gain 0.1 to 0.2.
   Cost, MEASURED at 3840x2160 under the bench lock (weft_test multi, three rounds each): RTX 5080, the analysis of each real
   frame 0.75 ms as before, a batch of x6 1.22 to 1.23 ms, one generated frame of x2 0.167 to 0.181 ms (pass 5b runs once per
   pair); the Ryzen's Radeon, the analysis 27.7 to 27.9 ms (the means of pass 3), a batch of x6 25.0 to 25.2 ms.
   (3.1.4) THE GAME'S OWN MOTION, as a prior. Over a game whose layer sends its DLSS motion vectors (capa/motion_share.h,
   src/game_motion.h), the caller writes them into priorImage() for each new real frame, in UV of the frame and in the
   flow's backward sense (where each texel of the newest frame was in the previous one), and turns them on with
   usePrior(true) before recordAnalysis. Pass 3 then has one more seed at every level, the game's vector (and, for the
   forward direction, the same vector followed back to the previous frame), and among the seeds that explain the patch
   about as well as the best one it takes the game's: block matching still decides, so the HUD and whatever the game's
   vectors do not cover (the UI is drawn after DLSS, and is not in them) keep the motion their pixels show, a still HUD its
   zero, unless the game's vector explains it better. MEASURED in weft_test motion (a camera turn between two real
   frames with motion blur, a smooth sky, a row of pillars and a still HUD; x8; 3840x2160 on the RTX 5080): over turns
   of 2 to 15 % of the width per real frame, 36.1 dB before and 38.7 with the game's vectors (33.1 to 36.6 at 10 %, 31.9 to
   35.2 at 15 %), the error of the edges 0.34 to 0.23; the HUD loses some at the fast turns (47.7 to 41.8 dB at 15 %: its
   edges go a little with the scene around them). The analysis costs the same (0.80 ms), and so does a batch of 7 (1.65 ms).
   Pass 6 also stops reading a real frame from outside its picture (the strip a turn brings in at one edge exists only in
   the newest frame; it used to be read from the previous one's clamped edge, a streak): with the vectors, the strips at
   10 % are 35.3 dB against 34.4 read anywhere, and the mean 38.7 against 38.5; with the flow alone it changes little
   (0.1 dB less: there the flow itself is what is wrong).
   (3.2.16) TORN OUTLINES WHEN THE CAMERA TURNS. Rodolfo: «un ruido horrible en los bordes de los personajes y las cosas»,
   worst in Cyberpunk, since the work on moving pictures; the game's vectors helped a little. MEASURED, each earlier
   version's shaders in today's code (weft_test edges: a night street turning behind a dark walker and a car, x6, 1920x1080
   on the RTX 5080; edges that are in the generated frame and not in the true one, per thousand pixels of the band around
   what moves in front, where a plain blend draws 2.81):
       the prototype 2.49 · 2.7.15 (the ribs) 3.81 · 3.0.22 (NINJA GAIDEN 2) 3.56 · 3.1.4 with the game's vectors 3.00
   So it came with 2.7.15, not with 3.0.22 or the vectors, and from one of its three changes: among the seeds that explain a
   patch about as well as the best, pass 3 took the smallest motion (without that rule 2.57; without its filling from the
   slower surface 3.39; its tent changes nothing here). That is right for a knit that hardly moves under a hand, and wrong
   whenever the camera turns: what hardly moves on the screen is then the character in front, and the ground behind it,
   wherever the picture alone cannot tell (along an edge, over a flat or a dark surface), took the character's motion or none
   in patches. A recorded turn of NINJA GAIDEN 2 with heavy motion blur did not show it (there the smallest motion is a soft
   blend that nobody sees, and every version measured about the same); a dark scene with sharp edges does.
   Now pass 5c says, after each level, what each part of the picture does as a whole (a grid of 3 x 3 windows, each half
   the picture, the motion most of the window agrees on), and pass 3 takes the seed nearest to that. The smallest as before
   where the windows around a texel do not say (under 0.7 of a window agrees: a blurred turn about the character, where
   following a wrong motion drew more false edges than standing still, 0.24 to 0.34 per thousand pixels on the recorded
   turn) and where no seed explains the patch; and standing still wherever that explains the patch at least as well, for
   the HUD. «As good as the best» is also measured from the cheapest seed once, not from each seed taken in turn.
   MEASURED with it (RTX 5080; 3.2.14 first):
     - weft_test edges, the street: false edges 3.56 to 3.01 at 1920x1080 (the blend 2.81) and 1.98 to 1.62 at 3840x2160
       (the blend 1.43); the band's pixels off by more than 40, 3.91 to 3.46 %; the frame 26.68 to 27.19 dB;
     - weft_test ribs: 47.7 to 46.7 dB at x2 (the blend 39.3; 0.05 % on the wrong rib, 0.04 before); the hand 17.7 to 17.9;
     - the recorded turn of NINJA GAIDEN 2 (weft_test replay, frames 2686 to 2764): false edges 0.239 and 0.241, 28.72 to
       28.87 dB; weft_test multi at 3840x2160 34.26 to 34.67 dB, with twice the motion 29.78 to 29.98; synth 33.57 to 34.01;
     - what it costs, weft_test motion (a turn with motion blur and a still HUD): the flow alone 35.93 to 35.65 dB, with the
       game's vectors 38.70 to 38.13, and THE STILL HUD LOSES: 43.7 to 39.0 dB over the five turns (49.2 to 39.2 at 7 % of
       the width; 37.9 over the five without the standing-still exception). Its text and outlines sit on the moving
       picture, and a patch that is half HUD and half picture is the same case as a patch that is half walker and half
       street: the smallest motion is right for the first and wrong for the second, and the picture alone does not say
       which one it is. weft_test motion fails under 38 dB;
     - the analysis of a real frame at 3840x2160, 0.70 to 0.74 ms; the generated frames as before.
   TRIED and left out: the same choice for pass 5's filling (the surface that moves like the picture around: the street
   2.59, the ribs 44.1, the recorded turn 0.31); a plain average there (the ribs 42.4); the rule only where the two seeds
   are a pattern's two places (a ridge of cost halfway between them: the ribs 36, since along the ribs they are not); patch
   taps weighted by their likeness to the middle one (the ribs 49.6, but 4.1 % of the street's band off); standing still
   with some slack, or wherever the texel itself did not change (the street back to 3.5).
   NOT FIXED: a thin fast thing no level finds (a blade in mid swing) still comes out double or in pieces, and the halo of
   blurred ground dragged along a character is little better. Two frames alone cannot say which of two surfaces a hidden
   texel belongs to; a depth map can (the farther one). TRIED with a perfect one in weft_test edges (this class's `depth`,
   the filling by depth alone, and in pass 3 the difference of depth between a texel and where a seed takes it added to
   the cost): the band 19.7 to 20.7 dB, the car's outline clean, the windows behind the walker's arm still torn (that part
   is pass 6's). But the viewer has no depth map of each real frame to give: one image (VkWeave::depth_, 518 x 518), made
   6 times a second by the network and up to 170 ms old, scaled anew for each map, with the HUD on the screen's plane, and
   none at all with 3D off. Only the game's own buffer comes once per game frame (capa/protocolo.h, and each field of
   game_motion.h already carries its depthSeq, which nothing reads). That is a job of its own, not this one.
   (3.2.22) THE GAME'S OWN DEPTH OF EACH REAL FRAME, which is that job. What reaches Weft is not the viewer's map but the
   game's depth buffer itself, read once per real frame from the layer's shared memory and paired with its picture by the
   number each field of vectors carries (game_depth_reader.h; FgVideo::gameDepth): 480 x 270 points of it, as nearness.
   While BOTH frames of a pair have their map (useDepth):
     - pass 3 adds to what each vector costs how far the depth where it takes the texel is from the texel's own (half of
       what the same difference of luminance costs). Along an outline, over a flat surface or a dark one, where the
       picture cannot tell the street from the walker in front of it, their depths do. Standing still is still judged by
       the picture alone (a HUD is not in the game's depth);
     - pass 3 again, with the game's vector too: where that vector lands on a surface that is NEARER in the other frame,
       the texel is hidden behind it there. Nothing in the picture can be matched to it, and the game still knows where
       it went: its vector is taken as it is, and pass 5 leaves it. This is what mends the outline. MEASURED, the flow
       across the band a turn uncovers next to the walker, where the street does 24 texels: -8 to 16 with the picture
       alone, 8 to 16 with the vectors, a ramp from -8 to 20 with the depth alone, and 24 all the way with both;
     - pass 5 fills what is hidden from the candidates of its own depth, and «the slower surface fills» (2.7.15) is kept
       only between candidates of one depth of which one stands still, which is the HUD (weft_fill.comp);
     - pass 6: of two sources at different depths, the nearer one, when it is seen in both frames, hides the other (a
       thin thing passing over what is behind it).
   Without a map for one of the two frames every pass does exactly what it did (pass 3 is then its own pipeline, with none
   of this in it: as a push constant it cost 8 % of the analysis with nothing to read).
   MEASURED (RTX 5080; weft_test edges, the street x6 at 1920x1080, which now has steps of depth between its buildings;
   the band is the 24 px around what moves in front, the false edges per thousand of its pixels):
                                              frame      band       off > 40   false edges   (at 3840x2160)
       Weft                                   27.19 dB   19.68 dB   3.46 %     3.01          1.62
       with the game's vectors                27.96      19.98      3.16       2.88          1.57
       with the depth                         27.74      20.02      3.16       2.74          1.49
       with both                              28.67      20.73      2.41       2.35          1.27
       both, the map as a game's comes (*)    28.70      20.76      2.36       2.36          1.38
       both, the map a frame late             28.25      20.32      2.52       2.74          1.49
   (*) a quarter of the frame's size, one sample of each block, in another scale than the map before it (0.88 of it and
   0.04 more). How bad a map still helps, without the vectors: at a half, a quarter and an eighth of the frame's size
   2.77, 2.77 and 2.77 false edges (2.74 whole); one sample of each block 2.71; a frame late 2.80; in another scale 2.71.
   So its size and its scale hardly matter and its age does, which is why the reader gives the frame's own map or the
   one a frame late and nothing older.
   Through FgVideo as the viewer drives it (weft_test depthviewer: x2, a turn of 2.5 % of the width, the vectors first):
   31.15 to 32.12 dB, the band 22.25 to 23.47 dB, 2.68 to 1.74 % off, false edges 2.37 to 1.88 (1.37 to 1.11 at
   3840x2160); with the map a frame late 31.63 dB, 22.79 dB, 1.93 % and 2.21. weft_test motion (the turn with motion blur,
   the map without the HUD in it, a quarter of the size): with the vectors 38.13 to 39.71 dB, without them 35.65 to 37.09,
   the strips a turn brings in 1.6 and 3.5 dB better at the two fastest turns. weft_test synth with its maps, 33.94 to 35.60 dB.
   WHAT IT COSTS:
     - the still HUD, again: over the five turns of weft_test motion 39.00 to 37.98 dB with the flow alone and 36.11 to
       35.28 with the vectors (38.42 to 37.35 and 36.06 to 35.33 at 3840x2160). Under the HUD the game's map holds the scene
       behind it, moving, and the HUD's own outline has the depth of that scene: the depth cannot tell the two apart, and
       what it does for the scene's outlines it does there too. weft_test motion fails if it takes more than 1.5 dB;
     - on the card, at 3840x2160: the analysis of a real frame with the vectors 0.82 to 0.91 ms, a batch of seven 1.66 to
       1.70 ms; without maps 0.74 ms as in 3.2.16. On the processor, the reader's 0.5 ms per real frame for a 2560x1440
       depth (weft_test depthreader) and a 130 KB upload.
   TRIED and left out (the street, false edges):
     - pass 6's nearer source winning whenever it is found, not only when both frames see it: 2.84 to 3.66. The nearer
       «source» of a texel the turn uncovers is the outline itself, stretched over the band by the flow read between two
       texels; and dropping such a source instead (nearer, seen in one frame only) gave 0.1 dB in the band, more false
       edges (2.27 to 2.35) and less HUD;
     - pass 5 by depth alone, with no second round at all: 0.1 fewer false edges (2.35 against 2.46, on the scene before
       it had steps of depth), and the still HUD 35.3 dB, 32.8 with the vectors;
     - a map that is a frame late, carried to its frame along the game's vectors (each texel read where the game says
       it was): 27.61 dB against 28.25 as it is, since the band a turn uncovers then reads the depth of what hid it; the
       farther of the two readings 28.33. Not worth a pass;
     - the HUD's mask, which the layer has for some games (capa/protocolo.h), stamped on the map as the nearest thing:
       the still HUD 41.2 dB with the flow alone but 35.7 with the vectors (35.3 without the mask), and a game that gives
       its depth gives its vectors. Not read, for 0.4 dB;
     - half and twice the depth's share of pass 3's cost: no better (2.78 and 2.94 against 2.66 without the vectors, on
       the scene before it had steps of depth).
   NOT DONE: filling to the refresh (a waiting frame's map would have to wait with it, and the vectors are not used there
   either) and the two offload paths (weft_remote.h, weft_compose.h: no map crosses, and with the analysis on another
   card none is used on this one, so that the picture does not depend on which card answered): all three go on exactly
   as in 3.2.16. For the offload it would take the map, 130 KB, next to the megabyte of luminance that already crosses,
   and the half that runs there (analysisOnly) taking a guide without frames.
   NOT VERIFIED, for want of a live game: that the depth a real frame is paired with is its own (the pairing is the
   layer's numbers, tested against a region made by weft_test depthreader, not against a game); how late the most used
   buffer really comes in each game; that the square root of the nearness spreads a real scene as the drawn one's is
   spread (the steps that tell two surfaces apart, 0.03 to 0.10 of the range, were set on the drawn scene); that the game's
   depth covers the same rectangle as the captured picture; and the look of it all in Cyberpunk.
   The class owns no queue and submits nothing: it records into the caller's command buffer. The two real frames live in two
   images of the caller (`init` takes their views, sampled in GENERAL), written in turn; the generated ones come out in images
   of its own, in GENERAL, for the caller to copy. That is all a backend needs to share with it, on any system. */
#include <vulkan/vulkan.h>

#include <string>
#include <vector>

class Weft {
public:
  struct Options {
    int analysisRows = 540;   /* the finest pyramid level has about this many rows */
    int flowLevel = 0;        /* the pyramid level the flow stops at (0 = the finest; 1 = half of it, cheaper) */
    int polish = 1;           /* extra search rounds at the last flow level, half a texel each */
    bool bgr = false;         /* the frames' bytes are B, G, R, A (a capture) and not R, G, B, A */
    bool wideSeeds = true;    /* each level starts from the 3x3 texels of the level before, not only the 2x2 nearest */
    bool fill = true;         /* pass 5 */
    /* (2.6.20) the half that runs on another card (weft_remote.h): passes 2 to 5 alone. The luminance of each real frame
       arrives by upload into lumaImage and the flow is read back from flowImage; it has no frames and no outputs, so `init`
       takes no views and no count for it */
    bool analysisOnly = false;
  };
  /* the caller's depth maps of the two real frames (their first channel, 1 = near; any size), written in turn like the
     frames. `outputs`: each generated frame gets its depth map too (depthOutput) */
  struct Depth {
    VkImageView views[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    int w = 0, h = 0;
    bool outputs = true;
  };

  Weft() = default;
  ~Weft() { destroy(); }
  Weft(const Weft &) = delete;
  Weft &operator=(const Weft &) = delete;

  // Optional, caller-owned array of outputs in GENERAL. The caller provides
  // writable RGBA8 views, handles reuse barriers and outlives this engine.
  struct Target { VkImage image; VkImageView view; };
  /* `frames`: views (R8G8B8A8_UNORM) of the two images the caller writes the real frames to, in turn */
  bool init(VkPhysicalDevice phys, VkDevice device, int w, int h, const VkImageView frames[2], uint32_t outputs, const Options &options,
            std::string *err, const Depth *depth = nullptr, const Target *targets = nullptr);
  void destroy();
  /* forgets everything without touching the device: for a caller whose device is already gone */
  void abandon() {
    device_ = VK_NULL_HANDLE;
    destroy();
  }
  bool ready() const { return device_ != VK_NULL_HANDLE && built_; }

  /* the analysis of a new real frame, already written to frames[newest] (and readable from a compute shader). The other
     one must hold the frame before it */
  void recordAnalysis(VkCommandBuffer cb, int newest, bool gameEdges = false) {
    recordLuma(cb, newest);
    recordFlow(cb, newest, gameEdges);
  }
  /* (2.6.20) The analysis in its two halves, for when the second one runs on another card (weft_remote.h). recordLuma is pass
     1 (and the pyramid down to the level the flow stops at, which is what recordGenerate reads): the card that holds the
     frames does it, and its lumaImage(newest) is what crosses. recordFlow is the rest (passes 2 to 5), from the luminance of
     both frames to flowImage. On the card with the frames it is also what is done when the other card's flow does not come:
     the previous frame's pyramid, left at its luminance when its flow came from the other card, is then built too (deep_
     says which are) */
  void recordLuma(VkCommandBuffer cb, int newest);
  // Pass the game flag with this frame, including when analysis runs on a second device.
  void recordFlow(VkCommandBuffer cb, int newest, bool gameEdges = false);
  /* a frame's luminance was written from outside (an upload into lumaImage): its pyramid is to be built again */
  void lumaWritten(int k) { deep_[k & 1] = false, sceneStale_ = true; }
  /* gives its images their layout, the first time: for a caller that writes to one of them (an upload) before recording
     anything else. recordLuma and recordFlow do it by themselves */
  void recordFirst(VkCommandBuffer cb);
  /* each real frame's luminance (R16F at lumaWidth x lumaHeight, in GENERAL): read back on one card, uploaded on the other */
  VkImage lumaImage(int k) const { return pyramid_[k & 1].empty() ? VK_NULL_HANDLE : pyramid_[k & 1][0].image; }
  int lumaWidth() const { return sizes_.empty() ? 0 : (int)sizes_[0].width; }
  int lumaHeight() const { return sizes_.empty() ? 0 : (int)sizes_[0].height; }
  /* (2.6.20) a third frame, one that waits to take the older one's place (FgVideo's, filling to the refresh): its luminance
     can be made ahead, into an image of its own, so that its flow is measured on the other card while it waits. Right after
     init; `frame` is its view, like the two of init */
  bool addAhead(VkImageView frame, std::string *err);
  void recordAheadLuma(VkCommandBuffer cb);
  VkImage aheadLumaImage() const { return ahead_.image; }
  /* one generated frame at `t` (0 = the previous real frame, 1 = the newest) into output `index`; after recordAnalysis.
     It is left readable for a transfer or a shader */
  void recordGenerate(VkCommandBuffer cb, int newest, float t, uint32_t index, bool gameEdges = true);
  /* (3.1.4) the game's motion vectors as a prior (see the head of this file): RGBA16F at priorWidth x priorHeight, in GENERAL,
     xy = where each texel of the newest frame was in the previous one, in UV; z = 1 where there is a vector, 0 where not.
     Written by the caller (a transfer) before the analysis that uses it; usePrior says whether that analysis does */
  VkImage priorImage() const { return prior_.image; }
  static constexpr int kPriorW = 480, kPriorH = 272;
  void usePrior(bool on) { priorOn_ = on && prior_.image != VK_NULL_HANDLE; }
  bool priorOn() const { return priorOn_; }
  /* (3.2.22) with depth maps (init's `depth`): whether the frame the next recordLuma takes has its map written. A real
     frame can come without one (the game's depth is not copied on every frame, weft.h); the passes go by depth only while
     BOTH frames of the pair have theirs, and by the picture alone, as without maps, while one does not */
  void useDepth(bool on, int32_t pid = 0, bool current = true) {
    depthOn_ = on;
    depthPid_ = pid;
    currentDepth_ = current;
  }
  bool depthInUse() const { return guideHas_[0] && guideHas_[1] && guidePid_[0] == guidePid_[1]; }
  /* (3.1.4) a coarse level's flow (as flowImage, at that level's size), for a cheap read-back: -1 when it has none */
  int coarseLevel() const;
  VkImage levelFlow(int l) const { return l >= 0 && (size_t)l < flow_.size() ? flow_[(size_t)l].image : VK_NULL_HANDLE; }
  int levelWidth(int l) const { return l >= 0 && (size_t)l < sizes_.size() ? (int)sizes_[(size_t)l].width : 0; }
  int levelHeight(int l) const { return l >= 0 && (size_t)l < sizes_.size() ? (int)sizes_[(size_t)l].height : 0; }
  /* (3.1.4) for weft_test: false reads a real frame outside its picture again (its clamped edge), as before 3.1.4 */
  void edgeSources(bool on) { edgeSources_ = on; }

  VkImage output(uint32_t index) const { return outputs_[index].image; }
  VkImageView outputView(uint32_t index) const { return outputs_[index].view; }
  uint32_t outputCount() const { return (uint32_t)outputs_.size(); }
  /* with depth maps: the generated frame's (RGBA8, the depth in its first channel, at the maps' size) */
  bool hasDepth() const { return !depthOutputs_.empty(); }
  VkImage depthOutput(uint32_t index) const { return depthOutputs_[index].image; }
  /* the last analysis's flow (RGBA16F at flowWidth x flowHeight, in GENERAL): xy where each texel of the previous frame went,
     zw where each texel of the newest came from, in texels. For whoever wants to look at it */
  VkImage flowImage() const { return flowLast_; }
  int flowWidth() const { return flowW_; }
  int flowHeight() const { return flowH_; }
  int levels() const { return (int)sizes_.size(); }
  /* (3.0.22) pass 5b's verdict on the last generated frame's pair (RGBA16F, 2 x 1, in GENERAL; weft_scene.comp says what is in it) */
  VkImage sceneImage() const { return scene_.image; }
  /* (3.2.16) pass 5c's answer for the last analysis, from the level before the one the flow stops at (RGBA16F, kRegions x
     2 kRegions, in GENERAL; weft_region.comp says what is in it). Never written when the pyramid has no such level */
  VkImage regionsImage() const { return regions_.image; }
  static constexpr int kRegions = 3;

private:
  struct Texture {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
  };
  struct Push {
    int32_t size[2];
    int32_t other[2];
    float f[4];
    float g[4];   /* pass 3: x the game's prior on (3.1.4) · y `regions` is written (3.2.16) */
  };
  /* kSearchDepth: (3.2.22) pass 3 again, with its depth-map constant set */
  enum Pass { kLuma, kDown, kSearch, kMedian, kFill, kProject, kCompose, kScene, kRegion, kSearchDepth, kPasses };

  bool makeTexture(Texture &t, VkFormat format, int w, int h, VkImageUsageFlags extra, std::string *err);
  VkDescriptorSet makeSet(const std::vector<VkImageView> &sampled, const std::vector<VkImageView> &stored,
                          const std::vector<VkImageView> &more = {});
  void run(VkCommandBuffer cb, Pass pass, VkDescriptorSet set, const Push &push);
  void recordDown(VkCommandBuffer cb, int k, int l);

  VkPhysicalDevice phys_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  Options options_;
  int w_ = 0, h_ = 0, flowW_ = 0, flowH_ = 0, depthW_ = 0, depthH_ = 0;
  bool fresh_ = true;   /* its images have not been given their layout yet */
  bool built_ = false;  /* init went through */
  bool sceneStale_ = true;   /* (3.0.22) pass 5b is to run before the next generated frame */
  bool deep_[2] = {false, false};   /* each frame's pyramid is built below what recordLuma leaves (recordFlow did it) */
  Texture ahead_;       /* the waiting frame's luminance (addAhead) */
  VkDescriptorSet aheadSet_ = VK_NULL_HANDLE;
  std::vector<VkExtent2D> sizes_;           /* of each pyramid level */
  std::vector<Texture> all_;                /* everything made, to destroy it */
  std::vector<Texture> pyramid_[2];         /* luminance of each real frame, by level */
  std::vector<Texture> guide_[2];           /* with depth maps: their pyramid, what pass 5 tells surfaces apart by */
  std::vector<Texture> rough_, median_, flow_;   /* each level's flow: as searched, after its median and filled */
  Texture offsets_, weights_;
  Texture scene_;   /* (3.0.22) 1 x 1: whether the two real frames are one scene (pass 5b, weft_scene) */
  Texture prior_;   /* (3.1.4) the game's motion vectors, kPriorW x kPriorH */
  Texture regions_;   /* (3.2.16) kRegions x 2 kRegions: what each part of the picture does (pass 5c, weft_region) */
  bool priorOn_ = false;
  bool edgeSources_ = true;
  bool depthOn_ = true;                     /* (3.2.22) useDepth */
  bool currentDepth_ = true, guideCurrent_[2] = {};  // Reprojection requires both maps to match their originals.
  bool guideHas_[2] = {false, false};       /* each frame's depth pyramid was made from a map of its own */
  int32_t depthPid_ = 0, guidePid_[2] = {}; /* the two originals must come from the same producer */
  std::vector<Texture> outputs_, depthOutputs_;
  VkImage flowLast_ = VK_NULL_HANDLE;
  VkSampler sampler_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
  VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  VkShaderModule modules_[kPasses] = {};
  VkPipeline pipelines_[kPasses] = {};
  /* the descriptor sets, by which of the two frames is the newest */
  VkDescriptorSet lumaSet_[2] = {}, guideLumaSet_[2] = {};
  std::vector<VkDescriptorSet> downSet_[2], guideDownSet_[2], searchSet_[2], polishSet_[2], fillSet_[2], fillPlainSet_[2], medianSet_, regionSet_;
  VkDescriptorSet projectSet_[2] = {}, sceneSet_[2] = {};
  std::vector<VkDescriptorSet> composeSet_[2], depthComposeSet_[2];
};
