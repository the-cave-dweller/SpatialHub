#pragma once
/* game_motion.h — (3.1.4) the viewer's side of capa/motion_share.h: the game's motion vectors for Weft, and what is decided
   from them. Header-only and without Vulkan, so tools/prueba_game_motion.cpp tests it without a game or a card.

     Reader    maps the layer's region, says it reads (its heartbeat and `readerWants`), and keeps the last few whole fields
               with the moment each was first seen here
     Units     the vectors' units and signs, learnt by comparing them with Weft's own flow (the layer cannot read DLSS's
               scale parameters): pixels of the render size, UV or clip space, either sign on each axis. Nothing is used
               until one reading wins three pairs of real frames clearly; a run of disagreement forgets it
     prior     a field, in those units, as Weft's prior image: backward motion in UV, at Weft::kPriorW x kPriorH
     Guard     fewer generated frames while the picture moves fast (Fluidez › Avanzado, «Menos cuadros en giros rápidos»)

   Which field goes with which real frame. The layer records one field per game frame, in the evaluate that also reads the
   frame's depth; the card writes it before that frame is presented, and the capture brings the frame some milliseconds
   after its present. So when a real frame reaches Weft its field is the newest whole one (the next frame's is written ~one
   frame time later, at the end of its render). Take() picks the newest field first seen no later than the frame's arrival,
   and only if that is less than 1.5 of the source's intervals old. Between two real frames Weft compares, the fields must be
   consecutive game frames: one game frame apart, the field is the motion; two or three (the capture skipped a frame), it is
   scaled by that many (constant motion assumed); the same field (a frame the game generated with its own frame generation,
   or a repeat) or more than three, no prior for that pair.
   (3.2.22) The field also names the game's depth of its frame (`depthSeq`, the depth region's number recorded by then):
   Reader::takenDepth hands it on to game_depth_reader.h, which reads that depth for Weft. */
#ifdef _WIN32
#include "../capa/msvc_atomics.h"   /* before the protocol header, for MSVC */
#endif
#include "../capa/motion_share.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
/* (Windows, docs/PORT-WINDOWS.md) no producer writes motion vectors there yet (the DirectX hook does not take DLSS's); the
   reader looks for the same region as a numbered section of the session (capa/shared_region.h) and finds none */
#include "../capa/shared_region.h"
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

