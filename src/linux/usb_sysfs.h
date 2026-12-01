/* usb_sysfs.h (Linux) — the USB id of the device a /sys/class node hangs from. */
#pragma once

#include <filesystem>
#include <string>

#include "util.h"

/* "354b:0116", going up from the node's `device` (the interface) to the USB device; empty if it does not hang from one */
inline std::string usbIdBehind(const std::filesystem::path &node) {
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::path dev = fs::canonical(node / "device", ec);
  for (int depth = 0; depth < 8 && dev != fs::path("/") && !dev.empty(); depth++, dev = dev.parent_path()) {
    std::string vid, pid;
    if (!readSmallFile((dev / "idVendor").string(), vid) || !readSmallFile((dev / "idProduct").string(), pid)) continue;
    return strLower(strTrim(vid)) + ":" + strLower(strTrim(pid));
  }
  return {};
}
