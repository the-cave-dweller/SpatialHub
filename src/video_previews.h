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
// valid while a renderer holds the returned snapshot.
class PreviewCache {
public:
  PreviewCache();
  ~PreviewCache();
  std::shared_ptr<const PreviewClip> lookup(const std::string &path, bool animated = false);
  bool unavailable(const std::string &path) const;
  void clear();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace media
