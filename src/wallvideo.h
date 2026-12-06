/* mpv plays wallpaper and screensaver media. The viewer uploads the latest CPU frame.
   (2.8.5) libmpv is loaded on the first use, so the core does not need it to start. */
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class WallVideo {
public:
  WallVideo();
  // The optional guard reads cached activity on the decoder thread, even if
  // the compositor stops scheduling the viewer. Its captured state must outlive the player.
  explicit WallVideo(std::function<bool()> audioAllowed);
  ~WallVideo();
  WallVideo(const WallVideo &) = delete;
  WallVideo &operator=(const WallVideo &) = delete;

  /* libmpv can be loaded (it is loaded once, on the first call); `why` says why not. */
  static bool available(std::string *why = nullptr);

  /* Queue a file, looping or holding its last frame. A successful open means
     mpv accepted the request; the first successful take delivers the pixels. */
  bool open(const std::string &path, bool loop, std::string *err);
  void close();
  bool playing() const;   /* there is one open */
  const std::string &path() const;
  /* nobody sees it: it waits */
  void pause(bool on);
  // Applies to the current and next file. New players start silent.
  void audio(bool enabled, int volume);
  /* The newest unread picture as tightly packed RGBX. The fourth byte is padding. */
  bool take(std::vector<uint8_t> &rgbx, int &w, int &h);

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
