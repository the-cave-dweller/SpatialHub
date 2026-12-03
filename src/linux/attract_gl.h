/* attract_gl.h — (v1.72) the covers of the panel at rest (attract.h), drawn on the card in a surface of its own. Without EGL or
   wayland-egl it does not open and there is no rest: the panel goes on as always */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct wl_display;
struct wl_surface;

class AttractGl {
public:
  struct Cover {
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    bool inGrid = false;                           /* it is in sight in Juegos: it leaves from there and goes back there */
    float x = 0.0f, y = 0.0f, gw = 0.0f, gh = 0.0f; /* its box there, in pixels of the screen */
  };
  AttractGl();
  ~AttractGl();
  AttractGl(const AttractGl &) = delete;
  AttractGl &operator=(const AttractGl &) = delete;

  /* `caption` (v1.81): what is being played, with the colour already multiplied by its opacity; then there is one cover or none, and no ring */
  bool open(wl_display *dpy, wl_surface *surf, int w, int h, const std::vector<Cover> &covers, std::string *err, const Cover *caption = nullptr);
  /* a frame, with that much of it in (0 to 1) and `t` seconds since it came. It attaches and commits the surface */
  bool draw(double amount, double t, std::string *err = nullptr, bool show = true);
  /* where the head of whoever looks is, from the middle (-1 to 1 each way: left and right, up and down): the covers turn towards it and the
     near ones shift more than the far ones. Without head tracking, 0 and 0 */
  void head(double x, double y) { headX_ = x, headY_ = y; }
  /* the frame drawn without showing it, read back (the tests); rgba, from the top */
  bool read(std::vector<uint8_t> &rgba, int *w, int *h);
  /* (1.98) the controller's carousel: the ring turned by hand (which cover is in the middle, counted in covers and without bounds) instead of
     by itself; a cover put in place `k` while it turns (the one going round at the back, out of sight); and the name of the one in front,
     under it (an empty one: none) */
  void steer(double turned, const float accent[3]) {
    steered_ = true;
    turned_ = turned;
    for (int i = 0; i < 3; ++i) accent_[i] = accent[i];
  }
  bool setCover(int k, const Cover &c);
  bool label(const Cover &c);

private:
  struct Impl;
  Impl *d;
  double headX_ = 0.0, headY_ = 0.0;
  bool steered_ = false;
  double turned_ = 0.0;
  float accent_[3]{};
};
