/* viewer_main.cpp — (Windows, M1 of docs/PORT-WINDOWS.md) spatialhub.exe: the Vulkan viewer (vkview.cpp) with its options
   read as Linux's main.cpp reads them (viewer_flags.h). Linux's main.cpp holds every command of the runtime (the service,
   the panel, the hub, `ctl`...); they join this program as their files build on Windows. Until then it has:

     spatialhub --version                  the version, as on Linux
     spatialhub self-check                 what the viewer finds on this machine without opening a window: its folders, the
                                           head's shared section, the game's depth sections, Vulkan and GLFW. 0 when the
                                           parts that need no card work (CTest `viewer_self_check`)
     spatialhub test [options]             the viewer over its test pattern (Linux's `spatialhub test`)
     spatialhub capture3d --uuid HWND [options]   the viewer over a window, by its handle: the game's frames from the DirectX
                                           hook or Windows Graphics Capture (frame_source.h)
     spatialhub role                       the role this machine gets (src/vm_role.h) and why: in provider or off the viewer
                                           does not open (a Linux SpatialHub shows this virtual machine's screen)
     spatialhub net-worker ...             the depth network in its own process (net_process.h), started by the viewer */
#include "ajuste.h"   /* leerServeConf: serve.conf's `role` */
#include "depth.h"
#include "depth_memory.h"   /* gameLayerPid */
#include "headshare.h"
#include "plataforma.h"
#include "profjuego.h"
#include "util.h"
#include "viewer.h"
#include "viewer_flags.h"
#include "vm_role.h"

#include <GLFW/glfw3.h>
#include <vulkan/vulkan.h>

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr char kUsage[] = R"help(SpatialHub for Windows (the viewer; the rest of the runtime joins as it is ported)

  spatialhub --version
  spatialhub self-check
  spatialhub role
  spatialhub test [options]
  spatialhub capture3d --uuid HWND [options]

The viewer's options are Linux's (--output, --hz, --windowed, --borderless, --no-lens, --no-scaler, --no-panel, --2d,
--sbs, --tb, --convert, --model FILE, --dump FILE, --seconds N, ...): see docs/PORT-WINDOWS.md.
)help";

/* the face model for --track: head tracking is not on Windows yet */
std::string noFaceModel() { return {}; }

