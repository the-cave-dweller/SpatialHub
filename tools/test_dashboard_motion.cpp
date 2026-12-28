// c++ -std=c++17 -Isrc tools/test_dashboard_motion.cpp -o /tmp/test_dashboard_motion
#include "dashboard_motion.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

using namespace dashboard;

static void check(bool value, const char *what) {
  if (!value)
    throw std::runtime_error(what);
}

static void load(Game &g) {
  g.width = g.height = 2;
  g.pixels = std::make_shared<std::vector<uint8_t>>(16, 255);
}

static void bounds(const TileMotion &m) {
  check(m.alpha > 0 && m.alpha <= 1 && std::abs(m.dx) <= 34 && std::abs(m.dy) <= 11, "tile bounds");
  const auto &c = m.cover;
  check(c.alpha >= 0 && c.alpha <= 1 && c.scale >= .94f && c.scale <= 1.055f, "cover bounds");
  check(c.glintX >= 0 && c.glintX <= 1 && c.glint >= 0 && c.glint < .23f, "highlight bounds");
  check(c.sheen.strength >= 0 && c.sheen.strength <= .25f && c.sheen.position >= -.24f && c.sheen.position <= 1.39f, "sheen bounds");
  check(std::abs(c.tiltX) < .1f && std::abs(c.tiltY) < .3f, "tilt bounds");
}

// Exercise the projected edges and the title gap at every refresh rate.
static void clearance(const TileMotion &m, float offset) {
  const auto area = jacket(offset);
  const auto &c = m.cover;
  const float h = area.h, w = area.w, frame = 1.6f, distance = 2.4f * h;
  const float tilt = area.tilt + c.tiltY;
  for (int sign : {-1, 1})
    for (int edge : {-1, 1}) {
      const float z = -sign * (w * .5f + frame) * c.scale * std::sin(tilt);
      const float y = edge * (h * .5f + frame) * c.scale;
      const float ry = y * std::cos(c.tiltX) - z * std::sin(c.tiltX);
      const float rz = y * std::sin(c.tiltX) + z * std::cos(c.tiltX);
      const float projected = area.cy + c.dy + m.dy + ry * distance / (distance - rz);
      check(projected > 201 && projected < 622, "title and top rim stay clear of moving frame");
      const float x = area.cx + m.dx + sign * (w * .5f + frame) * c.scale * std::cos(tilt) * distance / (distance - rz);
      check(x > 119 && x < 1182, "side rim clearance");
    }
}

static int shelfChecks(int rate, int count, int step) {
  Model d;
  Motion m;
  padlauncher::State ctx;
  d.reset(ctx);
  d.games.resize(count);
  for (auto &g : d.games)
    load(g);
  d.page = step > 0 ? 0 : 2;
  d.compose(ctx);
  m.update(d, 0, true);
  m.turn(step);
  d.turn(step, ctx);
  check(int(d.tiles.size()) == count && d.tiles.back().action == A::Play, "shelf capacity");
  int frames = 0;
  std::array<int, 5> peak{};
  for (int n = 0; n <= 2 * rate; ++n) {
    const double time = double(n) / rate;
    const bool moving = m.update(d, 1 + time, true);
    if (time > 1.46)
      check(!moving, "shelf sleeps after last pass");
    for (int i = 0; i < count; ++i) {
      const auto v = m.tile(d, i, i == d.focus);
      bounds(v);
      for (float lit : {0.f, .5f, 1.f})
        clearance(m.tile(d, i, lit), i - d.focus);
      const auto &s = v.cover.sheen;
      if (s.light(.5f, .5f) > .125f && !peak[i])
        peak[i] = n;
    }
    ++frames;
  }
  for (int i = 0; i < count; ++i)
    check(peak[i] > 0 && (!i || step * (peak[i] - peak[i - 1]) > 0), "each cover lit once in order");
  check(!m.passDue(10.99) && m.passDue(11), "wake only after idle interval");
  check(m.update(d, 11, true) && !m.passDue(11), "idle pass requested once");
  m.update(d, 11.525, true);
  const auto idle = m.tile(d, 0, 1).cover.sheen;
  check(idle.light(.5f, .5f) > .1f && idle.strength < .16f && idle.light(0, 0) == 0 && idle.light(1, 1) == 0, "gentle diagonal at rest");
  check(!m.update(d, 13, true), "idle pass ends");
  m.update(d, 14, true);
  d.move(pad::Left);
  m.update(d, 15, true);
  m.update(d, 15.36, true);
  const auto mid = m.tile(d, d.focus, 1).cover;
  check(count == 1 ? mid.sheen.strength == 0 : mid.sheen.light(.5f, .5f) > .24f, "a new selection triggers a reflection");
  // The neighbours join a single step, each a little after the one before.
  for (int i = 0; i < count; ++i) {
    if (i == d.focus || count < 3) continue;
    const double due = 15 + .07 * std::abs(i - d.focus);
    Motion probe = m;
    probe.update(d, due + .36, true);
    check(probe.tile(d, i, 0).cover.sheen.light(.5f, .5f) > .1f, "every cover takes part in a single step");
  }
  d.confirming = true;
  m.update(d, 15.36, true);
  check(mid.dy == m.tile(d, d.focus, 1).cover.dy, "no snap on confirm");
  check(!m.update(d, 15.6, true) && !m.passDue(100) && !m.tile(d, d.focus, 1).cover.sheen.strength, "prompt stops sweep");
  d.confirming = false;
  m.update(d, 20, true);
  d.selectCover(0);
  m.update(d, 21, true);
  for (int i = 0; i <= rate; ++i) {
    const double t = double(i) / rate;
    const int index = int(t / pad::kRepeatEvery) % (2 * count);
    d.selectCover(index);
    m.update(d, 22 + t, true);
    for (int j = 0; j < count; ++j) {
      auto motion = m.tile(d, j, j == d.focus);
      bounds(motion);
      motion.cover.tiltY += m.turnTilt();
      clearance(motion, j - d.focus + m.slide);
    }
    ++frames;
  }
  check(!m.update(d, 23.01, false) && !m.passDue(100), "disable cancels scheduled pass");
  for (int j = 0; j < count; ++j)
    check(!m.tile(d, j, 1).cover.sheen.strength, "no reflection when disabled");
  d.games.clear();
  d.compose(ctx);
  m.update(d, 24, true);
  check(!m.update(d, 25, true) && !m.passDue(100), "empty library sleeps");
  return frames;
}