namespace gamemotion {

inline float halfToFloat(uint16_t v) {
  const int e = (v >> 10) & 31, m = v & 1023;
  const float f = e == 0 ? std::ldexp((float)m, -24) : e == 31 ? 0.0f : std::ldexp((float)(m + 1024), e - 25);
  return v & 0x8000 ? -f : f;
}
/* rounded to nearest; what is under half's smallest normal (6e-5, far under a thousandth of a pixel here) goes to zero, and
   what is over its largest to the largest */
inline uint16_t floatToHalf(float f) {
  uint32_t x;
  std::memcpy(&x, &f, 4);
  const uint32_t sign = (x >> 16) & 0x8000u;
  const int32_t e = (int32_t)((x >> 23) & 0xffu) - 127 + 15;
  if ((x & 0x7fffffffu) > 0x7f800000u) return 0;   /* NaN */
  if (e <= 0) return (uint16_t)sign;
  if (e >= 31) return (uint16_t)(sign | 0x7bffu);
  const uint32_t r = ((uint32_t)e << 10) + (((x & 0x7fffffu) + 0x1000u) >> 13);   /* a carry of the rounding goes into the exponent */
  return (uint16_t)(sign | (r >= 0x7c00u ? 0x7bffu : r));
}

/* one field of the game's vectors, raw */
struct Field {
  uint64_t seq = 0, presents = 0, depthSeq = 0, recordNs = 0;
  int32_t pid = 0;
  int depthAge = 0;   /* 2 also covers an unproven age */
  double seenAt = -1.0;   /* the viewer's clock (seconds) when it was first found whole */
  uint32_t renderW = 0, renderH = 0, w = 0, h = 0, format = 0, flags = 0;
  std::vector<float> xy;   /* w * h * 2, as the game wrote them */
  bool valid() const { return w > 0 && h > 0 && xy.size() == (size_t)w * h * 2; }
  /* the nearest vector at (u, v) in [0, 1] */
  void at(float u, float v, float *x, float *y) const {
    const int i = std::min((int)w - 1, std::max(0, (int)(u * (float)w))), j = std::min((int)h - 1, std::max(0, (int)(v * (float)h)));
    *x = xy[((size_t)j * w + i) * 2], *y = xy[((size_t)j * w + i) * 2 + 1];
  }
};

/* ---- the units ---- */
struct Reading {
  int unit = 0;    /* 0 pixels of the render size, 1 UV, 2 clip space (half a unit is the picture's width) */
  int sx = 1, sy = 1;
  bool operator==(const Reading &o) const { return unit == o.unit && sx == o.sx && sy == o.sy; }
};
constexpr int kReadings = 12;
inline Reading readingOf(int i) { return Reading{i / 4, (i & 1) ? -1 : 1, (i & 2) ? -1 : 1}; }
inline const char *unitName(int u) { return u == 0 ? "render pixels" : u == 1 ? "UV" : "clip space"; }
/* a raw vector in that reading, as UV backward motion (where the texel was in the previous frame, minus where it is) */
inline void toUv(const Reading &r, float x, float y, uint32_t renderW, uint32_t renderH, float *u, float *v) {
  const float cx = r.unit == 0 ? 1.0f / (float)std::max(1u, renderW) : r.unit == 1 ? 1.0f : 0.5f;
  const float cy = r.unit == 0 ? 1.0f / (float)std::max(1u, renderH) : r.unit == 1 ? 1.0f : 0.5f;
  *u = (float)r.sx * x * cx, *v = (float)r.sy * y * cy;
}

/* What a pair of real frames says about the readings: Weft's backward flow on a coarse level (RGBA16F as floats, zw = where
   each texel of the newest frame was, in texels of that level) against the field, scaled by `steps` game frames.
   Each axis on its own (a turn is nearly all horizontal, and says nothing about the vertical sign): per unit and sign, the
   median distance on that axis over the texels that move on it. And, for a reading already known, its distance in 2D over
   the texels that move at all, to notice when it stops agreeing */
constexpr int kAxisReadings = 6;   /* unit * 2 + (sign < 0) */
struct Verdict {
  bool usable = false;   /* enough of the picture moves to tell */
  float motion = 0.0f;   /* the flow's median speed (UV) where it moves */
  float error[kReadings] = {};
  int best = -1;
  bool axisUsable[2] = {false, false};
  float axisMotion[2] = {0.0f, 0.0f};
  float axisError[2][kAxisReadings] = {};
  int axisBest[2] = {-1, -1};
};
inline float axisScale(int unit, uint32_t renderSize) { return unit == 0 ? 1.0f / (float)std::max(1u, renderSize) : unit == 1 ? 1.0f : 0.5f; }
inline Verdict judge(const Field &f, float steps, const float *flow, int lw, int lh) {
  Verdict out;
  if (!f.valid() || !flow || lw <= 0 || lh <= 0) return out;
  auto median = [](std::vector<float> &v) {
    std::nth_element(v.begin(), v.begin() + (long)v.size() / 2, v.end());
    return v[v.size() / 2];
  };
  std::vector<float> speeds, errors[kReadings], axisSpeeds[2], axisErrors[2][kAxisReadings];
  const float minMove[2] = {0.5f / (float)lw, 0.5f / (float)lh};   /* half a coarse texel */
  for (int j = 0; j < lh; j++)
    for (int i = 0; i < lw; i++) {
      const float *t = flow + ((size_t)j * lw + i) * 4;
      const float fuv[2] = {t[2] / (float)lw, t[3] / (float)lh};
      float raw[2];
      f.at(((float)i + 0.5f) / (float)lw, ((float)j + 0.5f) / (float)lh, &raw[0], &raw[1]);
      for (int axis = 0; axis < 2; axis++) {
        if (std::fabs(fuv[axis]) < minMove[axis]) continue;
        axisSpeeds[axis].push_back(std::fabs(fuv[axis]));
        for (int a = 0; a < kAxisReadings; a++) {
          const float c = (a & 1 ? -1.0f : 1.0f) * raw[axis] * axisScale(a / 2, axis == 0 ? f.renderW : f.renderH) * steps;
          axisErrors[axis][a].push_back(std::fabs(c - fuv[axis]));
        }
      }
      const float speed = std::sqrt(fuv[0] * fuv[0] + fuv[1] * fuv[1]);
      if (speed < std::min(minMove[0], minMove[1])) continue;
      speeds.push_back(speed);
      for (int r = 0; r < kReadings; r++) {
        float u, v;
        toUv(readingOf(r), raw[0], raw[1], f.renderW, f.renderH, &u, &v);
        u *= steps, v *= steps;
        errors[r].push_back(std::sqrt((u - fuv[0]) * (u - fuv[0]) + (v - fuv[1]) * (v - fuv[1])));
      }
    }
  const size_t enough = (size_t)(lw * lh) / 6;
  for (int axis = 0; axis < 2; axis++) {
    if (axisSpeeds[axis].size() < enough) continue;
    out.axisUsable[axis] = true;
    out.axisMotion[axis] = median(axisSpeeds[axis]);
    float least = 1e9f;
    for (int a = 0; a < kAxisReadings; a++) {
      out.axisError[axis][a] = median(axisErrors[axis][a]);
      if (out.axisError[axis][a] < least) least = out.axisError[axis][a], out.axisBest[axis] = a;
    }
  }
  if (speeds.size() < enough) return out;
  out.usable = true;
  out.motion = median(speeds);
  float least = 1e9f;
  for (int r = 0; r < kReadings; r++) {
    out.error[r] = median(errors[r]);
    if (out.error[r] < least) least = out.error[r], out.best = r;
  }
  return out;
}

class Units {
public:
  /* A pair's verdict. Per axis, a vote when one unit and sign is clearly the best (under 40 % of that axis's motion, and
     the next one more than 1.5 times further); the horizontal axis decides once it has three, and the vertical one's sign
     when it has three of the same unit (until then it is taken as the horizontal one's, flipped for clip space, whose y
     goes up). Once known, a run of 7 disagreements in the last 10 pairs that move forgets it */
  void see(const Verdict &v, const char **said = nullptr) {
    if (said) *said = nullptr;
    for (int axis = 0; axis < 2; axis++) {
      if (!v.axisUsable[axis] || v.axisBest[axis] < 0 || known_[axis] >= 0) continue;
      const int b = v.axisBest[axis];
      float second = 1e9f;
      for (int a = 0; a < kAxisReadings; a++)
        if (a != b) second = std::min(second, v.axisError[axis][a]);
      if (!(v.axisError[axis][b] < 0.4f * v.axisMotion[axis] && second > 1.5f * v.axisError[axis][b])) continue;
      if (axis == 1 && known_[0] >= 0 && b / 2 != known_[0] / 2) continue;   /* the same units on both axes */
      votes_[axis][b]++;
      for (int a = 0; a < kAxisReadings; a++)
        if (a != b && votes_[axis][a] > 0) votes_[axis][a]--;
      if (votes_[axis][b] >= 3) {
        known_[axis] = b;
        if (axis == 0 && said) *said = "learnt";
      }
    }
    if (known_[1] >= 0 && known_[0] >= 0 && known_[1] / 2 != known_[0] / 2) known_[1] = -1, std::fill(votes_[1], votes_[1] + kAxisReadings, 0);
    if (known_[0] < 0 || !v.usable) return;
    const bool agrees = v.error[index()] < 0.5f * v.motion;
    recent_ = (recent_ << 1) | (agrees ? 0u : 1u);
    if (++recentCount_ >= 10 && __builtin_popcount(recent_ & 0x3ffu) >= 7) {
      reset();
      if (said) *said = "forgotten";
    }
  }
  bool known() const { return known_[0] >= 0; }
  Reading reading() const {
    Reading r;
    if (known_[0] < 0) return r;
    r.unit = known_[0] / 2, r.sx = known_[0] & 1 ? -1 : 1;
    r.sy = known_[1] >= 0 ? (known_[1] & 1 ? -1 : 1) : r.unit == 2 ? -r.sx : r.sx;
    return r;
  }
  bool verticalKnown() const { return known_[1] >= 0; }
  int index() const {
    if (!known()) return -1;
    const Reading r = reading();
    for (int i = 0; i < kReadings; i++)
      if (readingOf(i) == r) return i;
    return -1;
  }
  void reset() { *this = Units(); }
  /* (for a test or a caller that knows) */
  void set(const Reading &r) {
    known_[0] = r.unit * 2 + (r.sx < 0 ? 1 : 0), known_[1] = r.unit * 2 + (r.sy < 0 ? 1 : 0);
  }

private:
  int known_[2] = {-1, -1};
  int votes_[2][kAxisReadings] = {};
  uint32_t recent_ = 0;
  int recentCount_ = 0;
};

/* The prior image Weft reads (Weft::priorImage, RGBA16F kPriorW x kPriorH): the field in that reading, scaled by `steps`,
   as UV backward motion, z = 1. Nearest from the field: no vector made up across an edge */
inline void prior(const Field &f, const Reading &r, float steps, int pw, int ph, std::vector<uint16_t> &out) {
  out.assign((size_t)pw * ph * 4, 0);
  if (!f.valid()) return;
  const uint16_t one = floatToHalf(1.0f);
  float u1, v1;   /* one raw unit on each axis, in UV, times the steps */
  toUv(r, 1.0f, 1.0f, f.renderW, f.renderH, &u1, &v1);
  u1 *= steps, v1 *= steps;
  std::vector<uint32_t> column((size_t)pw);
  for (int i = 0; i < pw; i++) column[(size_t)i] = std::min(f.w - 1, (uint32_t)(((float)i + 0.5f) / (float)pw * (float)f.w));
  for (int j = 0; j < ph; j++) {
    const uint32_t row = std::min(f.h - 1, (uint32_t)(((float)j + 0.5f) / (float)ph * (float)f.h));
    const float *in = &f.xy[(size_t)row * f.w * 2];
    uint16_t *o = &out[(size_t)j * pw * 4];
    for (int i = 0; i < pw; i++, o += 4) {
      const float u = in[column[(size_t)i] * 2] * u1, v = in[column[(size_t)i] * 2 + 1] * v1;
      if (!(std::fabs(u) <= 2.0f * steps && std::fabs(v) <= 2.0f * steps)) continue;   /* past two pictures, or not a number: none */
      o[0] = floatToHalf(u), o[1] = floatToHalf(v), o[2] = one;
    }
  }
}
/* how fast the field says the picture moves: the median speed, in widths of the picture per real frame */
inline float speedOf(const Field &f, const Reading &r, float steps) {
  if (!f.valid()) return 0.0f;
  std::vector<float> s;
  s.reserve((size_t)f.w * f.h / 4 + 1);
  for (uint32_t j = 0; j < f.h; j += 2)
    for (uint32_t i = 0; i < f.w; i += 2) {
      float u, v;
      toUv(r, f.xy[((size_t)j * f.w + i) * 2], f.xy[((size_t)j * f.w + i) * 2 + 1], f.renderW, f.renderH, &u, &v);
      const float aspect = f.renderW && f.renderH ? (float)f.renderH / (float)f.renderW : 1.0f;
      s.push_back(std::sqrt(u * u + (v * aspect) * (v * aspect)) * steps);
    }
  std::nth_element(s.begin(), s.begin() + (long)s.size() / 2, s.end());
  return s[s.size() / 2];
}
/* the same from Weft's coarse flow (zw, texels of that level), for a game without vectors */
inline float speedOfFlow(const float *flow, int lw, int lh) {
  if (!flow || lw <= 0 || lh <= 0) return 0.0f;
  std::vector<float> s((size_t)lw * lh);
  for (size_t k = 0; k < s.size(); k++) {
    const float u = flow[k * 4 + 2] / (float)lw, v = flow[k * 4 + 3] / (float)lw;   /* both in widths */
    s[k] = std::sqrt(u * u + v * v);
  }
  std::nth_element(s.begin(), s.begin() + (long)s.size() / 2, s.end());
  return s[s.size() / 2];
}

/* ---- fewer generated frames while the picture moves fast ----
   At 26 real frames a second a fast turn moves the picture a tenth of its width or more between two real frames, and every
   generated frame then shows what the flow missed. Past kFrom the count goes down with the speed, to a quarter of it at kTo
   (at least one generated frame: the motion still gets one step between the real ones), by up to two a real frame; it comes
   back one a real frame once the speed has been under kCalm for four real frames. The speed is the median of the picture's
   motion, so a small fast object does not trigger it; a turn of the camera moves all of it. */
class Guard {
public:
  static constexpr float kFrom = 0.04f, kTo = 0.12f, kCalm = 0.03f;
  /* the count for this real frame, given what the user's settings would make (`wanted`) and the speed (widths per real
     frame; < 0 = not known, nothing changes). `said` gets a line for the log when the cap starts, changes a lot or ends */
  int count(int wanted, float speed, std::string *said = nullptr) {
    if (said) said->clear();
    if (!on_ || wanted <= 1) {
      cap_ = -1;
      return wanted;
    }
    if (speed < 0.0f) return cap_ < 0 ? wanted : std::min(wanted, cap_);
    const float k = speed <= kFrom ? 1.0f : speed >= kTo ? 0.25f : 1.0f - 0.75f * (speed - kFrom) / (kTo - kFrom);
    const int target = std::max(1, std::min(wanted, (int)std::lround((float)wanted * k)));
    calm_ = speed < kCalm ? calm_ + 1 : 0;
    const int before = cap_ < 0 ? wanted : cap_;
    int now = before;
    if (target < before) now = std::max(target, before - 2);
    else if (calm_ >= 4 && before < wanted) now = before + 1;
    now = std::min(now, wanted);
    if (said) {
      char line[200];
      if (cap_ < 0 && now < wanted)
        std::snprintf(line, sizeof line, "fast motion (%.1f %% of the width per real frame): %d generated per real frame instead of %d", speed * 100.0f, now, wanted),
            *said = line;
      else if (cap_ >= 0 && now >= wanted)
        std::snprintf(line, sizeof line, "calm again (%.1f %% of the width per real frame): back to %d generated per real frame", speed * 100.0f, wanted), *said = line;
    }
    cap_ = now >= wanted ? -1 : now;
    if (now < wanted) capped_++;
    return now;
  }
  void enable(bool on) {
    if (!on) cap_ = -1, calm_ = 0;
    on_ = on;
  }
  bool enabled() const { return on_; }
  bool capping() const { return cap_ >= 0; }
  long cappedFrames() const { return capped_; }

private:
  bool on_ = true;
  int cap_ = -1, calm_ = 0;
  long capped_ = 0;
};

/* ---- the reader ---- */
#ifdef _WIN32
inline uint64_t monotonicNs() { return shregion::monotonicNs(); }
inline std::string shmName() {
  if (const char *e = std::getenv("SPATIALHUB_MOTION_SHM")) return e;
  return "/spatialhub-motion-" + shregion::userTag();
}
#else
inline uint64_t monotonicNs() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}
inline std::string shmName() {
  if (const char *e = std::getenv("SPATIALHUB_MOTION_SHM")) return e;
  return "/spatialhub-motion-" + std::to_string((long)getuid());
}
#endif

