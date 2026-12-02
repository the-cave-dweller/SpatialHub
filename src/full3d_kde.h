/* full3d_kde.h — (2.0) what Full 3D mode changes in KDE while it is on, and gives back when it is turned off.

   Rodolfo: «enable deslizar hacia atras by default on kde while the 3d mode is active, and set my current animation speed, you can revert it
   once off», and then «baje la animacion, esta mejor esta velocidad». KWin's «Slide back» effect (a window that is raised slides over the
   others instead of jumping in front) and half the normal animation speed by default. KDE settings changed in Full 3D are kept as
   Full 3D preferences. The previous desktop values are restored when the mode ends, including after a service restart.
   Handing the screen to a game is part of the same Full 3D session. */
#pragma once

namespace full3dkde {

/* the mode is on: what there was is kept (once) and ours is set */
void apply();
/* the mode was turned off: what there was, back (nothing if nothing was changed) */
void restore();
// Suspend only the running effect during a programmatic change to window stacking.
bool pauseSlideBack();
bool resumeSlideBack();

}  // namespace full3dkde
