#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <map>
#include <string>
#include <string_view>

namespace hudlayout {

inline constexpr char key[] = "hud_layout";
enum Part { Controls, Fps, Frames, Gpu, Notices, Guide, Diagnostics, Count };
enum Edge { Top, Right, Bottom, Left };

struct Box {
  float x = 0, y = 0, w = 0, h = 0;
  bool inside(float mx, float my) const { return mx >= x && mx <= x + w && my >= y && my <= y + h; }
};

struct Point { float x, y; };

// Coordinates refer to remaining travel, so the same anchor fits different widgets and outputs.
struct Position {
  int x, y, degrees = 0;
  bool custom = false;
  Edge edge(Part part) const {
    // At a corner the long side of the rotated control picks the reveal edge.
    const int horizontal = std::min(y,1000-y), vertical = std::min(x,1000-x);
    const bool turned = std::abs(degrees) > 45 && std::abs(degrees) < 135;
    const bool upright = (part == Controls) ? turned : !turned;
    if (vertical < horizontal || (vertical == horizontal && upright))
      return x < 500 ? Left : Right;
    return y < 500 ? Top : Bottom;
  }
};

using Layout = std::array<Position, Count>;
inline constexpr Layout defaults{{{1000,0}, {650,0}, {1000,500}, {0,500}, {1000,1000}, {500,1000}, {0,0}}};

inline std::string encode(const Layout &layout) {
  std::string s = "1";
  for (auto p : layout) {
    s += '|';
    if (p.custom) s += std::to_string(p.x) + "," + std::to_string(p.y) + "," + std::to_string(p.degrees);
    else s += '-';
  }
  return s;
}

inline Layout decode(std::string_view s) {
  Layout result = defaults;
  if (s.empty() || s.front() != '1') return defaults;
  s.remove_prefix(1);
  auto take = [&](char ch) {
    if (s.empty() || s.front() != ch) return false;
    s.remove_prefix(1);
    return true;
  };
  auto number = [&](int &value) {
    const auto r = std::from_chars(s.data(), s.data() + s.size(), value);
    if (r.ec != std::errc()) return false;
    s.remove_prefix(r.ptr - s.data());
    return true;
  };
  for (auto &p : result) {
    if (!take('|')) return defaults;
    if (take('-')) continue;
    if (!number(p.x) || !take(',') || !number(p.y) || !take(',') || !number(p.degrees) ||
        p.x < 0 || p.x > 1000 || p.y < 0 || p.y > 1000 || p.degrees < -180 || p.degrees > 180)
      return defaults;
    p.custom = true;
  }
  return s.empty() ? result : defaults;
}

inline Layout fromSettings(const std::map<std::string, std::string> &settings) {
  const auto i = settings.find(key);
  return i == settings.end() ? defaults : decode(i->second);
}

struct Transform {
  float c = 1, s = 0, dx = 0, dy = 0;
  Point map(float x, float y) const { return {x * c - y * s + dx, x * s + y * c + dy}; }
  Point local(float x, float y) const {
    const float d = c*c + s*s;
    return {((x-dx)*c + (y-dy)*s)/d, ((y-dy)*c - (x-dx)*s)/d};
  }
  Box bounds(Box r) const {
    const auto p = map(r.x + r.w/2, r.y + r.h/2);
    const float w = std::abs(c)*r.w + std::abs(s)*r.h, h = std::abs(s)*r.w + std::abs(c)*r.h;
    return {p.x - w/2, p.y - h/2, w, h};
  }
};

// Intersect each narrow band with the rotated control. The empty corners of its
// enclosing box must not eat input intended for the game or player underneath.
template<class Add>
inline void inputBands(Box source, Transform t, float scaleX, float scaleY, Add add) {
  const auto point = [&](float x,float y) {
    const auto q = t.map(x,y);
    return Point{q.x*scaleX,q.y*scaleY};
  };
  const float x = source.x, y = source.y, w = source.w, h = source.h;
  const Point quad[] = {point(x,y),point(x+w,y),point(x+w,y+h),point(x,y+h)};
  const Box b = t.bounds(source);
  const int end = int(std::ceil((b.y+b.h)*scaleY));
  for (int top = int(std::floor(b.y*scaleY)); top < end; top += 3) {
    const int bottom = std::min(top+3,end);
    float left = 1e30f, right = -1e30f;
    for (int i=0;i<4;++i) {
      const auto &a = quad[i], &z = quad[(i+1)%4];
      if (a.y == z.y || std::max(a.y,z.y) < top || std::min(a.y,z.y) > bottom) continue;
      for (int row : {top,bottom}) {
        const float px = a.x + (z.x-a.x)*std::clamp((row-a.y)/(z.y-a.y),0.f,1.f);
        left = std::min(left,px);
        right = std::max(right,px);
      }
    }
    if (right > left) add(int(std::floor(left)),top,int(std::ceil(right)-std::floor(left)),bottom-top);
  }
}

inline Transform fit(Position p, Box source, Box area) {
  if (!p.custom || source.w <= 0 || source.h <= 0 || area.w <= 0 || area.h <= 0) return {};
  const double a = p.degrees * 0.017453292519943295;
  Transform t{float(std::cos(a)),float(std::sin(a))};
  if (p.degrees % 90 == 0) t.c = std::round(t.c), t.s = std::round(t.s);
  const Box b = t.bounds(source);
  const float scale = std::min({1.f, area.w/b.w, area.h/b.h});
  t.c *= scale;
  t.s *= scale;
  t.dx = area.x + (area.w - b.w*scale)*p.x/1000.f - b.x*scale;
  t.dy = area.y + (area.h - b.h*scale)*p.y/1000.f - b.y*scale;
  return t;
}

inline int position(float offset, float room, bool snap) {
  if (room < 1) return 500;
  if (snap) {
    const float step = std::round(offset * 2 / room) / 2;
    if (std::abs(offset - step*room) <= 10) offset = step*room;
  }
  return int(std::round(std::clamp(offset/room, 0.f, 1.f)*1000));
}

// Keep edge gestures separate even when several controls share an anchor.
// The unmodified drawers retain their full strip unless another target needs that edge.
inline Box strip(const Layout &layout, Part part, float w, float h, float thickness, float top, float bottom,
                 bool frames = true, bool gpu = true) {
  const Edge side = layout[part].edge(part);
  const bool horizontal = side == Top || side == Bottom;
  const float length = horizontal ? w : h;
  auto center = [&](Part k) { return (horizontal ? layout[k].x : layout[k].y)*0.001f*length; };
  std::array<Part,3> order{};
  int count = 0;
  float low = 0, high = length;
  for (Part k : {Controls,Frames,Gpu}) {
    if ((k == Frames && !frames) || (k == Gpu && !gpu)) continue;
    const Edge edge = layout[k].edge(k);
    if (edge == side) order[count++] = k;
    // A top or bottom strip owns the corner where it meets a perpendicular strip.
    if (!horizontal && (edge == Top || edge == Bottom)) {
      const float x = layout[k].x*0.001f*w;
      if ((side == Left ? x : w-x) <= 85.f) {
        if (edge == Top) low = 8;
        else high = length-8;
      }
    }
  }
  if (!count || high <= low) return {};
  // Keep the default bar at the top right when a drawer shares that corner.
  auto before = [&](Part a, Part b) {
    if (center(a) != center(b)) return center(a) < center(b);
    return center(a) > length/2 ? a > b : a < b;
  };
  for (int i = 1; i < count; ++i)
    for (int j = i; j > 0 && before(order[j],order[j-1]); --j)
      std::swap(order[j-1],order[j]);
  const float gap = std::min(4.f,(high-low)/(2*count));
  float size = std::min(170.f, (high-low-(count-1)*gap)/count), start = low;
  if (part != Controls && !layout[part].custom && count == 1) {
    start = std::max(low,top);
    size = std::max(0.f, std::min(high,length-bottom) - start);
  } else {
    for (int i = 0; i < count; ++i) {
      start = std::min(std::max(start, center(order[i]) - size/2), high - (count-i)*size - (count-i-1)*gap);
      if (order[i] == part) break;
      start += size+gap;
    }
  }
  if (horizontal) return {start, side == Top ? 0.f : h-thickness, size, thickness};
  return {side == Left ? 0.f : w-thickness, start, thickness, size};
}

enum Action { Anchor = Count, Minus = Anchor + 9, Plus, Horizontal, Vertical, Snap, Aspect, Reset, ResetAll, Cancel, Save, Actions };

struct Editor {
  bool open = false, snap = true, dragging = false;
  int selected = Controls, aspect = 0;
  float grabX = 0, grabY = 0, factor = 1;
  Layout draft = defaults;
  Box canvas{};
  std::array<Box, Actions> buttons{};
  std::array<Box, Count> sources{};
  std::array<Transform, Count> transforms{};
  std::string error;

