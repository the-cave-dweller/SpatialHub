/* Control of the browser's video through MPRIS.
   Zen and Firefox publish an MPRIS player (org.mpris.MediaPlayer2.firefox...), so the video can be paused and resumed
   without removing the 3D layer, and resumed on its own when the monitor's mode change leaves it stopped. It talks through
   sd-bus, the same library the desktop notifications already use; without libsystemd the class is built but always says
   it is not available.                                                      */
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

class Mpris {
public:
  Mpris() = default;
  ~Mpris();
  Mpris(const Mpris &) = delete;
  Mpris &operator=(const Mpris &) = delete;

  /* Opens the user's bus and looks for a player. Returns false if there is no bus. */
  bool open(std::string *err = nullptr, uint64_t callTimeoutUs = 0);
  bool available() const { return bus_ != nullptr; }
  bool playerFound() const { return !name_.empty(); }
  const std::string &playerName() const { return name_; }

  /* App of the video's window (its app_id, e.g. "firefox"): the player that matches wins.
     Without a hint, the one chosen is a browser by its Identity that is playing. */
  void pista(const std::string &appId) { pista_ = appId; }

  /* Looks again in case the browser was opened after the session began. */
  bool refresh(std::string *err = nullptr, uint32_t pid = 0);

  /* "Playing" | "Paused" | "Stopped" | "" if it could not be read. */
  bool status(std::string *state, std::string *err = nullptr);

  /* (v1.18) The title of what is playing (xesam:title). Used by apretado.h: «VR», «Full SBS», «Half SBS». */
  bool titulo(std::string *t);

  /* Toggles playback. */
  bool playPause(std::string *err = nullptr);

  /* Seeks only when the player belongs to the browser window and reports the same video. */
  bool seekVideo(uint32_t pid, std::string_view windowTitle, int64_t offsetUs);

  /* Resumes if it was stopped or paused. Returns true if it sent the order. */
  bool resumeIfNeeded(std::string *err = nullptr);

private:
  bool connect(std::string *err, uint64_t callTimeoutUs);
  struct sd_bus *bus_ = nullptr;
  std::string name_;
  std::string pista_;
};
