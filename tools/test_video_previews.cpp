// Pass a moving landscape clip at least three seconds long and a one-frame portrait clip.
// The third clip contains a red left eye and a blue right eye, and has SBS in its name.
#include "video_previews.h"

#include <chrono>
#include <cstdio>
#include <thread>
using namespace std::chrono_literals;

int main(int argc, char **argv) {
  if (argc != 4) return 2;
  auto fail = [](const char *message) { std::fprintf(stderr, "%s\n", message); return 1; };
  media::PreviewCache cache;
  auto ready = [&](const char *path, bool animate, size_t count) {
    std::shared_ptr<const media::PreviewClip> image;
    const auto until = std::chrono::steady_clock::now() + 12s;
    do {
      image = cache.lookup(path, animate);
      if (image && image->frames.size() >= count) return image;
      std::this_thread::sleep_for(12ms);
    } while (std::chrono::steady_clock::now() < until);
    std::fprintf(stderr, "Preview timed out: %s\n", path);
    return std::shared_ptr<const media::PreviewClip>{};
  };
  if (cache.lookup("https://example.com/video.mp4", true)) return fail("accepted a URL");
  auto still = ready(argv[1], false, 1);
  if (!still || still->frames.size() != 1) return fail("wrong still image");
  auto playing = ready(argv[1], true, 6);
  if (!playing || playing->frames.front() == playing->frames.back()) return fail("frames did not move");
  if (still->frames.size() != 1) return fail("wrong still image");
  cache.clear();
  auto shortClip = ready(argv[2], false, 1);
  if (!shortClip) return fail("short video unavailable");
  const auto &portrait = shortClip->frames.front();
  const int middle = 4 * shortClip->width * (shortClip->height / 2);
  if (portrait[middle] > 8 || portrait[middle + shortClip->width * 2] < 200) return fail("unexpected portrait borders");
  auto stereo = ready(argv[3], true, 1);
  if (!stereo) return fail("stereo clip unavailable");
  const int center = 4 * (stereo->width * (stereo->height / 2) + stereo->width / 2);
  if (stereo->frames.front()[center] < 200 || stereo->frames.front()[center + 2] > 16) return fail("wrong stereo eye");
  if (cache.lookup("/missing/video.mp4")) return fail("invalid clip produced an image");
  const auto deadline = std::chrono::steady_clock::now() + 2s;
  while (!cache.unavailable("/missing/video.mp4") && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(10ms);
  if (!cache.unavailable("/missing/video.mp4")) return fail("missing clip did not settle");
  cache.clear();
  std::puts("PASS: motion preview, immutable thumbnails, short portrait, SBS left eye, cancellation");
  return 0;
}
