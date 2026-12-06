"""scenes_dir.py -- (2.8.2) where the screen savers' scenes are: the plugins repository's backgrounds/scenes
(https://github.com/the-cave-dweller/spatialhub-plugins), no longer this one. SPATIALHUB_SCENES_DIR names it; else a checkout of
spatialhub-plugins next to this repository (or next to its worktrees folder) is used. The scenes compiled into the program are copied from
there into assets/scenes by tools/screensavers.py."""
import os

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
BUILTIN = ["ball", "bubbles", "lights", "recorded", "snow", "stars"]   # CMakeLists.txt embeds these
BUILTIN_DIR = os.path.join(ROOT, "assets", "scenes")


def scenes_dir():
    if os.environ.get("SPATIALHUB_SCENES_DIR"):
        return os.environ["SPATIALHUB_SCENES_DIR"]
    for up in ("..", os.path.join("..", "..")):
        d = os.path.join(ROOT, up, "spatialhub-plugins", "backgrounds", "scenes")
        if os.path.isfile(os.path.join(d, "head.glsl")):
            return os.path.abspath(d)
    raise SystemExit("the scenes are in the plugins repository: clone https://github.com/the-cave-dweller/spatialhub-plugins next to this one "
                     "or set SPATIALHUB_SCENES_DIR to its backgrounds/scenes")
