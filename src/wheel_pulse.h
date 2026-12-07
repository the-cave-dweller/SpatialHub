#pragma once
/* wheel_pulse.h — (3.0.14) the controller wheel's pulse when a game starts. Rodolfo: «al arrancar el juego, en la última posición del
   círculo del mando, añade una animación que indique pulsar el botón central para acceder a las integraciones de gamepad … que se vea
   moderno, como un pulso».

   What: where the circular launcher was last left on that monitor (pad_launcher.h, launcher-position), a disc with the central button
   and two or three soft rings in the wheel's glow going out of it, and one short line under it. It fades in a moment after the game is
   on screen, pulses three times (about 3.4 s in all) and fades out; any controller input puts it away at once.

   When: a controller is connected, the central button is ours (not handed to Steam: `steam_guide`), and the box clears the pill and the
   FPS box. Only the first three game starts: a reminder, not a habit. The count is a user setting in ~/.config/spatialhub/wheel-pulse
   («shown = N»); Ajustes › Interfaz turns it back on (N = 0) or off (N = kTimes).

   How it costs nothing: its own passive layer (no input region, no focus), painted for 3.4 s by the CPU-side Hud like the launcher, then
   gone. ODYSSEYVK_WHEEL_PULSE=1 shows it every time (the tests), =0 never. */
#include "pad_launcher.h"
#include "util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace wheelpulse {

inline constexpr int kTimes = 3;
inline constexpr float kSeconds = 3.4f, kDelay = 2.5f;   /* its length, and the wait after the game is on screen */

/* how visible at `t` seconds: in over 0.35 s, out over the last 0.4 s */
inline float fade(float t) {
  if (t <= 0.0f || t >= kSeconds) return 0.0f;
  const float in = std::min(1.0f, t / 0.35f), out = std::min(1.0f, (kSeconds - t) / 0.4f);
  const float k = std::min(in, out);
  return k * k * (3.0f - 2.0f * k);
}

/* ring `k` (0..2) at `t`: how far out (0..1) and how strong, or a strength of 0 when it is not out yet or is done */
struct Ring {
  float reach = 0.0f, alpha = 0.0f;
};
inline Ring ring(int k, float t) {
  const float start = 0.15f + 1.0f * (float)k, p = (t - start) / 1.25f;
  if (p <= 0.0f || p >= 1.0f) return {};
  const float ease = 1.0f - (1.0f - p) * (1.0f - p) * (1.0f - p);   /* fast out, soft at the end */
  return {ease, (1.0f - p) * (1.0f - p) * 0.85f};
}

/* the launcher's box on a screen of vw x vh points (the same sums as Hud::drawPadLauncher): x, y, diameter */
struct Box {
  float x = 0.0f, y = 0.0f, d = 0.0f;
};
inline Box launcherBox(float posX, float posY, float vw, float vh) {
  constexpr float margin = 22.0f;
  const float d = std::min(352.0f, std::min(vw, vh) - 2.0f * margin);
  if (d < 100.0f) return {};
  const padlauncher::Position p = padlauncher::clampPosition({posX, posY});
  return {margin + p.x * std::max(0.0f, vw - 2.0f * margin - d), margin + p.y * std::max(0.0f, vh - 2.0f * margin - d), d};
}

/* what the pulse takes around the launcher's centre: its outer ring and the line under it */
inline Box pulseBox(const Box &b) {
  const float r = 130.0f;
  return {b.x + b.d * 0.5f - r, b.y + b.d * 0.5f - r, 2.0f * r};
}

inline bool overlaps(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
  return aw > 0.0f && ah > 0.0f && bw > 0.0f && bh > 0.0f && ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

/* ---- the count (a user setting) ---- */
inline std::string path() { return rutaConfigOdyssey("wheel-pulse"); }

inline int shown() {
  std::string t;
  if (!readSmallFile(path(), t)) return 0;
  const size_t i = t.find("shown =");
  return i == std::string::npos ? 0 : std::max(0, std::atoi(t.c_str() + i + 7));
}

inline void setShown(int n) {
  if (FILE *f = std::fopen(path().c_str(), "we")) {
    std::fprintf(f, "# how many game starts showed the controller wheel's pulse (wheel_pulse.h); it stops at %d, 0 shows it again\nshown = %d\n", kTimes, n);
    std::fclose(f);
  }
}

inline bool due() {
  if (const char *f = entornoOdyssey("ODYSSEYVK_WHEEL_PULSE"); f && *f) return f[0] != '0';
  return shown() < kTimes;
}

}  // namespace wheelpulse
