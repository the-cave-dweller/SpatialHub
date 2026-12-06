// Quick check of the YouTube profile's frame generation (src/video_profile.h): x0 turns it off and keeps the multiplier, and
// x2 to x6 (x5 and x6 are Weft's) reach `fg_video`. Before 2.7.5 only 2 to 4 were taken, so x5 and x6 never stayed chosen.
//   c++ -std=c++17 -Isrc tools/test_youtube_frames.cpp -o /tmp/test_youtube_frames && /tmp/test_youtube_frames
#include "video_profile.h"

#include <cstdio>
#include <map>
#include <string>

int main() {
  int failed = 0;
  for (const char *m : {"2", "3", "4", "5", "6"}) {
    std::map<std::string, std::string> c{{"fg_video", "2"}, {videoprofile::kFrames, m}};
    videoprofile::applyYoutube(c);
    if (c["fg_video"] != m || c["fg_video_activo"] != "si") std::printf("FAIL x%s: fg_video %s, active %s\n", m, c["fg_video"].c_str(), c["fg_video_activo"].c_str()), failed++;
  }
  std::map<std::string, std::string> off{{"fg_video", "5"}, {videoprofile::kFrames, "0"}};
  videoprofile::applyYoutube(off);
  if (off["fg_video_activo"] != "no" || off["fg_video"] != "5") std::printf("FAIL x0\n"), failed++;
  // Off by the power button: the multiplier kept for YouTube comes back, not the general one.
  std::map<std::string, std::string> kept{{"fg_video", "2"}, {videoprofile::kFrames, "0"}, {videoprofile::kFramesLast, "6"}};
  videoprofile::applyYoutube(kept);
  if (kept["fg_video_activo"] != "no" || kept["fg_video"] != "6") std::printf("FAIL power off keeps x6\n"), failed++;
  std::map<std::string, std::string> bad{{"fg_video", "3"}, {videoprofile::kFrames, "7"}};
  videoprofile::applyYoutube(bad);
  if (bad["fg_video"] != "3" || bad.count("fg_video_activo")) std::printf("FAIL x7 should be ignored\n"), failed++;
  std::printf("test_youtube_frames: %s\n", failed ? "FAILED" : "ok");
  return failed ? 1 : 0;
}
