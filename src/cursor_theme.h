/* cursor_theme.h — (2.0) the hub's cursors (cursor3d.h) as a cursor theme of the system's, for the desktop while the controller is its mouse.
   Rodolfo: «y tambien marca si el cursor sale al modo escritorio como opcion», «solo con el mando». On Wayland each program puts its own
   cursor from the theme KDE says: the only way to change it in every window is the theme (plasma-apply-cursortheme, which the service runs
   when the controller takes the desktop and again, with the one there was, when a real mouse is used).

   Themes in ~/.local/share/icons: spatialhub-mando-RRGGBB (the controller's round one) and spatialhub-hub-RRGGBB (the hub's jewel), one per
   colour, as the hub's changes with the mode (Rodolfo: «recuerda considerar los cambios de tono de todos los modos»), inheriting the user's
   own theme as a fallback for unrecognised shapes. The files are in Xcursor format (no xcursorgen):
   a header, a table, and one image per size (ARGB premultiplied, as cursor3d draws them) */
#pragma once

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "cursor3d.h"

namespace cursortheme {

inline std::string nameOf(int style, const float rgb[3]) {
  char hex[8];
  std::snprintf(hex, sizeof hex, "%02x%02x%02x", (int)(rgb[0] * 255.0f + 0.5f), (int)(rgb[1] * 255.0f + 0.5f), (int)(rgb[2] * 255.0f + 0.5f));
  return std::string(style == 2 ? "spatialhub-mando-" : "spatialhub-hub-") + hex;
}
/* and back: the style and the colour a name of ours carries; false if it is not one */
inline bool parse(const std::string &name, int *style, float rgb[3]) {
  unsigned r = 0, g = 0, b = 0;
  if (std::sscanf(name.c_str(), "spatialhub-mando-%02x%02x%02x", &r, &g, &b) == 3) *style = 2;
  else if (std::sscanf(name.c_str(), "spatialhub-hub-%02x%02x%02x", &r, &g, &b) == 3) *style = 1;
  else return false;
  rgb[0] = (float)r / 255.0f, rgb[1] = (float)g / 255.0f, rgb[2] = (float)b / 255.0f;
  return true;
}
inline bool isOurs(const std::string &theme) { return theme.rfind("spatialhub-", 0) == 0; }

// KWin and some Xcursor clients still search the legacy directory.
inline void addLegacyEntry(const std::string &home, const std::string &icons, const std::string &name) {
  if (home.empty()) return;
  const std::filesystem::path legacy = std::filesystem::path(home) / ".icons";
  std::error_code error;
  std::filesystem::create_directories(legacy, error);
  if (!error) std::filesystem::create_directory_symlink(std::filesystem::path(icons) / name, legacy / name, error);
}

// The viewer may have a cursor of its own while the service drives the pointer for playback.
inline bool desktopControllerActive() {
  using Clock = std::chrono::steady_clock;
  static thread_local Clock::time_point checked{};
  static thread_local bool active = false;
  const auto now = Clock::now();
  if (now - checked < std::chrono::milliseconds(240)) return active;
  checked = now;
  active = false;
  const char *home = std::getenv("HOME"), *config = std::getenv("XDG_CONFIG_HOME");
  const std::string dir = config && *config ? config : home && *home ? std::string(home) + "/.config" : "";
  if (dir.empty()) return false;
  if (FILE *file = std::fopen((dir + "/kcminputrc").c_str(), "re")) {
    char line[256];
    bool mouse = false;
    while (std::fgets(line, sizeof line, file)) {
      line[std::strcspn(line, "\r\n")] = 0;
      if (line[0] == '[') mouse = std::strcmp(line, "[Mouse]") == 0;
      if (mouse && std::strncmp(line, "cursorTheme=", 12) == 0) {
        active = std::strncmp(line + 12, "spatialhub-mando-", 17) == 0;
        break;
      }
    }
    std::fclose(file);
  }
  return active;
}

/* the nominal sizes (KDE asks for 24 at 100 %, 36 at 150 %, 48 at 200 %...) */
inline const std::vector<int> &sizes() {
  static const std::vector<int> s = {24, 32, 36, 48, 64, 72, 96};
  return s;
}

/* the image of one size: the round one with a disc of about three quarters of the size; the jewel about as long as the size */
inline cursor3d::Image imageFor(int style, int nominal, const float rgb[3]) {
  return style == 2 ? cursor3d::drawDot((int)((float)nominal * 1.8f), rgb) : cursor3d::draw(nominal, rgb);
}

/* the Xcursor file with every size, in bytes */
inline std::vector<uint8_t> xcursor(int style, const float rgb[3]) {
  std::vector<cursor3d::Image> ims;
  for (int n : sizes()) ims.push_back(imageFor(style, n, rgb));
  std::vector<uint8_t> out;
  auto u32 = [&](uint32_t v) {
    for (int k = 0; k < 4; k++) out.push_back((uint8_t)(v >> (8 * k)));
  };
  const uint32_t header = 16, toc = 12, chunk = 36;
  u32(0x72756358u), u32(header), u32(0x00010000u), u32((uint32_t)ims.size());   /* "Xcur" */
  uint32_t at = header + toc * (uint32_t)ims.size();
  for (size_t k = 0; k < ims.size(); k++) {
    u32(0xfffd0002u), u32((uint32_t)sizes()[k]), u32(at);
    at += chunk + 4u * (uint32_t)ims[k].w * (uint32_t)ims[k].h;
  }
  for (size_t k = 0; k < ims.size(); k++) {
    const cursor3d::Image &im = ims[k];
    u32(chunk), u32(0xfffd0002u), u32((uint32_t)sizes()[k]), u32(1u);
    u32((uint32_t)im.w), u32((uint32_t)im.h), u32((uint32_t)im.hotX), u32((uint32_t)im.hotY), u32(0u);
    out.insert(out.end(), im.bgra.begin(), im.bgra.end());   /* BGRA in memory = 0xAARRGGBB little endian, premultiplied */
  }
  return out;
}

// Wayland and XWayland clients can request different aliases for the same pointer shape.
inline std::vector<std::string> names(int style) {
  std::vector<std::string> n = {"left_ptr", "default", "arrow", "top_left_arrow"};
  if (style == 2) n.insert(n.end(), {
      "pointer", "hand1", "hand2", "pointing_hand", "text", "ibeam", "xterm", "vertical-text", "cross", "crosshair",
      "move", "fleur", "all-scroll", "size_all", "grab", "grabbing", "openhand", "closedhand", "copy", "alias",
      "dnd-copy", "dnd-move", "dnd-link", "dnd-none", "not-allowed", "forbidden", "no-drop", "context-menu", "help",
      "wait", "watch", "progress", "left_ptr_watch", "col-resize", "row-resize", "ew-resize", "ns-resize",
      "nesw-resize", "nwse-resize", "n-resize", "ne-resize", "e-resize", "se-resize", "s-resize", "sw-resize",
      "w-resize", "nw-resize", "sb_h_double_arrow", "sb_v_double_arrow", "size_hor", "size_ver", "size_bdiag", "size_fdiag",
      "top_side", "bottom_side", "left_side", "right_side", "top_left_corner", "top_right_corner",
      "bottom_left_corner", "bottom_right_corner"});
  return n;
}

/* writes the theme in `icons` (~/.local/share/icons), inheriting `inherits`; false and why if it could not */
inline bool write(const std::string &icons, int style, const float rgb[3], const std::string &inherits, std::string *err) {
  const std::string dir = icons + "/" + nameOf(style, rgb), cur = dir + "/cursors";
  std::error_code ec;
  std::filesystem::create_directories(cur, ec);   /* the whole way (a home without ~/.local/share yet: MEASURED in the test) */
  if (ec) {
    if (err) *err = cur + ": " + ec.message();
    return false;
  }
  const std::string index = "[Icon Theme]\nName=SpatialHub " + std::string(style == 2 ? "(mando)" : "(hub)") +
                            "\nComment=The hub's cursor, for the desktop while the controller is its mouse\nInherits=" + inherits + "\n";
  auto put = [&](const std::string &path, const void *data, size_t n) {
    FILE *f = std::fopen(path.c_str(), "we");
    if (!f) return false;
    const bool ok = std::fwrite(data, 1, n, f) == n;
    return std::fclose(f) == 0 && ok;
  };
  const std::vector<uint8_t> file = xcursor(style, rgb);
  const std::vector<std::string> ns = names(style);
  bool ok = put(dir + "/index.theme", index.data(), index.size()) && put(cur + "/" + ns[0], file.data(), file.size());
  for (size_t k = 1; k < ns.size() && ok; k++) {
    const std::string link = cur + "/" + ns[k];
    ::unlink(link.c_str());
    ok = ::symlink(ns[0].c_str(), link.c_str()) == 0;
  }
  if (!ok && err) *err = dir + ": " + std::strerror(errno);
  return ok;
}

}  // namespace cursortheme