class Reader {
public:
  ~Reader() { close(); }
  /* once a turn of the viewer while Weft runs over a game: says it reads, and keeps the fields that became whole.
     `now` is the viewer's clock in seconds */
  void poll(double now, bool wanted) {
    if (now - lastOpen_ > 1.0 || now < lastOpen_) {   /* once a second: is it there, or was it made again */
      lastOpen_ = now;
      if (!map_ || stale()) open();
    }
    if (!map_) return;
    volatile ShMotionHeader *h = (volatile ShMotionHeader *)map_;
    h->readerBeat = monotonicNs();
    h->readerWants = wanted ? 1u : 0u;
    if (!wanted) return;
    const uint64_t seq = h->lastSeq;
    const int32_t pid = h->pid;
    if (pid != producer_ || seq < lastSeen_) {
      fields_.clear();
      lastSeen_ = lastTaken_ = takenDepth_ = 0;
      producer_ = pid;
    }
    if (!seq || seq == lastSeen_) return;
    Field f;
    if (!read(seq, f) || h->pid != pid) return;
    lastSeen_ = seq, f.seenAt = now, f.pid = pid;
    fields_.push_back(std::move(f));
    if (fields_.size() > 6) fields_.erase(fields_.begin());
  }
  /* the field of a real frame that arrived at `at`, and how many game frames it is from the one before (0 = no prior);
     `interval` is the source's (seconds between real frames) */
  const Field *take(double at, double interval, float *steps) {
    *steps = 0.0f;
    takenDepth_ = 0, takenDepthOld_ = 0;
    const Field *pick = nullptr;
    for (const Field &f : fields_)
      if (f.seenAt <= at + 0.002 && (!pick || f.seq > pick->seq)) pick = &f;
    if (!pick || at - pick->seenAt > 1.5 * std::max(interval, 1.0 / 240.0)) {
      lastTaken_ = 0;
      return nullptr;
    }
    /* (3.2.22) the depth recorded with that field, and how many fields before it carry the same one (game_depth_reader.h):
       whether or not the field itself serves as a prior */
    const uint64_t before = lastTaken_;
    const uint64_t ns = monotonicNs();
    if (pick->depthSeq && pick->seq > before && pick->recordNs && pick->recordNs <= ns &&
        (ns - pick->recordNs) * 1e-9 <= std::min(0.2, 2.0 * std::max(interval, 1.0 / 240.0))) {
      takenDepth_ = pick->depthSeq, takenDepthOld_ = pick->depthAge;
      takenPid_ = pick->pid, takenPresents_ = pick->presents;
    }
    lastTaken_ = pick->seq;
    if (!before || pick->seq <= before || pick->seq - before > 3) return nullptr;
    *steps = (float)(pick->seq - before);
    return pick;
  }
  bool opened() const { return map_ != nullptr; }
  uint64_t seen() const { return lastSeen_; }
  /* (3.2.22) of the real frame take() was last asked about: the number of the depth the layer had recorded by its field
     (0 = no field, or no depth), and how many game frames that depth had already been the last one */
  uint64_t takenDepth(int32_t capturedPid, int *fieldsOld, uint64_t *presents = nullptr) const {
    *fieldsOld = takenDepthOld_;
    if (presents) *presents = takenPresents_;
    return capturedPid > 0 && takenPid_ == capturedPid ? takenDepth_ : 0;
  }

private:
#ifdef _WIN32
  /* a section cannot be made again under its name: its producer leaves the old one (magic at 0) for the next number */
  bool stale() const {
    const ShMotionHeader *h = (const ShMotionHeader *)map_;
    return !h || h->magic != SH_MOTION_MAGIC;
  }
  bool mapRegion() {
    name_ = shmName();
    for (unsigned n = 1; n <= shregion::kVersions; n++) {
      if (!region_.open(shregion::versioned(name_, n), true, SH_MOTION_HEADER)) continue;
      const ShMotionHeader *h = (const ShMotionHeader *)region_.data();
      if (h->magic == SH_MOTION_MAGIC) {
        map_ = region_.data(), size_ = (size_t)region_.size();
        return true;
      }
      region_.close();
    }
    return false;
  }
#else
  bool stale() const {
    /* the layer remade it (another game, or this one restarted): a new object under the same name */
    struct stat a{}, b{};
    return fd_ < 0 || fstat(fd_, &a) != 0 || stat(("/dev/shm" + name_).c_str(), &b) != 0 || a.st_ino != b.st_ino;
  }
  bool mapRegion() {
    name_ = shmName();
    fd_ = shm_open(name_.c_str(), O_RDWR, 0600);
    if (fd_ < 0) return false;
    struct stat st{};
    if (fstat(fd_, &st) != 0 || (size_t)st.st_size < SH_MOTION_HEADER) return false;
    size_ = (size_t)st.st_size;
    void *m = mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (m == MAP_FAILED) return false;
    map_ = (uint8_t *)m;
    return true;
  }
#endif
  void open() {
    close();
    if (!mapRegion()) return close();
    const ShMotionHeader *h = (const ShMotionHeader *)map_;
    if (h->magic != SH_MOTION_MAGIC || h->version != SH_MOTION_VERSION || h->slots != SH_MOTION_SLOTS ||
        h->slotSize < SH_MOTION_DATA + 8 || h->slotSize % 8 || h->slotSize > (size_ - SH_MOTION_HEADER) / SH_MOTION_SLOTS)
      return close();
  }
  void close() {
#ifdef _WIN32
    region_.close();
#else
    if (map_) munmap(map_, size_);
    if (fd_ >= 0) ::close(fd_);
#endif
    map_ = nullptr, fd_ = -1, size_ = 0;
    fields_.clear(), lastSeen_ = lastTaken_ = takenDepth_ = 0;
  }
  /* Use the preceding published slots even when the viewer skipped a poll. Missing history or two repeated
     numbers cannot prove that this map is within one game frame of the picture. */
  int depthAge(const ShMotionHeader *h, const ShMotionSlot &head) const {
    for (int age = 0; age < 2; ++age) {
      const uint64_t previous = head.seqBefore - (uint64_t)age - 1;
      if (!previous) return age;
      const uint8_t *s = map_ + shMotionSlotOffset(h, previous % SH_MOTION_SLOTS);
      if (__atomic_load_n((const uint64_t *)(s + h->slotSize - 8), __ATOMIC_ACQUIRE) != previous) return 2;
      ShMotionSlot prior;
      std::memcpy(&prior, s, sizeof prior);
      __atomic_thread_fence(__ATOMIC_ACQUIRE);
      if (__atomic_load_n((const uint64_t *)s, __ATOMIC_RELAXED) != previous || prior.seqBefore != previous) return 2;
      if (prior.depthSeq != head.depthSeq) return age;
      if (head.presents < prior.presents || head.presents - prior.presents > 1) return 2;
    }
    return 2;
  }
  bool read(uint64_t seq, Field &f) {
    const ShMotionHeader *h = (const ShMotionHeader *)map_;
    const uint8_t *slot = map_ + shMotionSlotOffset(h, seq % SH_MOTION_SLOTS);
    uint64_t after;
    std::memcpy(&after, slot + h->slotSize - 8, 8);
    if (after != seq) return false;
    ShMotionSlot head;
    std::memcpy(&head, slot, sizeof head);
    if (head.seqBefore != seq || head.fieldW == 0 || head.fieldH == 0 || head.fieldW > SH_MOTION_MAX_W || head.fieldH > SH_MOTION_MAX_H) return false;
    const size_t n = (size_t)head.fieldW * head.fieldH;
    if (n * 4 > h->slotSize - SH_MOTION_DATA - 8) return false;
    std::vector<uint16_t> raw(n * 2);
    std::memcpy(raw.data(), slot + SH_MOTION_DATA, n * 4);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    uint64_t before;
    std::memcpy(&before, slot, 8);
    if (before != seq) return false;   /* the card started on this slot again while it was read */
    f.seq = seq, f.presents = head.presents, f.depthSeq = head.depthSeq, f.recordNs = head.recordNs;
    if (head.depthSeq) f.depthAge = depthAge(h, head);
    f.renderW = head.renderW, f.renderH = head.renderH, f.w = head.fieldW, f.h = head.fieldH, f.format = head.sourceFormat, f.flags = head.flags;
    f.xy.resize(n * 2);
    for (size_t i = 0; i < n * 2; i++) f.xy[i] = halfToFloat(raw[i]);
    return true;
  }
  std::string name_;
#ifdef _WIN32
  shregion::Region region_;
#endif
  int fd_ = -1;
  uint8_t *map_ = nullptr;
  size_t size_ = 0;
  double lastOpen_ = -10.0;
  uint64_t lastSeen_ = 0, lastTaken_ = 0, takenDepth_ = 0;
  int takenDepthOld_ = 0;
  int32_t producer_ = 0, takenPid_ = 0;
  uint64_t takenPresents_ = 0;
  std::vector<Field> fields_;
};

}  // namespace gamemotion
