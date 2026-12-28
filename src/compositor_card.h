/* compositor_card.h — (2.6.20) the card the Wayland compositor composites on, and what to tell the user when it is not the
   card of the monitor SpatialHub shows on.

   KWin 6.8 picks its compositing card once, when it starts (KWIN_DRM_DEVICES first; else the card with most monitors; a tie
   goes to the first card by PCI path) and only changes it if that card disappears. `boot_vga` (gpus::bootCard) disagrees with
   it on ties and when a monitor is plugged in after login. The compositor itself says which card it uses: the `main_device`
   of zwp_linux_dmabuf_v1's default feedback (version 4+), a dev_t that sysfs maps to a PCI address.

   MEASURED on 5 Dec (/var/tmp/spatialhub-kwin-gpu/REPORT.md): KWin on the RTX 5080 and the Odyssey on the RTX 4090, the
   viewer cannot import KWin's DMA-BUFs and falls back to memory capture: ~37 fps and 39-49 ms instead of 164 fps and 3.3 ms.

   The pure parts are inline here so tools/prueba_compositor_card.cpp can test them without a desktop; compositorCard()
   lives in src/linux/compositor_card.cpp. */
#pragma once

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

namespace compositorcard {

/* Where the card came from: the compositor itself (Wayland) or the boot card guess (boot_vga), or nothing known */
enum class Source { None, Wayland, BootVga };

struct Card {
  std::string pci;          /* «0000:05:00.0»; empty = unknown */
  Source source = Source::None;
};

/* The compositor's card. Asked once per process over Wayland and cached; asked again only when the cached card is gone
   (KWin only moves when its card disappears) or, after a failed query, at most every 30 s. Falls back to boot_vga when the
   compositor does not say (X11, older KWin, compositors without linux-dmabuf v4). Thread safe. */
Card compositorCard();

/* A PCI address as sysfs writes it: «0000:05:00.0» */
inline bool looksLikePci(const std::string &s) {
  return s.size() == 12 && s[4] == ':' && s[7] == ':' && s[10] == '.';
}

/* dev_t (major, minor) of a DRM node → the PCI address of its card, through sysfs (`<sysRoot>/dev/char/MAJ:MIN/device`,
   a link to the PCI device). Empty when it is not a PCI device. `sysRoot` is "/sys" except in tests */
inline std::string pciOfDevice(unsigned major, unsigned minor, const std::string &sysRoot = "/sys") {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path dev = fs::canonical(fs::path(sysRoot) / "dev" / "char" / (std::to_string(major) + ":" + std::to_string(minor)) / "device", ec);
  if (ec) return {};
  const std::string pci = dev.filename().string();
  return looksLikePci(pci) ? pci : std::string();
}

/* A path inside KWIN_DRM_DEVICES: the list is split on «:», so each «:» of a path is written «\:» */
inline std::string escapeKwinPath(const std::string &path) {
  std::string out;
  for (char c : path) {
    if (c == ':') out += '\\';
    out += c;
  }
  return out;
}

/* Whether a card drives a connected monitor now (`<sysRoot>/class/drm/cardN-<connector>/status`) */
inline bool hasConnectedOutput(const std::string &pci, const std::string &sysRoot = "/sys") {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path drm = fs::path(sysRoot) / "class" / "drm";
  for (const fs::directory_entry &c : fs::directory_iterator(drm, ec)) {
    const std::string n = c.path().filename().string();   /* «card2-DP-4» */
    const size_t g = n.find('-');
    if (n.rfind("card", 0) != 0 || g == std::string::npos) continue;
    std::ifstream f(c.path() / "status");
    std::string status;
    if (!(f >> status) || status != "connected") continue;
    std::error_code e2;
    if (fs::canonical(drm / n.substr(0, g) / "device", e2).filename().string() == pci && !e2) return true;
  }
  return false;
}

/* The KWIN_DRM_DEVICES value that makes KWin composite on `displayPci`: its /dev/dri/by-path card first, then the other PCI
   cards in that folder that `keep` accepts (in PCI order; a card left out of the list stays dark, so the hub keeps those
   that drive a monitor now: hasConnectedOutput). Empty when `displayPci` has no entry there. `byPathDir` is
   "/dev/dri/by-path" except in tests */
inline std::string kwinDrmDevicesValue(const std::string &displayPci, const std::string &byPathDir = "/dev/dri/by-path",
                                       const std::function<bool(const std::string &)> &keep = nullptr) {
  namespace fs = std::filesystem;
  if (displayPci.empty()) return {};
  std::vector<std::string> others;
  bool haveDisplay = false;
  std::error_code ec;
  for (const fs::directory_entry &e : fs::directory_iterator(byPathDir, ec)) {
    const std::string n = e.path().filename().string();   /* «pci-0000:01:00.0-card» */
    const std::string pre = "pci-", post = "-card";
    if (n.size() <= pre.size() + post.size() || n.rfind(pre, 0) != 0 || n.compare(n.size() - post.size(), post.size(), post) != 0)
      continue;
    const std::string pci = n.substr(pre.size(), n.size() - pre.size() - post.size());
    if (!looksLikePci(pci)) continue;
    if (pci == displayPci) haveDisplay = true;
    else if (!keep || keep(pci)) others.push_back(pci);
  }
  if (!haveDisplay) return {};
  std::sort(others.begin(), others.end());
  const std::string dir = byPathDir.empty() || byPathDir.back() != '/' ? byPathDir + "/" : byPathDir;
  std::string value = escapeKwinPath(dir + "pci-" + displayPci + "-card");
  for (const std::string &p : others) value += ":" + escapeKwinPath(dir + "pci-" + p + "-card");
  return value;
}

/* The line for ~/.config/plasma-workspace/env/ (a shell script Plasma sources before KWin starts) */
inline std::string kwinDrmDevicesLine(const std::string &value) {
  return value.empty() ? std::string() : "export KWIN_DRM_DEVICES='" + value + "'";
}
/* Where that line goes; SpatialHub never writes it */
inline const char *kwinEnvFile() { return "~/.config/plasma-workspace/env/kwin-gpu.sh"; }

/* Whether the hub warns: both cards known, the compositor's said by the compositor itself (the boot_vga guess is wrong on
   ties, so it never warns on its own), and different */
inline bool shouldWarn(const Card &compositor, const std::string &displayPci) {
  return compositor.source == Source::Wayland && !compositor.pci.empty() && !displayPci.empty() && compositor.pci != displayPci;
}

/* (3.5.14) Whether the viewer treats a captured DMA-BUF frame as drawn on another card than its own (`viewerPci`), and so
   does not import a modifier its Vulkan does not list (sourceFromDma). Only on the compositor's own word, as shouldWarn: a
   boot_vga guess naming the wrong card would refuse frames NVIDIA imports fine on its own card. Without it the import is
   tried, and twelve failures still send a real cross-card capture to memory */
inline bool drawnElsewhere(const Card &compositor, const std::string &viewerPci) { return shouldWarn(compositor, viewerPci); }

/* What the viewer leaves in its state (`captura_memoria`) when the capture fell back to memory, and how the hub reads it:
   «<reason> <compositor pci or -> <viewer pci or ->». Reasons: «other-card» (the compositor is on another card: its frames
   cannot be imported), «format» (the card cannot import this format) */
struct MemoryFallback {
  std::string reason, compositorPci, viewerPci;
};
inline std::string memoryFallbackText(const MemoryFallback &m) {
  auto or_ = [](const std::string &s) { return s.empty() ? std::string("-") : s; };
  return m.reason.empty() ? std::string("-") : m.reason + " " + or_(m.compositorPci) + " " + or_(m.viewerPci);
}
inline bool memoryFallbackOf(const std::string &text, MemoryFallback &m) {
  char r[32], c[32], v[32];
  if (std::sscanf(text.c_str(), "%31s %31s %31s", r, c, v) != 3) return false;
  m.reason = r, m.compositorPci = std::string(c) == "-" ? std::string() : c, m.viewerPci = std::string(v) == "-" ? std::string() : v;
  return m.reason == "other-card" || m.reason == "format";
}

/* Only the PCI address of compositorCard() */
inline std::string compositorCardPci() { return compositorCard().pci; }

}  // namespace compositorcard
