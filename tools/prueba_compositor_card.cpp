/* prueba_compositor_card.cpp — (2.6.20) the compositor's card (src/compositor_card.h) without a desktop: dev_t → PCI through a
   fake sysfs, the KWIN_DRM_DEVICES line from a fake /dev/dri/by-path, and when the hub warns.
   g++ -std=c++17 -O1 -Isrc tools/prueba_compositor_card.cpp -o /tmp/compositor_card && /tmp/compositor_card   */
#include "compositor_card.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>
#include <unistd.h>

namespace compositorcard {
Card compositorCard() { return {}; }   /* the Wayland part is not tested here */
}  // namespace compositorcard

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace compositorcard;
namespace fs = std::filesystem;

int main() {
  char tmpl[] = "/tmp/compositor_card.XXXXXX";
  if (!::mkdtemp(tmpl)) return 2;
  const fs::path root = tmpl;

  /* a sysfs like Rodolfo's: two NVIDIA cards behind bridges, render and primary nodes, and a non-PCI device */
  const fs::path sys = root / "sys";
  fs::create_directories(sys / "devices/pci0000:00/0000:00:01.1/0000:01:00.0/drm/renderD128");
  fs::create_directories(sys / "devices/pci0000:00/0000:00:02.1/0000:04:00.0/0000:05:00.0/drm/renderD130");
  fs::create_directories(sys / "devices/platform/vgem/drm/renderD131");
  fs::create_directories(sys / "dev/char");
  fs::create_directories(sys / "class/drm");
  auto node = [&](const char *majMin, const std::string &devDir) {
    fs::create_directories(sys / "class/drm" / majMin);
    fs::create_directory_symlink(sys / devDir, sys / "class/drm" / majMin / "device");
    fs::create_directory_symlink(sys / "class/drm" / majMin, sys / "dev/char" / majMin);
  };
  node("226:128", "devices/pci0000:00/0000:00:01.1/0000:01:00.0");
  node("226:130", "devices/pci0000:00/0000:00:02.1/0000:04:00.0/0000:05:00.0");
  node("226:2", "devices/pci0000:00/0000:00:02.1/0000:04:00.0/0000:05:00.0");
  node("226:131", "devices/platform/vgem");
  CHECK(pciOfDevice(226, 130, sys.string()) == "0000:05:00.0", "renderD130 → the RTX 5080's address");
  CHECK(pciOfDevice(226, 2, sys.string()) == "0000:05:00.0", "a primary node too");
  CHECK(pciOfDevice(226, 128, sys.string()) == "0000:01:00.0", "renderD128 → the RTX 4090's");
  CHECK(pciOfDevice(226, 131, sys.string()).empty(), "a platform device is not a PCI card");
  CHECK(pciOfDevice(226, 199, sys.string()).empty(), "a node that is not there");
  CHECK(looksLikePci("0000:01:00.0") && !looksLikePci("vgem") && !looksLikePci("0000:01:00"), "what a PCI address looks like");

  /* the escaping and the KWIN_DRM_DEVICES line */
  CHECK(escapeKwinPath("/dev/dri/by-path/pci-0000:01:00.0-card") == "/dev/dri/by-path/pci-0000\\:01\\:00.0-card", "each «:» escaped");
  const fs::path byPath = root / "by-path";
  fs::create_directories(byPath);
  for (const char *n : {"pci-0000:05:00.0-card", "pci-0000:05:00.0-render", "pci-0000:01:00.0-card", "pci-0000:01:00.0-render",
                        "platform-simple-framebuffer.0-card"})
    std::ofstream(byPath / n) << "";
  const std::string dir = byPath.string();
  const std::string e = escapeKwinPath(dir + "/");
  CHECK(kwinDrmDevicesValue("0000:01:00.0", dir) == e + "pci-0000\\:01\\:00.0-card:" + e + "pci-0000\\:05\\:00.0-card",
        "the display card first, then the other one");
  CHECK(kwinDrmDevicesValue("0000:05:00.0", dir) == e + "pci-0000\\:05\\:00.0-card:" + e + "pci-0000\\:01\\:00.0-card",
        "the other way round when the display is on the 5080");
  CHECK(kwinDrmDevicesValue("0000:09:00.0", dir).empty() && kwinDrmDevicesValue("", dir).empty(), "no line for a card that is not there");
  CHECK(kwinDrmDevicesValue("0000:01:00.0", (root / "none").string()).empty(), "no line without by-path");
  CHECK(kwinDrmDevicesLine("/dev/dri/by-path/pci-0000\\:01\\:00.0-card:/dev/dri/by-path/pci-0000\\:05\\:00.0-card") ==
            "export KWIN_DRM_DEVICES='/dev/dri/by-path/pci-0000\\:01\\:00.0-card:/dev/dri/by-path/pci-0000\\:05\\:00.0-card'",
        "the line is the report's, byte for byte");
  CHECK(kwinDrmDevicesLine("").empty(), "no value, no line");
  /* a third card (the processor's) without a monitor: left out when only cards with a monitor are kept */
  std::ofstream(byPath / "pci-0000:10:00.0-card") << "";
  CHECK(kwinDrmDevicesValue("0000:01:00.0", dir) ==
            e + "pci-0000\\:01\\:00.0-card:" + e + "pci-0000\\:05\\:00.0-card:" + e + "pci-0000\\:10\\:00.0-card",
        "without a filter, every card");
  for (const auto &[conn, st] : {std::pair<const char *, const char *>{"card1-DP-1", "disconnected"}, {"card2-DP-4", "connected"},
                                 {"card3-DP-7", "connected"}}) {
    fs::create_directories(sys / "class/drm" / conn);
    std::ofstream(sys / "class/drm" / conn / "status") << st << "\n";
  }
  fs::create_directories(sys / "devices/pci0000:00/0000:00:08.1/0000:10:00.0");
  fs::create_directories(sys / "class/drm/card1"), fs::create_directories(sys / "class/drm/card2"), fs::create_directories(sys / "class/drm/card3");
  fs::create_directory_symlink(sys / "devices/pci0000:00/0000:00:08.1/0000:10:00.0", sys / "class/drm/card1/device");
  fs::create_directory_symlink(sys / "devices/pci0000:00/0000:00:01.1/0000:01:00.0", sys / "class/drm/card2/device");
  fs::create_directory_symlink(sys / "devices/pci0000:00/0000:00:02.1/0000:04:00.0/0000:05:00.0", sys / "class/drm/card3/device");
  CHECK(hasConnectedOutput("0000:05:00.0", sys.string()) && hasConnectedOutput("0000:01:00.0", sys.string()) &&
            !hasConnectedOutput("0000:10:00.0", sys.string()),
        "which cards drive a monitor");
  const auto withMonitor = [&](const std::string &pci) { return hasConnectedOutput(pci, sys.string()); };
  CHECK(kwinDrmDevicesValue("0000:01:00.0", dir, withMonitor) == e + "pci-0000\\:01\\:00.0-card:" + e + "pci-0000\\:05\\:00.0-card",
        "both monitor cards, the display's first, the idle one left out");
  CHECK(kwinDrmDevicesValue("0000:10:00.0", dir, withMonitor) == e + "pci-0000\\:10\\:00.0-card:" + e + "pci-0000\\:01\\:00.0-card:" +
                                                                    e + "pci-0000\\:05\\:00.0-card",
        "the display card is always in, even with its monitor off");
  {
    const fs::path one = root / "one";
    fs::create_directories(one);
    std::ofstream(one / "pci-0000:01:00.0-card") << "";
    CHECK(kwinDrmDevicesValue("0000:01:00.0", one.string()) == escapeKwinPath(one.string() + "/") + "pci-0000\\:01\\:00.0-card",
          "a single card: just it");
  }

  /* when the hub warns */
  CHECK(shouldWarn({"0000:05:00.0", Source::Wayland}, "0000:01:00.0"), "KWin on the 5080, the Odyssey on the 4090: warn");
  CHECK(!shouldWarn({"0000:01:00.0", Source::Wayland}, "0000:01:00.0"), "same card: quiet");
  CHECK(!shouldWarn({"0000:05:00.0", Source::BootVga}, "0000:01:00.0"), "only boot_vga's guess: quiet (it is wrong on ties)");
  CHECK(!shouldWarn({"0000:05:00.0", Source::Wayland}, ""), "no 3D monitor connected: quiet");
  CHECK(!shouldWarn({"", Source::None}, "0000:01:00.0"), "compositor unknown: quiet");

  /* (3.5.14) when the viewer treats a captured frame as drawn on another card */
  CHECK(drawnElsewhere({"0000:01:00.0", Source::Wayland}, "0000:05:00.0"), "KWin reports the 4090, the viewer on the 5080: elsewhere");
  CHECK(!drawnElsewhere({"0000:05:00.0", Source::Wayland}, "0000:05:00.0"), "KWin reports the viewer's card: here");
  CHECK(!drawnElsewhere({"0000:01:00.0", Source::BootVga}, "0000:05:00.0"),
        "only boot_vga's guess of another card: the import is tried (the guess is wrong on ties)");
  CHECK(!drawnElsewhere({"", Source::None}, "0000:05:00.0"), "compositor unknown: the import is tried");
  CHECK(!drawnElsewhere({"0000:01:00.0", Source::Wayland}, ""), "the viewer's card unknown: the import is tried");

  /* the viewer's `captura_memoria`, there and back */
  MemoryFallback m;
  CHECK(memoryFallbackText({}) == "-" && !memoryFallbackOf("-", m), "no fallback");
  CHECK(memoryFallbackOf(memoryFallbackText({"other-card", "0000:05:00.0", "0000:01:00.0"}), m) && m.reason == "other-card" &&
            m.compositorPci == "0000:05:00.0" && m.viewerPci == "0000:01:00.0",
        "other card, there and back");
  CHECK(memoryFallbackOf(memoryFallbackText({"format", "", "0000:01:00.0"}), m) && m.reason == "format" && m.compositorPci.empty(),
        "format, with the compositor unknown");
  CHECK(!memoryFallbackOf("weird 1 2", m) && !memoryFallbackOf("other-card 1", m), "a broken value is not one");

  std::error_code ec;
  fs::remove_all(root, ec);
  std::printf("%s\n", failures ? "FAILED" : "all ok");
  return failures ? 1 : 0;
}
