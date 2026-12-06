#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace media {

enum class AudioTrack { Unknown, Present, Absent };

struct PreviewClip {
  AudioTrack audio = AudioTrack::Unknown;
  int width = 240;
  int height = 136;
  static constexpr int framesPerSecond = 12;
  static constexpr int frameMillis = 1000 / framesPerSecond;
  std::vector<std::vector<uint8_t>> frames;
};

// One worker per open library, allocated on its first request. Pixel data remains
// valid while a renderer holds the returned snapshot. Every clip of a cache has the
// same size: the thumbnails' by default, or a larger one for the preview beside the panel.
class PreviewCache {
public:
  explicit PreviewCache(int width = 240, int height = 136, size_t capacity = 24);
  ~PreviewCache();
  std::shared_ptr<const PreviewClip> lookup(const std::string &path, bool animated = false);
  // What is already there for `path`, without asking for anything.
  std::shared_ptr<const PreviewClip> peek(const std::string &path) const;
  bool unavailable(const std::string &path) const;
  void clear();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  int width_, height_;
  size_t capacity_;
};

}  // namespace media
