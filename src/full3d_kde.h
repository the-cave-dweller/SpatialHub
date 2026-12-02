/* full3d_kde.h — (2.0) what Full 3D mode changes in KDE while it is on, and gives back when it is turned off.

   Rodolfo: «enable deslizar hacia atras by default on kde while the 3d mode is active, and set my current animation speed, you can revert it
   once off», and then «baje la animacion, esta mejor esta velocidad». KWin's «Slide back» effect (a window that is raised slides over the
   others instead of jumping in front, which reads well with each one at its depth) and the animation speed at KDE's own (factor 1, his).
   What each user had is kept in ~/.local/state/odysseyvk/full3d-kde the first time and put back when the mode is turned off, also after a
   restart of the service. Stepping aside for a game is not turning it off: nothing changes then. */
#pragma once

namespace full3dkde {

/* the mode is on: what there was is kept (once) and ours is set */
void apply();
/* the mode was turned off: what there was, back (nothing if nothing was changed) */
void restore();

}  // namespace full3dkde
