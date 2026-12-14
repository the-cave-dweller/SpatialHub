/* test_dx_launch_line.cpp — the DirectX hook's launcher in a Windows Steam line (src/dx_launch_line.h): written quoted beside the
   program, with --effects when the game runs its effects, and read back as the saved invocation whatever its quoting, case and
   switches. tools/test_dx_launch_line.sh on Linux; the Windows CI runs it too. */
#include "../src/dx_launch_line.h"

#include <cstdio>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

using namespace dxlaunchline;

int main() {
  const char *saved = "spatialhub game";
  CHECK(launcherWord("C:\\Program Files\\SpatialHub", false) == "\"C:\\Program Files\\SpatialHub\\spatialhub-dx-launch.exe\"");
  CHECK(launcherWord("C:\\Program Files\\SpatialHub\\", true) == "\"C:\\Program Files\\SpatialHub\\spatialhub-dx-launch.exe\" --effects");
  CHECK(launcherWord("", false) == "\"spatialhub-dx-launch.exe\"");

  /* what it writes reads back as the saved invocation */
  const std::string line = launcherWord("C:\\Program Files\\SpatialHub", true) + " %command% -dx12";
  CHECK(toSavedInvocation(line, saved) == "spatialhub game %command% -dx12");
  CHECK(toSavedInvocation(launcherWord("D:\\SH", false) + " %command%", saved) == "spatialhub game %command%");
  /* as a user may have typed it: unquoted, another case, its other switches, a command of the user's after it */
  CHECK(toSavedInvocation("C:\\SH\\Spatialhub-DX-Launch.exe --no-copies --appid 1245620 %command%", saved) == "spatialhub game %command%");
  CHECK(toSavedInvocation("\"C:\\SH\\spatialhub-dx-launch.exe\" --effects mangohud.exe %command% -fullscreen", saved) ==
        "spatialhub game mangohud.exe %command% -fullscreen");
  /* a line without it, and a switch that only starts like one of its own, stay as they are */
  CHECK(toSavedInvocation("%command% -dx11", saved) == "%command% -dx11");
  CHECK(toSavedInvocation("", saved).empty());
  CHECK(toSavedInvocation("\"C:\\SH\\spatialhub-dx-launch.exe\" --effectsX %command%", saved) == "spatialhub game --effectsX %command%");
  /* its quote closed before it is another word's, not its own */
  CHECK(toSavedInvocation("\"x\" C:\\SH\\spatialhub-dx-launch.exe %command%", saved) == "\"x\" spatialhub game %command%");

  std::printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "all ok", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
