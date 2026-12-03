// CPU playback fixture for test_wallpaper_kwin.py's private audio server.
#include "wallvideo.h"

#include <atomic>
#include <iostream>

int main(int argc, char **argv) {
  std::atomic<bool> allowed{true};
  WallVideo player([&] { return allowed.load(); });
  std::string error;
  if (argc != 2 || !player.open(argv[1], true, &error)) {
    std::cerr << error << '\n';
    return 1;
  }
  std::vector<uint8_t> frame;
  int volume, w = 0, h = 0;
  while (std::cin >> volume) {
    if (volume == -2 || volume == -3) allowed = volume == -3;
    else player.audio(volume >= 0, volume);
    std::cout << player.take(frame, w, h) << std::endl;
  }
}
