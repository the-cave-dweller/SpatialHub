/* priority_choice.h — the viewer's priority on the card, by what it is over: real time over a video, high over a game, unless the
   user changed it. Rodolfo: «default realtime on videos, high on games, remember if the user changes those».

   Until 1.67 there was one key for everything, `exp_prioridad` (normal by default). Now each has its own in serve.conf, which is
   where what the user changes is kept: `prioridad_video` and `prioridad_juego`. Whoever had `exp_prioridad` keeps what they chose:
   `normal` (they took it off) and `alta` hold for both, and `tiempo_real` for the videos; over a game it is at most high, which is
   what is asked for now. The panel writes the new keys, one at a time. To test it alone: tools/prueba_priority.cpp */
#pragma once

#include <string>

namespace priority {

inline constexpr const char *kNormal = "normal", *kHigh = "alta", *kRealTime = "tiempo_real";
inline bool known(const std::string &v) { return v == kNormal || v == kHigh || v == kRealTime; }

/* what goes over a video: the own key, what was chosen with the old one, or real time */
inline std::string overVideo(const std::string &own, const std::string &old) { return known(own) ? own : known(old) ? old : kRealTime; }
/* and over a game: the own key, what was chosen with the old one up to high, or high */
inline std::string overGame(const std::string &own, const std::string &old) {
  return known(own) ? own : old == kNormal ? kNormal : kHigh;
}
/* (2.0) and Full 3D mode's, which presents the whole desktop of the 3D monitor: real time (Rodolfo: «que full3d mode tenga prioridad tiempo
   real»), unless both were taken off, which is also when install.sh does not give the permission */
inline std::string overDesk(const std::string &video, const std::string &game, const std::string &old) {
  return overVideo(video, old) == kNormal && overGame(game, old) == kNormal ? kNormal : kRealTime;
}

}  // namespace priority