  void rotate(int delta) {
    auto &p = draft[selected];
    p.degrees += delta;
    if (p.degrees > 180) p.degrees -= 360;
    if (p.degrees <= -180) p.degrees += 360;
    p.custom = true;
  }
  void nudge(int dx, int dy) {
    auto &p = draft[selected];
    p.x = std::clamp(p.x + dx*10, 0, 1000);
    p.y = std::clamp(p.y + dy*10, 0, 1000);
    p.custom = true;
  }
  void action(int id) {
    if (id < 0 || id >= Actions) return;
    dragging = false;
    if (id < Count) selected = id;
    else if (id < Minus) {
      auto &p = draft[selected];
      p.x = ((id - Anchor)%3)*500;
      p.y = ((id - Anchor)/3)*500;
      p.custom = true;
    } else if (id == Minus || id == Plus) rotate(id == Plus ? 15 : -15);
    else if (id == Horizontal || id == Vertical) {
      auto &p = draft[selected];
      p.degrees = id == Horizontal ? 0 : 90;
      p.custom = true;
    } else if (id == Snap) snap = !snap;
    else if (id == Aspect) aspect = (aspect + 1)%3;
    else if (id == Reset) draft[selected] = defaults[selected];
    else if (id == ResetAll) draft = defaults;
    else if (id == Cancel) open = false;
  }
  int press(float x, float y) {
    x /= factor;
    y /= factor;
    dragging = false;
    for (int id = 0; id < Actions; ++id)
      if (buttons[id].w > 0 && buttons[id].inside(x,y)) return id;
    if (!canvas.inside(x,y)) return -1;
    for (int j = Count; j >= 0; --j) {
      const int k = j == Count ? selected : j;
      const Point q = transforms[k].local(x,y);
      if (!sources[k].inside(q.x,q.y)) continue;
      const Box b = transforms[k].bounds(sources[k]);
      selected = k;
      dragging = true;
      grabX = x - b.x;
      grabY = y - b.y;
      break;
    }
    return -1;
  }
  void move(float x, float y) {
    if (!dragging) return;
    x /= factor;
    y /= factor;
    const Box b = transforms[selected].bounds(sources[selected]);
    auto &p = draft[selected];
    p.x = position(x - grabX - canvas.x, canvas.w - b.w, snap);
    p.y = position(y - grabY - canvas.y, canvas.h - b.h, snap);
    p.custom = true;
  }
};

} // namespace hudlayout