int selfCheck() {
  int bad = 0;
  const auto line = [&](bool ok, const std::string &what, bool counts = true) {
    std::printf("[self-check] %s %s\n", ok ? "ok  " : (counts ? "BAD " : "--  "), what.c_str());
    if (!ok && counts) bad++;
  };
  std::printf("[self-check] %s %s, %s\n", hubidentity::kAppId, ODYSSEYVK_VERSION, plat::rutaEjecutable().c_str());

  /* the folders: settings in %APPDATA%\spatialhub, state and models under %LOCALAPPDATA%\spatialhub */
  const std::string config = rutaConfigOdyssey("self-check.tmp"), state = rutaEstadoOdyssey("self-check.tmp");
  for (const std::string &file : {config, state}) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(file).parent_path(), ec);
    bool wrote = false;
    if (FILE *f = std::fopen(file.c_str(), "we")) {   /* glibc's "e" too: posix_compat.h drops it */
      wrote = std::fputs("ok\n", f) >= 0;
      wrote = std::fclose(f) == 0 && wrote;
    }
    const std::string aside = file + ".new";
    if (FILE *f = std::fopen(aside.c_str(), "w")) std::fputs("new\n", f), std::fclose(f);
    const bool renamed = wrote && std::rename(aside.c_str(), file.c_str()) == 0;
    const std::string back = renamed ? readFileText(file) : std::string();
    const bool replaced = back == "new\n";
    line(wrote && replaced, "writes and replaces a file in " + file.substr(0, file.find_last_of('/')) +
                                (wrote ? renamed ? replaced ? "" : " (read back " + std::to_string(back.size()) + " bytes)" : " (the rename failed)"
                                       : " (could not write)"));
    std::remove(file.c_str());
    std::remove(aside.c_str());
  }
  line(true, "models in " + carpetaRedes(), false);

  /* the head's shared section: written and read back by this process (Local\spatialhub-head-selfcheck-PID) */
  {
    const std::string name = "spatialhub-head-selfcheck-" + std::to_string((unsigned long)GetCurrentProcessId());
    _putenv_s("ODYSSEYVK_HEADSHARE", name.c_str());
    headshare::Pose before;
    const bool nothing = !headshare::read(before);
    const double cm[3] = {1.5, -2.0, 62.0};
    headshare::publish(true, cm);
    headshare::Pose p;
    const bool got = headshare::read(p) && p.seen && p.cm[0] == 1.5 && p.cm[2] == 62.0 && p.pid == (int)GetCurrentProcessId();
    line(nothing && got, "the head's shared section (Local\\" + name + ")");
    _putenv_s("ODYSSEYVK_HEADSHARE", "");
  }

  /* the game's depth: the DirectX hook's numbered sections of this session */
  line(true, gameLayerPresent() ? "a game's depth section is open (pid " + std::to_string(gameLayerPid()) + ")"
                                : "no game's depth section (no hooked game running)", false);

  /* Vulkan: the loader, an instance and its cards; none on a machine without a driver, which is not a failure here */
  {
    uint32_t api = 0;
    const auto enumerate = (PFN_vkEnumerateInstanceVersion)vkGetInstanceProcAddr(nullptr, "vkEnumerateInstanceVersion");
    if (enumerate) enumerate(&api);
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "spatialhub self-check";
    app.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app;
    VkInstance instance = VK_NULL_HANDLE;
    const VkResult r = vkCreateInstance(&ci, nullptr, &instance);
    std::string cards;
    uint32_t n = 0;
    if (r == VK_SUCCESS) {
      vkEnumeratePhysicalDevices(instance, &n, nullptr);
      std::vector<VkPhysicalDevice> devices(n);
      if (n) vkEnumeratePhysicalDevices(instance, &n, devices.data());
      for (VkPhysicalDevice d : devices) {
        VkPhysicalDeviceProperties pp{};
        vkGetPhysicalDeviceProperties(d, &pp);
        cards += std::string(cards.empty() ? "" : ", ") + pp.deviceName;
      }
      vkDestroyInstance(instance, nullptr);
    }
    char text[160];
    std::snprintf(text, sizeof text, "Vulkan %u.%u: %s", VK_API_VERSION_MAJOR(api), VK_API_VERSION_MINOR(api),
                  r == VK_SUCCESS ? (n ? "" : "an instance, no card") : "no instance (no Vulkan driver)");
    line(r == VK_SUCCESS && n > 0, text + cards, false);
  }

  /* GLFW: the window system the viewer opens its window with */
  {
    const bool up = glfwInit() == GLFW_TRUE;
    line(up, up ? std::string("GLFW ") + glfwGetVersionString() + (glfwVulkanSupported() ? ", Vulkan surfaces" : ", no Vulkan surface")
                : "GLFW did not start (no desktop)", false);
    if (up) glfwTerminate();
  }

  std::printf("[self-check] %s\n", bad ? "FAILED" : "all ok");
  std::fflush(stdout);
  return bad ? 1 : 0;
}

}  // namespace

int main(int argc, char **argv) {
  plat::prepareEnvironment();
  if (argc < 2) {
    std::fputs(kUsage, stdout);
    return 2;
  }
  const std::string cmd = argv[1];
  if (cmd == "-h" || cmd == "--help" || cmd == "help") {
    std::fputs(kUsage, stdout);
    return 0;
  }
  if (cmd == "--version" || cmd == "-v" || cmd == "version") {
    std::printf("%s %s\n", hubidentity::kAppId, ODYSSEYVK_VERSION);
    return 0;
  }
  if (cmd == "net-worker") return DepthNet::workerMain(argc - 2, argv + 2);
  if (cmd == "self-check") return selfCheck();
  if (cmd == "role" || cmd == "test" || cmd == "capture3d") {
    /* the role gate, as in spatialhub-panel: in a virtual machine whose screen a Linux SpatialHub shows (provider), or with
       role = off, no presenter, capture or window here. SPATIALHUB_ROLE=viewer overrides it for a test inside a VM */
    const vmrole::Decision role = vmrole::here(ajuste::leerServeConf()["role"]);
    if (cmd == "role") {
      std::printf("%s\n", vmrole::describe(role).c_str());
      return 0;
    }
    if (role.role != vmrole::Role::Viewer) {
      std::printf("[role] %s: the viewer does not open on this machine (SPATIALHUB_ROLE=viewer overrides it)\n",
                  vmrole::describe(role).c_str());
      return 0;
    }
  }
  if (cmd == "test" || cmd == "capture3d") {
    ViewerOpts o{};
    if (!parseViewerFlagsWith(argc - 2, argv + 2, o, kUsage, noFaceModel)) return 2;
    if (cmd == "capture3d" && o.captureUuid.empty()) {
      std::fprintf(stderr, "capture3d needs --uuid HWND (the window's handle, as a number)\n");
      return 2;
    }
    return runViewerVk(o, cmd == "test" ? SourceKind::Test : SourceKind::Capture);
  }
  std::fputs(kUsage, stderr);
  return 2;
}