int main() {
  padlauncher::State ctx;
  Model d;
  d.reset(ctx);
  d.games.resize(8);
  for (auto &g : d.games)
    load(g);
  d.compose(ctx);
  Motion m;
  check(m.update(d, 0, true), "open");
  check(m.tile(d, 0, 1).cover.alpha == 0, "first artwork frame");
  m.update(d, .035, true);
  const auto hero = m.tile(d, 0, 1), corner = m.tile(d, 8, 0);
  check(hero.alpha > corner.alpha && hero.dy < corner.dy, "centre leads on Home");
  check(hero.cover.alpha > 0 && hero.cover.alpha < 1, "cover fades in");
  check(!m.update(d, .240, true), "desktop rests");
  const auto rest = m.tile(d, 0, 1);
  check(rest.alpha == 1 && rest.dy == 0 && rest.cover.alpha == 1, "opaque at rest");
  check(rest.cover.tiltY < hero.cover.tiltY && rest.cover.glintX < hero.cover.glintX, "cover settles");
  check(!m.update(d, 600, true), "no idle loop after a long gap");

  auto turn = [&](int step, double now) {
    m.turn(step);
    d.turn(step, ctx);
    check(m.update(d, now, true) && step * m.tile(d, 0, 1).dx > 0, "turn direction");
  };
  turn(-1, 601);
  turn(1, 601.04);
  turn(1, 602);
  check(d.section() == Games, "shelf");
  m.update(d, 602.05, true);
  check(m.tile(d, 0, 1).alpha > m.tile(d, 4, 0).alpha, "forward stagger");
  for (int step : {-1, 1}) {
    const double now = step < 0 ? 602.2 : 604;
    m.turn(step);
    d.selectCover(5 - d.position);
    d.compose(ctx);
    check(m.update(d, now, true) && step * m.tile(d, 0, 1).dx > 0, "two-shelf wrap");
    const int first = step < 0 ? int(d.tiles.size()) - 1 : 0;
    m.update(d, now + .26, true);
    const auto sweep = m.tile(d, first, 0).cover.sheen;
    check(sweep.strength > 0 && step * (sweep.position - .575f) < 0, "incoming light follows turn");
    check(!m.tile(d, first + 2 * step, 0).cover.sheen.strength, "neighbour waits its turn");
    check(!m.update(d, now + 1.5, true), "shelf rests");
  }
  m.turn(1);
  check(!m.update(d, 605.6, true), "unchanged shelf");
  d.move(pad::Right);
  m.update(d, 606, true);
  m.update(d, 606.075, true);
  const auto right = m.tile(d, d.focus, 1);
  check(right.lift > 0 && m.slide > 0 && m.slide < 1, "right focus");
  check(m.turnTilt() < -.035f, "all visible jackets follow the turn");
  for (int i = 0; i < int(d.tiles.size()); ++i) {
    const float at = float(i - d.focus);
    check(jacket(at + m.slide).cx > jacket(at).cx && jacket(at + m.slide).cx < jacket(at + 1).cx,
          "the centre, neighbours and edges travel together");
  }
  clearance(right, m.slide);
  const float before = m.slide;
  d.move(pad::Left);
  m.update(d, 606.075, true);
  check(std::abs(m.slide + 1 - before) < .001f, "rapid reversal preserves position");
  m.update(d, 606.16, true);
  check(m.slide < 0 && m.slide > -1, "left focus");
  clearance(m.tile(d, d.focus, 1), m.slide);
  check(!m.update(d, 607, true) && m.slide == 0, "focus rests");

  {
    auto list = d;
    list.changeView();
    list.selectCover(2);
    Motion scroll;
    scroll.update(list, 0, true);
    scroll.update(list, 2, true);
    const int previous = list.current().game;
    list.move(pad::Down);
    scroll.update(list, 3, true);
    check(list.tiles[list.focus - 1].game == previous && scroll.slide == 1, "list keeps the previous row in motion");
    scroll.update(list, 3.075, true);
    const float offset = scroll.slide;
    check(offset > 0 && offset < 1, "continuous list scroll");
    list.move(pad::Up);
    scroll.update(list, 3.075, true);
    check(std::abs(scroll.slide - offset + 1) < .001f, "list reverses without snapping");
    scroll.update(list, 3.08, false);
    check(!scroll.slide && !scroll.turnTilt(), "reduced motion settles immediately");
  }
  std::weak_ptr<const std::vector<uint8_t>> old = d.games[1].pixels;
  d.games[1].pixels.reset();
  check(old.expired() && !m.update(d, 608, true), "no retained image or work while loading");
  load(d.games[1]);
  check(m.update(d, 610, true) && m.tile(d, d.focus + 1, 0).cover.alpha == 0, "late artwork");
  check(m.tile(d, 0, 1).cover.alpha == 1, "neighbour stays visible");
  check(!m.update(d, 611, true), "late artwork rests");

  d.confirming = true;
  m.update(d, 612, true);
  m.update(d, 612.04, true);
  const float opening = m.confirm;
  check(opening > 0 && opening < 1 && m.confirmY > 0, "prompt opens");
  d.confirming = false;
  d.move(pad::Right);
  m.update(d, 612.04, true);
  check(m.confirm == opening && m.confirmGame == 0, "cancel keeps the selected game while fading");
  check(m.update(d, 612.17, true) && m.confirm == 0 && m.confirmGame == -1, "prompt disappears before focus rests");
  check(m.update(d, 612.8, true), "neighbours finish their pass after the centre");
  check(!m.update(d, 612.95, true), "focus after cancel rests");
  d.confirming = true;
  m.update(d, 613, true);
  check(!m.update(d, 613.2, true) && m.confirm == 1 && m.confirmGame == 1, "confirmation rests");
  d.confirming = false;
  m.update(d, 614, true);
  turn(1, 615);
  // Reproducible at different display rates. Disabling animation during any
  // of these transitions must show the committed model immediately.
  int frames = 0;
  for (int rate : {30, 60, 90, 120, 165, 240})
    for (bool game : {false, true}) {
      ctx.media = ctx.game = game;
      d.reset(ctx);
      d.compose(ctx);
      m = {};
      for (int i = 0; i <= rate; ++i) {
        const double now = double(i) / rate;
        const bool active = m.update(d, now, true);
        if (now > (game ? .125 : .25))
          check(!active, "duration budget");
        for (int n = 0; n < int(d.tiles.size()); ++n)
          bounds(m.tile(d, n, n == d.focus));
        ++frames;
      }
      turn(1, 2);
      d.confirming = !game;
      check(!m.update(d, 2.03, false), "reduced motion");
      check(m.confirm == (game ? 0 : 1) && !m.confirmY, "reduced confirmation");
      for (int n = 0; n < int(d.tiles.size()); ++n) {
        const auto v = m.tile(d, n, 1);
        check(!v.dx && !v.dy && !v.lift && v.alpha == 1, "stationary tiles");
        check(!v.cover.tiltX && !v.cover.tiltY && v.cover.scale == 1 && v.cover.alpha == 1, "flat artwork");
      }
      check(!m.update(d, 2.04, true), "no replay after re-enabling motion");
    }
  for (int rate : {30, 60, 90, 120, 165, 240})
    for (int count = 1; count <= 5; ++count)
      for (int step : {-1, 1})
        frames += shelfChecks(rate, count, step);
  std::printf("Dashboard motion passed, %d frames across six refresh rates, both directions and all shelf sizes\n", frames);
}
