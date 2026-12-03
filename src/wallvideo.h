/* wallvideo.h — (2.0) a wallpaper's video, decoded for Full 3D mode's viewer, which draws it itself when it has an image per eye (SBS). mpv decodes
   it, in a thread, without sound, into pictures of the CPU: the viewer uploads the newest one. Without mpv there is none */
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class WallVideo {
public:
  WallVideo();
  ~WallVideo();
  WallVideo(const WallVideo &) = delete;
  WallVideo &operator=(const WallVideo &) = delete;

  /* Queue a file, looping or holding its last frame. A successful open means
     mpv accepted the request; the first successful take delivers the pixels. */
  bool open(const std::string &path, bool loop, std::string *err);
  void close();
  bool playing() const;   /* there is one open */
  const std::string &path() const;
  /* nobody sees it: it waits */
  void pause(bool on);
  /* The newest unread picture as tightly packed RGBX. The fourth byte is padding. */
  bool take(std::vector<uint8_t> &rgbx, int &w, int &h);

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
