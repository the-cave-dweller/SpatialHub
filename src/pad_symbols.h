#pragma once

#include "gamepad.h"
#include <string_view>

namespace pad {

// Describe the layout exposed by the driver. An Xbox device emulated by
// Steam Input cannot tell us which physical controller is behind it.
inline bool xboxLayout(unsigned vendor, const std::string &lowerName, const std::string &driver) {
  return vendor == 0x045e || driver == "xpad" || driver == "xpadneo" ||
         lowerName.find("xbox") != std::string::npos || lowerName.find("x-box") != std::string::npos;
}

inline Family detectFamily(unsigned vendor, std::string name, const std::string &driver, unsigned product = 0,
                           bool *xboxOrder = nullptr) {
  for (char &c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  auto has = [&](const char *part) { return name.find(part) != std::string::npos; };
  const bool xbox = xboxLayout(vendor, name, driver);
  if (xboxOrder) *xboxOrder = xbox;
  if (xbox) return Family::Xbox;
  if ((vendor == 0x054c && (product == 0x0ce6 || product == 0x0df2)) ||
      has("dualsense") || has("dual sense") || has("ps5 controller")) return Family::DualSense;
  if (vendor == 0x054c || driver == "playstation" || driver == "sony" || has("dualshock") || has("dual shock") ||
      has("playstation") || has("play station") || has("ps4 controller") || has("ps3 controller") || has("ps4 gamepad"))
    return Family::PlayStation;
  if (vendor == 0x057e || driver == "nintendo" || has("switch pro") || has("nintendo") || has("joy-con"))
    return Family::Nintendo;
  return Family::Xbox;
}

inline const char *familyName(Family family) {
  if (family == Family::DualSense) return "dualsense";
  return family == Family::PlayStation ? "playstation" : family == Family::Nintendo ? "nintendo" : "xbox";
}

inline Family parseFamily(std::string_view name) {
  if (name == "dualsense") return Family::DualSense;
  return name == "playstation" ? Family::PlayStation : name == "nintendo" ? Family::Nintendo : Family::Xbox;
}

// Only display names change. Bindings, test input and saved profiles use
// the original positional codes, including the user's confirm swap.
inline const char *symbol(Family family, Button physical) {
  constexpr const char *playstation[] = {"×", "○", "□", "△", "L1", "R1", "L2", "R2", "Share", "Options", "PS"};
  constexpr const char *nintendo[] = {"B", "A", "Y", "X", "L", "R", "ZL", "ZR", "-", "+", "Home"};
  if (physical >= A && physical <= Guide) {
    if (family == Family::DualSense && physical == View) return "Create";
    if (family == Family::PlayStation || family == Family::DualSense) return playstation[physical];
    if (family == Family::Nintendo) return nintendo[physical];
  }
  return name(physical);
}

// Existing translations use standalone positional tokens. Read each token
// once so a Nintendo A/B exchange cannot replace its own result.
inline std::string prompt(std::string_view text, Family family, const Bindings &bindings = {}, bool east = false) {
  std::string result;
  auto letter = [](char c) { return ('A' <= c && c <= 'Z') || ('a' <= c && c <= 'z'); };
  for (size_t pos = 0; pos < text.size();) {
    if (!letter(text[pos])) {
      result += text[pos++];
      continue;
    }
    size_t start = pos++;
    while (pos < text.size() && letter(text[pos])) ++pos;
    const auto word = text.substr(start, pos - start);
    int key = A;
    while (key <= RT && word != name(key)) ++key;
    if (key > RT) result += word;
    else {
      if (east && (key == A || key == B)) key = key == A ? B : A;
      result += symbol(family, bindings.input[key]);
    }
  }
  return result;
}

inline int shape(std::string_view label) {
  return label == "×" ? 0 : label == "○" ? 1 : label == "□" ? 2 : label == "△" ? 3 : -1;
}
} // namespace pad
