/* window_shots.cpp — see window_shots.h */
#include "window_shots.h"

#ifdef HAVE_CAPTURE
#include "capture.h"

#include <chrono>
#include <memory>
#include <poll.h>
#endif

std::vector<WindowShot> takeShots(const std::vector<std::string> &ids, double seconds) {
  std::vector<WindowShot> out;
#ifdef HAVE_CAPTURE
  struct One {
    std::unique_ptr<WindowCapture> cap = std::make_unique<WindowCapture>();
    std::string id;
    bool done = false;
  };
  std::vector<One> all;
  for (const std::string &id : ids) {
    One o;
    o.id = id;
    o.cap->soloMemoria(true);   /* a single picture, to the CPU */
    if (o.cap->start(id)) all.push_back(std::move(o));
  }
  const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds((int)(seconds * 1000));
  size_t done = 0;
  while (done < all.size() && std::chrono::steady_clock::now() < until) {
    std::vector<pollfd> fds;
    for (One &o : all)
      if (!o.done && o.cap->fd() >= 0) fds.push_back({o.cap->fd(), POLLIN, 0});
    ::poll(fds.data(), fds.size(), 10);
    for (One &o : all) {
      if (o.done) continue;
      o.cap->pump();
      if (!o.cap->framesFlowing()) continue;
      WindowShot s;
      s.id = o.id;
      o.cap->conCuadro([&](const uint8_t *px, int w, int h, int stride, uint32_t fourcc) {
        if (!px || w <= 0 || h <= 0) return;
        /* XR24 and AR24 come as B, G, R; XB24 and AB24 as R, G, B */
        const bool bgr = fourcc == 0x34325258u || fourcc == 0x34325241u;
        s.w = w, s.h = h, s.rgba.resize((size_t)w * h * 4);
        for (int y = 0; y < h; y++)
          for (int x = 0; x < w; x++) {
            const uint8_t *p = px + (size_t)y * stride + (size_t)x * 4;
            uint8_t *q = &s.rgba[((size_t)y * w + x) * 4];
            q[0] = bgr ? p[2] : p[0], q[1] = p[1], q[2] = bgr ? p[0] : p[2], q[3] = 255;
          }
      });
      if (!s.rgba.empty()) out.push_back(std::move(s)), o.done = true, done++;
    }
  }
  for (One &o : all) o.cap->stop();
#else
  (void)ids, (void)seconds;
#endif
  return out;
}
