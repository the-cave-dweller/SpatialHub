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
  // The preview beside the column: a cache of larger clips that keeps few of them.
  media::PreviewCache large(960, 540, 2);
  if (large.peek(argv[1])) return fail("peek asked for a clip");
  std::shared_ptr<const media::PreviewClip> wide;
  const auto until = std::chrono::steady_clock::now() + 12s;
  while ((!(wide = large.lookup(argv[1], true)) || wide->frames.size() < 6) && std::chrono::steady_clock::now() < until)
    std::this_thread::sleep_for(12ms);
  if (!wide || wide->width != 960 || wide->height != 540 || wide->frames.front().size() != 960u * 540u * 4u) return fail("wrong large clip");
  if (large.peek(argv[1]) != wide) return fail("peek does not return what is there");
  if (still->width != 240 || still->height != 136) return fail("the thumbnails changed size");
  large.lookup(argv[3], true);
  large.lookup(argv[2], false);
  if (large.peek(argv[1])) return fail("the large cache kept more clips than its capacity");
  std::puts("PASS: motion preview, immutable thumbnails, short portrait, SBS left eye, cancellation, large clips");
  return 0;
}
