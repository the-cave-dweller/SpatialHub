/* Test of Weft (src/weft.h) without a window: it only computes on the card and reads the result back.
   What it measures: the milliseconds each real frame's analysis and each generated frame take, and how close the generated
   middle frame is to the real one that was left out (PSNR over R, G, B and SSIM over luminance), next to the plain blend of
   the two neighbours, which is what there is without a flow.

     weft_test synth WIDTH HEIGHT OUTDIR
         a drawn scene: a textured background that pans, a textured disc and a small fast square crossing it the other way
         (what they cover and uncover), and a still bar on top, like a game's HUD
     weft_test multi WIDTH HEIGHT OUTDIR [SPAN]
         (2.7.5) the same scene for the multipliers x2 to x6: a and b SPAN scene frames apart (2 by default, what synth leaves
         between them; 4 is a 30 fps source with the motion of a 15 fps one), each generated frame at k/x against the scene
         drawn at that moment and against the plain blend, and the time of each batch. OUTDIR gets the frames of x6
     weft_test ribs WIDTH HEIGHT OUTDIR [PERIOD PAIRS]
         (2.7.15) a ribbed knit drifting slowly (ribs PERIOD px apart at 1080 rows, 26 by default) and a fast hand with
         flexing fingers over it, 24 fps: x2, x4 and x6 over PAIRS pairs (8), measured apart over the hand and over the
         ribs, and the share of the ribs' flow that took the wrong rib. OUTDIR gets crops of a, the truth, Weft, the blend, b
     weft_test pan
         Check camera motion recovery requires two current depth maps and no game motion vectors.
     weft_test motion WIDTH HEIGHT OUTDIR [MULT]
         (3.1.4) a camera turning between two real frames: a panorama with a smooth sky, a textured ground and a row of
         pillars (a repeating pattern), a box that moves on its own, motion blur, and a still HUD on top (text, a map and a
         crosshair) that the game's vectors do not know about. The game's motion vectors are drawn with it (DLSS's way:
         render pixels at half the size, where each pixel was in the previous frame) and go through what the viewer does with
         them (src/game_motion.h). For turns of 2 to 15 % of the width per real frame, x MULT (8) between the two: each
         generated frame against the true one, for the plain blend, Weft as before 3.1.4, Weft with sources only inside their
         frame, and with the game's vectors as its prior. PSNR, the edge error (how far the generated frame's edges are from
         the true ones: a ghost doubles them), the HUD's PSNR and that of the strips the turn brings in and takes out. It also
         learns the vectors' units from the flow, as the viewer does, and fails if it learns the wrong ones, if the vectors
         make any turn worse or (3.2.16) if the still HUD, with the flow alone, is under 38 dB over the five turns. (3.2.22)
         And with the game's depth of each real frame, a quarter of the frame's size and WITHOUT the HUD in it, as a game
         gives it (alone and with the vectors), and with the HUD's mask stamped on it as the nearest thing (tried, not what
         the viewer does): it fails if the depth takes more than 1.5 dB from the still HUD. OUTDIR gets a crop of each way
         at the fastest turns
     weft_test edges WIDTH HEIGHT OUTDIR [MULT]
         (3.2.16) a night street while the camera turns, like a dark game: a dark wall with neon signs, a building's lit
         windows and wet asphalt go by behind a dark walker who hardly moves on the screen (with a thin arm that swings and a
         thin bright blade) and a car with a flat body driving the other way. For turns of 1, 2.5 and 5 % of the width per
         real frame, x MULT (6): each generated frame against the true one, for the plain blend, Weft, and Weft with the
         game's vectors (which do not have the arm's swing). Measured in the band around what moves in front (24 px at 1080
         rows): PSNR, the share of pixels off by more than 40, and the edges that are in the generated frame and not in the
         true one (torn outlines, patches read from the wrong place). It fails if Weft's false edges are more than 1.15 of
         the plain blend's or its share of pixels off more than half the blend's (3.2.14 did both: 1.27 and 0.53; 3.2.16
         1.07 and 0.47 at 1920x1080, 1.13 and 0.45 at 3840x2160).
         (3.2.22) And with a depth map of each real frame, drawn with the scene as a game's depth buffer is: alone and with
         the vectors, then worse and worse (a half, a quarter and an eighth of the frame's size, one sample of each block
         instead of its average, a frame late, in another scale than the map before it) to learn how bad a map still helps.
         It fails unless the vectors with the frame's own map draw at most 0.9 of the false edges of the vectors alone and
         leave at most 0.85 of the pixels off (measured 0.81 and 0.76 at both sizes), unless the map as a game's comes (a
         quarter by points, in another scale) draws at most 0.93 and leaves 0.85 (0.82 and 0.75; 0.88 and 0.76 at
         3840x2160), and unless a map a frame late is no worse than the vectors alone (0.95 and 0.80).
         OUTDIR gets crops around the walker and the car at each turn: a, the truth, the blend, Weft, with the vectors, with
         the depth, with both, with both and the map as a game's comes, b; and depth.png, the map of one frame.
         WEFT_FLOWDUMP=1 adds, for Weft, the vectors, the depth and both, the flow's error against the scene's own
         motion as flowerr-WAY-TURN.png (left the forward flow, right the backward one; red = off by more than 2 texels;
         the arm's swing is not in that truth, so the arm is always red)
     weft_test motionviewer WIDTH HEIGHT
         (3.1.4) FgVideo over a game with the game's vectors, as the viewer drives it: a slow turn, a fast one and calm, 26
         real frames a second at x8. Fails unless it learns the vectors' units from its own read-back flow, analyses with
         them, generates fewer frames in the fast turn and goes back to the multiplier once calm
     weft_test depthviewer WIDTH HEIGHT
         (3.2.22) FgVideo over a game that gives its vectors and its depth, as the viewer drives it (FgVideo::gameDepth): the
         street of `edges` turning, x2, with the vectors alone, with each frame's own depth map and with the map of the
         frame before. Fails unless FgVideo analyses with the maps when given them and only then, and unless the frame's own
         maps draw fewer false edges and leave fewer pixels off than the vectors alone
     weft_test depthfill WIDTH HEIGHT
         local filling at 60 fps on 165 Hz: map uploads, lateness and pair eligibility as originals wait and are promoted
     weft_test depthreader
         (3.2.22) no card: src/game_depth_reader.h against a depth region made here as the layer makes it: each format and
         either way round, which depth is read for a real frame (its own, the one a frame late, or none), what is not a
         depth, and the processor's time for one map
     weft_test clip RAWDIR FRAMES WIDTH HEIGHT OUTDIR [SAVE_FROM SAVE_COUNT]
         RAWDIR/001.rgba, 002.rgba...: every even frame is left out and generated from its two neighbours
     weft_test carry RAWDIR FRAMES WIDTH HEIGHT
         (2.7.5) the flow as the motion of a HISTORY (the neural pass in the viewer, src/neural_stage.h, which hands the network's
         previous answer on along it): for each frame and the one before, the flow's last two channels say where each texel
         came from; the frame before is read there and compared with the new one. Printed per pair: the mean difference
         with that carry and without it (0 to 255), and how many texels the carry leaves worse than not moving at all.
         The frames are given at the size the stage analyses them at (about 540 rows)
     weft_test compare WIDTH HEIGHT A.rgba B.rgba
         the two measures between two frames (to measure another generator's output with the same ruler)
     weft_test png WIDTH HEIGHT FILE.rgba...
         each raw frame as FILE.png next to it (another generator's output, to look at it)
     weft_test viewer-ring   (compare the two output paths byte for byte)
     weft_test viewer-x6 WIDTH HEIGHT HZ FPS [fifo|jit|mailbox]
         Measure one virtual second of full x6 video by reading five distinct, completed GPU images for every source pair.
     weft_test viewer-adaptive WIDTH HEIGHT HZ FPS [mailbox]
         Fill the display by the adaptive video route, alternating saved manual limits, including ratios above x6.
     weft_test viewer WIDTH HEIGHT [HZ FPS]
         FgVideo with Weft as the viewer drives it (src/fgvideo.h), on a device made by VkDev with no window: first in batches
         (x2: the frame halfway, against the true one), then filling to the refresh of a screen of HZ (75) from a source of FPS
         (30): the frame FgVideo gives for every refresh, against the drawn scene at that very moment
     weft_test offload WIDTH HEIGHT [HZ FPS]
         (2.6.20) the same drive with Weft's analysis on another card (src/weft_remote.h): each real frame's luminance goes to a
         second Vulkan device and its flow comes back. The frames FgVideo gives must be the ones it gives with the analysis on
         its own card, both when every flow is waited for and when none comes in time (it is then measured here). CARD2=name
         picks the second card; without it, a second device on the same card, which is how it runs on the CPU driver.
         (3.6.30) And the guard against fast motion (src/game_motion.h, Guard) over a game without vectors, x4: a camera
         turning 9 % of the width per real frame and then 1 %. It fails unless fewer frames are generated in the fast turn
         and the multiplier's count is back once calm, with the flow measured here, there from the first frame, there once
         the card answers with the turn already on, sent there in the middle of the turn, there with every flow late, and
         with Weft whole there
     weft_test share
         (2.6.20) whether two cards can share memory without the processor's: device groups, a buffer of one as a DMA-BUF into
         the other, and the same ordinary memory taken by both. It allocates 4 MB on each and draws nothing
     weft_test profile
         no card: what is kept of Weft in each game (src/weft_profile.h) is written and read back in the HOME given (a temporary
         one), and the launcher's question, whether MAKO stays out of a game, answers by the model alone
     weft_test route
         no card: what the viewer's generation does over a video and over a game (fgpacing::route, the decision the viewer
         follows): the engine, the multiplier, filling to the refresh and the way of presenting. Nothing in it depends on where
         the depth comes from, so Weft goes the same with the network, with the game's depth and in performance mode
     weft_test launch
         no card: how a game is launched (src/launch_decision.h), for every combination of who generates its frames, gamescope,
         its HDR, Neural Forge, an anticheat, MAKO installed or not, x0 allowed or not and what the game's own variables say
         about gamescope's layer. It fails if MAKO and gamescope's WSI layer ever meet, and on each rule it was written from
     weft_test pacing
         no card: the moments each generated frame is shown at (src/fg_pacing.h, what FgVideo follows), against a simulated
         screen presenting in FIFO and in Mailbox, for several sources, multipliers and refreshes. It fails if a picture
         ever goes back in time or stalls
     weft_test cadence
         (2.7.21) no card: the source's pace over its distinct frames and the beat each batch starts on (fgpacing::Cadence),
         for videos seen through a capture of 30 to 120 buffers a second, games, dropped frames and changes of rate, against
         2.7.5's median: the pace estimated, how evenly the pictures move, and how soon a new rate is followed
     weft_test latency
         Verify Weft Latency's local FIFO deadlines at the refresh boundaries, including fractional refresh rates.
     weft_test adaptive [TRACE]
         (3.0.12) no card: the adaptive target (fgpacing::Adaptive) over synthetic traces (a game varying from 40 to 90, hitches,
         menu pauses, fast-present bursts, 24/25/60 fps videos, and a closed loop where x3 costs the game frames) on 165 and
         75 Hz, FIFO, just in time and Mailbox, against fixed multipliers and «Refresco»; then each idea on its own. TRACE: a
         file of arrival moments (seconds, one a line) replayed instead
     weft_test mailbox
         (2.7.21) no card: the pictures presented a second in Mailbox (fgpacing::mailboxMay), real frames x N past the
         refresh, against 2.7.5's one per refresh
     weft_test smooth
         (3.0.22) no card: bars panning at constant speed, presented in FIFO (filled), just in time, the old Mailbox and
         Mailbox locked to the refresh (fgpacing::locked, LockWatch), against a compositor that latches before each refresh:
         the step's deviation in px, judder, pictures a second and delay, the worst of eight phases
   OUTDIR gets a, b, truth, own and blend of the saved frames (.rgba and .png) and flow.png, the flow Weft measured (the
   colour is the direction, its strength the speed).
   CARD=name picks the card (a part of its name; by default the first discrete one). WEFT_ROWS, WEFT_LEVEL, WEFT_POLISH,
   WEFT_SEEDS=0 (the narrow seeds) and WEFT_FILL=0 (no filling) are Weft::Options. WEFT_DEPTH=1 gives Weft the drawn scene's
   depth maps (synth only): its passes then go by depth too (weft.h, 3.2.22), and the generated frame's depth map is
   measured against the true one. */
#include "../src/weft.h"
#include "../src/game_motion.h"
#include "../src/fg_pacing.h"
#include "../src/fgvideo.h"
#include "../src/weft_profile.h"
#include "../src/launch_decision.h"
#include "../src/offload.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <thread>
#include <atomic>

/* mako.cpp, which fgvideo.cpp needs for MAKO FG's host, words its errors through the interface's language: here, as they are */
namespace idioma {
const char *tr(const char *text) { return text; }
}  // namespace idioma

namespace {
[[noreturn]] void die(const std::string &m) {
  std::fprintf(stderr, "ERROR: %s\n", m.c_str());
  std::exit(1);
}
#define VK(x)                                                                       \
  do {                                                                              \
    VkResult r_ = (x);                                                              \
    if (r_ != VK_SUCCESS) die(std::string(#x) + " = " + std::to_string((int)r_)); \
  } while (0)

double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

using Frame = std::vector<uint8_t>;

/* ---- the two measures ---- */
double psnr(const Frame &a, const Frame &b) {
  double sum = 0.0;
  size_t n = 0;
  for (size_t i = 0; i + 3 < a.size(); i += 4)
    for (int c = 0; c < 3; c++) {
      const double d = (double)a[i + c] - (double)b[i + c];
      sum += d * d, n++;
    }
  const double mse = sum / (double)std::max<size_t>(n, 1);
  return mse <= 1e-9 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / mse);
}
double ssim(const Frame &a, const Frame &b, int w, int h) {
  std::vector<float> la((size_t)w * h), lb((size_t)w * h);
  for (size_t i = 0; i < la.size(); i++) {
    la[i] = 0.299f * a[i * 4] + 0.587f * a[i * 4 + 1] + 0.114f * a[i * 4 + 2];
    lb[i] = 0.299f * b[i * 4] + 0.587f * b[i * 4 + 1] + 0.114f * b[i * 4 + 2];
  }
  const double c1 = 6.5025, c2 = 58.5225;
  double total = 0.0;
  long windows = 0;
  for (int y = 0; y + 8 <= h; y += 4)
    for (int x = 0; x + 8 <= w; x += 4) {
      double ma = 0, mb = 0, saa = 0, sbb = 0, sab = 0;
      for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
          const double p = la[(size_t)(y + j) * w + x + i], q = lb[(size_t)(y + j) * w + x + i];
          ma += p, mb += q, saa += p * p, sbb += q * q, sab += p * q;
        }
      ma /= 64, mb /= 64;
      const double va = saa / 64 - ma * ma, vb = sbb / 64 - mb * mb, cov = sab / 64 - ma * mb;
      total += ((2 * ma * mb + c1) * (2 * cov + c2)) / ((ma * ma + mb * mb + c1) * (va + vb + c2));
      windows++;
    }
  return total / (double)std::max(windows, 1L);
}

Frame load(const std::string &path, int w, int h) {
  Frame f((size_t)w * h * 4);
  std::ifstream in(path, std::ios::binary);
  if (!in || !in.read((char *)f.data(), (std::streamsize)f.size())) die("cannot read " + path);
  return f;
}
void save(const std::string &path, const Frame &f) {
  std::ofstream out(path, std::ios::binary);
  out.write((const char *)f.data(), (std::streamsize)f.size());
}
/* a PNG with no compression (stored deflate blocks): nothing to link, and these are only looked at */
void savePng(const std::string &path, const uint8_t *rgba, int w, int h) {
  static uint32_t table[256];
  if (!table[1])
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
  std::vector<uint8_t> raw;
  raw.reserve((size_t)h * ((size_t)w * 3 + 1));
  for (int y = 0; y < h; y++) {
    raw.push_back(0);
    for (int x = 0; x < w; x++) raw.insert(raw.end(), rgba + ((size_t)y * w + x) * 4, rgba + ((size_t)y * w + x) * 4 + 3);
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t s1 = 1, s2 = 0;
  for (size_t at = 0; at < raw.size();) {
    const size_t n = std::min<size_t>(65535, raw.size() - at);
    const uint8_t header[5] = {(uint8_t)(at + n == raw.size()), (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)~n, (uint8_t)(~n >> 8)};
    z.insert(z.end(), header, header + 5);
    z.insert(z.end(), raw.begin() + (long)at, raw.begin() + (long)(at + n));
    for (size_t i = at; i < at + n; i++) s1 = (s1 + raw[i]) % 65521, s2 = (s2 + s1) % 65521;
    at += n;
  }
  const uint32_t adler = (s2 << 16) | s1;
  for (int i = 3; i >= 0; i--) z.push_back((uint8_t)(adler >> (i * 8)));
  std::ofstream out(path, std::ios::binary);
  auto chunk = [&](const char *type, const std::vector<uint8_t> &data) {
    std::vector<uint8_t> c(type, type + 4);
    c.insert(c.end(), data.begin(), data.end());
    uint32_t crc = 0xffffffffu;
    for (uint8_t b : c) crc = table[(crc ^ b) & 0xff] ^ (crc >> 8);
    crc = ~crc;
    const uint32_t n = (uint32_t)data.size();
    const uint8_t length[4] = {(uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n};
    const uint8_t sum[4] = {(uint8_t)(crc >> 24), (uint8_t)(crc >> 16), (uint8_t)(crc >> 8), (uint8_t)crc};
    out.write((const char *)length, 4), out.write((const char *)c.data(), (std::streamsize)c.size()), out.write((const char *)sum, 4);
  };
  out.write("\x89PNG\r\n\x1a\n", 8);
  chunk("IHDR", {(uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w, (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8),
                 (uint8_t)h, 8, 2, 0, 0, 0});
  chunk("IDAT", z);
  chunk("IEND", {});
}
/* a frame, raw and as a picture */
void keep(const std::string &base, const Frame &f, int w, int h) {
  save(base + ".rgba", f);
  savePng(base + ".png", f.data(), w, h);
}
float halfToFloat(uint16_t v) {
  const int e = (v >> 10) & 31, m = v & 1023;
  const float f = e == 0 ? std::ldexp((float)m, -24) : e == 31 ? 0.0f : std::ldexp((float)(m + 1024), e - 25);
  return v & 0x8000 ? -f : f;
}
Frame blend(const Frame &a, const Frame &b) {
  Frame r(a.size());
  for (size_t i = 0; i < a.size(); i++) r[i] = (uint8_t)(((int)a[i] + (int)b[i] + 1) / 2);
  return r;
}
/* (2.7.5) the plain blend at t (what compose falls back to there) */
Frame blendAt(const Frame &a, const Frame &b, float t) {
  Frame r(a.size());
  for (size_t i = 0; i < a.size(); i++) r[i] = (uint8_t)std::lround((1.0f - t) * a[i] + t * b[i]);
  return r;
}

/* ---- the drawn scene ---- */
float hash(int x, int y, int seed) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float)((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}
float noise(float x, float y, int seed) {
  const float fx = std::floor(x), fy = std::floor(y);
  const int ix = (int)fx, iy = (int)fy;
  float tx = x - fx, ty = y - fy;
  tx = tx * tx * (3 - 2 * tx), ty = ty * ty * (3 - 2 * ty);
  const float a = hash(ix, iy, seed), b = hash(ix + 1, iy, seed), c = hash(ix, iy + 1, seed), d = hash(ix + 1, iy + 1, seed);
  return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
}
float texture(float x, float y, int seed) {
  return 0.5f * noise(x / 64, y / 64, seed) + 0.3f * noise(x / 16, y / 16, seed + 1) + 0.2f * noise(x / 5, y / 5, seed + 2);
}
/* `time` in frames; the sizes and speeds follow the height, so 4K moves twice the pixels of 1080p.
   `depth`: its depth map too, near = bright: the bar on the screen's plane, the square, the disc and the background far */
Frame scene(int w, int h, float time, Frame *depth = nullptr) {
  Frame f((size_t)w * h * 4);
  if (depth) depth->assign((size_t)w * h * 4, 255);
  const float s = (float)h / 1080.0f;
  const float panX = 7.0f * s * time, panY = 2.0f * s * time;
  const float discX = 0.30f * w + 26.0f * s * time, discY = 0.55f * h - 6.0f * s * time, discR = 0.17f * h;
  const float boxX = 0.75f * w - 44.0f * s * time, boxY = 0.30f * h + 10.0f * s * time, boxR = 0.045f * h;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      float r, g, b, z;
      const float dx = x + 0.5f - discX, dy = y + 0.5f - discY;
      const float bx = std::fabs(x + 0.5f - boxX), by = std::fabs(y + 0.5f - boxY);
      if (y < (int)(0.06f * h)) {   /* the still bar */
        const bool mark = ((int)(x / (24 * s)) % 3 == 0) && y > (int)(0.015f * h) && y < (int)(0.045f * h);
        r = g = b = mark ? 0.92f : 0.12f, z = 1.0f;
      } else if (bx < boxR && by < boxR) {
        const float v = texture((x - boxX) / s * 2 + 500, (y - boxY) / s * 2 + 500, 31);
        r = 0.9f * v + 0.1f, g = 0.25f + 0.3f * v, b = 0.15f, z = 0.8f;
      } else if (dx * dx + dy * dy < discR * discR) {
        const float v = texture(dx / s + 900, dy / s + 900, 17);
        r = 0.15f + 0.3f * v, g = 0.35f + 0.6f * v, b = 0.95f * v + 0.05f, z = 0.6f;
      } else {
        z = 0.15f + 0.2f * (float)y / (float)h;
        const float u = (x + panX) / s, v2 = (y + panY) / s;
        const float v = texture(u, v2, 3);
        const bool tile = (((int)std::floor(u / 96) + (int)std::floor(v2 / 96)) & 1) != 0;
        r = v * (tile ? 0.95f : 0.6f), g = v * 0.8f, b = 0.25f + 0.5f * (1 - v);
      }
      uint8_t *p = &f[((size_t)y * w + x) * 4];
      p[0] = (uint8_t)std::lround(std::min(1.0f, r) * 255), p[1] = (uint8_t)std::lround(std::min(1.0f, g) * 255);
      p[2] = (uint8_t)std::lround(std::min(1.0f, b) * 255), p[3] = 255;
      if (depth) {
        uint8_t *d = &(*depth)[((size_t)y * w + x) * 4];
        d[0] = d[1] = d[2] = (uint8_t)std::lround(z * 255);
      }
    }
  return f;
}

/* ---- Vulkan, with no window ---- */
struct Gpu {
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice phys = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  uint32_t family = 0;
  VkQueue queue = VK_NULL_HANDLE;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer cb = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;
};
uint32_t memoryType(Gpu &g, uint32_t bits, VkMemoryPropertyFlags wanted) {
  VkPhysicalDeviceMemoryProperties mp;
  vkGetPhysicalDeviceMemoryProperties(g.phys, &mp);
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
    if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
  die("no memory type");
}
void open(Gpu &g) {
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_2;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  VK(vkCreateInstance(&ici, nullptr, &g.instance));
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(g.instance, &n, nullptr);
  std::vector<VkPhysicalDevice> all(n);
  vkEnumeratePhysicalDevices(g.instance, &n, all.data());
  const char *wanted = std::getenv("CARD");
  for (VkPhysicalDevice p : all) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(p, &props);
    const bool match = wanted ? std::strstr(props.deviceName, wanted) != nullptr : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    if (match && !g.phys) {
      g.phys = p;
      std::printf("card: %s\n", props.deviceName);
    }
  }
  if (!g.phys) die("the card is not there");
  uint32_t nq = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(g.phys, &nq, nullptr);
  std::vector<VkQueueFamilyProperties> qs(nq);
  vkGetPhysicalDeviceQueueFamilyProperties(g.phys, &nq, qs.data());
  for (uint32_t i = 0; i < nq; i++)
    if (qs[i].queueFlags & VK_QUEUE_COMPUTE_BIT) {
      g.family = i;
      break;
    }
  const float priority = 1.0f;
  VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex = g.family, qci.queueCount = 1, qci.pQueuePriorities = &priority;
  VkPhysicalDeviceFeatures has{}, features{};
  vkGetPhysicalDeviceFeatures(g.phys, &has);
  features.shaderStorageImageExtendedFormats = has.shaderStorageImageExtendedFormats;
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.queueCreateInfoCount = 1, dci.pQueueCreateInfos = &qci, dci.pEnabledFeatures = &features;
  VK(vkCreateDevice(g.phys, &dci, nullptr, &g.device));
  vkGetDeviceQueue(g.device, g.family, 0, &g.queue);
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = g.family;
  VK(vkCreateCommandPool(g.device, &pci, nullptr, &g.pool));
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = g.pool, cai.commandBufferCount = 1;
  VK(vkAllocateCommandBuffers(g.device, &cai, &g.cb));
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VK(vkCreateFence(g.device, &fci, nullptr, &g.fence));
}
void begin(Gpu &g) {
  VK(vkResetCommandBuffer(g.cb, 0));
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  VK(vkBeginCommandBuffer(g.cb, &bi));
}
/* submits and waits; the seconds it took */
double finish(Gpu &g) {
  VK(vkEndCommandBuffer(g.cb));
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1, si.pCommandBuffers = &g.cb;
  const double t0 = now();
  VK(vkQueueSubmit(g.queue, 1, &si, g.fence));
  VK(vkWaitForFences(g.device, 1, &g.fence, VK_TRUE, 10000000000ull));
  const double t1 = now();
  VK(vkResetFences(g.device, 1, &g.fence));
  return t1 - t0;
}
struct Image {
  VkImage image;
  VkDeviceMemory memory;
  VkImageView view;
};
Image frameImage(Gpu &g, int w, int h) {
  Image r{};
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D, ci.format = VK_FORMAT_R8G8B8A8_UNORM, ci.extent = {(uint32_t)w, (uint32_t)h, 1};
  ci.mipLevels = 1, ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  VK(vkCreateImage(g.device, &ci, nullptr, &r.image));
  VkMemoryRequirements mr;
  vkGetImageMemoryRequirements(g.device, r.image, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size, ai.memoryTypeIndex = memoryType(g, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  VK(vkAllocateMemory(g.device, &ai, nullptr, &r.memory));
  VK(vkBindImageMemory(g.device, r.image, r.memory, 0));
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = r.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = ci.format, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VK(vkCreateImageView(g.device, &vi, nullptr, &r.view));
  return r;
}
struct Staging {
  VkBuffer buffer;
  VkDeviceMemory memory;
  void *bytes;
};
Staging staging(Gpu &g, VkDeviceSize size) {
  Staging r{};
  VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  ci.size = size, ci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VK(vkCreateBuffer(g.device, &ci, nullptr, &r.buffer));
  VkMemoryRequirements mr;
  vkGetBufferMemoryRequirements(g.device, r.buffer, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size;
  ai.memoryTypeIndex = memoryType(g, mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  VK(vkAllocateMemory(g.device, &ai, nullptr, &r.memory));
  VK(vkBindBufferMemory(g.device, r.buffer, r.memory, 0));
  VK(vkMapMemory(g.device, r.memory, 0, size, 0, &r.bytes));
  return r;
}
VkImageMemoryBarrier barrier(VkImage image, VkImageLayout from, VkAccessFlags src, VkAccessFlags dst) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = src, b.dstAccessMask = dst, b.oldLayout = from, b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.image = image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  return b;
}

struct Bench {
  Gpu g;
  int w = 0, h = 0, dw = 0, dh = 0;   /* the frames' size and the depth maps' */
  Image in[2], depthIn[2];
  Staging stage;
  Weft fg;
  bool first = true, guided = false;
  std::vector<double> analysis, generate;

  /* `depthW` x `depthH`: the depth maps' size (the frame's by default); `depthOutputs`: Weft also makes each generated frame's map */
  void start(int width, int height, bool withDepth = false, uint32_t outputs = 1, int depthW = 0, int depthH = 0, bool depthOutputs = true) {
    w = width, h = height, guided = withDepth;
    dw = depthW > 0 ? depthW : w, dh = depthH > 0 ? depthH : h;
    open(g);
    for (Image &i : in) i = frameImage(g, w, h);
    if (guided)
      for (Image &i : depthIn) i = frameImage(g, dw, dh);
    // The motion prior can exceed the frame on small regression fixtures.
    stage = staging(g, std::max({VkDeviceSize(w) * h, VkDeviceSize(dw) * dh, VkDeviceSize(Weft::kPriorW) * Weft::kPriorH}) * 8);
    Weft::Options o;
    if (const char *e = std::getenv("WEFT_ROWS")) o.analysisRows = std::atoi(e);
    if (const char *e = std::getenv("WEFT_LEVEL")) o.flowLevel = std::atoi(e);
    if (const char *e = std::getenv("WEFT_POLISH")) o.polish = std::atoi(e);
    if (const char *e = std::getenv("WEFT_SEEDS")) o.wideSeeds = std::atoi(e) != 0;
    if (const char *e = std::getenv("WEFT_FILL")) o.fill = std::atoi(e) != 0;
    const VkImageView views[2] = {in[0].view, in[1].view};
    Weft::Depth depth;
    depth.views[0] = depthIn[0].view, depth.views[1] = depthIn[1].view, depth.w = dw, depth.h = dh, depth.outputs = depthOutputs;
    std::string err;
    if (!fg.init(g.phys, g.device, w, h, views, outputs, o, &err, guided ? &depth : nullptr)) die(err);
    std::printf("frame %dx%d · flow %dx%d · %d pyramid levels · %d polish round(s) · %s seeds · %s\n", w, h, fg.flowWidth(), fg.flowHeight(),
                fg.levels(), o.polish, o.wideSeeds ? "3x3" : "2x2", !o.fill ? "no filling" : guided ? "filling guided by depth" : "filling guided by luminance");
  }
  void upload(const Frame &f, int which, bool depth = false) {
    const Image &to = depth ? depthIn[which] : in[which];
    std::memcpy(stage.bytes, f.data(), f.size());
    begin(g);
    VkImageMemoryBarrier pre = barrier(to.image, first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)(depth ? dw : w), (uint32_t)(depth ? dh : h), 1};
    vkCmdCopyBufferToImage(g.cb, stage.buffer, to.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    VkImageMemoryBarrier post = barrier(to.image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
  }
  Frame download(VkImage image, int width, int height) {
    begin(g);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)width, (uint32_t)height, 1};
    vkCmdCopyImageToBuffer(g.cb, image, VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    finish(g);
    Frame out((size_t)width * height * 4);
    std::memcpy(out.data(), stage.bytes, out.size());
    return out;
  }
  /* pass 5b's verdict on the last generated frame's pair: the share of the flow that agrees, the change of luminance, what is
     left besides it, and how much the flow is followed */
  std::array<float, 4> scene(int column = 0) {
    begin(g);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {1, 1, 1};
    c.imageOffset.x = column;
    vkCmdCopyImageToBuffer(g.cb, fg.sceneImage(), VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    finish(g);
    const uint16_t *half = (const uint16_t *)stage.bytes;
    return {halfToFloat(half[0]), halfToFloat(half[1]), halfToFloat(half[2]), halfToFloat(half[3])};
  }
  /* (3.2.16) pass 5c's answer for the last analysis: what each of its windows does, forward and backward, in fractions of the picture */
  std::vector<float> regions() {
    begin(g);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)Weft::kRegions, 2u * (uint32_t)Weft::kRegions, 1};
    vkCmdCopyImageToBuffer(g.cb, fg.regionsImage(), VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    finish(g);
    const uint16_t *half = (const uint16_t *)stage.bytes;
    std::vector<float> out((size_t)Weft::kRegions * Weft::kRegions * 8);
    for (size_t i = 0; i < out.size(); i++) out[i] = halfToFloat(half[i]);
    return out;
  }
  /* the flow of the last analysis as a picture: the colour is the direction, its strength the speed (full at 4 % of the width) */
  void saveFlow(const std::string &path) {
    const int fw = fg.flowWidth(), fh = fg.flowHeight();
    begin(g);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)fw, (uint32_t)fh, 1};
    vkCmdCopyImageToBuffer(g.cb, fg.flowImage(), VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    finish(g);
    const uint16_t *half = (const uint16_t *)stage.bytes;
    Frame picture((size_t)fw * fh * 4, 255);
    for (int i = 0; i < fw * fh; i++) {
      const float x = halfToFloat(half[i * 4]), y = halfToFloat(half[i * 4 + 1]);
      const float speed = std::min(1.0f, std::sqrt(x * x + y * y) / (0.04f * (float)fw)), angle = std::atan2(y, x);
      for (int k = 0; k < 3; k++)
        picture[(size_t)i * 4 + k] = (uint8_t)std::lround(255.0f * (1.0f - speed + speed * (0.5f + 0.5f * std::cos(angle - 2.0944f * (float)k))));
    }
    savePng(path, picture.data(), fw, fh);
  }
  /* the frame halfway between a and b; `repeat` runs measure the time. With depth maps, the halfway one comes out in `depthOut` */
  Frame middle(const Frame &a, const Frame &b, int repeat, const Frame *depthA = nullptr, const Frame *depthB = nullptr, Frame *depthOut = nullptr) {
    upload(a, 0);
    if (guided && depthA) upload(*depthA, 0, true);
    if (first) {
      upload(b, 1);
      if (guided && depthB) upload(*depthB, 1, true);
    }
    first = false;
    begin(g);
    fg.recordAnalysis(g.cb, 0, true);   /* a's pyramid, as when it arrived */
    finish(g);
    upload(b, 1);
    if (guided && depthB) upload(*depthB, 1, true);
    for (int i = 0; i < repeat; i++) {
      begin(g);
      fg.recordAnalysis(g.cb, 1, true);
      const double ta = finish(g);
      begin(g);
      fg.recordGenerate(g.cb, 1, 0.5f, 0);
      const double tg = finish(g);
      if (i > 0 || repeat == 1) analysis.push_back(ta * 1000), generate.push_back(tg * 1000);
    }
    if (depthOut && fg.hasDepth()) *depthOut = download(fg.depthOutput(0), dw, dh);
    return download(fg.output(0), w, h);
  }
  /* (2.7.5) the frames of a multiplier between a and b: generated `mult - 1`, at 1/mult, 2/mult... as FgVideo's batch does,
     all in one command buffer like the viewer's. `repeat` runs measure the time of the analysis and of the whole batch */
  std::vector<Frame> batch(const Frame &a, const Frame &b, int mult, int repeat, double *batchMs) {
    upload(a, 0);
    if (first) upload(b, 1);
    first = false;
    begin(g);
    fg.recordAnalysis(g.cb, 0, true);
    finish(g);
    upload(b, 1);
    std::vector<double> took;
    for (int i = 0; i < repeat; i++) {
      begin(g);
      fg.recordAnalysis(g.cb, 1, true);
      const double ta = finish(g);
      begin(g);
      for (int k = 1; k < mult; k++) fg.recordGenerate(g.cb, 1, (float)k / (float)mult, (uint32_t)(k - 1));
      const double tg = finish(g);
      if (i > 0 || repeat == 1) analysis.push_back(ta * 1000), took.push_back(tg * 1000);
    }
    std::sort(took.begin(), took.end());
    if (batchMs) *batchMs = took.empty() ? 0.0 : took[took.size() / 2];
    std::vector<Frame> out;
    for (int k = 1; k < mult; k++) out.push_back(download(fg.output((uint32_t)(k - 1)), w, h));
    return out;
  }
  /* (3.1.4) the game's prior (RGBA16F, Weft::kPriorW x kPriorH) into Weft's image, after Weft gave its images their layout */
  void uploadPrior(const std::vector<uint16_t> &prior) {
    std::memcpy(stage.bytes, prior.data(), prior.size() * 2);
    begin(g);
    fg.recordFirst(g.cb);
    VkImageMemoryBarrier pre = barrier(fg.priorImage(), VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)Weft::kPriorW, (uint32_t)Weft::kPriorH, 1};
    vkCmdCopyBufferToImage(g.cb, stage.buffer, fg.priorImage(), VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    VkImageMemoryBarrier post = barrier(fg.priorImage(), VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
  }
  /* (3.1.4) a coarse level's flow, as floats (what FgVideo reads back to learn the vectors' units) */
  std::vector<float> coarseFlow(int *lw, int *lh) {
    const int l = fg.coarseLevel();
    *lw = fg.levelWidth(l), *lh = fg.levelHeight(l);
    begin(g);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)*lw, (uint32_t)*lh, 1};
    vkCmdCopyImageToBuffer(g.cb, fg.levelFlow(l), VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    finish(g);
    std::vector<float> flow((size_t)*lw * *lh * 4);
    const uint16_t *half = (const uint16_t *)stage.bytes;
    for (size_t i = 0; i < flow.size(); i++) flow[i] = halfToFloat(half[i]);
    return flow;
  }
  /* (3.1.4) batch() with the game's prior for the pair (nullptr = none): the analysis of b with it, `repeat` times.
     (3.2.22) `depthA` and `depthB`: each frame's depth map, for a bench started with depth (without them, a pair that came
     without maps: by the picture alone) */
  std::vector<Frame> batchWith(const Frame &a, const Frame &b, int mult, const std::vector<uint16_t> *prior, int repeat, double *analysisMs, double *batchMs,
                               const Frame *depthA = nullptr, const Frame *depthB = nullptr, bool currentA = true, bool currentB = true) {
    upload(a, 0);
    if (guided && depthA) upload(*depthA, 0, true);
    if (first) {
      upload(b, 1);
      if (guided) upload(depthB ? *depthB : Frame((size_t)dw * dh * 4, 0), 1, true);
    }
    first = false;
    fg.usePrior(false);
    fg.useDepth(guided && depthA, 0, currentA);
    begin(g);
    fg.recordAnalysis(g.cb, 0, true);
    finish(g);
    upload(b, 1);
    if (guided && depthB) upload(*depthB, 1, true);
    fg.useDepth(guided && depthB, 0, currentB);
    if (prior) uploadPrior(*prior);
    fg.usePrior(prior != nullptr);
    std::vector<double> ta, tb;
    for (int i = 0; i < repeat; i++) {
      begin(g);
      fg.recordAnalysis(g.cb, 1, true);
      ta.push_back(finish(g) * 1000);
      begin(g);
      for (int k = 1; k < mult; k++) fg.recordGenerate(g.cb, 1, (float)k / (float)mult, (uint32_t)(k - 1));
      tb.push_back(finish(g) * 1000);
    }
    fg.usePrior(false);
    std::sort(ta.begin(), ta.end()), std::sort(tb.begin(), tb.end());
    if (analysisMs) *analysisMs = ta[ta.size() / 2];
    if (batchMs) *batchMs = tb[tb.size() / 2];
    std::vector<Frame> out;
    for (int k = 1; k < mult; k++) out.push_back(download(fg.output((uint32_t)(k - 1)), w, h));
    return out;
  }
  /* the last analysis's flow as floats (RGBA16F, flowWidth x flowHeight) */
  std::vector<float> lastFlow() {
    const int fw = fg.flowWidth(), fh = fg.flowHeight();
    begin(g);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)fw, (uint32_t)fh, 1};
    vkCmdCopyImageToBuffer(g.cb, fg.flowImage(), VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    finish(g);
    const uint16_t *half = (const uint16_t *)stage.bytes;
    std::vector<float> flow((size_t)fw * fh * 4);
    for (size_t i = 0; i < flow.size(); i++) flow[i] = halfToFloat(half[i]);
    return flow;
  }
  /* (2.7.5) the flow from `a` to `b` as Weft leaves it (RGBA16F, flowWidth x flowHeight): b's analysis against a */
  std::vector<float> flowBetween(const Frame &a, const Frame &b) {
    upload(a, 0);
    if (first) upload(b, 1);
    first = false;
    begin(g);
    fg.recordAnalysis(g.cb, 0, true);
    finish(g);
    upload(b, 1);
    begin(g);
    fg.recordAnalysis(g.cb, 1, true);
    analysis.push_back(finish(g) * 1000);
    const int fw = fg.flowWidth(), fh = fg.flowHeight();
    begin(g);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)fw, (uint32_t)fh, 1};
    vkCmdCopyImageToBuffer(g.cb, fg.flowImage(), VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    finish(g);
    const uint16_t *half = (const uint16_t *)stage.bytes;
    std::vector<float> flow((size_t)fw * fh * 4);
    for (size_t i = 0; i < flow.size(); i++) flow[i] = halfToFloat(half[i]);
    return flow;
  }
  void times() {
    auto median = [](std::vector<double> v) {
      std::sort(v.begin(), v.end());
      return v.empty() ? 0.0 : v[v.size() / 2];
    };
    auto worst = [](std::vector<double> v) {
      std::sort(v.begin(), v.end());
      return v.empty() ? 0.0 : v[v.size() * 95 / 100];
    };
    std::printf("time per real frame (analysis): median %.2f ms, p95 %.2f · per generated frame: median %.2f ms, p95 %.2f · x2 total %.2f ms\n",
                median(analysis), worst(analysis), median(generate), worst(generate), median(analysis) + median(generate));
  }
};

/* ---- the pace, with no card: what the viewer's loop does with FgVideo's plan, against a screen ----
   A source of `fps` frames, generated up to x`mult`, on a screen of `hz`. The loop turns as the way of presenting lets it:
   in FIFO once per refresh (the present call waits), in Mailbox whenever it is done (a turn costs `cost`) but drawing at
   most once per refresh (fgpacing::nextTurn), and the screen shows at each refresh the last picture drawn before it.
   Each picture is known by its moment in the source (the real frame j is j / fps; the generated one i of its batch, the
   fraction of the way from j - 1). Checked: that moment never goes back, it never falls more than the batch's delay plus
   two refreshes behind, and with a screen fast enough every frame of every batch gets a refresh. */
struct Paced {
  long refreshes = 0, shown = 0, missed = 0, backwards = 0;
  double worstLag = 0.0;
  /* (2.7.5) how unevenly the picture moves: at each refresh it should advance by one refresh of the source's time. The root
     mean square of what it advances by less that, over the refresh (0 = as even as the screen allows; a picture held for
     two refreshes is 1 there and 1 at the next one) */
  double judder = 0.0;
  double meanLag = 0.0;   /* (2.7.5) how far behind the source the picture on screen is, on average (its moment against the refresh) */
};
/* `byPlace`: ShaderBeam by itself, where the screen's refreshes come in groups of `mult` per real frame and each one
   takes the slot of its place in the group (fgpacing::slotOfPlace), with no clock */
Paced pace(fgpacing::Present present, double fps, int mult, double hz, double cost, double seconds, bool byPlace = false) {
  Paced r;
  const double interval = 1.0 / fps, refresh = 1.0 / hz;
  std::vector<fgpacing::Slot> plan;
  long batch = 0, taken = 0;   /* the real frame the plan belongs to, and how many arrived */
  double drawn = -1.0, before = -1.0, turn = 0.0, lastDraw = -1.0;
  std::vector<char> seen;
  long seenBatch = -1;
  size_t place = 0;
  long steps = 0, lags = 0;
  uint32_t noise = 12345;
  /* the screen has a refresh for every frame, with room to spare, and the way of presenting drops none: then none may be lost.
     Mailbox is «the newest wins»: a frame may go without its refresh there, and it is only counted */
  const bool enough = (hz >= fps * (double)mult * 1.05 && present == fgpacing::Present::Fifo) || byPlace;
  for (long tick = 1; (double)tick * refresh < seconds; tick++) {
    const double vblank = (double)tick * refresh;
    /* the loop's turns up to this refresh */
    while (turn < vblank) {
      const double now = turn;
      /* a real frame arrived (with a little jitter in its arrival, as a capture has; by place, the source keeps the screen's beat) */
      noise = noise * 1664525u + 1013904223u;
      const double jitter = byPlace ? 0.0 : 0.0015 * (double)(noise >> 16) / 65535.0;
      bool fresh = false;
      while ((double)(taken + 1) * interval + jitter <= now + 1e-7) {
        taken++, fresh = true;
        if (taken > 1) plan = fgpacing::plan(now, interval, mult - 1), batch = taken;
      }
      place = fresh ? 0 : place + 1;
      const bool may = present == fgpacing::Present::Fifo || lastDraw < 0.0 || now >= fgpacing::nextTurn(lastDraw, hz) - 1e-9;
      if (!plan.empty() && may) {
        const fgpacing::Slot &slot = plan[byPlace ? fgpacing::slotOfPlace(plan, place) : fgpacing::slotAt(plan, fgpacing::lookAt(present, now, hz, true))];
        drawn = slot.frame < 0 ? (double)batch * interval : ((double)(batch - 1) + (double)(slot.frame + 1) / (double)mult) * interval;
        lastDraw = now;
        if (batch != seenBatch) {
          if (seenBatch >= 0)
            for (char c : seen) r.missed += c ? 0 : 1;
          seen.assign((size_t)mult, 0), seenBatch = batch;
        }
        seen[(size_t)(slot.frame < 0 ? mult - 1 : slot.frame)] = 1;
      }
      /* FIFO: the present call returns at the next refresh. Mailbox: the turn's own cost, or a short nap when held back */
      turn = present == fgpacing::Present::Fifo ? vblank + 1e-6 : now + (may ? cost : 0.0004);
    }
    if (drawn < 0.0) continue;
    r.refreshes++;
    if (drawn != before) r.shown++;
    if (drawn < before - 1e-9) r.backwards++;
    if (vblank > 1.0 && before >= 0.0) {
      const double off = (drawn - before - refresh) / refresh;
      r.judder += off * off, steps++;
    }
    before = drawn;
    if (vblank > 1.0) r.worstLag = std::max(r.worstLag, vblank - drawn), r.meanLag += vblank - drawn, lags++;
  }
  if (!enough) r.missed = -r.missed;   /* some may go, and it is no failure */
  r.judder = steps ? std::sqrt(r.judder / (double)steps) : 0.0;
  r.meanLag = lags ? r.meanLag / (double)lags : 0.0;
  return r;
}
int repeats();

int pacing() {
  /* Rodolfo's two screens: the Odyssey at 165 Hz and the 4:3 CRT at 75 Hz (FIFO, and ShaderBeam by its refreshes); and the usual 60 and 120 */
  const struct {
    double fps;
    int mult;
    double hz;
    bool byPlace;
  } cases[] = {{37.5, 2, 75, false}, {37.5, 2, 75, true}, {25, 3, 75, false}, {25, 3, 75, true}, {30, 2, 75, false}, {24, 3, 75, false},
               {45, 2, 75, false},   {60, 2, 75, false},  {82.5, 2, 165, false}, {82.5, 2, 165, true}, {60, 2, 165, false}, {55, 3, 165, true},
               {48, 3, 165, false},  {30, 4, 165, false}, {24, 4, 165, false},  {60, 3, 165, false},  {24, 2, 60, false},  {30, 2, 60, false},
               {48, 2, 120, false},  {60, 2, 120, false},
               /* (2.7.5) x5 and x6: a low source on the Odyssey's 165 Hz, and a fast one the screen caps */
               {27.5, 6, 165, false}, {25, 6, 165, false}, {30, 6, 165, false}, {33, 5, 165, false}, {30, 5, 165, false}, {72, 6, 165, false}, {22, 6, 165, false}};
  bool bad = false;
  std::printf("source x mult on screen  | way              | pictures/s | frames with no refresh | went back | judder | mean delay | worst delay (limit)\n");
  for (const auto &c : cases)
    for (int way = 0; way < (c.byPlace ? 1 : 2); way++) {
      const fgpacing::Present present = way ? fgpacing::Present::Mailbox : fgpacing::Present::Fifo;
      const double seconds = 20.0;
      const Paced r = pace(present, c.fps, c.mult, c.hz, 0.0021, seconds, c.byPlace);
      /* the batch runs (mult - 1) / mult of an interval behind, a frame may wait a whole interval for the next one to be
         generated against, and a picture drawn is seen up to two refreshes later */
      const double limit = (1.0 + (double)(c.mult - 1) / (double)c.mult) / c.fps + 2.0 / c.hz + 0.002;
      const bool failed = r.backwards > 0 || r.worstLag > limit || r.missed > 0;
      bad = bad || failed;
      char missed[48];
      if (r.missed < 0) std::snprintf(missed, sizeof missed, "%ld (allowed)", -r.missed);
      else std::snprintf(missed, sizeof missed, "%ld", r.missed);
      std::printf("%5.1f x%d on %5.1f Hz    | %-16s | %10.1f | %22s | %9ld | %6.2f | %7.1f ms | %.1f ms (%.1f)%s\n", c.fps, c.mult, c.hz,
                  c.byPlace ? "FIFO, by place" : way ? "Mailbox" : "FIFO", (double)r.shown / seconds, missed, r.backwards, r.judder, r.meanLag * 1000.0, r.worstLag * 1000.0,
                  limit * 1000.0, failed ? "  FAILED" : "");
    }
  /* filling to the refresh, what a CRT gets: fgpacing::Filler as FgVideo drives it, against a FIFO screen. The loop turns once
     per refresh (the turn starts a little after it, never at the same moment twice), takes the real frames that came, and asks
     for the frame of its refresh. Checked after the first two seconds: every refresh got a frame of its own, no frame was
     shown twice and none went back, and the picture advanced by the same step at every refresh */
  const struct {
    double fps, hz;
    int every;   /* a frame for each refresh, or for one in so many (a target of half the screen's rate) */
  } fills[] = {{30, 75, 1}, {37.5, 75, 1}, {45, 75, 1}, {60, 75, 1}, {24, 75, 1}, {50, 75, 1}, {37.4, 75, 1},
               {30, 60, 1}, {48, 85, 1}, {60, 165, 1}, {90, 165, 1}, {48, 165, 2}, {60, 165, 2},
               /* Explicit refresh target at the same input rates as the batch tests above. */
               {30, 165, 1}, {33, 165, 1}, {27.5, 165, 1}, {72, 165, 1}};
  std::printf("\nfilling to the refresh (FIFO) | real + generated per s | refreshes without a new frame | went back | uneven steps (worst) | judder | mean delay | delay\n");
  for (const auto &c : fills) {
    fgpacing::Filler filler;
    const double interval = 1.0 / c.fps, refresh = 1.0 / c.hz, step = (double)c.every * refresh / interval, seconds = 20.0;
    long taken = 0, stale = 0, backwards = 0, uneven = 0, reals = 0, made = 0, counted = 0, between = 0;
    double before = -1e9, worstStep = 0.0, worstLag = 0.0, judder = 0.0, lagSum = 0.0, shownPlace = -1.0;
    long judged = 0;
    uint32_t noise = 777;
    for (long tick = 1; (double)tick * refresh < seconds; tick++) {
      noise = noise * 1664525u + 1013904223u;
      const double now = (double)tick * refresh + 0.0002 + 0.0006 * (double)(noise >> 16) / 65535.0;
      noise = noise * 1664525u + 1013904223u;
      const double jitter = 0.0015 * (double)(noise >> 16) / 65535.0;
      while ((double)(taken + 1) * interval + jitter <= now) taken++, filler.arrived(now);
      if (!filler.fills(c.hz / (double)c.every)) continue;
      const fgpacing::Filler::Turn t = filler.turn(now, c.hz, c.every);
      if (now < 2.0) {
        before = t.fresh ? t.place : before;
        continue;
      }
      counted++;
      /* with a frame for one refresh in `every`, the others keep it: only its own refreshes are looked at */
      if (c.every > 1 && !t.fresh) {
        between++;
        continue;
      }
      if (!t.fresh || t.place <= before + 1e-6) stale++;
      {   /* (2.7.5) the same judder and delay as the batches above: the picture is on screen at the next refresh */
        const double place = t.fresh ? t.place : shownPlace;
        if (shownPlace >= 0.0) {
          const double off = ((place - shownPlace) * interval - refresh) / refresh;
          judder += off * off, lagSum += std::ceil(now / refresh) * refresh - (place + 1.0) * interval, judged++;
        }
        shownPlace = place;
      }
      if (t.fresh && t.place < before - 1e-6) backwards++;
      if (t.fresh) {
        const double off = std::fabs(t.place - before - step) / step;
        worstStep = std::max(worstStep, off);
        if (off > 0.12) uneven++;
        (t.kind == fgpacing::Filler::Between ? made : reals)++;
        /* frame n of the source is the one that arrived at (n + 1) * interval */
        worstLag = std::max(worstLag, now - (t.place + 1.0) * interval);
        before = t.place;
      }
    }
    const bool failed = stale > 0 || backwards > 0 || uneven > 0 || counted < (long)((seconds - 2.1) * c.hz) || worstLag > 2.2 * interval + 2.0 * refresh ||
                        (c.every > 1 && std::labs(between * (long)c.every - counted * (long)(c.every - 1)) > 2 * (long)c.every);
    bad = bad || failed;
    std::printf("%5.1f on %5.1f Hz %-4s        | %8.1f + %-11.1f | %29ld | %9ld | %7ld (%4.1f %%)    | %6.2f | %7.1f ms | %.1f ms%s\n", c.fps, c.hz, c.every > 1 ? "(/2)" : "",
                (double)reals / (seconds - 2.0), (double)made / (seconds - 2.0), stale, backwards, uneven, worstStep * 100.0,
                judged ? std::sqrt(judder / (double)judged) : 0.0, judged ? lagSum / (double)judged * 1000.0 : 0.0, worstLag * 1000.0,
                failed ? "  FAILED" : "");
  }
  /* just in time over FIFO (fgpacing::JustInTime), against a simulated screen: refreshes at whole periods, and a desktop that
     takes what it will show `latch` before each one. A turn waits for its last picture's refresh, sleeps what JustInTime says,
     works for a while that trembles (and, once, for far too long) and presents; its picture is on screen at the first refresh
     whose latch comes after the work ended. Measured: how old the turn's inputs are when they reach the screen, against plain
     FIFO (a turn that starts as soon as the refresh before has passed). Checked: the long turn is seen as a miss and the margin
     grows with it, misses stay rare afterwards, the margin comes down again, and the inputs are fresher than in plain FIFO.
     (2.6.31) And what Rodolfo's log of 6 Dec 2026 showed it did not do: after the one long turn the screen keeps getting a
     picture for each refresh (before, a margin that had grown sent every turn two refreshes ahead); and through six seconds
     in which one turn in five takes 1.45 refreshes (a real frame that waits for its flow: 8.6 ms on 6.06) it stands down,
     once, the turns go as fast as plain FIFO would take them (before: one picture every three refreshes), and it comes back
     by itself when the turns are short again */
  std::printf("\njust in time over FIFO      | age of the inputs on screen (plain FIFO) | misses | margin: start, after the late turn, end | budget  | pictures after the late turn | with long turns (plain FIFO) | stood down, back\n");
  /* (2.7.x) and under a compositor: each picture is said to be on screen `reportLag` refreshes after the one it was latched for
     (KWin, measured in Raji on 6 Dec 2026). Before, every picture was taken as late and it stood down within a second */
  const struct {
    double hz;
    double reportLag;   /* in refreshes */
  } jitCases[] = {{165.0, 0.0}, {75.0, 0.0}, {165.0, 1.0}, {75.0, 1.0}, {165.0, 2.0}};
  for (const auto &jc : jitCases) {
    const double hz = jc.hz;
    fgpacing::JustInTime jit;
    std::vector<double> reportedAt(1, 0.0);   /* by present number, from 1 */
    const double period = 1.0 / hz, latch = 0.0012, work = 0.0022;
    const double heavyFrom = 20.0, heavyTo = 26.0, longTurn = 1.45 * period, share = 0.21;
    uint32_t noise = 4242;
    auto roll = [&]() {
      noise = noise * 1664525u + 1013904223u;
      return (double)(noise >> 16) / 65535.0;
    };
    double now = 0.0, shownAt = -1.0, age = 0.0, plainAge = 0.0, marginStart = 0.0, marginAfter = 0.0, spikeAt = -1.0, downAt = -1.0, backAt = -1.0;
    long turns = 0, missesBefore = 0, missesAtSpike = 0, lateMisses = 0, afterSpike = 0, heavyTurns = 0, heldWhileDown = 0, downs = 0, backs = 0;
    const long spike = (long)(10.0 * hz);
    for (long i = 0; now < 40.0; i++) {
      if (shownAt >= 0.0 && jit.standingDown()) {
        /* stood down, the viewer is in plain FIFO: the present call waits for room in the swapchain (a picture ahead), not
           for the picture to be seen */
        now = std::max(now, shownAt - period);
      } else if (shownAt >= 0.0 && (long)reportedAt.size() - 1 > jit.behind()) {   /* the wait for the picture `behind` presents back */
        const uint64_t id = (uint64_t)(reportedAt.size() - 1 - (size_t)jit.behind());
        now = std::max(now, reportedAt[id] + 0.0001 + 0.0003 * roll());
        const bool missed = jit.shown(now, period, id);
        /* late ones are counted where the turns are short: after the one long turn, and before and well after the six seconds */
        if (missed && i > spike + 2 && now > 12.0 && (now < heavyFrom || now > heavyTo + 6.0)) lateMisses++;
      }
      if (i == spike) missesBefore = jit.misses, marginStart = jit.marginNow(), spikeAt = now;
      if (i == spike + 3) missesAtSpike = jit.misses - missesBefore, marginAfter = jit.marginNow();
      const double slept = jit.wait(now, period);
      if (const int change = jit.changed(); change > 0) downs++, downAt = now;
      else if (change < 0) backs++, backAt = now;
      if (jit.standingDown() && slept > 0.0) heldWhileDown++;
      now += slept;
      const double started = now;
      const bool longOnes = started >= heavyFrom && started < heavyTo;
      jit.begin(now);
      now += work * (0.85 + 0.3 * roll()) + (roll() > 0.97 ? 0.0006 : 0.0) + (i == spike ? 1.4 * period : 0.0);
      if (longOnes && roll() < share) now = started + longTurn * (0.95 + 0.1 * roll());
      /* on screen at the first refresh whose latch is after the present, and never before the picture before it */
      const double first = std::ceil((now + latch) / period) * period;
      shownAt = std::max(first, shownAt + period);
      reportedAt.push_back(shownAt + jc.reportLag * period);
      jit.end(now, (uint64_t)(reportedAt.size() - 1));
      if (i > spike && started < spikeAt + 2.0) afterSpike++;
      if (longOnes) heavyTurns++;
      if (started > 32.0) {
        turns++, age += shownAt - started;
        /* plain FIFO: the turn starts when the refresh before has passed and its picture waits for the next one */
        plainAge += period - 0.0003;
      }
    }
    /* plain FIFO through those six seconds: a short turn is a refresh, a long one two */
    const double plainHeavy = (heavyTo - heavyFrom) * hz / (1.0 + share);
    const double meanAge = age / (double)std::max(1L, turns), meanPlain = plainAge / (double)std::max(1L, turns);
    const bool failed = missesAtSpike < 1 || marginAfter <= marginStart || lateMisses > turns / 200 || jit.marginNow() >= marginAfter || meanAge >= meanPlain ||
                        (double)afterSpike < 0.97 * 2.0 * hz || (double)heavyTurns < 0.97 * plainHeavy || downs != 1 || backs != 1 || heldWhileDown > 0 ||
                        downAt < heavyFrom || downAt > heavyFrom + 1.0 || backAt < heavyTo || backAt > heavyTo + fgpacing::JustInTime::kHold + 1.5;
    bad = bad || failed;
    std::printf("%5.1f Hz%s, turns of %.1f ms   | %.2f ms (%.2f ms)                       | %6ld | %.2f, %.2f, %.2f ms                     | %.2f ms | %ld in 2 s (%.0f refreshes)   | %ld (%.0f)                 | %ld at %.2f s, %ld at %.2f s%s\n",
                hz, jc.reportLag == 0.0 ? "     " : jc.reportLag == 1.0 ? " +1  " : " +2  ", work * 1000.0, meanAge * 1000.0, meanPlain * 1000.0, jit.misses, marginStart * 1000.0, marginAfter * 1000.0, jit.marginNow() * 1000.0,
                jit.budget() * 1000.0, afterSpike, 2.0 * hz, heavyTurns, plainHeavy, downs, downAt, backs, backAt, failed ? "  FAILED" : "");
  }
  /* (3.6.30) the screen's own delay, mixed (fgpacing::JustInTime, `lag`). The same screen as above, with a compositor that
     shows each picture one or two refreshes after the one it was latched for. Two ways of mixing them. «delay»: the
     compositor's delay is its own and changes by itself, one picture at a time or in runs of a dozen (nothing the turn
     does changes it). «latch»: the delay is always one refresh, but on some refreshes the compositor takes its picture
     early (0.55 of a refresh before it instead of 1.2 ms), so a picture presented late in the refresh comes a refresh
     later: there a larger margin mends it, and those pictures ARE misses.
     Checked: a constant delay is learned as it is; mostly two with some at one stays at two and never stands down (what
     KWin gave on 6 Dec 2026); mostly one with some at two stays at one; and with the early latch it stays at one, the late
     ones count as misses and the margin grows. Said without a check: half and half in runs, where the ones at two count
     as misses and it stands down (fg_pacing.h says why the rule is kept all the same) */
  {
    struct Mixed {
      double age = 0.0, perSecond = 0.0, downShare = 0.0, margin = 0.0, lagMean = 0.0;
      long misses = 0, downs = 0, turns = 0;
    };
    const auto mixedRun = [&](double hz, double shareOne, double stretch, bool byLatch) {
      fgpacing::JustInTime jit;
      Mixed r;
      std::vector<double> reportedAt(1, 0.0);   /* by present number, from 1 */
      const double period = 1.0 / hz, latch = 0.0012, early = 0.55 * period, work = 0.0022, from = 8.0, to = 40.0;
      uint32_t noise = 977;
      auto roll = [&]() {
        noise = noise * 1664525u + 1013904223u;
        return (double)(noise >> 16) / 65535.0;
      };
      /* the compositor's delay goes in runs: `stretch` pictures on average for the rarer of the two */
      const bool oneRare = shareOne <= 0.5;
      const double rare = oneRare ? shareOne : 1.0 - shareOne;
      const double leaveRare = 1.0 / std::max(1.0, stretch), leaveCommon = rare <= 0.0 ? 0.0 : rare >= 0.5 ? leaveRare : leaveRare * rare / (1.0 - rare);
      bool inRare = false;
      uint64_t waited = 0;
      double now = 0.0, shownAt = -1.0, downSince = -1.0, downFor = 0.0, lastShown = -1.0;
      long lagSum = 0, lagN = 0, pictures = 0;
      while (now < to) {
        if (shownAt >= 0.0 && jit.standingDown()) {
          now = std::max(now, shownAt - period);   /* plain FIFO: the present call waits for room, a picture ahead */
        } else if (shownAt >= 0.0 && (long)reportedAt.size() - 1 > jit.behind()) {
          /* the wait for the picture `behind` presents back, as VkWeave::waitPresented: nothing if it was waited for already */
          const uint64_t id = (uint64_t)(reportedAt.size() - 1 - (size_t)jit.behind());
          if (id > waited) {
            waited = id;
            now = std::max(now, reportedAt[id] + 0.0001 + 0.0003 * roll());
            if (jit.shown(now, period, id) && now >= from) r.misses++;
          }
        }
        const double slept = jit.wait(now, period);
        if (const int change = jit.changed(); change > 0) {
          downSince = now;
          if (now >= from) r.downs++;
        } else if (change < 0 && downSince >= 0.0) {
          if (now > from) downFor += now - std::max(from, downSince);
          downSince = -1.0;
        }
        now += slept;
        const double started = now;
        jit.begin(now);
        now += work * (0.85 + 0.3 * roll()) + (roll() > 0.97 ? 0.0006 : 0.0);
        /* latched for the first refresh whose latch is after the present, and never the one before's */
        double first = std::ceil(now / period) * period;
        for (int tries = 0; tries < 3; tries++) {
          uint32_t h = (uint32_t)std::lround(first / period) * 2654435761u;
          h ^= h >> 15;
          const bool earlyLatch = byLatch && (double)(h & 0xffffu) / 65535.0 >= shareOne;
          if (now + (earlyLatch ? early : latch) <= first) break;
          first += period;
        }
        shownAt = std::max(first, shownAt + period);
        int delay = 1;
        if (!byLatch) {
          if (roll() < (inRare ? leaveRare : leaveCommon)) inRare = !inRare;
          delay = (inRare == oneRare) ? 1 : 2;
        }
        const double at = shownAt + delay * period;   /* on screen, and said so */
        reportedAt.push_back(at);
        jit.end(now, (uint64_t)(reportedAt.size() - 1));
        if (started >= from) {
          r.turns++, r.age += at - started, lagSum += jit.behind(), lagN++;
          if (at > lastShown + 0.5 * period) pictures++;
        }
        lastShown = std::max(lastShown, at);
      }
      if (downSince >= 0.0) downFor += to - std::max(from, downSince);
      r.age /= (double)std::max(1L, r.turns), r.perSecond = (double)pictures / (to - from), r.downShare = downFor / (to - from);
      r.margin = jit.marginNow(), r.lagMean = lagN ? (double)lagSum / (double)lagN : 0.0;
      return r;
    };
    std::printf("\njust in time, the screen's delay mixed      | delay learned | age of the inputs on screen | misses | margin  | pictures a second | stood down\n");
    const struct {
      const char *what;
      double shareOne, stretch;
      bool byLatch;
      int expect;   /* the delay it must learn; 0 = said, not checked */
    } mixes[] = {
        {"always one refresh", 1.0, 1.0, false, 1},
        {"always two", 0.0, 1.0, false, 2},
        {"two, one in ten at one", 0.1, 1.0, false, 2},
        {"two, one in ten at one, in runs", 0.1, 12.0, false, 2},
        {"two, one in five at one, in runs", 0.2, 12.0, false, 2},
        {"one, one in ten at two", 0.9, 1.0, false, 1},
        {"one, the latch early in one of ten", 0.9, 1.0, true, 1},
        {"one, the latch early in three of ten", 0.7, 1.0, true, 1},
        {"half and half, in runs", 0.5, 12.0, false, 0},
        {"one, three in ten at two, in runs", 0.7, 12.0, false, 0},
    };
    for (double hz : {165.0, 75.0})
      for (const auto &m : mixes) {
        const Mixed r = mixedRun(hz, m.shareOne, m.stretch, m.byLatch);
        const double startMargin = std::max(0.0025, 0.3 / hz);
        const bool failed = m.expect != 0 && (std::fabs(r.lagMean - (double)m.expect) > 0.05 || r.downs != 0 ||
                                              (m.byLatch && (r.misses < 1 || r.margin <= startMargin)));
        bad = bad || failed;
        std::printf("%5.1f Hz %-37s | %4.2f          | %6.2f ms                   | %6ld | %4.2f ms | %7.1f           | %ld times, %.0f %% of the time%s\n", hz,
                    m.what, r.lagMean, r.age * 1000.0, r.misses, r.margin * 1000.0, r.perSecond, r.downs, r.downShare * 100.0,
                    failed ? "  FAILED" : m.expect == 0 ? "  (not checked)" : "");
      }
  }
  /* (3.6.30) stood down: the pictures queued. Once just in time has stood down the turns go as in plain FIFO, and what holds
     them is the swapchain: a turn finds no free image (or its present call does not come back) until the screen has taken a
     picture. With turns shorter than a refresh on average the queue is then always full, and every picture waits behind it.
     The trial (ODYSSEYVK_WEFT_JIT_DOWN_WAIT=1 in the viewer): before the turn's work, wait for the picture `lag + 1`
     presents back to be on screen, which leaves one picture queued ahead and no more. The same screen as above under a
     compositor that says a picture is shown one refresh after it took it, with a swapchain of `images` (the viewer asks for
     minImageCount + 1) that holds the turn at its acquire, after the turn's inputs are taken, or at the present call, before
     the next turn's. Three ways: plain FIFO; the trial; and waiting for the picture `lag` presents back, which is what the
     viewer did before 2.6.31 and gave it up for (a long turn then costs a refresh, always).
     Said, not checked: how many images a swapchain has and where it holds a turn are the driver's and the compositor's */
  {
    struct Queued {
      double age = 0.0, perSecond = 0.0;
    };
    const auto queueRun = [&](double hz, int images, bool atAcquire, int kind, int back) {   /* back: -1 = plain FIFO */
      const double period = 1.0 / hz, latch = 0.0012, from = 4.0, to = 24.0;
      const int lag = 1;
      std::vector<double> taken(1, -1e9);   /* by present number, from 1: the refresh that takes the picture */
      uint32_t noise = 31337;
      auto roll = [&]() {
        noise = noise * 1664525u + 1013904223u;
        return (double)(noise >> 16) / 65535.0;
      };
      auto takenAt = [&](long id) { return id >= 1 && id < (long)taken.size() ? taken[(size_t)id] : -1e9; };
      Queued r;
      double now = 0.0;
      long turns = 0;
      for (long k = 1; now < to; k++) {
        /* the wait, when there is one: the picture `lag + back` presents back, said to be shown `lag` refreshes after it was */
        if (back >= 0) now = std::max(now, takenAt(k - 1 - lag - back) + lag * period + 0.0001 + 0.0003 * roll());
        const double started = now;
        double work = 0.36, card = 0.0;   /* in refreshes: the turn's work, and what the card takes after the present */
        if (kind == 0) work = roll() < 0.2 ? 1.45 : 0.36;
        else if (kind == 1) work = 0.72 + 0.16 * roll();
        else if (kind == 2) work = 1.2 + 0.2 * roll();
        else if (kind == 3) card = 1.2;
        else card = 2.0;
        now += work * period * (0.95 + 0.1 * roll());
        /* no free image until the screen has taken the picture `images - 1` presents back */
        if (atAcquire) now = std::max(now, takenAt(k - (images - 1)));
        const double at = std::max(std::ceil((now + card * period + latch) / period) * period, taken.back() + period);
        taken.push_back(at);
        if (!atAcquire) now = std::max(now, takenAt(k + 1 - (images - 1)));   /* the present call comes back when the next turn has room */
        if (started >= from) turns++, r.age += at + lag * period - started;
      }
      r.age /= (double)std::max(1L, turns), r.perSecond = (double)turns / (to - from);
      return r;
    };
    static const char *const kinds[] = {"one turn in five of 1.45 refreshes, the rest 0.36", "every turn about 0.8 of a refresh", "every turn about 1.3 refreshes",
                                        "turns of 0.36, the card 1.2 refreshes behind", "turns of 0.36, the card 2 refreshes behind"};
    std::printf("\nstood down at 165 Hz, the pictures queued          | images, held at | plain FIFO: age, pictures a second | waiting for the picture lag+2 back | for the picture lag+1 back | for the picture lag back\n");
    for (int kind = 0; kind < 5; kind++)
      for (int images = 3; images <= 5; images += 2)
        for (bool atAcquire : {true, false}) {
          if (images == 5 && !atAcquire) continue;
          const Queued plain = queueRun(165.0, images, atAcquire, kind, -1), two = queueRun(165.0, images, atAcquire, kind, 2), one = queueRun(165.0, images, atAcquire, kind, 1),
                       each = queueRun(165.0, images, atAcquire, kind, 0);
          std::printf("%-50s | %d, %-12s | %6.2f ms, %5.1f                   | %6.2f ms, %5.1f                   | %6.2f ms, %5.1f           | %6.2f ms, %5.1f\n", kinds[kind], images,
                      atAcquire ? "the acquire" : "the present", plain.age * 1000.0, plain.perSecond, two.age * 1000.0, two.perSecond, one.age * 1000.0, one.perSecond,
                      each.age * 1000.0, each.perSecond);
        }
  }
  /* (2.6.31) «En pantalla» in the FPS box (fgpacing::ShownCount): what the viewer is given to draw, turn by turn, for 32 real
     frames a second on a 165 Hz screen, x2 and x3, with and without the frame held while a flow comes from the other card.
     Rodolfo: «32+32 no suman 96 fps, está mal el counter»: the held frame was counted as a third picture */
  std::printf("\npictures counted as shown   | x2: real + generated | counted, no hold | counted, with the held frame | x3, with the held frame\n");
  {
    const int reals = 32;
    const auto count = [&](int multiplier, bool hold) {
      fgpacing::ShownCount pictures;
      int views[4] = {0, 0, 0, 0};   /* stand-ins for the views: [0] the held frame, the others each generated one */
      for (int frame = 0; frame < reals; frame++) {
        /* the turn that takes the real frame: with the other card measuring, the held frame; otherwise the first generated one */
        if (hold) {
          pictures.turn(&views[0], true, true);
          for (int idle = 0; idle < 2; idle++) pictures.turn(&views[0], false, true);   /* turns that go on while the flow comes */
          pictures.turn(&views[1], false, false);
        } else {
          pictures.turn(&views[1], true, false);
        }
        pictures.turn(&views[1], false, false);                                         /* the same picture, a refresh later: not another */
        for (int k = 2; k < multiplier; k++) pictures.turn(&views[k], false, false);    /* the other generated ones */
        pictures.turn(nullptr, false, false);                                           /* and the real frame that closes the batch */
        pictures.turn(nullptr, false, false);
      }
      return pictures.generated == pictures.shown - reals ? pictures.shown : -1;   /* (2.7.x) and of them, the generated ones */
    };
    fgpacing::ShownCount plain;   /* nothing generated: each real frame is a picture */
    for (int frame = 0; frame < reals; frame++) plain.turn(nullptr, true, false), plain.turn(nullptr, false, false);
    const long x2 = count(2, false), x2held = count(2, true), x3held = count(3, true);
    /* (2.7.x) the next real frame comes before a batch reaches its own real one (the flow took a third of the interval, Raji
       on 6 Dec 2026): the held frame is the only time each real frame is seen, and it counts */
    fgpacing::ShownCount cut;
    int stand[3] = {0, 0, 0};
    cut.turn(&stand[2], false, false);    /* a generated one of the batch before on screen */
    for (int frame = 0; frame < reals; frame++) {
      cut.turn(&stand[0], true, true);    /* the held frame: the real one before, never seen otherwise */
      cut.turn(&stand[1], false, false);  /* one generated one, and the next real frame comes */
    }
    const bool cutOk = cut.shown == 2 * reals + 1 && cut.generated == reals + 1;
    const bool failed = x2 != 2 * reals || x2held != 2 * reals || x3held != 3 * reals || plain.shown != reals || plain.generated != 0 || !cutOk;
    bad = bad || failed;
    std::printf("%d real frames a second     | %d + %d              | %ld               | %ld                           | %ld%s\n", reals, reals, reals, x2, x2held,
                x3held, failed ? "  FAILED" : "");
  }
  bad = repeats() != 0 || bad;
  std::printf(bad ? "pacing: FAILED\n" : "pacing: ok (no picture went back or stalled, no frame lost its refresh in FIFO where the screen has one for each, and filling gave every refresh its own frame)\n");
  return bad ? 1 : 0;
}

/* (2.7.5) A VIDEO WHOSE CAPTURE BRINGS REPEATS. Rodolfo: «just in time frames sometimes have slight cuts; it's also being
   miscalculated». A video of 24 frames in the browser, on the 165 Hz screen, Weft x4 just in time: the compositor brings a
   buffer whenever something drew, and in his log of 6 Dec 2026 that was 24 to 131 a second. Here: the video's own 24, and
   for stretches (4-8 s and 20-24 s at 60 a second, 12-14 s at every refresh, with the cursor moving over the picture)
   buffers of the same picture between them. Every other frame of the video changes only a mouth's worth of it (75 pixels
   wide on three of the 48 rows read back, at 1920 wide), the hardest change to tell from a repeat.
   Two ways, against the same buffers: as before (every buffer a real frame, taken in its turn) and as now (FgVideo: each one
   compared with the one before by its rows, fgpacing::samePicture, and taken the turn after or let go). Checked as now: 24
   real frames a second counted, every two-second sample retains the selected manual batch size and JIT,
   and in batches and filling to the refresh no picture goes back and the steps are as even as 24 x4 on 165
   Hz allows (the batches' 0.85 of pacing above; filling, 0.01) */
static int repeatsOn(double hz, int mult) {
  // Unaligned rows spanning two full blocks and a scalar tail. Count a
  // pixel once if multiple channels change, ignore alpha and include the
  // exact tolerance and share boundaries.
  for (size_t n : {63u, 64u, 65u, 128u, 129u}) {
    std::vector<uint8_t> a(4*n+1, 0), b(4*n+3, 3);
    for (size_t i=0; i<n; ++i) b[4*i+6]=255;
    const auto same = [&] { return fgpacing::samePicture(a.data()+1,b.data()+3,n,3,1.5/n); };
    if (!same()) die("alpha-only difference or tolerance boundary");
    b[3]=4; b[4]=255;
    if (!same()) die("one changed pixel counted twice");
    b[4*n+1]=4;
    if (same()) die("missed the last changed pixel");
  }
  const double refresh = 1.0 / hz, fps = 24.0, seconds = 30.0;
  const int w = 1920, rows = 48;
  struct Buffer {
    double at;
    long content;
    int cursor;   /* where the cursor crosses row 10; -1 = not there */
  };
  /* the compositor's buffers, on its refreshes: the video's frames, and with `busy` the ones of the same picture between them */
  const auto make = [&](bool busy) {
    std::vector<Buffer> buffers;
    const auto extra = [&](double t) { return !busy ? 0.0 : t >= 4.0 && t < 8.0 ? 60.0 : t >= 12.0 && t < 14.0 ? hz : t >= 20.0 && t < 24.0 ? 60.0 : 0.0; };
    long last = -1;
    double nextExtra = 0.0;
    for (long k = 1; (double)k * refresh < seconds; k++) {
      const double t = (double)k * refresh;
      const long c = (long)std::floor(t * fps);
      bool comes = c != last;
      if (const double rate = extra(t); rate > 0.0 && t >= nextExtra - 1e-9) comes = true, nextExtra = t + 1.0 / rate;
      if (!comes) continue;
      buffers.push_back({t + 0.0005, c, busy && t >= 12.0 && t < 14.0 ? (int)((k * 37) % (w - 16)) : -1});
      last = c;
    }
    return buffers;
  };
  const std::vector<Buffer> buffers = make(true), clean = make(false);
  /* the rows read back of a buffer: a picture that changes whole every other frame and only in a mouth (rows 20 to 22, x 900
     to 975) in between, and the cursor 16 pixels wide on row 10 */
  const auto rowsOf = [&](const Buffer &b) {
    std::vector<uint8_t> px((size_t)w * rows * 4);
    for (int y = 0; y < rows; y++)
      for (int x = 0; x < w; x++) {
        const bool mouth = y >= 20 && y <= 22 && x >= 900 && x < 975;
        const uint32_t v = (uint32_t)(hash(x, y, mouth ? (int)b.content * 2 + 1 : (int)(b.content / 2) * 2) * 255.0f);
        uint8_t *p = &px[((size_t)y * w + x) * 4];
        p[0] = (uint8_t)v, p[1] = (uint8_t)(v * 3), p[2] = (uint8_t)(v * 7), p[3] = 255;
        if (y == 10 && b.cursor >= 0 && x >= b.cursor && x < b.cursor + 16) p[0] = p[1] = p[2] = 255;
      }
    return px;
  };
  /* what FgVideo's comparison says of each buffer against the one before */
  std::vector<char> same(buffers.size(), 0);
  long wrong = 0;
  {
    std::vector<uint8_t> before;
    for (size_t i = 0; i < buffers.size(); i++) {
      std::vector<uint8_t> now = rowsOf(buffers[i]);
      same[i] = i > 0 && fgpacing::samePicture(now.data(), before.data(), (size_t)w * rows);
      /* a video frame that moved only its mouth is not a repeat; the cursor alone does not make one new */
      const bool truth = i > 0 && buffers[i].content == buffers[i - 1].content;
      if (i > 0 && (bool)same[i] != truth) wrong++;
      before.swap(now);
    }
  }
  bool bad = wrong > 0;
  std::printf("\na 24 fps video, x%d on %.0f Hz                 | buffers/s | real frames/s | route mismatches | batches: judder, went back | filling: judder, went back\n", mult, hz);
  double cleanJudder = 0.0, cleanFill = 0.0;   /* the same video without repeats, as it always went: what «as now» is held to */
  for (int way : {2, 0, 1}) {
    const bool now = way == 1;
    const std::vector<Buffer> &source = way == 2 ? clean : buffers;
    size_t next = 0;
    long a = -1, b = -1, newest = -1, taken = 0, windowTaken = 0, flips = 0, backwards = 0, fillBack = 0, steps = 0, fillSteps = 0;
    std::vector<fgpacing::Slot> plan;
    double interval = 1.0 / 24.0, last = -1.0, before = -1.0, fillBefore = -1.0, judder = 0.0, fillJudder = 0.0, window = 0.0;
    fgpacing::Cadence cadence;
    cadence.smooth = false;   /* each batch from when its frame is taken: what this measures is the repeats */
    fgpacing::Filler filler;
    std::vector<long> contents;   /* the Filler's frames by number */
    bool trial = false;
    size_t trialAt = 0;
    const auto take = [&](const Buffer &buf, double at) {
      taken++, windowTaken++;
      if (last > 0.0) {
        const double dt = at - last;
        if (now) cadence.taken(at), interval = cadence.interval(interval);
        else if (dt > 1.0 / 90.0 && dt < 0.2) interval = interval * 0.8 + dt * 0.2;
      }
      last = at;
      a = b, b = buf.content;
      if (a >= 0) plan = fgpacing::plan(at, interval, mult - 1);
      filler.arrived(at), contents.push_back(buf.content);
    };
    for (long tick = 1; (double)tick * refresh < seconds; tick++) {
      const double turn = (double)tick * refresh + 0.0003;
      if (trial) {   /* the turn after: taken, or let go */
        trial = false;
        if (!same[trialAt]) take(buffers[trialAt], turn);
      }
      while (next < source.size() && source[next].at <= turn) {
        newest = source[next].content;
        if (!now) take(source[next], turn);
        else {
          if (trial && !same[trialAt]) take(buffers[trialAt], turn);
          trial = true, trialAt = next;
        }
        next++;
      }
      /* every 2 s the viewer looks at the route, with the real frames of the last stretch */
      if (turn - window >= 2.0) {
        fgpacing::RouteInput in;
        in.notGame = true, in.video.on = true, in.video.weft = true, in.video.multiplier = mult, in.video.justInTime = true, in.hz = hz;
        in.realFps = (double)windowTaken / (turn - window);
        const fgpacing::Route r = fgpacing::route(in);
        if (r.fill || r.adaptive || r.multiplier != mult || r.present != 2) flips++;
        window = turn, windowTaken = 0;
      }
      /* batches: the source moment on screen at the next refresh */
      double moment = (double)std::max(0L, newest) / fps;
      if (!plan.empty()) {
        const fgpacing::Slot &slot = plan[fgpacing::slotAt(plan, fgpacing::lookAt(fgpacing::Present::Fifo, turn, hz, true))];
        moment = slot.frame < 0 ? (double)(now && trial ? b : newest) / fps : ((double)a + (double)(slot.frame + 1) / mult * (double)(b - a)) / fps;
      }
      if (turn > 1.0 && before >= 0.0) {
        const double off = (moment - before - refresh) / refresh;
        judder += off * off, steps++;
        if (moment < before - 1e-9) backwards++;
      }
      before = moment;
      /* filling to the refresh, from the same real frames */
      if (filler.fills(hz)) {
        const fgpacing::Filler::Turn t = filler.turn(turn, hz);
        if (t.fresh) {
          const long i0 = (long)std::floor(t.place);
          const double frac = t.place - (double)i0;
          const double m = i0 + 1 < (long)contents.size() ? ((double)contents[(size_t)i0] + frac * (double)(contents[(size_t)i0 + 1] - contents[(size_t)i0])) / fps
                                                         : (double)contents[(size_t)std::min<long>(i0, (long)contents.size() - 1)] / fps;
          if (turn > 2.0 && fillBefore >= 0.0) {
            const double off = (m - fillBefore - refresh) / refresh;
            fillJudder += off * off, fillSteps++;
            if (m < fillBefore - 1e-9) fillBack++;
          }
          fillBefore = m;
        }
      }
    }
    judder = steps ? std::sqrt(judder / (double)steps) : 0.0, fillJudder = fillSteps ? std::sqrt(fillJudder / (double)fillSteps) : 0.0;
    const double perSecond = (double)taken / seconds;
    if (way == 2) cleanJudder = judder, cleanFill = fillJudder;
    const bool failed = now && (perSecond < 23.5 || perSecond > 24.5 || flips > 0 || backwards > 0 || fillBack > 0 || judder > cleanJudder + 0.05 ||
                                fillJudder > cleanFill + 0.02);
    bad = bad || failed;
    std::printf("%-46s | %9.1f | %13.1f | %15ld | %6.2f, %ld %13s | %6.2f, %ld%s\n",
                way == 2 ? "without repeats (the reference)" : now ? "as now: repeats let go, a turn later" : "as before: every buffer a real frame",
                (double)source.size() / seconds, perSecond, flips, judder, backwards, "", fillJudder, fillBack, failed ? "  FAILED" : "");
  }
  if (wrong) std::printf("the comparison of rows was wrong for %ld buffers  FAILED\n", wrong);
  return bad ? 1 : 0;
}
/* the Odyssey's 165 Hz with x4 (batches), and the 75 Hz CRT, which always fills to its refresh */
int repeats() { return repeatsOn(165.0, 4) | repeatsOn(75.0, 2); }

/* ---- FgVideo with Weft, as the viewer drives it ---- */
/* (2.6.20) `share`: can two cards share memory without going through the processor's? What each pair of dedicated cards says,
   asked of the driver and not assumed: whether they are one device group (the only way Vulkan gives one image to two cards),
   whether a buffer of one, exported as a DMA-BUF, is taken by the other, and whether both can use the same ordinary memory
   (VK_EXT_external_memory_host: the crossing that is left when the first two fail, without the copy between two buffers) */
int share() {
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_2;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  VkInstance instance = VK_NULL_HANDLE;
  VK(vkCreateInstance(&ici, nullptr, &instance));
  uint32_t groups = 0;
  vkEnumeratePhysicalDeviceGroups(instance, &groups, nullptr);
  std::vector<VkPhysicalDeviceGroupProperties> group(groups, VkPhysicalDeviceGroupProperties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GROUP_PROPERTIES});
  vkEnumeratePhysicalDeviceGroups(instance, &groups, group.data());
  uint32_t largest = 0;
  for (const VkPhysicalDeviceGroupProperties &g : group) largest = std::max(largest, g.physicalDeviceCount);
  std::printf("device groups: %u, the largest of %u card(s)%s\n", groups, largest, largest > 1 ? "" : ": no two cards are one device, so no image is shared between them");
  struct Card {
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    std::string name;
    bool dmaBuf = false, hostPointer = false;
    VkDeviceSize hostAlign = 0;
  };
  std::vector<Card> cards;
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(instance, &n, nullptr);
  std::vector<VkPhysicalDevice> all(n);
  vkEnumeratePhysicalDevices(instance, &n, all.data());
  for (VkPhysicalDevice p : all) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(p, &props);
    if (props.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU && all.size() > 1) continue;
    Card c;
    c.phys = p, c.name = props.deviceName;
    uint32_t en = 0;
    vkEnumerateDeviceExtensionProperties(p, nullptr, &en, nullptr);
    std::vector<VkExtensionProperties> ex(en);
    vkEnumerateDeviceExtensionProperties(p, nullptr, &en, ex.data());
    auto has = [&](const char *name) {
      for (const VkExtensionProperties &e : ex)
        if (std::strcmp(e.extensionName, name) == 0) return true;
      return false;
    };
    std::vector<const char *> names;
    c.dmaBuf = has("VK_KHR_external_memory_fd") && has("VK_EXT_external_memory_dma_buf");
    c.hostPointer = has("VK_EXT_external_memory_host");
    if (c.dmaBuf) names.push_back("VK_KHR_external_memory_fd"), names.push_back("VK_EXT_external_memory_dma_buf");
    if (c.hostPointer) {
      names.push_back("VK_EXT_external_memory_host");
      VkPhysicalDeviceExternalMemoryHostPropertiesEXT host{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
      VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
      p2.pNext = &host;
      vkGetPhysicalDeviceProperties2(p, &p2);
      c.hostAlign = host.minImportedHostPointerAlignment;
    }
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = 0, qci.queueCount = 1, qci.pQueuePriorities = &priority;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1, dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = (uint32_t)names.size(), dci.ppEnabledExtensionNames = names.data();
    if (vkCreateDevice(p, &dci, nullptr, &c.device) != VK_SUCCESS) continue;
    std::printf("card: %s · DMA-BUF export and import %s · ordinary memory by its address %s", c.name.c_str(), c.dmaBuf ? "yes" : "no", c.hostPointer ? "yes" : "no");
    if (c.hostPointer) std::printf(" (aligned to %llu bytes)", (unsigned long long)c.hostAlign);
    std::printf("\n");
    cards.push_back(c);
  }
  auto typeFor = [](VkPhysicalDevice phys, uint32_t bits, VkMemoryPropertyFlags wanted) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(phys, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
      if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
    return UINT32_MAX;
  };
  const VkDeviceSize size = 4u << 20;
  for (const Card &a : cards)
    for (const Card &b : cards) {
      if (&a == &b) continue;
      /* a buffer of `a`, exported as a DMA-BUF, into `b` */
      std::string said = "not tried (one of them has no DMA-BUF)";
      if (a.dmaBuf && b.dmaBuf) {
        VkExternalMemoryBufferCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
        ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.pNext = &ext, bi.size = size, bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        int fd = -1;
        said = "the first card does not export it";
        if (vkCreateBuffer(a.device, &bi, nullptr, &buffer) == VK_SUCCESS) {
          VkMemoryRequirements mr;
          vkGetBufferMemoryRequirements(a.device, buffer, &mr);
          VkExportMemoryAllocateInfo exp{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO};
          exp.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
          VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
          ai.pNext = &exp, ai.allocationSize = mr.size, ai.memoryTypeIndex = typeFor(a.phys, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
          auto getFd = (PFN_vkGetMemoryFdKHR)vkGetDeviceProcAddr(a.device, "vkGetMemoryFdKHR");
          VkMemoryGetFdInfoKHR gi{VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR};
          gi.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
          if (ai.memoryTypeIndex != UINT32_MAX && vkAllocateMemory(a.device, &ai, nullptr, &memory) == VK_SUCCESS && (gi.memory = memory, getFd) &&
              getFd(a.device, &gi, &fd) == VK_SUCCESS && fd >= 0) {
            auto fdProps = (PFN_vkGetMemoryFdPropertiesKHR)vkGetDeviceProcAddr(b.device, "vkGetMemoryFdPropertiesKHR");
            VkMemoryFdPropertiesKHR fp{VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
            const VkResult asked = fdProps ? fdProps(b.device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, fd, &fp) : VK_ERROR_FEATURE_NOT_PRESENT;
            VkImportMemoryFdInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR};
            imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, imp.fd = fd;
            VkMemoryAllocateInfo bi2{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            bi2.pNext = &imp, bi2.allocationSize = mr.size;
            VkDeviceMemory taken = VK_NULL_HANDLE;
            VkResult r = VK_ERROR_FORMAT_NOT_SUPPORTED;
            if (asked == VK_SUCCESS && fp.memoryTypeBits) {
              for (uint32_t i = 0; i < 32 && taken == VK_NULL_HANDLE; i++) {
                if (!(fp.memoryTypeBits & (1u << i))) continue;
                bi2.memoryTypeIndex = i;
                r = vkAllocateMemory(b.device, &bi2, nullptr, &taken);
              }
            }
            if (taken != VK_NULL_HANDLE) {
              said = "TAKEN: the second card has the first one's memory";
              vkFreeMemory(b.device, taken, nullptr);   /* the import owns the fd */
            } else {
              said = asked != VK_SUCCESS ? "refused when asked about it (vkGetMemoryFdPropertiesKHR = " + std::to_string((int)asked) + ")"
                     : !fp.memoryTypeBits ? "refused: no kind of memory of the second card takes it"
                                          : "refused on import (vkAllocateMemory = " + std::to_string((int)r) + ")";
              close(fd);
            }
          }
        }
        if (memory) vkFreeMemory(a.device, memory, nullptr);
        if (buffer) vkDestroyBuffer(a.device, buffer, nullptr);
      }
      std::printf("%s → %s, a buffer as a DMA-BUF: %s\n", a.name.c_str(), b.name.c_str(), said.c_str());
    }
  /* the same pages of ordinary memory, taken by every card at once */
  if (cards.size() >= 2) {
    VkDeviceSize align = 4096;
    bool every = true;
    for (const Card &c : cards) every = every && c.hostPointer, align = std::max(align, c.hostAlign);
    std::string said = "not every card has VK_EXT_external_memory_host";
    if (every) {
      void *pages = nullptr;
      if (posix_memalign(&pages, (size_t)align, (size_t)size) != 0) die("no memory");
      std::memset(pages, 0, (size_t)size);
      size_t took = 0;
      std::vector<VkDeviceMemory> held(cards.size(), VK_NULL_HANDLE);
      for (size_t i = 0; i < cards.size(); i++) {
        auto hostProps = (PFN_vkGetMemoryHostPointerPropertiesEXT)vkGetDeviceProcAddr(cards[i].device, "vkGetMemoryHostPointerPropertiesEXT");
        VkMemoryHostPointerPropertiesEXT hp{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
        if (!hostProps || hostProps(cards[i].device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, pages, &hp) != VK_SUCCESS || !hp.memoryTypeBits) continue;
        VkImportMemoryHostPointerInfoEXT imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
        imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, imp.pHostPointer = pages;
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.pNext = &imp, ai.allocationSize = size;
        for (uint32_t t = 0; t < 32 && held[i] == VK_NULL_HANDLE; t++) {
          if (!(hp.memoryTypeBits & (1u << t))) continue;
          ai.memoryTypeIndex = t;
          if (vkAllocateMemory(cards[i].device, &ai, nullptr, &held[i]) != VK_SUCCESS) held[i] = VK_NULL_HANDLE;
        }
        if (held[i]) took++;
      }
      said = took == cards.size() ? "TAKEN by every card at once: a read-back of one card can be the upload of the other, with no copy between them"
                                  : "taken by " + std::to_string(took) + " of " + std::to_string(cards.size());
      for (size_t i = 0; i < cards.size(); i++)
        if (held[i]) vkFreeMemory(cards[i].device, held[i], nullptr);
      std::free(pages);
    }
    std::printf("the same %llu MB of ordinary memory, by its address: %s\n", (unsigned long long)(size >> 20), said.c_str());
  }
  for (Card &c : cards) vkDestroyDevice(c.device, nullptr);
  vkDestroyInstance(instance, nullptr);
  return 0;
}

/* (3.0.28) `compose W H HZ FPS MULT [mailbox|fifo] [SECONDS]`: Weft WHOLE on another card (weft_compose.h), as FgVideo drives it.
   CARD=name is the viewer's card (the display card), CARD2=name the other one. Three things:
     - the picture: x2 at 30 fps, every generated frame made there against the one made here (the same Weft: the same bytes);
     - a stand-in for the game: Weft's own analysis and six generated frames at W x H, in a loop on a device of its own on the
       display card, as fast as that card lets it ("game loops a second"); alone, beside the viewer composing here, and beside
       the viewer with Weft whole on the other card. That is what the game's own frame rate loses to the composing;
     - in real time, SECONDS at HZ with FPS real frames and xMULT: the pictures that came back a second, the ones shown, the
       late ones, and how long each step took */
int composeBench(int w, int h, double hz, double fps, int mult, bool mailbox, double seconds) {
  VkDev dev;
  std::string err;
  if (!dev.init({}, &err)) die("VkDev: " + err);
  uint32_t count = 0;
  vkEnumeratePhysicalDevices(dev.instance(), &count, nullptr);
  std::vector<VkPhysicalDevice> cards(count);
  vkEnumeratePhysicalDevices(dev.instance(), &count, cards.data());
  int here = -1, other = -1;
  const char *a = std::getenv("CARD"), *b = std::getenv("CARD2");
  for (uint32_t i = 0; i < count; i++) {
    VkPhysicalDeviceProperties p{};
    vkGetPhysicalDeviceProperties(cards[i], &p);
    if (a && *a && std::strstr(p.deviceName, a) && here < 0) here = (int)i;
    if (b && *b && std::strstr(p.deviceName, b) && other < 0) other = (int)i;
  }
  if (here < 0 || other < 0) die("CARD=name (the display card) and CARD2=name (the other one), please");
  if (!dev.createDevice({}, VK_NULL_HANDLE, &err, here)) die("VkDev: " + err);
  std::printf("display card: %s at %s, %s; the other card: device %d\n", dev.deviceName().c_str(), dev.pci().c_str(),
              dev.copyQueue() != VK_NULL_HANDLE ? "with a copy queue" : "WITHOUT a copy queue", other);
  Gpu g;
  g.phys = dev.phys(), g.device = dev.device(), g.family = dev.queueFamily(), g.queue = dev.queue();
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = g.family;
  VK(vkCreateCommandPool(g.device, &pci, nullptr, &g.pool));
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = g.pool, cai.commandBufferCount = 1;
  VK(vkAllocateCommandBuffers(g.device, &cai, &g.cb));
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VK(vkCreateFence(g.device, &fci, nullptr, &g.fence));
  const Image source = frameImage(g, w, h);
  Staging stage = staging(g, (VkDeviceSize)w * h * 4);
  bool first = true;
  auto put = [&](const Frame &f) {
    std::memcpy(stage.bytes, f.data(), f.size());
    begin(g);
    VkImageMemoryBarrier pre = barrier(source.image, first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyBufferToImage(g.cb, stage.buffer, source.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    VkImageMemoryBarrier post = barrier(source.image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
    first = false;
  };
  auto get = [&](VkImage image) {
    begin(g);
    VkImageMemoryBarrier pre = barrier(image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyImageToBuffer(g.cb, image, VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    VkImageMemoryBarrier post = barrier(image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
    Frame out((size_t)w * h * 4);
    std::memcpy(out.data(), stage.bytes, out.size());
    return out;
  };
  VkImg real;
  real.img = source.image, real.view = source.view, real.w = w, real.h = h;
  bool bad = false;
  auto openRemote = [&](FgVideo &fg, int m) {
    fg.offloadTo(std::string(), other, true);
    fg.refreshRate(hz);
    if (!fg.preparar(dev, w, h, m, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft)) die("FgVideo: " + err);
    for (int i = 0; i < 3000 && !fg.composeWorking(); i++) usleep(10000);
    if (!fg.composeWorking()) die("the other card did not come up in 30 s");
  };

  /* ---- the picture: x2 at 30 fps, here and there ---- */
  {
    std::vector<Frame> madeHere, madeThere;
    for (int pass = 0; pass < 2; pass++) {
      FgVideo fg;
      if (pass == 1) openRemote(fg, 2);
      const double interval = 1.0 / 30.0;
      for (int j = 0; j < 6; j++) {
        const double t = 10.0 + j * interval;
        put(scene(w, h, 2.0f * j));
        frame_trace::Capture capture;
        capture.sequence = (uint64_t)j + 1;
        if (!fg.preparar(dev, w, h, 2, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft) || !fg.nuevoReal(real, t, &err, nullptr, capture))
          die("FgVideo: " + err);
        bool changed = false;
        double at = t;
        VkImageView v = fg.vista(at, &changed);
        const auto ours = [&](VkImageView view) {
          frame_trace::Generated id;
          return view != VK_NULL_HANDLE && fg.imagenDe(view, &id) != VK_NULL_HANDLE && id.current.sequence == capture.sequence;
        };
        /* with Weft whole there the batch is shown a little later (FgVideo::composeDelayMs_): the turns go on, a millisecond
           apart, until the batch's generated frame is the picture */
        if (pass == 1 && j > 1)
          for (int k = 0; k < 4000 && !ours(v); k++) usleep(250), at += 0.00025, v = fg.vista(at, &changed);
        if (j < 2) continue;   /* the first pair: nothing goes there before the frame before went too */
        if (!v) die("FgVideo: no generated frame");
        (pass ? madeThere : madeHere).push_back(get(fg.imagenDe(v)));
      }
      fg.cerrar();
    }
    double least = 99.0, truth = 99.0;
    for (size_t i = 0; i < madeHere.size() && i < madeThere.size(); i++)
      least = std::min(least, psnr(madeHere[i], madeThere[i])), truth = std::min(truth, psnr(madeThere[i], scene(w, h, 2.0f * (float)(i + 2) - 1.0f)));
    const bool failed = madeThere.size() != 4 || least < 50.0 || truth < 27.0;
    std::printf("the picture: %zu generated frames made there, the least alike to the ones made here at %.2f dB, the worst against the true one %.2f dB%s\n",
                madeThere.size(), least, truth, failed ? "  FAILED" : "");
    bad = bad || failed;
  }

  /* ---- the game's stand-in on the display card ---- */
  std::atomic<bool> gameStop{false};
  std::atomic<long> gameLoops{0};
  std::thread game([&] {
    VkDev gd;
    std::string e;
    if (!gd.init({}, &e) || !gd.createDevice({}, VK_NULL_HANDLE, &e, here)) die("the game's stand-in: " + e);
    Gpu gg;
    gg.phys = gd.phys(), gg.device = gd.device(), gg.family = gd.queueFamily(), gg.queue = gd.queue();
    VkCommandPoolCreateInfo p{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    p.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, p.queueFamilyIndex = gg.family;
    VK(vkCreateCommandPool(gg.device, &p, nullptr, &gg.pool));
    VkCommandBufferAllocateInfo c{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    c.commandPool = gg.pool, c.commandBufferCount = 1;
    VK(vkAllocateCommandBuffers(gg.device, &c, &gg.cb));
    VkFenceCreateInfo f{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VK(vkCreateFence(gg.device, &f, nullptr, &gg.fence));
    const Image fa = frameImage(gg, w, h), fb = frameImage(gg, w, h);
    begin(gg);
    for (VkImage im : {fa.image, fb.image}) {
      VkImageMemoryBarrier bb = barrier(im, VK_IMAGE_LAYOUT_UNDEFINED, 0, VK_ACCESS_SHADER_READ_BIT);
      vkCmdPipelineBarrier(gg.cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &bb);
    }
    finish(gg);
    Weft weft;
    const VkImageView views[2] = {fa.view, fb.view};
    if (!weft.init(gg.phys, gg.device, w, h, views, 6, Weft::Options{}, &e)) die("the game's stand-in: " + e);
    for (long k = 0; !gameStop.load(); k++) {
      begin(gg);
      for (int r = 0; r < 4; r++) {
        weft.recordAnalysis(gg.cb, (int)((k * 4 + r) & 1));
        for (uint32_t i = 0; i < 6; i++) weft.recordGenerate(gg.cb, (int)((k * 4 + r) & 1), (float)(i + 1) / 7.0f, i);
      }
      finish(gg);
      gameLoops += 4;
    }
    vkDeviceWaitIdle(gg.device);
    weft.destroy();
    for (const Image &im : {fa, fb}) vkDestroyImageView(gg.device, im.view, nullptr), vkDestroyImage(gg.device, im.image, nullptr), vkFreeMemory(gg.device, im.memory, nullptr);
    vkDestroyFence(gg.device, gg.fence, nullptr), vkDestroyCommandPool(gg.device, gg.pool, nullptr);
  });
  const auto gameRate = [&](double s) {
    const long before = gameLoops.load();
    usleep((useconds_t)(s * 1e6));
    return (double)(gameLoops.load() - before) / s;
  };
  usleep(500000);
  const double alone = gameRate(3.0);
  std::printf("the game's stand-in alone on the display card: %.0f loops a second\n", alone);
  /* the source's frames, made once and kept on the card: a real frame is a copy from one of them, so the loop runs at the
     screen's pace (making a 3840x2160 scene on the processor takes longer than a refresh) */
  std::vector<Image> cached;
  for (int k = 0; k < 12; k++) {
    cached.push_back(frameImage(g, w, h));
    put(scene(w, h, 2.0f * (float)k));
    begin(g);
    VkImageMemoryBarrier pre = barrier(cached.back().image, VK_IMAGE_LAYOUT_UNDEFINED, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkImageCopy c{};
    c.srcSubresource = c.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.extent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyImage(g.cb, source.image, VK_IMAGE_LAYOUT_GENERAL, cached.back().image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    finish(g);
  }
  auto putCached = [&](long n) {
    begin(g);
    VkImageCopy c{};
    c.srcSubresource = c.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.extent = {(uint32_t)w, (uint32_t)h, 1};
    VkImageMemoryBarrier pre = barrier(source.image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    vkCmdCopyImage(g.cb, cached[(size_t)(n % 12)].image, VK_IMAGE_LAYOUT_GENERAL, source.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    VkImageMemoryBarrier post = barrier(source.image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
  };

  /* ---- in real time: the viewer composing here, then there ---- */
  struct Run {
    double game = 0.0;
    long shown = 0, generatedShown = 0, turns = 0;
    double cost = 0.0;
    WeftCompose::Figures f;
  };
  const auto run = [&](bool there) {
    Run r;
    FgVideo fg;
    if (there) openRemote(fg, mult);
    const double refresh = 1.0 / hz, interval = 1.0 / fps;
    const auto t0 = std::chrono::steady_clock::now();
    const auto clock = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    long taken = 0, tick = 0;
    VkImageView last = VK_NULL_HANDLE;
    const long before = gameLoops.load();
    while (clock() < seconds) {
      const double t = clock();
      if ((double)taken * interval <= t) {
        putCached(taken);
        if (!fg.preparar(dev, w, h, mult, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft) || !fg.nuevoReal(real, t + 100.0, &err)) die("FgVideo: " + err);
        taken++;
      }
      bool changed = false;
      const VkImageView v = fg.vista(t + 100.0, &changed);
      r.turns++;
      if (v != last) r.shown++, r.generatedShown += v != VK_NULL_HANDLE && !fg.holding() ? 1 : 0;
      last = v;
      /* the next refresh; in Mailbox the turns go as fast as the work allows, a quarter of a refresh apart here */
      tick++;
      const double next = mailbox ? t + refresh * 0.25 : (double)tick * refresh;
      while (clock() < next) usleep(200);
    }
    r.game = (double)(gameLoops.load() - before) / seconds;
    std::printf("  (%ld real frames in %.0f s)\n", taken, seconds);
    r.cost = fg.costMs(), r.f = fg.composeFigures();
    fg.cerrar();
    return r;
  };
  Run local = run(false), remote = run(true);
  {   /* the display card also has Rodolfo's desktop on it: a second round of each, and the mean */
    const Run l2 = run(false), r2 = run(true);
    std::printf("  the game's stand-in, first round %.0f here and %.0f there; second round %.0f and %.0f\n", local.game, remote.game, l2.game, r2.game);
    local.game = (local.game + l2.game) / 2.0, remote.game = (remote.game + r2.game) / 2.0;
  }
  const double aloneAfter = gameRate(3.0);
  std::printf("the game's stand-in alone again: %.0f loops a second\n", aloneAfter);
  const double alone2 = (alone + aloneAfter) / 2.0;
  const auto said = [&](const char *what, const Run &r) {
    std::printf("%s: game %.0f loops a second (%.1f %% of alone); %ld turns, %.0f pictures a second changed, %.0f of them generated\n", what, r.game,
                r.game / alone2 * 100.0, r.turns, (double)r.shown / seconds, (double)r.generatedShown / seconds);
  };
  said("Weft composing here", local);
  std::printf("  Weft's own cost on the display card: %.2f ms a generated frame, %.0f generated a second\n", local.cost, fps * (mult - 1));
  said("Weft whole there", remote);
  const WeftCompose::Figures &f = remote.f;
  std::printf("  %ld batches, %ld pictures back (%.0f a second), %ld shown, %ld late, %ld not made; frame up %.2f ms, there %.2f ms, a picture back %.2f ms, "
              "the first picture %.2f ms after its real frame\n",
              f.batches, f.pictures, (double)f.pictures / seconds, f.shown, f.late, f.skipped, f.up, f.there, f.pictureMs, f.first);
  std::printf("  by the links' arithmetic: %.1f MB a frame, %.0f MB/s to the other card and %.0f MB/s back\n", offload::pictureBytes(w, h) / 1e6,
              fps * offload::pictureBytes(w, h) / 1e6, (double)f.pictures / seconds * offload::pictureBytes(w, h) / 1e6);
  const bool failed = f.pictures == 0 || f.batches == 0;
  bad = bad || failed;
  gameStop = true;
  game.join();
  for (const Image &im : cached) vkDestroyImageView(g.device, im.view, nullptr), vkDestroyImage(g.device, im.image, nullptr), vkFreeMemory(g.device, im.memory, nullptr);
  vkDeviceWaitIdle(g.device);
  vkDestroyBuffer(g.device, stage.buffer, nullptr), vkFreeMemory(g.device, stage.memory, nullptr);
  vkDestroyImageView(g.device, source.view, nullptr), vkDestroyImage(g.device, source.image, nullptr), vkFreeMemory(g.device, source.memory, nullptr);
  vkDestroyFence(g.device, g.fence, nullptr), vkDestroyCommandPool(g.device, g.pool, nullptr);
  std::printf(bad ? "compose: FAILED\n" : "compose: ok\n");
  return bad ? 1 : 0;
}

/* a camera's turn with nothing else in it: the textured ground of `scene`, `offset` px to the left, under a still bar like a
   game's HUD. The median of its motion is the turn */
Frame panorama(int w, int h, float offset) {
  Frame f((size_t)w * h * 4);
  const float s = (float)h / 1080.0f;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      float r, g, b;
      if (y < (int)(0.06f * h)) {
        const bool mark = ((int)(x / (24 * s)) % 3 == 0) && y > (int)(0.015f * h) && y < (int)(0.045f * h);
        r = g = b = mark ? 0.92f : 0.12f;
      } else {
        const float u = (x + offset) / s, v2 = y / s;
        const float v = texture(u, v2, 3);
        const bool tile = (((int)std::floor(u / 96) + (int)std::floor(v2 / 96)) & 1) != 0;
        r = v * (tile ? 0.95f : 0.6f), g = v * 0.8f, b = 0.25f + 0.5f * (1 - v);
      }
      uint8_t *p = &f[((size_t)y * w + x) * 4];
      p[0] = (uint8_t)std::lround(std::min(1.0f, r) * 255), p[1] = (uint8_t)std::lround(std::min(1.0f, g) * 255);
      p[2] = (uint8_t)std::lround(std::min(1.0f, b) * 255), p[3] = 255;
    }
  return f;
}

static void releaseViewerTest(Gpu &g, const Image &source, const Staging &stage) {
  vkDeviceWaitIdle(g.device);
  vkUnmapMemory(g.device, stage.memory);
  vkDestroyBuffer(g.device, stage.buffer, nullptr), vkFreeMemory(g.device, stage.memory, nullptr);
  vkDestroyImageView(g.device, source.view, nullptr), vkDestroyImage(g.device, source.image, nullptr), vkFreeMemory(g.device, source.memory, nullptr);
  vkDestroyFence(g.device, g.fence, nullptr), vkDestroyCommandPool(g.device, g.pool, nullptr);
}

int viewer(int w, int h, double hz, double fps, bool offload = false, bool adaptiveVideo = false, bool adaptiveMailbox = false, int manualSixMode = -1, bool compareRing = false) {
  VkDev dev;
  std::string err;
  if (!dev.init({}, &err)) die("VkDev: " + err);
  int card = -1;   /* CARD=name here too: which card is the viewer's (without it, the one VkDev takes by itself) */
  if (const char *wanted = std::getenv("CARD"); wanted && *wanted) {
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(dev.instance(), &count, nullptr);
    std::vector<VkPhysicalDevice> cards(count);
    vkEnumeratePhysicalDevices(dev.instance(), &count, cards.data());
    for (uint32_t i = 0; i < count && card < 0; i++) {
      VkPhysicalDeviceProperties p{};
      vkGetPhysicalDeviceProperties(cards[i], &p);
      if (std::strstr(p.deviceName, wanted)) card = (int)i;
    }
    if (card < 0) die("CARD: no card with that in its name");
  }
  if (!dev.createDevice({}, VK_NULL_HANDLE, &err, card)) die("VkDev: " + err);
  std::printf("card: %s%s%s\n", dev.deviceName().c_str(), dev.pci().empty() ? "" : " at ", dev.pci().c_str());
  Gpu g;   /* the helpers above, on VkDev's device and queue */
  g.phys = dev.phys(), g.device = dev.device(), g.family = dev.queueFamily(), g.queue = dev.queue();
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = g.family;
  VK(vkCreateCommandPool(g.device, &pci, nullptr, &g.pool));
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = g.pool, cai.commandBufferCount = 1;
  VK(vkAllocateCommandBuffers(g.device, &cai, &g.cb));
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VK(vkCreateFence(g.device, &fci, nullptr, &g.fence));
  const Image source = frameImage(g, w, h);   /* what the capture would be: the real frame, in GENERAL */
  Staging stage = staging(g, (VkDeviceSize)w * h * 4);
  bool first = true;
  auto put = [&](const Frame &f) {
    std::memcpy(stage.bytes, f.data(), f.size());
    begin(g);
    VkImageMemoryBarrier pre = barrier(source.image, first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyBufferToImage(g.cb, stage.buffer, source.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    VkImageMemoryBarrier post = barrier(source.image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
    first = false;
  };
  auto get = [&](VkImage image) {
    begin(g);
    /* after whatever FgVideo's buffers wrote to it, and readable again for them (the validation layer's synchronization
       check, run on the CPU driver, flagged this copy without it) */
    VkImageMemoryBarrier pre = barrier(image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyImageToBuffer(g.cb, image, VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    VkImageMemoryBarrier post = barrier(image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
    Frame out((size_t)w * h * 4);
    std::memcpy(out.data(), stage.bytes, out.size());
    return out;
  };
  VkImg real;
  real.img = source.image, real.view = source.view, real.w = w, real.h = h;
  bool bad = false;
  /* `other` >= 0: Weft's analysis on that Vulkan device (FgVideo::offloadTo), which is waited for before the first frame so
     that every pair's flow is the other card's. `kept`: every frame FgVideo gave, to compare two runs */
  struct Sent {
    long used = 0, late = 0;
    long heldBatches = 0, longestMs = 0;   /* (2.6.31) the batches the turns went on for with the frame before, and the longest call */
    double heldWorst = 99.0;                               /* the frame they showed, against the real frame before */
    WeftRemote::Figures figures;
  };
  auto ready = [&](FgVideo &fg, int other, bool fill) {
    if (other < 0) return;
    fg.offloadTo(std::string(), other);
    if (!fg.preparar(dev, w, h, 2, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft, fill)) die("FgVideo: " + err);
    for (int i = 0; i < 3000 && !fg.offloadWorking(); i++) usleep(10000);
    if (!fg.offloadWorking()) die("the other card did not come up in 30 s");
  };
  auto batches = [&](int other, std::vector<Frame> *kept, Sent *sent) {
    /* in batches, x2: each real frame is two steps of the scene on, and the generated one must be the step between */
    FgVideo fg;
    ready(fg, other, false);
    const double interval = 1.0 / 30.0;
    double worst = 99.0;
    for (int j = 0; j < 6; j++) {
      const double now = 10.0 + j * interval;
      put(scene(w, h, 2.0f * j));
      if (!fg.preparar(dev, w, h, 2, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft) || !fg.nuevoReal(real, now, &err)) die("FgVideo: " + err);
      bool changed = false;
      /* (2.6.31) with the analysis on another card a turn does not wait for the flow: it is given the real frame from before
         (which is checked to be it) and goes on, a refresh later each time, until the batch is made. No call may stand still */
      double at = now, longest = 0.0, heldWorst = 99.0;
      const auto turn = [&](double when) {
        const auto began = std::chrono::steady_clock::now();
        const VkImageView view = fg.vista(when, &changed);
        longest = std::max(longest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
        return view;
      };
      VkImageView first = turn(at);
      for (int held = 0; fg.holding(); held++) {
        if (held == 0 && j > 0) heldWorst = psnr(get(fg.imagenDe(first)), scene(w, h, 2.0f * (j - 1)));
        if (held > 200000) die("FgVideo: the batch never came out of its hold");
        usleep(300);
        first = turn(at += 1.0 / 165.0);
      }
      /* (2.7.21) three quarters of an interval on: until FgVideo has measured the source (three frames), its batches are
         planned for 1/24 s, and the real one closing the second batch is due 20.8 ms on (0.6 of 1/30 s was 20 ms: failed) */
      const VkImageView then = turn(at + 0.75 * interval);
      if (sent) sent->longestMs = std::max(sent->longestMs, (long)std::lround(longest)), sent->heldWorst = std::min(sent->heldWorst, heldWorst);
      if (j == 0) continue;
      if (!first || then) die("FgVideo: the batch is not a generated frame and then the real one");
      const Frame made = get(fg.imagenDe(first));
      worst = std::min(worst, psnr(made, scene(w, h, 2.0f * j - 1.0f)));
      if (kept) kept->push_back(made);
    }
    if (sent)
      sent->used = fg.offloadUsed(), sent->late = fg.offloadLate(), sent->figures = fg.offloadFigures(), sent->heldBatches = fg.offloadHeldBatches();
    fg.cerrar();
    return worst;
  };
  struct Filled {
    long frames = 0, stale = 0, generated = 0, originals = 0, interpolations = 0;
    double worst = 99.0, sum = 0.0, cost = 0.0;
  };
  auto filling = [&](int other, std::vector<Frame> *kept, Sent *sent) {
    /* filling to the refresh: a turn per refresh, the real frames as they come, and each refresh's frame against the scene there */
    FgVideo fg;
    ready(fg, other, true);
    const double interval = 1.0 / fps, refresh = 1.0 / hz;
    long taken = 0;
    Filled r;
    for (long tick = 1; tick < (long)(1.6 * hz); tick++) {
      const double now = 20.0 + (double)tick * refresh + 0.0003;
      while ((double)(taken + 1) * interval <= now - 20.0) {
        put(scene(w, h, 2.0f * (float)taken));   /* frame n of the source is the scene at 2 n */
        // Move the multiplier during filled video, including x2 -> x6
        // with only one output allocated. No source pair may be lost.
        int mult = offload ? 2 : 6 - (int)(taken % 5);
        if (adaptiveVideo) {
          fgpacing::RouteInput in;
          in.notGame = in.video.on = in.video.weft = true;
          in.hz = hz;
          in.video.target = 3;
          in.video.mailbox = adaptiveMailbox;
          in.video.multiplier = mult;
          const auto route = fgpacing::route(in);
          if (!route.fill || !route.adaptive || route.present != (adaptiveMailbox ? 1 : 0))
            die("wrong adaptive video route");
          mult = route.multiplier;
        }
        if (!fg.preparar(dev, w, h, mult, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft, true) ||
            !fg.nuevoReal(real, now, &err, nullptr, {uint64_t(taken + 1), {}})) die("FgVideo: " + err);
        taken++;
        if (fg.reales() != taken || fg.multiplicador() != mult) die("FgVideo: lost history on a multiplier change");
      }
      if (!fg.abierto()) continue;
      bool changed = false;
      const VkImageView view = fg.vistaRefresh(now, hz, &changed, 1, (offload || adaptiveVideo) ? 0 : 6, adaptiveMailbox);
      if (!offload && !adaptiveMailbox) fg.submittedVideo();
      if (now - 20.0 < 1.0) continue;   /* the two clocks, settling */
      if (!view || !changed) {
        r.stale++;
        continue;
      }
      frame_trace::Generated id;
      const Frame made = get(fg.imagenDe(view, &id));
      const double moment = fg.fillPlace();
      if (id.current.sequence == 0 || fg.fillOriginal() != (id.batch == 0)) die("missing fill frame identity");
      if (id.batch) {
        if (id.previous.sequence + 1 != id.current.sequence || moment < id.previous.sequence - 1.0 ||
            moment > id.current.sequence - 1.0) die("wrong source pair for interpolation");
        ++r.interpolations;
      } else {
        if (uint64_t(std::lround(moment) + 1) != id.current.sequence) die("wrong source for original");
        ++r.originals;
      }
      const double p = psnr(made, scene(w, h, 2.0f * (float)fg.fillPlace()));
      r.frames++, r.sum += p, r.worst = std::min(r.worst, p);
      if (kept) kept->push_back(made);
    }
    r.generated = fg.generados(), r.cost = fg.costMs();
    if (sent) sent->used = fg.offloadUsed(), sent->late = fg.offloadLate(), sent->figures = fg.offloadFigures();
    fg.cerrar();
    return r;
  };
  /* (2.7.21) over a video, as the viewer drives it (FgVideo::watchRepeats): a 24 fps source seen in 35 buffers a second (the
     window capture of Rodolfo's log, so some buffers are the same picture again), turns of a 165 Hz screen in FIFO, x`mult`.
     Each turn's picture is known by its source moment: a generated frame by its identity (its batch's two real frames and
     its place), the real frames by their bytes (the one closing the batch on screen, the batch before's, carried until this
     batch's beat, and the new one). Checked: every real frame is the one it should be, no picture goes back, every picture
     the turns are given exists, and the phases are as even as fgpacing's simulation (weft_test cadence) says */
  struct VideoRun {
    long turns = 0, back = 0, wrongReal = 0, missing = 0, carried = 0;
    double phase = 0.0, hold = 0.0, pace = 0.0, delay = 0.0;
  };
  auto video = [&](int mult) {
    FgVideo fg;
    VideoRun r;
    const double fps = 24.0, arrive = 35.0, hzv = 165.0, refresh = 1.0 / hzv, t0 = 30.0, seconds = 4.0;
    fg.watchRepeats(true);
    if (!fg.preparar(dev, w, h, mult, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft)) die("FgVideo: " + err);
    std::vector<Frame> frames;   /* the source's frames, by number */
    const auto frameOf = [&](long n) -> const Frame & {
      while ((long)frames.size() <= n) frames.push_back(scene(w, h, 2.0f * (float)frames.size()));
      return frames[(size_t)n];
    };
    long buffer = 0, newest = -1;
    std::vector<long> takenFrames;   /* the distinct ones fed, in order */
    double before = -1.0, holdStart = -1.0;
    std::vector<double> lags, holds;
    for (long tick = 1; (double)tick * refresh < seconds; tick++) {
      const double now = t0 + (double)tick * refresh + 0.0003;
      if (std::string e; !fg.settleTrial(now, &e)) die("FgVideo: " + e);
      while (t0 + (0.37 + (double)buffer) / arrive <= now) {
        const long n = (long)std::floor((0.37 + (double)buffer) / arrive * fps);
        put(frameOf(n));
        frame_trace::Capture capture;
        capture.sequence = (uint64_t)n + 1;
        if (!fg.preparar(dev, w, h, mult, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft) || !fg.nuevoReal(real, now, &err, nullptr, capture))
          die("FgVideo: " + err);
        if (n != newest) takenFrames.push_back(n);
        newest = n, buffer++;
      }
      usleep(1500);   /* the card's work, done by the next turn as on a screen */
      bool changed = false;
      const VkImageView view = fg.vista(fgpacing::lookAt(fgpacing::Present::Fifo, now, hzv, true), &changed);
      if (takenFrames.size() < 3) continue;
      double moment = -1.0;
      if (view == VK_NULL_HANDLE) {
        moment = (double)newest;   /* the weave's own source: the newest buffer */
      } else {
        frame_trace::Generated id;
        const VkImage image = fg.imagenDe(view, &id);
        if (!image) {
          r.missing++;
          continue;
        }
        if (fg.holding()) {   /* a real frame, copied aside: which one, by its bytes */
          const Frame got = get(image);
          for (size_t k = takenFrames.size(); k-- > 0 && k + 4 > takenFrames.size();)
            if (psnr(got, frameOf(takenFrames[k])) > 60.0) moment = (double)takenFrames[k];
          if (moment < 0.0) r.wrongReal++, moment = before;
          r.carried++;
        } else {
          const double a = (double)id.previous.sequence - 1.0, b = (double)id.current.sequence - 1.0;
          moment = a + (double)(id.position + 1) / (double)mult * (b - a);
        }
      }
      const double vblank = (double)(tick + 1) * refresh, m = moment / fps;
      if (vblank > 1.0) {
        lags.push_back(vblank - m);
        if (before >= 0.0 && m < before - 1e-9) r.back++;
        if (before >= 0.0 && m != before) {
          if (holdStart >= 0.0) holds.push_back(vblank - holdStart);
          holdStart = vblank;
        }
        r.turns++;
      }
      before = m;
    }
    const long half = std::lround(0.25 * hzv), n = (long)lags.size();
    double q = 0.0, sum = 0.0;
    long k = 0;
    for (double l : lags) sum += l;
    for (long i = half; i + half < n; i++, k++) {
      double mean = 0.0;
      for (long j = i - half; j <= i + half; j++) mean += lags[(size_t)j];
      mean /= (double)(2 * half + 1);
      q += (lags[(size_t)i] - mean) * (lags[(size_t)i] - mean);
    }
    r.phase = k ? std::sqrt(q / (double)k) : 0.0, r.delay = n ? sum / (double)n : 0.0;
    double hs = 0.0, hq = 0.0;
    for (double x : holds) hs += x, hq += x * x;
    const double hn = (double)std::max<size_t>(1, holds.size());
    r.hold = std::sqrt(std::max(0.0, hq / hn - (hs / hn) * (hs / hn)));
    r.pace = (double)fg.reales() / seconds;
    fg.cerrar();
    return r;
  };
  /* (3.6.30) the guard against fast motion (game_motion.h, Guard), over a game that gives no vectors: x4 at 26 real frames a
     second, a turn of 9 % of the width per real frame and then one of 1 %. The speed the guard goes by is the flow's, so it
     has to follow the picture wherever the flow is measured. `Joins`: Weft is opened with the other card asked for and the
     frames start at once, so the first ones are analysed here; the fast turn goes on until that card has answered.
     `Moved`: the analysis is here until the count is down, then it is sent to the other card (Weft opens again) */
  enum class Where { Here, There, Joins, Moved, Whole };
  struct Guarded {
    bool cappedFast = false, cappedEnd = false;
    int calmAt = -1;      /* the calm real frame the multiplier's count was back at */
    int thereFrom = -1;   /* the real frame the other card first answered at */
    int fastFrames = 0;
    float fastSpeed = -1.0f, calmSpeed = -1.0f;
    long used = 0, late = 0, fewer = 0;
  };
  auto guarded = [&](Where where, int other) {
    FgVideo fg;
    Guarded r;
    const int mult = 4, fast = 12, calm = 16;
    const double interval = 1.0 / 26.0, refresh = 1.0 / 165.0;
    const auto there = [&] { return where == Where::Whole ? fg.composeWorking() : fg.offloadWorking(); };
    if (where != Where::Here && where != Where::Moved) fg.offloadTo(std::string(), other, where == Where::Whole);
    fg.refreshRate(165.0);
    if (!fg.preparar(dev, w, h, mult, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft)) die("FgVideo: " + err);
    if (where == Where::There || where == Where::Whole) {
      for (int i = 0; i < 3000 && !there(); i++) usleep(10000);
      if (!there()) die("the other card did not come up in 30 s");
    }
    float offset = 0.0f;
    int calmFrames = 0;
    bool capping = false;
    for (int i = 0; calmFrames < calm; i++) {
      if (where == Where::Moved && r.thereFrom < 0 && capping && i >= 6) {
        fg.offloadTo(std::string(), other);
        if (!fg.preparar(dev, w, h, mult, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft)) die("FgVideo: " + err);
        for (int n = 0; n < 3000 && !there(); n++) usleep(10000);
        if (!there()) die("the other card did not come up in 30 s");
      }
      if (where != Where::Here && r.thereFrom < 0 && there()) r.thereFrom = i;
      const bool joins = where == Where::Joins || where == Where::Moved;
      const bool turning = i < fast || (joins && (r.thereFrom < 0 || i < r.thereFrom + 3));
      if (i > 600) die("the other card did not come up in 600 real frames");
      offset += (turning ? 0.09f : 0.01f) * (float)w;
      put(panorama(w, h, offset));
      fg.gameMotion(true, nullptr, 0.0f, true);
      const double now = 40.0 + (double)i * interval;
      if (!fg.nuevoReal(real, now, &err)) die("FgVideo: " + err);
      /* the turns of this real frame. With the analysis there the batch is made by the turn that finds its flow in (or its
         wait over): the turns go on, without leaving this real frame's interval, until one has made it */
      bool changed = false;
      double at = now;
      fg.vista(at, &changed);
      for (int held = 0; where != Where::Whole && fg.flowOwed(); held++) {
        if (held > 200000) die("FgVideo: the batch never came out of its hold");
        usleep(300);
        if (at + refresh < now + interval - 0.5 * refresh) at += refresh;
        fg.vista(at, &changed);
      }
      if (where == Where::Whole) {   /* the other card's time for this batch: its pictures and its speed come when it is done */
        const long before = fg.composeFigures().batches;
        for (int n = 0; n < 3000 && fg.composeFigures().batches == before; n++) usleep(1000);
      }
      for (at += refresh; at < now + interval - 0.5 * refresh; at += refresh) fg.vista(at, &changed);
      const FgVideo::MotionFigures m = fg.motionFigures();
      if (turning) {
        r.fastFrames = i + 1, r.fastSpeed = m.speed;
        if (m.capping) r.cappedFast = true;
      } else {
        if (!m.capping && r.calmAt < 0) r.calmAt = calmFrames;
        if (m.capping) r.calmAt = -1;
        calmFrames++, r.calmSpeed = m.speed;
      }
      r.cappedEnd = capping = m.capping, r.fewer = m.capped;
    }
    r.used = fg.offloadUsed(), r.late = fg.offloadLate();
    fg.cerrar();
    return r;
  };
  if (compareRing) {
    // Deterministic input. Read every generated image across ring wraps,
    // plus retained originals while the next capture is still under test.
    // Cover direct game input and the video's duplicate probe separately.
    fgpacing::RouteInput input;
    input.overGame = input.video.on = input.video.weft = input.game.weft = true;
    input.game.multiplier = input.video.multiplier = 6;
    input.realFps = fps;
    input.hz = hz;
    if (fgpacing::route(input).multiplier) die("video generation leaked into a game with Weft off");
    input.game.on = true;
    input.game.target = 1;
    if (!fgpacing::route(input).fill) die("missing game refresh generation");
    input.game.target = 0;
    input.game.mailbox = true;
    const auto batch = fgpacing::route(input);
    if (!batch.overGame || batch.multiplier != 6 || batch.fill) die("missing game x6 batch");
    enum class Route { VideoBatch, VideoFill, GameBatch, GameFill };
    for (auto format : {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM}) {
      for (Route route : {Route::VideoBatch, Route::VideoFill, Route::GameBatch, Route::GameFill}) {
        const bool game = route == Route::GameBatch || route == Route::GameFill;
        const bool videoFill = route == Route::VideoFill, fill = videoFill || route == Route::GameFill;
        std::vector<Frame> expected;
        for (int direct : {0, 1}) {
          setenv("ODYSSEYVK_WEFT_DIRECT", direct ? "1" : "0", 1);
          FgVideo fg;
          if (!fg.preparar(dev,w,h,6,format,&err,0,FgVideo::Engine::Weft,fill)) die(err);
          fg.watchRepeats(!game);
          fg.gameMotion(game,nullptr,0,false);
          size_t checked=0;
          auto verify = [&](VkImageView v) {
            const VkImage image=fg.imagenDe(v);
            if (!image) die("missing ring image");
            const auto pixels=get(image);
            if (!direct) expected.push_back(pixels);
            else if (checked>=expected.size() || expected[checked]!=pixels) die("ring byte mismatch");
            ++checked;
          };
          const int frames=16;
          for (int i=0; i<frames; ++i) {
            const double now=10.0+i/fps;
            // Two identical game frames are still two separate captures.
            put(scene(w,h,2.f*(game && i==8 ? i-1 : i)));
            if (!fg.nuevoReal(real,now,&err,nullptr,{uint64_t(i+1),{}})) die(err);
            if (game && fg.reales()!=i+1) die("game capture stalled or lost");
            bool changed=false;
            if (!game && !fill && i>=2) {
              // Ask for the endpoint even before the cadence has locked to the source.
              auto held=fg.vista(now+.1,&changed);
              if (!held || !fg.holding()) die("trial did not retain original");
              frame_trace::Generated id;
              const VkImage original=fg.imagenDe(held,&id);
              if (!original || id.current.sequence!=uint64_t(i) || get(original)!=scene(w,h,2.f*(i-1)))
                die("wrong retained original");
              verify(held);
            }
            VK(vkDeviceWaitIdle(g.device));
            if (!fg.settleTrial(now,&err)) die(err);
            if (fill) {
              if (videoFill) {
                // Keep a confirmed original waiting through a duplicate
                // while the viewer still uses the preceding pair.
                if (!fg.nuevoReal(real,now+.001,&err,nullptr,{uint64_t(100+i),{}})) die(err);
                VK(vkDeviceWaitIdle(g.device));
                if (!fg.settleTrial(now+.001,&err) || fg.reales()!=i+1) die("repeat advanced fill");
                if (i==7) continue;  // next arrival promotes the waiting original
              }
              for (int step=0; step<4; ++step) {
                auto v=fg.vistaRefresh(now+step/hz,hz,&changed);
                if (v) verify(v);
              }
            } else if (i>0) {
              for (int j=0; j<5; ++j) verify(fg.vistaEn(j,&changed));
              if (game) continue;
              // A duplicate must not start another video batch.
              if (!fg.nuevoReal(real,now+.003,&err,nullptr,{uint64_t(100+i),{}})) die(err);
              VK(vkDeviceWaitIdle(g.device));
              if (!fg.settleTrial(now+.003,&err) || fg.reales()!=i+1) die("repeat advanced the input");
            }
          }
          if (videoFill) {
            // Switch back to batches while a confirmed frame is pending.
            const double at = 10.0+frames/fps;
            put(scene(w,h,2.f*frames));
            if (!fg.nuevoReal(real,at,&err,nullptr,{uint64_t(frames+1),{}})) die(err);
            VK(vkDeviceWaitIdle(g.device));
            if (!fg.settleTrial(at,&err) || fg.reales()!=frames+1 ||
                !fg.preparar(dev,w,h,6,format,&err,0,FgVideo::Engine::Weft,false)) die("fill to batch failed");
            bool changed=false;
            for (int j=0; j<5; ++j) verify(fg.vistaEn(j,&changed));
            put(scene(w,h,2.f*(frames+1)));
            if (!fg.nuevoReal(real,at+1/fps,&err,nullptr,{uint64_t(frames+2),{}})) die(err);
            auto held=fg.vista(at+.1,&changed);
            frame_trace::Generated id;
            const VkImage original=fg.imagenDe(held,&id);
            if (!original || id.current.sequence!=uint64_t(frames+1) || get(original)!=scene(w,h,2.f*frames))
              die("fill to batch lost its original");
            verify(held);
          }
          if (checked<32 || checked!=expected.size()) die("ring coverage");
          fg.cerrar();
        }
        std::printf("Ring test %s %s %s: %zu byte-identical images\n",
                    format==VK_FORMAT_R8G8B8A8_UNORM ? "RGBA8" : "BGRA8",game ? "game" : "video",fill ? "fill" : "x6",expected.size());
      }
    }
  } else if (manualSixMode >= 0) {
    fgpacing::RouteInput in;
    in.video.weft = in.video.on = in.notGame = true;
    in.video.mailbox = manualSixMode == 1;
    in.video.justInTime = manualSixMode == 2;
    in.video.multiplier = 6;
    in.hz = hz;
    in.realFps = fps;
    const auto route = fgpacing::route(in);
    if (!fgpacing::manualVideoSix(in) || route.fill || route.adaptive || route.multiplier != 6 ||
        route.present != manualSixMode || fps != std::round(fps) || fps < 1 || fps > 240)
      die("wrong x6 route or unsupported test rate");
    FgVideo fg;
    if (!fg.preparar(dev,w,h,route.multiplier,VK_FORMAT_R8G8B8A8_UNORM,&err,
                     in.video.mailbox ? 6 : 0,FgVideo::Engine::Weft,route.fill)) die(err);
    fg.manualBatch(6);
    fg.refreshRate(hz);
    fg.watchRepeats(true);
    fg.lockMailbox(false,hz,0);
    double worst=99;
    int checked=0;
    long lastPlace=-1, distinct=0, turns=0;
    double draw=10.0+1/fps;
    for (int j=0; j<=int(fps); ++j) {
      const double now=10.0+j/fps;
      put(scene(w,h,2.0f*j));
      if (!fg.nuevoReal(real,now,&err,nullptr,{uint64_t(j+1),{}})) die(err);
      VK(vkDeviceWaitIdle(g.device));
      if (!fg.settleTrial(now,&err)) die(err);
      VK(vkDeviceWaitIdle(g.device));
      if (!j) { fg.production(now); continue; }  // prime the first pair
      unsigned seen=0;
      std::array<Frame,5> outputs;
      for (unsigned i=0;i<12 && seen!=31;++i) {
        bool changed=false;
        const auto view=fg.vistaEn(i,&changed);
        if (!view) continue;
        frame_trace::Generated id;
        const auto image=fg.imagenDe(view,&id);
        if (!id.batch || id.current.sequence!=uint64_t(j+1)) continue;
        if (!image || id.position>=5 || id.previous.sequence!=uint64_t(j)) die("wrong source pair");
        if (seen & (1u<<id.position)) continue;
        const Frame pixels=get(image);
        for (unsigned pos=0; pos<outputs.size(); ++pos)
          if ((seen & (1u<<pos)) && outputs[pos]==pixels) die("repeated x6 output");
        outputs[id.position]=pixels;
        const float t=(id.position+1)/6.f;
        worst=std::min(worst,psnr(pixels,scene(w,h,2.f*(j-1+t))));
        seen|=1u<<id.position;
        ++checked;
      }
      if (seen!=31) die("missing x6 output");
      if (!fg.pacedSix()) die("not using x6 presentation clock");
      while (draw < now+1.0/fps-1.e-8) {
        bool changed=false;
        const auto view=fg.vista(draw,&changed,hz,in.video.mailbox);
        if (fg.vista(draw,&changed,hz,in.video.mailbox) != view) die("poll consumed a sample");
        frame_trace::Generated id;
        const auto image=fg.imagenDe(view,&id);
        const long source = view ? long(id.current.sequence)-1 : j;
        if ((view && !image) || (source!=j && source!=j-1)) die("missing x6 view");
        const long place = 6*(source-1) + (id.batch ? long(id.position)+1 : 6);
        if (place < lastPlace) die("video went backwards");
        if (place!=lastPlace) ++distinct;
        if (id.batch && source==j && outputs.at(id.position)!=get(image)) die("changed selected pixels");
        lastPlace=place;
        fg.submittedSix();
        ++turns;
        draw+=1/hz;
      }
    }
    std::printf("x6 selected %ld distinct over %ld virtual refreshes (not compositor feedback)\n",distinct,turns);
    if (distinct>std::min<long>(6*fps,turns) || distinct+4 < std::min<long>(6*fps,turns)) die("x6 missed too many available positions");
    const auto meter=fg.production(11.);
    bad=meter.base!=fps || meter.made!=checked || meter.total()!=6*fps || checked!=5*fps || worst<27;
    std::printf("Virtual x6 %s at %.3f Hz: %.0f completed sources + %.0f GPU interpolations = %.0f produced, %d images read back, worst %.2f dB%s\n",
                in.video.justInTime ? "JIT" : in.video.mailbox ? "Mailbox" : "FIFO",hz,meter.base,meter.made,meter.total(),checked,worst,bad?" FAILED":"");
    fg.cerrar();
  } else if (!offload) {
    const double worst = batches(-1, nullptr, nullptr);
    std::printf("FgVideo + Weft in batches (x2): the generated frame against the true one, worst of 5: PSNR %.2f dB%s\n", worst, worst < 27.0 ? "  FAILED" : "");
    bad = bad || worst < 27.0;   /* a plain blend of this scene is 25 to 26 dB: under 27 it is not the frame between */
    if (adaptiveVideo) std::printf("Adaptive video %s, display-time interpolation without a manual ceiling\n", adaptiveMailbox ? "Mailbox" : "FIFO");
    const Filled r = filling(-1, nullptr, nullptr);
    std::printf("Fill identities (x6 to x2 sweep): %ld original + %ld interpolated = %ld distinct\n", r.originals, r.interpolations, r.frames);
    if (r.originals + r.interpolations != r.frames) die("wrong distinct frame count");
    const bool failed = r.stale > 0 || r.frames < (long)(0.55 * hz) || r.worst < 28.0;
    std::printf("FgVideo + Weft filling %.1f fps to %.1f Hz: %ld refreshes, %ld without a frame of their own, %ld generated in all; each against the scene at "
                "its moment: PSNR mean %.2f dB, worst %.2f%s\n",
                fps, hz, r.frames, r.stale, r.generated, r.frames ? r.sum / (double)r.frames : 0.0, r.worst, failed ? "  FAILED" : "");
    /* what the menu's «Ahora» says each generated frame costs, by the card's own clock */
    std::printf("FgVideo + Weft: the card takes %.2f ms per generated frame (FgVideo::costMs; 0 = this queue gives no timestamps)\n", r.cost);
    bad = bad || failed;
    // The viewer command already exercises both manual batch cadences.
    if (!adaptiveVideo) for (int mult : {2, 6}) {
      const VideoRun v = video(mult);
      /* the simulation's figures (weft_test cadence: x2 6.3 and 3.2 ms, x6 2.7 and 2.2), with half a millisecond to spare */
      const bool wrong = v.back > 0 || v.wrongReal > 0 || v.missing > 0 || v.phase > (mult == 2 ? 0.0068 : 0.0032) || v.hold > (mult == 2 ? 0.0037 : 0.0027);
      std::printf("FgVideo + Weft over a 24 fps video in 35 buffers a second, x%d on 165 Hz: %ld turns, %.1f real frames a second, %ld pictures of the "
                  "real frames kept aside (%ld not the right one), %ld missing, %ld went back; phase sd %.1f ms, hold sd %.1f ms, delay %.1f ms%s\n",
                  mult, v.turns, v.pace, v.carried, v.wrongReal, v.missing, v.back, v.phase * 1000.0, v.hold * 1000.0, v.delay * 1000.0, wrong ? "  FAILED" : "");
      bad = bad || wrong;
    }
  } else {
    /* (2.6.20) the same two drives three times: with the analysis here; with it on the other device and every flow waited for
       (ODYSSEYVK_OFFLOAD_WAIT_MS, long); and with no wait at all, so that every flow comes late and is measured here instead.
       The frames must be the same ones each time: a flow that crossed is the flow, and a late one costs work, not the picture */
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(dev.instance(), &count, nullptr);
    std::vector<VkPhysicalDevice> cards(count);
    vkEnumeratePhysicalDevices(dev.instance(), &count, cards.data());
    int other = -1;
    const char *wanted = std::getenv("CARD2");
    for (uint32_t i = 0; i < count; i++) {
      VkPhysicalDeviceProperties p{};
      vkGetPhysicalDeviceProperties(cards[i], &p);
      if (wanted && *wanted ? std::strstr(p.deviceName, wanted) != nullptr : cards[i] == dev.phys()) other = (int)i;
    }
    if (other < 0) die("CARD2: no card with that in its name");
    {
      VkPhysicalDeviceProperties p{};
      vkGetPhysicalDeviceProperties(cards[(size_t)other], &p);
      std::printf("the analysis goes to: %s%s\n", p.deviceName, cards[(size_t)other] == dev.phys() ? " (the same card, through a second device: CARD2=name picks another)" : "");
    }
    int aw = 0, ah = 0;
    offload::analysisSize(w, h, &aw, &ah);
    auto alike = [&](const std::vector<Frame> &a, const std::vector<Frame> &b, const char *what) {
      double least = 99.0;
      for (size_t i = 0; i < a.size() && i < b.size(); i++) least = std::min(least, psnr(a[i], b[i]));
      const bool failed = a.size() != b.size() || a.empty() || least < 50.0;
      std::printf("  %s: %zu frames against %zu, the least alike at %.2f dB%s\n", what, b.size(), a.size(), least, failed ? "  FAILED" : "");
      bad = bad || failed;
    };
    std::vector<Frame> here, there, late;
    Sent sent, none;
    const double worstHere = batches(-1, &here, nullptr);
    setenv("ODYSSEYVK_OFFLOAD_WAIT_MS", "60000", 1);
    const double worstThere = batches(other, &there, &sent);
    setenv("ODYSSEYVK_OFFLOAD_WAIT_MS", "0", 1);
    batches(other, &late, &none);
    std::printf("in batches (x2): %.2f dB with the analysis here, %.2f dB with it there; %ld flows came from there and %ld did not (of 5)%s\n", worstHere,
                worstThere, sent.used, sent.late, sent.used != 5 || sent.late != 0 || worstThere < 27.0 ? "  FAILED" : "");
    std::printf("  a flow takes %.1f ms to be back: %.1f on this card and %.1f there (on the CPU driver these are not the cards' times)\n", sent.figures.total,
                sent.figures.here, sent.figures.there);
    bad = bad || sent.used != 5 || sent.late != 0 || worstThere < 27.0;
    {   /* (2.6.31) no turn stood waiting for a flow: the ones that came before it went on with the real frame from before */
      const bool failed = sent.longestMs > 4 || (sent.heldBatches > 0 && sent.heldWorst < 50.0);
      std::printf("  while a flow came the turns went on with the frame before for %ld of the batches (%s); the longest call for a picture took %ld ms%s\n",
                  sent.heldBatches,
                  sent.heldBatches == 0 ? "every flow was in already" : sent.heldWorst >= 50.0 ? "it is the real frame before, bit for bit or nearly" : "NOT the real frame before",
                  sent.longestMs, failed ? "  FAILED" : "");
      bad = bad || failed;
    }
    alike(here, there, "with the analysis there");
    alike(here, late, "with every flow late (measured here instead)");
    if (none.used != 0 || none.late < 1) std::printf("  with no wait, %ld flows still came and %ld were late  FAILED\n", none.used, none.late), bad = true;
    {   /* and with the wait the viewer uses, which says whether the other card answers in time (on the CPU driver it does not) */
      unsetenv("ODYSSEYVK_OFFLOAD_WAIT_MS");
      Sent usual;
      batches(other, nullptr, &usual);
      std::printf("  with the viewer's own wait (10 ms): %ld flows came in time and %ld did not\n", usual.used, usual.late);
    }

    here.clear(), there.clear(), late.clear();
    sent = Sent{}, none = Sent{};
    const Filled fillHere = filling(-1, &here, nullptr);
    setenv("ODYSSEYVK_OFFLOAD_WAIT_MS", "60000", 1);
    const Filled fillThere = filling(other, &there, &sent);
    setenv("ODYSSEYVK_OFFLOAD_WAIT_MS", "0", 1);
    filling(other, &late, &none);
    unsetenv("ODYSSEYVK_OFFLOAD_WAIT_MS");
    const bool fillFailed = fillThere.stale > 0 || fillThere.worst < 28.0 || sent.used < 1 || sent.late != 0;
    std::printf("filling %.1f fps to %.1f Hz: worst %.2f dB here, %.2f dB there; %ld flows came from there and %ld did not%s\n", fps, hz, fillHere.worst,
                fillThere.worst, sent.used, sent.late, fillFailed ? "  FAILED" : "");
    bad = bad || fillFailed;
    alike(here, there, "with the analysis there");
    alike(here, late, "with every flow late (measured here instead)");
    std::printf("  a flow takes %.1f ms to be back: %.1f on this card and %.1f there\n", sent.figures.total, sent.figures.here, sent.figures.there);
    {   /* this loop does not run at the screen's pace, so a flow is asked for sooner here than the viewer would ask for it */
      Sent usual;
      filling(other, nullptr, &usual);
      std::printf("  with the viewer's own wait (3 ms) and no time between turns: %ld flows came in time and %ld did not\n", usual.used, usual.late);
    }
    {   /* (3.6.30) the guard against fast motion follows the picture wherever the flow is measured */
      std::printf("the guard against fast motion, x4 over a game without vectors: a turn of 9 %% of the width per real frame, then 1 %%\n");
      const auto told = [&](const char *what, const Guarded &r, bool flowsThere, bool flowsLate) {
        const bool speeds = r.fastSpeed >= gamemotion::Guard::kFrom && r.calmSpeed >= 0.0f && r.calmSpeed < gamemotion::Guard::kFrom;
        const bool crossed = (!flowsThere || r.used > 0) && (!flowsLate || (r.used == 0 && r.late > 0));
        const bool failed = !r.cappedFast || r.cappedEnd || r.calmAt < 0 || !speeds || !crossed;
        char answered[96] = "";
        if (r.thereFrom > 0) std::snprintf(answered, sizeof answered, "the other card answered at real frame %d of %d in the turn; ", r.thereFrom, r.fastFrames);
        std::printf("  %s: %s%s in the turn (speed seen %.1f %%), %s (speed seen %.1f %%); %ld real frames with fewer generated, %ld flows from there and "
                    "%ld measured here instead%s\n",
                    what, answered, r.cappedFast ? "fewer generated" : "NEVER fewer generated", r.fastSpeed * 100.0f,
                    r.cappedEnd || r.calmAt < 0 ? "STILL fewer generated at the end of the calm" : "the multiplier's count back", r.calmSpeed * 100.0f, r.fewer,
                    r.used, r.late, failed ? "  FAILED" : "");
        if (!failed && r.calmAt >= 0) std::printf("    back to the multiplier's count %d real frames into the calm\n", r.calmAt);
        bad = bad || failed;
      };
      told("with the analysis here", guarded(Where::Here, other), false, false);
      setenv("ODYSSEYVK_OFFLOAD_WAIT_MS", "60000", 1);
      told("with the analysis there from the first frame", guarded(Where::There, other), true, false);
      told("with the analysis there once the card answers", guarded(Where::Joins, other), true, false);
      told("with the analysis sent there in the middle of the turn", guarded(Where::Moved, other), true, false);
      setenv("ODYSSEYVK_OFFLOAD_WAIT_MS", "0", 1);
      told("with every flow late (measured here instead)", guarded(Where::There, other), false, true);
      unsetenv("ODYSSEYVK_OFFLOAD_WAIT_MS");
      told("with Weft whole there", guarded(Where::Whole, other), false, false);
    }
    std::printf("what crosses for a %dx%d frame: %.2f MB of luminance out and %.2f MB of flow back (%dx%d), against %.2f MB for the frame\n", w, h,
                offload::weftBytesOut(w, h) / 1e6, offload::weftBytesBack(w, h) / 1e6, aw, ah, offload::pictureBytes(w, h) / 1e6);
  }
  releaseViewerTest(g, source, stage);
  std::printf(bad ? "%s: FAILED\n" : "%s: ok\n", offload ? "offload" : "viewer");
  return bad ? 1 : 0;
}
/* what the viewer's generation does over what is under it (fgpacing::route). Its input has no depth source in it: the cases
   below are the whole of what decides, and they hold in every depth mode (the network, the game's buffer, performance mode) */
int route() {
  using namespace fgpacing;
  int bad = 0;
  const auto expect = [&](const char *what, bool ok) {
    if (!ok) bad++;
    std::printf("%s  %s\n", ok ? "ok   " : "FAIL ", what);
  };
  RouteInput game;
  game.overGame = true, game.game.weft = true, game.game.on = true, game.game.multiplier = 3;
  Route r = route(game);
  expect("Weft on over a game: Weft, its multiplier, FIFO", r.multiplier == 3 && r.weft && r.overGame && !r.fill && r.every == 1 && r.present == 0);
  game.game.justInTime = true, game.game.mailbox = true, r = route(game);
  expect("just in time goes before Mailbox", r.present == 2);
  game.game.justInTime = false, r = route(game);
  expect("Mailbox over a game", r.present == 1 && !r.fill);
  game.crt = true, r = route(game);
  expect("a CRT: filled to its refresh, in FIFO, whatever was chosen", r.fill && r.every == 1 && r.present == 0 && r.multiplier == 3);
  game.game.justInTime = true, r = route(game);
  expect("a CRT, just in time: still filled, FIFO just in time", r.fill && r.present == 2);
  game.beam = true, r = route(game);
  expect("ShaderBeam keeps its own places: no filling", !r.fill);
  game = RouteInput{}, game.overGame = true, game.game.weft = true, game.game.on = true, game.game.target = 2, r = route(game);
  expect("half the refresh, chosen on a screen that is not a CRT", r.fill && r.every == 2);
  game.game.on = false, r = route(game);
  expect("Weft off in the game: nothing generated", r.multiplier == 0 && !r.overGame && r.present == 0);
  game.game.on = true, game.game.weft = false, r = route(game);
  expect("another model in the game (MAKO's, inside it): the viewer generates nothing", r.multiplier == 0);
  game.video.on = true, game.video.weft = true, game.video.multiplier = 4, game.notGame = false, r = route(game);
  expect("the videos' generation never goes over a game", r.multiplier == 0);
  RouteInput video;
  video.notGame = true, video.video.on = true, video.video.multiplier = 4, video.video.weft = true, video.video.mailbox = true;
  r = route(video);
  expect("Weft over a video: its multiplier, Mailbox", r.multiplier == 4 && r.weft && !r.overGame && r.present == 1);
  video.movie = true, r = route(video);
  expect("Movie Mode: nothing generated", r.multiplier == 0 && r.present == 0);
  video.movie = false, video.video.weft = false, r = route(video);
  expect("MAKO FG over a video: no filling and nothing of Weft's presenting", r.multiplier == 4 && !r.weft && !r.fill && r.present == 0);
  video.notGame = false, r = route(video);
  expect("not yet known whether it is a game: the videos' generation waits", r.multiplier == 0);
  // Check the requested batch, including all intermediates, on both
  // sides of the refresh rate and across the previous cap thresholds.
  for (bool overGame : {false, true}) {
    RouteInput manual;
    manual.overGame = overGame;
    manual.notGame = !overGame;
    auto &choice = overGame ? manual.game : manual.video;
    choice.weft = choice.on = true;
    for (int mode : {0, 1, 2}) {
      choice.mailbox = mode == 1;
      choice.justInTime = mode == 2;
      bool ok = true;
      for (double hz : {60., 75., 120., 164.975, 165., 240.}) {
        manual.hz = hz;
        for (int mult = 2; mult <= kWeftMost; ++mult) {
          choice.multiplier = mult;
          for (double fps : {0., 23., 25., 30., 26., 57., 72., 144., hz / mult, 0.93 * hz / mult, 0.86 * hz / mult, 0.}) {
            manual.realFps = fps;
            const auto batch = route(manual);
            ok = ok && batch.weft && batch.overGame == overGame && !batch.fill && !batch.adaptive &&
                 batch.multiplier == mult && batch.every == 1 && batch.present == mode;
            if (fps <= 0 || batch.multiplier != mult) continue;
            const auto slots = plan(0.0, 1.0 / fps, batch.multiplier - 1);
            ok = ok && slots.size() == size_t(mult) && slots.back().frame == -1;
            for (int i = 0; i + 1 < mult && ok; ++i)
              ok = slots[size_t(i)].frame == i && std::abs(slots[size_t(i)].due - i / (fps * mult)) < 1e-9;
          }
        }
      }
      const char *name = mode == 0 ? "FIFO" : mode == 1 ? "Mailbox" : "JIT";
      const std::string label = std::string(overGame ? "game" : "video") + " manual x2-x6 in " + name + " keep full batches above refresh";
      expect(label.c_str(), ok);
    }
  }
  RouteInput low;
  low.overGame = low.game.weft = low.game.on = true;
  low.hz = 165.0, low.realFps = 72.0, low.game.multiplier = 3;
  low.beam = true, r = route(low);
  expect("ShaderBeam keeps its own places", !r.fill && !r.adaptive && r.multiplier == 3);
  low.beam = false, low.game.target = 2, r = route(low);
  expect("explicit half-refresh target still fills", r.fill && r.every == 2);
  // Adaptive controls its own batch count.
  RouteInput ad;
  ad.overGame = true, ad.game.weft = true, ad.game.on = true, ad.game.multiplier = 4, ad.game.target = 3, ad.hz = 165.0, ad.realFps = 72.0;
  r = route(ad);
  expect("adaptive at 72 on 165 Hz uses the full game engine range", r.adaptive && !r.fill && r.multiplier == kWeftMost && r.present == 0);
  ad.game.mailbox = true, r = route(ad);
  expect("adaptive in Mailbox: Mailbox, adaptive", r.adaptive && r.present == 1 && !r.fill);
  ad.game.mailbox = false, ad.game.justInTime = true, r = route(ad);
  expect("adaptive just in time", r.adaptive && r.present == 2 && !r.fill);
  ad.crt = true, r = route(ad);
  expect("adaptive on a CRT: filled to its refresh, as every target", r.fill && !r.adaptive);
  ad.crt = false, ad.beam = beamReservesRefreshes(true, 1.0), ad.game.presentByDefault = true, r = route(ad);
  expect("output-synchronous beam keeps adaptive and default JIT", r.adaptive && r.present == 2);
  ad.game.target = 1, r = route(ad);
  expect("output-synchronous beam keeps refresh target", r.fill);
  ad.game.target = 3, ad.beam = beamReservesRefreshes(true, 2.75), r = route(ad);
  expect("adaptive with ShaderBeam: its places, not adaptive", !r.adaptive && !r.fill);
  ad.beam = false, ad.game.on = false, r = route(ad);
  expect("adaptive with Weft off: nothing", !r.adaptive && r.multiplier == 0);
  RouteInput adv;
  adv.notGame = true, adv.video.on = true, adv.video.weft = true, adv.video.multiplier = 6, adv.video.target = 3;
  r = route(adv);
  expect("adaptive video without refresh information", r.adaptive && r.multiplier == 6 && !r.fill);
  adv.hz = 164.975;
  r = route(adv);
  expect("adaptive video uses one output at a time on the FIFO clock", r.adaptive && r.fill && r.present == 0 && r.multiplier == 2);
  adv.video.justInTime = true, r = route(adv);
  expect("adaptive video on the JIT clock", r.adaptive && r.fill && r.present == 2);
  adv.video.justInTime = false, adv.video.mailbox = true, r = route(adv);
  expect("adaptive video in Mailbox samples by display time", r.adaptive && r.fill && r.present == 1);
  adv.video.mailbox = false;
  adv.video.weft = false, r = route(adv);
  expect("adaptive asked of MAKO FG's host: not adaptive (Weft only)", !r.adaptive);
  RouteInput makoVideo;
  makoVideo.notGame = true, makoVideo.video.on = true, makoVideo.video.multiplier = 4, makoVideo.realFps = 60.0, makoVideo.hz = 165.0;
  r = route(makoVideo);
  expect("MAKO FG's host over a video: keeps batches", !r.fill && r.multiplier == 4);
  std::printf("route: %s\n", bad ? "FAILED" : "ok (and nothing in it asks where the depth comes from)");
  return bad ? 1 : 0;
}

/* how a game is launched (launch_decision.h): every combination against the rules, and the cases that were measured by name */
int launch() {
  using namespace launchdecision;
  int bad = 0, seen = 0;
  const auto fail = [&](const Input &in, const char *rule) {
    bad++;
    std::printf("FAIL  %s  [%s%s%s%s%s%s%s%s said=%d]\n", rule, name(in.generator), in.insideGamescope ? " gamescope" : "", in.hdrGamescope ? " hdr" : "",
                in.neuralForge ? " neural-forge" : "", in.anticheat ? " anticheat" : "", in.makoInstalled ? "" : " no-mako", in.asleepAllowed ? "" : " no-x0",
                in.lsfgVk ? " lsfg-vk" : "", (int)in.said);
  };
  for (const Generator g : {Generator::None, Generator::Weft, Generator::MakoFg, Generator::Lsfg})
    for (int bits = 0; bits < 128; bits++)
      for (const Said said : {Said::Nothing, Said::Wsi, Said::Xwayland}) {
        Input in;
        in.generator = g, in.said = said;
        in.insideGamescope = bits & 1, in.hdrGamescope = bits & 2, in.neuralForge = bits & 4, in.anticheat = bits & 8, in.makoInstalled = bits & 16, in.asleepAllowed = bits & 32;
        in.lsfgVk = bits & 64;
        const Decision d = decide(in);
        seen++;
        const bool gen = inGame(g) && in.makoInstalled;   /* without MAKO there is nothing to generate with in the game */
        /* (3.0.4) the WSI variables only with MAKO or lsfg-vk generating in the game; ENABLE_GAMESCOPE_WSI never outside gamescope */
        const bool wsiGen = gen || in.lsfgVk;
        if (d.ownWsiKept != wsiGen) fail(in, "the game's own WSI variables kept without MAKO or lsfg-vk generating, or dropped with them");
        if (!in.insideGamescope && wsiWordKept(d, false, "ENABLE_GAMESCOPE_WSI")) fail(in, "ENABLE_GAMESCOPE_WSI kept outside gamescope");
        if (!wsiGen && (wsiWordKept(d, in.insideGamescope, "DISABLE_GAMESCOPE_WSI") || wsiWordKept(d, in.insideGamescope, "ENABLE_GAMESCOPE_WSI")))
          fail(in, "a WSI variable kept for Weft, Neural Forge or a plain launch");
        if (wsiWordKept(d, in.insideGamescope, "__NV_DISABLE_EXPLICIT_SYNC") != (wsiGen || in.insideGamescope)) fail(in, "the NVIDIA sync variable kept or dropped wrongly");
        if (!wsiWordKept(d, in.insideGamescope, "MANGOHUD")) fail(in, "a variable that is not about the WSI layer dropped");
        /* the rule everything else serves */
        if (d.makoLoaded && d.path == Path::Wsi) fail(in, "MAKO and gamescope's WSI layer in the same game");
        if (d.makoLoaded && !in.makoInstalled) fail(in, "MAKO loaded where it is not installed");
        if (g == Generator::Weft && (d.makoLoaded || d.x0)) fail(in, "MAKO in a game whose frames Weft generates");
        if (d.x0 && (!d.makoLoaded || g != Generator::None || in.anticheat || !in.asleepAllowed)) fail(in, "x0 where MAKO is out, generates, or may not sleep");
        if (d.neuralForgeKept != in.neuralForge) fail(in, "Neural Forge taken out, or put in");
        if (!in.insideGamescope) {
          if (d.path != Path::Direct || d.sync != Sync::None || d.notes || d.hdrKept) fail(in, "something of gamescope's outside gamescope");
          if (d.makoLoaded != (in.makoInstalled && g != Generator::Weft)) fail(in, "outside gamescope MAKO goes in, except with Weft");
          continue;
        }
        if (d.path == Path::Direct) fail(in, "no way of presenting inside gamescope");
        /* (2.6.32) the game's own way to Xwayland is overruled unless MAKO or lsfg-vk generates in it (3.0.4: in every such game) */
        const bool overruled = said == Said::Xwayland && !wsiGen;
        if (d.ownXwaylandIgnored != overruled || ((d.notes & kOwnXwaylandIgnored) != 0) != overruled) fail(in, "the game's own Xwayland overruled where it should not be, or kept");
        const Said ruling = wsiGen ? said : Said::Nothing;
        if (ruling != Said::Nothing) {
          if (d.path != (ruling == Said::Wsi ? Path::Wsi : Path::Xwayland) || d.sync != Sync::None) fail(in, "the game's own variables do not rule");
        } else {
          if (d.sync != (d.path == Path::Wsi ? Sync::NvDisableExplicitSync : Sync::DisableGamescopeWsi)) fail(in, "the variable is not its way's");
          if (wsiGen && d.path != Path::Xwayland) fail(in, "MAKO, LSFG or lsfg-vk generating, and not through Xwayland");
          if (!wsiGen && d.path != Path::Wsi) fail(in, "nothing generates in the game, and it does not go gamescope's own way (its WSI layer)");
          if (gen && !d.makoLoaded) fail(in, "MAKO generates in the game and is not loaded");
        }
        if (d.path == Path::Xwayland && g == Generator::None && d.makoLoaded != (in.makoInstalled && in.asleepAllowed && !in.anticheat)) fail(in, "x0 through Xwayland");
        if (d.hdrKept != (in.hdrGamescope && d.path == Path::Wsi)) fail(in, "gamescope's HDR kept without its layer, or lost with it");
        if (((d.notes & kNeuralForgeStarvedOnXwayland) != 0) != (in.neuralForge && d.path == Path::Xwayland)) fail(in, "the Neural Forge note");
        if (((d.notes & kHdrLostOnXwayland) != 0) != (in.hdrGamescope && d.path == Path::Xwayland)) fail(in, "the HDR note");
        if (((d.notes & kMakoOutOnWsi) != 0) != (d.path == Path::Wsi && in.makoInstalled && g != Generator::Weft)) fail(in, "the note of MAKO left out by the layer");
        if (wsiPath(in) != (d.path == Path::Wsi)) fail(in, "wsiPath says another thing");
      }
  /* by name: the cases that were measured */
  const auto expect = [&](const char *what, bool ok) {
    if (!ok) bad++;
    std::printf("%s  %s\n", ok ? "ok   " : "FAIL ", what);
  };
  Input in;
  in.insideGamescope = true;
  Decision d = decide(in);
  expect("gamescope, nothing else (3.0.4): gamescope's WSI layer with __NV_DISABLE_EXPLICIT_SYNC, no DISABLE_GAMESCOPE_WSI, MAKO out",
         d.path == Path::Wsi && d.sync == Sync::NvDisableExplicitSync && !d.makoLoaded && !d.x0 && d.notes == kMakoOutOnWsi && !d.ownWsiKept);
  in.neuralForge = true, d = decide(in);
  expect("Neural Forge (NINJA GAIDEN 2): the WSI layer with __NV_DISABLE_EXPLICIT_SYNC, and MAKO out", d.path == Path::Wsi && d.sync == Sync::NvDisableExplicitSync && !d.makoLoaded && d.notes == kMakoOutOnWsi);
  in.generator = Generator::MakoFg, d = decide(in);
  expect("Neural Forge and MAKO FG (Raji): Xwayland, MAKO loaded, Neural Forge kept and its capture warned about",
         d.path == Path::Xwayland && d.makoLoaded && !d.x0 && d.neuralForgeKept && d.notes == kNeuralForgeStarvedOnXwayland);
  in.generator = Generator::Weft, d = decide(in);
  expect("Neural Forge and Weft: the WSI layer, no MAKO, nothing to warn about", d.path == Path::Wsi && !d.makoLoaded && d.neuralForgeKept && !d.notes);
  in = Input{}, in.insideGamescope = true, in.generator = Generator::Weft, d = decide(in);
  expect("Weft alone inside gamescope: the WSI layer", d.path == Path::Wsi && d.sync == Sync::NvDisableExplicitSync && !d.makoLoaded);
  in.generator = Generator::Lsfg, in.hdrGamescope = true, d = decide(in);
  expect("LSFG with gamescope's HDR: Xwayland, and the HDR is said to be lost", d.path == Path::Xwayland && d.makoLoaded && !d.hdrKept && d.notes == kHdrLostOnXwayland);
  in.generator = Generator::None, d = decide(in);
  expect("gamescope's HDR alone: the WSI layer, HDR kept, MAKO out", d.path == Path::Wsi && d.hdrKept && !d.makoLoaded);
  in = Input{}, in.insideGamescope = true, in.anticheat = true, d = decide(in);
  expect("an anticheat inside gamescope: MAKO out unless it generates", !d.makoLoaded && !d.x0);
  in.generator = Generator::MakoFg, d = decide(in);
  expect("and with MAKO FG chosen in it, loaded", d.makoLoaded && !d.x0 && d.path == Path::Xwayland);
  in = Input{}, in.insideGamescope = true, in.generator = Generator::MakoFg, in.said = Said::Wsi, d = decide(in);
  expect("the game's own ENABLE_GAMESCOPE_WSI=1 with MAKO FG: the layer rules, and MAKO stays out", d.path == Path::Wsi && d.sync == Sync::None && !d.makoLoaded && (d.notes & kMakoOutOnWsi));
  in = Input{}, in.generator = Generator::MakoFg, in.makoInstalled = false, in.insideGamescope = true, in.neuralForge = true, d = decide(in);
  expect("MAKO FG chosen and MAKO gone: as with nobody generating", d.path == Path::Wsi && !d.makoLoaded && !d.notes);
  /* (2.6.32) a hand-written DISABLE_GAMESCOPE_WSI=1 (Raji, 6 Dec: no frame reached KWin while the mouse moved) */
  in = Input{}, in.insideGamescope = true, in.said = Said::Xwayland, in.generator = Generator::Weft, d = decide(in);
  expect("the game's own DISABLE_GAMESCOPE_WSI=1 with Weft: dropped, the WSI layer with __NV_DISABLE_EXPLICIT_SYNC",
         d.ownXwaylandIgnored && d.path == Path::Wsi && d.sync == Sync::NvDisableExplicitSync && !d.makoLoaded && d.notes == kOwnXwaylandIgnored);
  in.generator = Generator::None, in.neuralForge = true, d = decide(in);
  expect("and with Neural Forge: dropped, the WSI layer, MAKO out", d.ownXwaylandIgnored && d.path == Path::Wsi && d.sync == Sync::NvDisableExplicitSync && !d.makoLoaded);
  in.generator = Generator::MakoFg, d = decide(in);
  expect("and with Neural Forge and MAKO FG: kept, Xwayland", !d.ownXwaylandIgnored && d.path == Path::Xwayland && d.sync == Sync::None && d.makoLoaded);
  in.generator = Generator::None, in.neuralForge = false, d = decide(in);
  expect("and with neither (3.0.4): dropped too, the WSI layer", d.ownXwaylandIgnored && d.path == Path::Wsi && d.sync == Sync::NvDisableExplicitSync);
  in.lsfgVk = true, d = decide(in);
  expect("and with lsfg-vk on in the game: kept, Xwayland", !d.ownXwaylandIgnored && d.path == Path::Xwayland && d.sync == Sync::None && d.ownWsiKept);
  /* (3.0.4) NINJA GAIDEN 2 Black, 6 Dec 2026: outside gamescope with ENABLE_GAMESCOPE_WSI=1 __NV_DISABLE_EXPLICIT_SYNC=1 in its
     other parameters, zenity's «Gamescope WSI Layer Error» and a white window at 0 fps */
  in = Input{}, in.neuralForge = true, in.said = Said::Wsi, d = decide(in);
  expect("NINJA GAIDEN 2 outside gamescope with Neural Forge: ENABLE_GAMESCOPE_WSI and __NV_DISABLE_EXPLICIT_SYNC left out",
         d.path == Path::Direct && !d.ownWsiKept && !wsiWordKept(d, false, "ENABLE_GAMESCOPE_WSI") && !wsiWordKept(d, false, "__NV_DISABLE_EXPLICIT_SYNC"));
  in.neuralForge = false, in.generator = Generator::Weft, d = decide(in);
  expect("and with Weft: the same", !d.ownWsiKept && !wsiWordKept(d, false, "ENABLE_GAMESCOPE_WSI") && !wsiWordKept(d, false, "DISABLE_GAMESCOPE_WSI"));
  in.generator = Generator::MakoFg, d = decide(in);
  expect("with MAKO FG outside gamescope: DISABLE_GAMESCOPE_WSI and the sync variable stay, ENABLE_GAMESCOPE_WSI never",
         d.ownWsiKept && !wsiWordKept(d, false, "ENABLE_GAMESCOPE_WSI") && wsiWordKept(d, false, "DISABLE_GAMESCOPE_WSI") && wsiWordKept(d, false, "__NV_DISABLE_EXPLICIT_SYNC"));
  expect("enablesLsfgVk: ENABLE_LSFG=1 and LSFG_PROCESS", enablesLsfgVk("ENABLE_LSFG", "1") && !enablesLsfgVk("ENABLE_LSFG", "0") &&
         enablesLsfgVk("LSFG_PROCESS", "game") && !enablesLsfgVk("LSFG_PROCESS", "") && !enablesLsfgVk("DISABLE_LSFGVK", "1"));
  expect("forcesXwayland: DISABLE_GAMESCOPE_WSI whatever its value, ENABLE_GAMESCOPE_WSI other than 1",
         forcesXwayland("DISABLE_GAMESCOPE_WSI", "1") && forcesXwayland("DISABLE_GAMESCOPE_WSI", "0") && forcesXwayland("ENABLE_GAMESCOPE_WSI", "0") &&
             !forcesXwayland("ENABLE_GAMESCOPE_WSI", "1") && !forcesXwayland("__NV_DISABLE_EXPLICIT_SYNC", "1"));
  /* who generates, from what is kept of the game */
  expect("generatorOf: Weft's choice goes first; MAKO's model only where MAKO generates",
         generatorOf(true, true, true, false) == Generator::Weft && generatorOf(false, true, true, false) == Generator::MakoFg && generatorOf(false, true, true, true) == Generator::Lsfg &&
             generatorOf(false, true, false, true) == Generator::None && generatorOf(false, false, true, false) == Generator::None && generatorNamed(name(Generator::Lsfg)) == Generator::Lsfg);
  /* the game's own variables */
  expect("saidBy: the off variable rules, whatever its value and its order",
         saidBy(Said::Nothing, "DISABLE_GAMESCOPE_WSI", "0") == Said::Xwayland && saidBy(Said::Xwayland, "ENABLE_GAMESCOPE_WSI", "1") == Said::Xwayland &&
             saidBy(Said::Nothing, "ENABLE_GAMESCOPE_WSI", "1") == Said::Wsi && saidBy(Said::Nothing, "ENABLE_GAMESCOPE_WSI", "0") == Said::Xwayland &&
             saidBy(Said::Wsi, "__NV_DISABLE_EXPLICIT_SYNC", "1") == Said::Wsi);
  /* the running game, read back, and what can be turned on in it */
  const std::map<std::string, std::string> wsi{{"GAMESCOPE_WAYLAND_DISPLAY", "gamescope-0"}, {"ENABLE_GAMESCOPE_WSI", "1"}, {"__NV_DISABLE_EXPLICIT_SYNC", "1"}, {"DISABLE_MAKO", "1"}, {"NEURAL_FORGE_ENABLE", "1"}};
  const std::map<std::string, std::string> xwl{{"GAMESCOPE_WAYLAND_DISPLAY", "gamescope-0"}, {"ENABLE_GAMESCOPE_WSI", "1"}, {"DISABLE_GAMESCOPE_WSI", "1"}, {"ENABLE_MAKO", "1"}};
  const std::map<std::string, std::string> plain{{"HOME", "/home/someone"}, {"ENABLE_MAKO", "1"}};
  const Launched a = launched(wsi), b = launched(xwl), c = launched(plain), none = launched({});
  expect("launched: the WSI layer, without MAKO and with Neural Forge", a.known && a.insideGamescope && a.path == Path::Wsi && a.makoOut && a.neuralForge);
  expect("launched: Xwayland with MAKO", b.known && b.insideGamescope && b.path == Path::Xwayland && !b.makoOut && !b.neuralForge);
  expect("launched: outside gamescope", c.known && !c.insideGamescope && c.path == Path::Direct && !c.makoOut);
  expect("launched: an environment that could not be read is not known", !none.known);
  expect("blocked: Weft and off are always allowed", blocked(a, Generator::Weft, false) == Blocked::No && blocked(a, Generator::None, false) == Blocked::No && blocked(none, Generator::Weft, false) == Blocked::No);
  expect("blocked: MAKO FG and LSFG, never in a game launched through the WSI layer",
         blocked(a, Generator::MakoFg, false) == Blocked::WsiPath && blocked(a, Generator::Lsfg, true) == Blocked::WsiPath);
  expect("blocked: nor where MAKO's layer is not in the game", blocked(b, Generator::MakoFg, false) == Blocked::MakoNotLoaded && blocked(none, Generator::Lsfg, false) == Blocked::MakoNotLoaded);
  expect("blocked: allowed through Xwayland, or outside gamescope, with MAKO in the game", blocked(b, Generator::MakoFg, true) == Blocked::No && blocked(c, Generator::Lsfg, true) == Blocked::No);
  /* (2.6.20) where the effects run: one layer, never vkDaedalus and vkBasalt together (they would apply them twice) */
  {
    for (int bits = 0; bits < 64; bits++) {
      EffectsInput fx;
      fx.inGame = bits & 1, fx.daedalusInstalled = bits & 2, fx.basaltInstalled = bits & 4, fx.daedalusOn = bits & 8, fx.daedalusRun = bits & 16,
      fx.basaltOn = bits & 32;
      const EffectsDecision e = effectsLayer(fx);
      seen++;
      const bool none = e.layer == EffectsLayer::None;
      expect("effects: in the viewer (the default) nothing goes in the game", fx.inGame || (none && !e.addEnable));
      expect("effects: only an installed layer", none || (e.layer == EffectsLayer::VkDaedalus ? fx.daedalusInstalled : fx.basaltInstalled));
      expect("effects: in the game whenever a layer is installed", !fx.inGame || !none || (!fx.daedalusInstalled && !fx.basaltInstalled));
      expect("effects: never vkDaedalus where the game already turns vkBasalt on", !(e.layer == EffectsLayer::VkDaedalus && fx.basaltOn && fx.basaltInstalled));
      expect("effects: the enable variable only where nothing else turns the layer on",
             !e.addEnable || (e.layer == EffectsLayer::VkDaedalus ? !fx.daedalusOn && !fx.daedalusRun : !fx.basaltOn));
    }
    EffectsInput fx;
    fx.inGame = true, fx.daedalusInstalled = true, fx.basaltInstalled = true;
    expect("effects: with both installed, vkDaedalus", effectsLayer(fx).layer == EffectsLayer::VkDaedalus && effectsLayer(fx).addEnable);
    fx.daedalusRun = true;
    expect("effects: with vkdaedalus-run, only its config", effectsLayer(fx).layer == EffectsLayer::VkDaedalus && !effectsLayer(fx).addEnable);
    fx.daedalusRun = false, fx.basaltOn = true;
    expect("effects: the game's own ENABLE_VKBASALT keeps vkBasalt, without a second enable", effectsLayer(fx).layer == EffectsLayer::VkBasalt && !effectsLayer(fx).addEnable);
    expect("effects: our config path is recognised, others are not",
           isEffectsLayerConfig("/home/a/.config/spatialhub/effects/layer/1091500.conf") && !isEffectsLayerConfig("/home/a/.config/vkBasalt/vkBasalt.conf") &&
               !isEffectsLayerConfig("/home/a/.config/spatialhub/effects/layer/sub/x.conf") && !isEffectsLayerConfig("/home/a/.config/spatialhub/effects/layer/.conf"));
    const std::string cfg = "/home/a/.config/spatialhub/effects/layer/1091500.conf";
    expect("launched: effects in vkDaedalus", launched({{"ENABLE_VKDAEDALUS", "1"}, {"VKDAEDALUS_CONFIG_FILE", cfg}}).effectsInGame);
    const std::string snapshot = "/run/user/1000/spatialhub/effects/render-launch/9654-1.conf";
    const auto split = launched({{"ENABLE_VKDAEDALUS", "1"}, {"VKDAEDALUS_CONFIG_FILE", snapshot},
                                 {kRenderEffectsPlan, "Clarity:RGB Sharpening"}});
    expect("launched: a split snapshot keeps only the chosen game-side prefix",
           split.effectsInGame && split.splitEffectsLayer == EffectsLayer::VkDaedalus && split.renderEffects == "Clarity:RGB Sharpening");
    expect("launched: a snapshot without its matching plan keeps the effects in the viewer",
           !launched({{"ENABLE_VKDAEDALUS", "1"}, {"VKDAEDALUS_CONFIG_FILE", snapshot}}).effectsInGame);
    expect("launched: effects in vkBasalt", launched({{"ENABLE_VKBASALT", "1"}, {"VKBASALT_CONFIG_FILE", cfg}}).effectsInGame);
    expect("launched: vkdaedalus-run turns it on by itself", launched({{"VKDAEDALUS_RUN", "1"}, {"VKDAEDALUS_CONFIG_FILE", cfg}}).effectsInGame);
    expect("launched: not with the layer off, nor without our config, nor with the config alone",
           !launched({{"ENABLE_VKDAEDALUS", "1"}, {"DISABLE_VKDAEDALUS", "1"}, {"VKDAEDALUS_CONFIG_FILE", cfg}}).effectsInGame &&
               !launched({{"ENABLE_VKDAEDALUS", "1"}, {"VKDAEDALUS_CONFIG_FILE", "/home/a/.config/vkdaedalus/vkdaedalus.conf"}}).effectsInGame &&
               !launched({{"VKBASALT_CONFIG_FILE", cfg}}).effectsInGame && !a.effectsInGame);
  }
  std::printf("launch: %d combinations, %s\n", seen, bad ? "FAILED" : "ok");
  return bad ? 1 : 0;
}

/* ---- (2.7.15) a ribbed sweater and a fast hand: what ghosted in Rodolfo's video at x2 and up ----
   A knit of fine vertical ribs that drifts slowly (the body breathing), and over it a hand whose palm crosses fast and
   whose four fingers flex on their own (non-rigid). `time` in source frames (24 fps); sizes follow the height. `mask`, if
   given, gets 1 where the hand is. `period`: the ribs' spacing in pixels at 1080 rows */
Frame ribScene(int w, int h, float time, float period, std::vector<uint8_t> *mask = nullptr) {
  Frame f((size_t)w * h * 4);
  if (mask) mask->assign((size_t)w * h, 0);
  const float s = (float)h / 1080.0f, pi = 3.14159265f;
  const float panX = 1.6f * s * time + 3.0f * s * std::sin(2 * pi * time / 31.0f), panY = 0.6f * s * time;
  const float cx = 0.5f * w + 0.12f * w * std::sin(2 * pi * time / 20.0f), cy = 0.62f * h + 0.05f * h * std::sin(2 * pi * time / 13.0f);
  const float rx = 0.09f * h, ry = 0.065f * h, len = 0.11f * h, half = 0.017f * h;
  float bx[4], by[4], dx[4], dy[4];
  const float base = -0.3f + 0.35f * std::sin(2 * pi * time / 9.0f);
  for (int i = 0; i < 4; i++) {
    const float a = base + ((float)i - 1.5f) * 0.32f, phi = a + 0.45f * std::sin(2 * pi * time / 7.0f + (float)i * 1.3f);
    bx[i] = cx + 0.8f * rx * std::cos(a), by[i] = cy + 0.8f * ry * std::sin(a);
    dx[i] = std::cos(phi), dy[i] = std::sin(phi);
  }
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const float px = x + 0.5f, py = y + 0.5f;
      bool hand = ((px - cx) * (px - cx)) / (rx * rx) + ((py - cy) * (py - cy)) / (ry * ry) < 1.0f;
      float shade = 1.0f;
      for (int i = 0; i < 4 && !hand; i++) {
        const float qx = px - bx[i], qy = py - by[i];
        const float along = std::max(0.0f, std::min(len, qx * dx[i] + qy * dy[i]));
        const float ex = qx - along * dx[i], ey = qy - along * dy[i];
        const float d2 = ex * ex + ey * ey;
        if (d2 < half * half) hand = true, shade = 0.8f + 0.2f * std::sqrt(1.0f - d2 / (half * half));
      }
      float r, g, b;
      if (hand) {
        /* skin, in the hand's own frame (it moves with the palm) */
        const float v = texture((px - cx) / s * 2 + 300, (py - cy) / s * 2 + 300, 41);
        r = (0.80f + 0.15f * v) * shade, g = (0.58f + 0.12f * v) * shade, b = (0.52f + 0.10f * v) * shade;
      } else {
        const float u = (px + panX) / s, v2 = (py + panY) / s;
        const float rib = 0.5f + 0.5f * std::cos(2 * pi * u / period);
        const float knit = 0.8f + 0.4f * noise(u / 2.5f, v2 / 2.5f, 7) * (0.5f + 0.5f * noise(u / 9.0f, v2 / 40.0f, 9));
        const float l = (0.25f + 0.65f * std::pow(rib, 0.8f)) * knit;
        r = 0.30f * l + 0.05f, g = 0.42f * l + 0.06f, b = 0.95f * l + 0.08f;
      }
      uint8_t *p = &f[((size_t)y * w + x) * 4];
      p[0] = (uint8_t)std::lround(std::min(1.0f, r) * 255), p[1] = (uint8_t)std::lround(std::min(1.0f, g) * 255);
      p[2] = (uint8_t)std::lround(std::min(1.0f, b) * 255), p[3] = 255;
      if (mask && hand) (*mask)[(size_t)y * w + x] = 1;
    }
  return f;
}
/* the mask grown by `r` pixels (a square), cheaply: rows then columns */
std::vector<uint8_t> grown(const std::vector<uint8_t> &m, int w, int h, int r) {
  std::vector<uint8_t> a(m.size(), 0), b(m.size(), 0);
  for (int y = 0; y < h; y++) {
    int last = -1000000;
    for (int x = 0; x < w; x++) if (m[(size_t)y * w + x]) last = x; else if (x - last <= r) a[(size_t)y * w + x] = 1;
    last = 1000000;
    for (int x = w - 1; x >= 0; x--) { if (m[(size_t)y * w + x]) { last = x; a[(size_t)y * w + x] = 1; } else if (last - x <= r) a[(size_t)y * w + x] = 1; }
  }
  for (int x = 0; x < w; x++) {
    int last = -1000000;
    for (int y = 0; y < h; y++) if (a[(size_t)y * w + x]) last = y, b[(size_t)y * w + x] = 1; else if (y - last <= r) b[(size_t)y * w + x] = 1;
    last = 1000000;
    for (int y = h - 1; y >= 0; y--) if (a[(size_t)y * w + x]) last = y; else if (last - y <= r) b[(size_t)y * w + x] = 1;
  }
  return b;
}
/* PSNR and the share of pixels off by more than 40 (of 255, any channel) where `m` is `want` */
struct Region {
  double psnr = 0.0, off = 0.0;
};
Region region(const Frame &a, const Frame &b, const std::vector<uint8_t> &m, uint8_t want) {
  double sum = 0.0;
  size_t n = 0, bad = 0;
  for (size_t i = 0; i < m.size(); i++) {
    if (m[i] != want) continue;
    int worst = 0;
    for (int c = 0; c < 3; c++) {
      const int d = (int)a[i * 4 + c] - (int)b[i * 4 + c];
      sum += (double)d * d, worst = std::max(worst, std::abs(d));
    }
    n++, bad += worst > 40;
  }
  Region r;
  const double mse = sum / (double)std::max<size_t>(n * 3, 1);
  r.psnr = mse <= 1e-9 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / mse);
  r.off = n ? (double)bad / (double)n : 0.0;
  return r;
}
/* a crop of several frames side by side, as one PNG */
void crops(const std::string &path, const std::vector<const Frame *> &frames, int w, int x0, int y0, int cw, int ch) {
  Frame out((size_t)cw * frames.size() * ch * 4);
  for (size_t k = 0; k < frames.size(); k++)
    for (int y = 0; y < ch; y++)
      std::memcpy(&out[(((size_t)y * cw * frames.size()) + k * cw) * 4], &(*frames[k])[(((size_t)(y0 + y) * w) + x0) * 4], (size_t)cw * 4);
  savePng(path, out.data(), cw * (int)frames.size(), ch);
}

/* ---- (3.1.4) a camera's turn, with the game's motion vectors ---- */
namespace turn {
/* the content moves left by `speed` px per frame (the camera turns right); the box moves on its own, right and down */
struct Look {
  int w, h;
  float speed;
};
float boxX(const Look &l, float time) { return 0.62f * l.w + 0.35f * l.speed * time; }   /* the box's own motion against the screen */
float boxY(const Look &l, float time) { return 0.62f * l.h + 0.004f * l.h * time; }
/* the picture without its HUD at one moment, and which layer a pixel is (0 the scene, 1 the box) */
void sceneAt(const Look &l, float time, float x, float y, float *rgb, int *layer) {
  const float s = (float)l.h / 1080.0f;
  const float bx = boxX(l, time), by = boxY(l, time), br = 0.09f * l.h;
  if (std::fabs(x - bx) < br && std::fabs(y - by) < br) {
    const float v = texture((x - bx) / s * 1.5f + 300, (y - by) / s * 1.5f + 300, 41);
    rgb[0] = 0.85f * v + 0.1f, rgb[1] = 0.3f * v + 0.2f, rgb[2] = 0.15f;
    *layer = 1;
    return;
  }
  *layer = 0;
  const float u = (x + l.speed * time) / s, v = y / s;   /* world, in 1080-row pixels */
  if (y < 0.36f * l.h) {   /* a smooth sky: almost nothing for block matching to hold on to */
    const float n = 0.035f * noise(u / 90, v / 90, 7);
    rgb[0] = 0.35f + 0.25f * (float)y / l.h + n, rgb[1] = 0.55f + 0.2f * (float)y / l.h + n, rgb[2] = 0.85f + n;
    return;
  }
  const float period = 44.0f;   /* pillars: a pattern that matches itself one period away */
  const float inPeriod = u - period * std::floor(u / period);
  if (y < 0.55f * l.h && inPeriod < 14.0f) {
    const float shade = 0.45f + 0.25f * std::sin(inPeriod / 14.0f * 3.14159f);
    rgb[0] = rgb[1] = rgb[2] = shade;
    return;
  }
  const float t = texture(u, v, 3);
  const bool tile = (((int)std::floor(u / 96) + (int)std::floor(v / 96)) & 1) != 0;
  rgb[0] = t * (tile ? 0.9f : 0.55f), rgb[1] = t * 0.75f, rgb[2] = 0.2f + 0.45f * (1 - t);
}
/* the HUD: text bars top left, a map bottom left, a crosshair in the middle; true where it is */
bool hudAt(const Look &l, int x, int y, float *rgb) {
  const float s = (float)l.h / 1080.0f;
  if (x > 40 * s && x < 520 * s && y > 40 * s && y < 140 * s) {
    const int row = (int)((y - 40 * s) / (20 * s));
    if ((row & 1) == 0 && ((int)(x / (9 * s)) % 5) != 4) {
      rgb[0] = rgb[1] = rgb[2] = 0.95f;
      return true;
    }
  }
  if (x > 40 * s && x < 300 * s && y > l.h - 300 * s && y < l.h - 40 * s) {
    const float v = texture(x / s * 2, y / s * 2, 77);
    rgb[0] = 0.1f + 0.3f * v, rgb[1] = 0.3f + 0.5f * v, rgb[2] = 0.2f;
    return true;
  }
  const float cx = std::fabs(x + 0.5f - 0.5f * l.w), cy = std::fabs(y + 0.5f - 0.5f * l.h);
  if ((cx < 2 * s && cy < 22 * s && cy > 6 * s) || (cy < 2 * s && cx < 22 * s && cx > 6 * s)) {
    rgb[0] = 0.1f, rgb[1] = 1.0f, rgb[2] = 0.2f;
    return true;
  }
  return false;
}
/* the frame at `time` (in real frames), with motion blur over half a frame when `blur`; `hud` gets 1 where the HUD is */
Frame frame(const Look &l, float time, bool blur, std::vector<uint8_t> *hud = nullptr) {
  Frame f((size_t)l.w * l.h * 4);
  if (hud) hud->assign((size_t)l.w * l.h, 0);
  const int taps = blur ? 5 : 1;
  for (int y = 0; y < l.h; y++)
    for (int x = 0; x < l.w; x++) {
      float rgb[3] = {0, 0, 0}, sum[3] = {0, 0, 0};
      uint8_t *p = &f[((size_t)y * l.w + x) * 4];
      if (hudAt(l, x, y, rgb)) {
        if (hud) (*hud)[(size_t)y * l.w + x] = 1;
      } else {
        for (int k = 0; k < taps; k++) {
          const float at = time + (taps > 1 ? 0.5f * ((float)k / (float)(taps - 1) - 0.5f) : 0.0f);
          int layer;
          sceneAt(l, at, x + 0.5f, y + 0.5f, rgb, &layer);
          for (int c = 0; c < 3; c++) sum[c] += rgb[c];
        }
        for (int c = 0; c < 3; c++) rgb[c] = sum[c] / (float)taps;
      }
      for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::lround(std::min(1.0f, std::max(0.0f, rgb[c])) * 255);
      p[3] = 255;
    }
  return f;
}
/* (3.2.22) the game's depth of the frame at `time`, near = bright: the sky far, the ground coming nearer down the picture,
   the pillars standing nearer than the ground seen between them, the box nearer still. Sharp, as a depth buffer is (the
   picture's motion blur is not in it), and WITHOUT THE HUD, which a game draws after it: under the HUD's text, its map and
   its crosshair it holds the scene behind them, steps and all, moving with the turn */
Frame depth(const Look &l, float time) {
  Frame d((size_t)l.w * l.h * 4, 255);
  const float s = (float)l.h / 1080.0f;
  for (int y = 0; y < l.h; y++)
    for (int x = 0; x < l.w; x++) {
      float rgb[3];
      int layer;
      sceneAt(l, time, x + 0.5f, y + 0.5f, rgb, &layer);
      const float u = (x + 0.5f + l.speed * time) / s, inPeriod = u - 44.0f * std::floor(u / 44.0f);
      float z = 0.02f;
      if (layer == 1) z = 0.6f;
      else if (y >= 0.36f * l.h && y < 0.55f * l.h && inPeriod < 14.0f) z = 0.32f;
      else if (y >= 0.36f * l.h) z = 0.12f + 0.45f * ((float)y / l.h - 0.36f) / 0.64f;
      uint8_t *q = &d[((size_t)y * l.w + x) * 4];
      q[0] = q[1] = q[2] = (uint8_t)std::lround(z * 255);
    }
  return d;
}
/* the game's vectors of the frame at `time`, as the layer sends them: DLSS's render size (half), reduced to the field, each
   vector in render pixels to where that pixel was one frame before. The HUD is not in them */
gamemotion::Field field(const Look &l, float time) {
  gamemotion::Field f;
  f.renderW = (uint32_t)l.w / 2, f.renderH = (uint32_t)l.h / 2;
  shMotionField(f.renderW, f.renderH, &f.w, &f.h);
  f.seq = (uint64_t)time + 1, f.format = 97 /* R16G16B16A16_SFLOAT */, f.flags = SH_MOTION_FROM_NEURAL;
  f.xy.resize((size_t)f.w * f.h * 2);
  const float toRender = (float)f.renderW / (float)l.w;
  for (uint32_t j = 0; j < f.h; j++)
    for (uint32_t i = 0; i < f.w; i++) {
      const float x = ((float)i + 0.5f) / (float)f.w * (float)l.w, y = ((float)j + 0.5f) / (float)f.h * (float)l.h;
      float rgb[3];
      int layer;
      sceneAt(l, time, x, y, rgb, &layer);
      float px, py;   /* where it was a frame before, minus where it is, in screen pixels */
      if (layer == 1) px = boxX(l, time - 1) - boxX(l, time), py = boxY(l, time - 1) - boxY(l, time);
      else px = l.speed, py = 0.0f;
      /* stored as half floats, as the layer's field is */
      f.xy[((size_t)j * f.w + i) * 2] = gamemotion::halfToFloat(gamemotion::floatToHalf(px * toRender));
      f.xy[((size_t)j * f.w + i) * 2 + 1] = gamemotion::halfToFloat(gamemotion::floatToHalf(py * toRender));
    }
  return f;
}
/* how far a frame's edges are from the true ones: the mean absolute difference of their gradient's size (Sobel over the
   luminance, 0 to 255). A ghost puts an edge where there is none and halves the real one */
double edgeError(const Frame &a, const Frame &b, int w, int h) {
  auto luma = [&](const Frame &f, int x, int y) {
    const uint8_t *p = &f[((size_t)y * w + x) * 4];
    return 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
  };
  auto grad = [&](const Frame &f, int x, int y) {
    const float gx = luma(f, x + 1, y - 1) + 2 * luma(f, x + 1, y) + luma(f, x + 1, y + 1) - luma(f, x - 1, y - 1) - 2 * luma(f, x - 1, y) - luma(f, x - 1, y + 1);
    const float gy = luma(f, x - 1, y + 1) + 2 * luma(f, x, y + 1) + luma(f, x + 1, y + 1) - luma(f, x - 1, y - 1) - 2 * luma(f, x, y - 1) - luma(f, x + 1, y - 1);
    return std::sqrt(gx * gx + gy * gy) * 0.25f;
  };
  double sum = 0.0;
  for (int y = 1; y < h - 1; y++)
    for (int x = 1; x < w - 1; x++) sum += std::fabs(grad(a, x, y) - grad(b, x, y));
  return sum / ((double)(w - 2) * (h - 2));
}
}  // namespace turn

/* ---- (3.2.16) a night street: what moves in front of a panning background, and the noise at its edges ---- */
namespace street {
struct Look {
  int w, h;
  float pan;   /* the street moves left by this many px per real frame (the camera turns right) */
};
float distToSegment(float px, float py, float ax, float ay, float bx, float by) {
  const float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
  const float k = std::min(1.0f, std::max(0.0f, (wx * vx + wy * vy) / (vx * vx + vy * vy)));
  return std::hypot(wx - k * vx, wy - k * vy);
}
/* the walker's and the car's places, in 1080-row pixels: the walker drifts right slowly (a third-person camera keeps it near
   the middle while the street turns behind it), the car drives right at half the turn's speed */
float walkerX(const Look &l, float time) { return 0.56f * 1080.0f * (float)l.w / (float)l.h + 6.0f * time; }
float carX(const Look &l, float time) { return 0.20f * 1080.0f * (float)l.w / (float)l.h + 0.5f * l.pan * 1080.0f / (float)l.h * time; }
/* the picture at one moment and which layer a pixel is: 0 the street, 1 the walker, 2 the car */
void sceneAt(const Look &l, float time, float x, float y, float *rgb, int *layer) {
  const float s = (float)l.h / 1080.0f, X = x / s, Y = y / s;
  /* the walker: a dark figure with little texture (a black suit at night), a lighter head, a thin arm that swings and a
     thin bright blade at its end */
  {
    const float dx = X - walkerX(l, time), dy = Y - 640.0f;
    const float swing = -0.45f + 0.22f * time, ex = 40.0f + 135.0f * std::cos(swing), ey = -120.0f + 135.0f * std::sin(swing);
    const float bx = ex + 190.0f * std::cos(swing - 0.6f), by = ey + 190.0f * std::sin(swing - 0.6f);
    if (distToSegment(dx, dy, ex, ey, bx, by) < 5.0f) {
      rgb[0] = 0.88f, rgb[1] = 0.9f, rgb[2] = 1.0f, *layer = 1;
      return;
    }
    if (std::hypot(dx, dy + 190.0f) < 34.0f) {
      rgb[0] = 0.46f, rgb[1] = 0.34f, rgb[2] = 0.28f, *layer = 1;
      return;
    }
    const bool torso = std::fabs(dx) < 52.0f && dy > -150.0f && dy < 40.0f;
    const bool legs = std::fabs(std::fabs(dx) - 29.0f) < 19.0f && dy >= 40.0f && dy < 260.0f;
    const bool arm = distToSegment(dx, dy, 40.0f, -120.0f, ex, ey) < 12.0f;
    if (torso || legs || arm) {
      const float v = 0.06f + 0.05f * texture(dx * 2 + 500, dy * 2 + 500, 91);
      rgb[0] = v, rgb[1] = v, rgb[2] = v * 1.15f, *layer = 1;
      return;
    }
  }
  /* the car: a flat body (nothing inside it for block matching to hold on to), dark windows and wheels */
  {
    const float dx = X - carX(l, time), dy = Y - 790.0f;
    const bool body = std::fabs(dx) < 230.0f && std::fabs(dy) < 62.0f, roof = std::fabs(dx) < 150.0f && dy > -118.0f && dy <= -62.0f;
    const bool wheel = std::hypot(std::fabs(dx) - 140.0f, dy - 62.0f) < 38.0f;
    if (wheel) {
      rgb[0] = rgb[1] = rgb[2] = 0.03f, *layer = 2;
      return;
    }
    if (roof) {
      rgb[0] = 0.05f, rgb[1] = 0.09f, rgb[2] = 0.12f, *layer = 2;
      return;
    }
    if (body) {
      rgb[0] = 0.44f, rgb[1] = 0.05f, rgb[2] = 0.08f, *layer = 2;
      return;
    }
  }
  *layer = 0;
  const float u = X + l.pan / s * time, v = Y;
  if (v < 300.0f) {   /* a dark wall with neon signs: flat, bright, sharp */
    const float inP = u - 520.0f * std::floor(u / 520.0f);
    const int which = ((int)std::floor(u / 520.0f) % 3 + 3) % 3;
    if (inP > 60.0f && inP < 300.0f && v > 110.0f && v < 190.0f) {
      rgb[0] = which == 0 ? 1.0f : which == 1 ? 0.1f : 0.95f, rgb[1] = which == 0 ? 0.1f : 0.9f, rgb[2] = which == 2 ? 0.15f : which == 0 ? 0.6f : 1.0f;
      return;
    }
    const float w = 0.05f + 0.03f * texture(u, v, 5);
    rgb[0] = w, rgb[1] = w, rgb[2] = w * 1.3f;
    return;
  }
  if (v < 620.0f) {   /* a building's windows, some of them lit */
    const int cx = (int)std::floor(u / 64.0f), cy = (int)std::floor(v / 80.0f);
    const float inX = u - 64.0f * (float)cx, inY = v - 80.0f * (float)cy;
    if (inX > 10.0f && inX < 54.0f && inY > 12.0f && inY < 68.0f && hash(cx, cy, 17) > 0.55f) {
      const float k = 0.6f + 0.4f * hash(cx, cy, 18);
      rgb[0] = 0.75f * k, rgb[1] = 0.6f * k, rgb[2] = 0.3f * k;
      return;
    }
    const float w = 0.06f + 0.03f * texture(u, v, 6);
    rgb[0] = rgb[1] = rgb[2] = w;
    return;
  }
  /* wet asphalt, with a lane's marks */
  if (v > 960.0f && v < 972.0f && u - 240.0f * std::floor(u / 240.0f) < 120.0f) {
    rgb[0] = rgb[1] = rgb[2] = 0.6f;
    return;
  }
  const float g = 0.07f + 0.06f * texture(u, v, 9);
  rgb[0] = g, rgb[1] = g, rgb[2] = g * 1.1f;
}
/* the frame at `time` (in real frames), 2x2 samples per pixel; `front` gets 1 where the walker or the car is */
Frame frame(const Look &l, float time, std::vector<uint8_t> *front = nullptr) {
  Frame f((size_t)l.w * l.h * 4);
  if (front) front->assign((size_t)l.w * l.h, 0);
  for (int y = 0; y < l.h; y++)
    for (int x = 0; x < l.w; x++) {
      float sum[3] = {0, 0, 0};
      bool any = false;
      for (int k = 0; k < 4; k++) {
        float rgb[3];
        int layer;
        sceneAt(l, time, (float)x + 0.25f + 0.5f * (float)(k & 1), (float)y + 0.25f + 0.5f * (float)(k >> 1), rgb, &layer);
        for (int c = 0; c < 3; c++) sum[c] += rgb[c];
        any = any || layer != 0;
      }
      uint8_t *p = &f[((size_t)y * l.w + x) * 4];
      for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::lround(std::min(1.0f, std::max(0.0f, sum[c] * 0.25f)) * 255);
      p[3] = 255;
      if (front && any) (*front)[(size_t)y * l.w + x] = 1;
    }
  return f;
}
/* (3.2.22) the depth map of the frame at `time`, as a game's depth buffer is: one sample per pixel, no smoothing along the
   outlines, near = bright. The wall and the building far, the asphalt coming nearer down the picture, and the walker and
   the car, upright things, at the depth of the ground they stand on (so a leg hardly differs from the asphalt next to it,
   and the arm over the windows does by a quarter of the range). The building is a row of blocks, every other one standing
   a step nearer: steps of depth that go by with the street, which is what a map that comes late puts in the wrong place.
   A frame, its first three channels */
float groundDepth(float Y) { return 0.15f + 0.35f * (Y - 620.0f) / 460.0f; }
Frame depth(const Look &l, float time) {
  Frame d((size_t)l.w * l.h * 4, 255);
  const float s = (float)l.h / 1080.0f;
  for (int y = 0; y < l.h; y++)
    for (int x = 0; x < l.w; x++) {
      float rgb[3];
      int layer;
      sceneAt(l, time, (float)x + 0.5f, (float)y + 0.5f, rgb, &layer);
      const float Y = ((float)y + 0.5f) / s;
      const float u = ((float)x + 0.5f) / s + l.pan / s * time;
      const bool block = Y >= 300.0f && Y < 620.0f && (((int)std::floor(u / 448.0f)) & 1) != 0;
      const float z = layer == 1 ? groundDepth(900.0f) : layer == 2 ? groundDepth(890.0f) : Y < 620.0f ? (block ? 0.19f : 0.1f) : groundDepth(Y);
      uint8_t *q = &d[((size_t)y * l.w + x) * 4];
      q[0] = q[1] = q[2] = (uint8_t)std::lround(z * 255);
    }
  return d;
}
/* a map reduced by a whole factor: each point the average of its block, or (`point`) the sample in its middle, which is
   what reading one point in every few of a shared buffer gives */
Frame reduced(const Frame &d, int w, int h, int factor, bool point) {
  const int rw = w / factor, rh = h / factor;
  Frame out((size_t)rw * rh * 4, 255);
  for (int y = 0; y < rh; y++)
    for (int x = 0; x < rw; x++) {
      int sum = 0;
      if (point) {
        sum = d[((size_t)(y * factor + factor / 2) * w + x * factor + factor / 2) * 4] * factor * factor;
      } else {
        for (int j = 0; j < factor; j++)
          for (int i = 0; i < factor; i++) sum += d[((size_t)(y * factor + j) * w + x * factor + i) * 4];
      }
      uint8_t *q = &out[((size_t)y * rw + x) * 4];
      q[0] = q[1] = q[2] = (uint8_t)((sum + factor * factor / 2) / (factor * factor));
    }
  return out;
}
/* a map whose scale was set anew (a reader that stretches each map to its own nearest and farthest point): v * gain + offset */
Frame rescaled(const Frame &d, float gain, float offset) {
  Frame out = d;
  for (size_t i = 0; i < out.size(); i += 4)
    out[i] = out[i + 1] = out[i + 2] = (uint8_t)std::lround(std::min(255.0f, std::max(0.0f, (float)d[i] * gain + offset * 255.0f)));
  return out;
}
/* the game's vectors of the frame at `time`, as turn::field: the walker's are its body's (its arm's swing is not in them) */
gamemotion::Field field(const Look &l, float time) {
  gamemotion::Field f;
  f.renderW = (uint32_t)l.w / 2, f.renderH = (uint32_t)l.h / 2;
  shMotionField(f.renderW, f.renderH, &f.w, &f.h);
  f.seq = (uint64_t)time + 1, f.format = 97 /* R16G16B16A16_SFLOAT */, f.flags = SH_MOTION_FROM_NEURAL;
  f.xy.resize((size_t)f.w * f.h * 2);
  const float toRender = (float)f.renderW / (float)l.w, s = (float)l.h / 1080.0f;
  for (uint32_t j = 0; j < f.h; j++)
    for (uint32_t i = 0; i < f.w; i++) {
      float rgb[3];
      int layer;
      sceneAt(l, time, ((float)i + 0.5f) / (float)f.w * (float)l.w, ((float)j + 0.5f) / (float)f.h * (float)l.h, rgb, &layer);
      const float px = layer == 1 ? (walkerX(l, time - 1) - walkerX(l, time)) * s : layer == 2 ? (carX(l, time - 1) - carX(l, time)) * s : l.pan;
      f.xy[((size_t)j * f.w + i) * 2] = gamemotion::halfToFloat(gamemotion::floatToHalf(px * toRender));
      f.xy[((size_t)j * f.w + i) * 2 + 1] = 0.0f;
    }
  return f;
}
/* Edges that are in the generated frame and not in the true one, where `m` is set: the generated frame's gradient (of the
   luminance, 0 to 1) over the largest gradient the true frame has within `near` pixels (two at 1080 rows), summed where it
   is over, per thousand pixels. A ghost, a torn outline or a patch read from the wrong place all draw edges the true frame
   does not have; a soft or slightly misplaced edge does not. `alsoA` and `alsoB`, for a recording: the two real frames it
   was made from count as true too (a game's frame halfway is not always halfway between its neighbours) */
double spurious(const Frame &made, const Frame &truth, const std::vector<uint8_t> &m, int w, int h, int near, const Frame *alsoA = nullptr,
                const Frame *alsoB = nullptr) {
  auto gradient = [&](const Frame &f) {
    std::vector<float> g((size_t)w * h, 0.0f);
    auto luma = [&](int x, int y) {
      const uint8_t *p = &f[((size_t)y * w + x) * 4];
      return (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f;
    };
    for (int y = 1; y < h; y++)
      for (int x = 1; x < w; x++) g[(size_t)y * w + x] = std::fabs(luma(x, y) - luma(x - 1, y)) + std::fabs(luma(x, y) - luma(x, y - 1));
    return g;
  };
  const std::vector<float> own = gradient(made);
  std::vector<float> real = gradient(truth);
  for (const Frame *also : {alsoA, alsoB}) {
    if (!also) continue;
    const std::vector<float> g = gradient(*also);
    for (size_t i = 0; i < real.size(); i++) real[i] = std::max(real[i], g[i]);
  }
  double sum = 0.0;
  size_t n = 0;
  for (int y = near; y < h - near; y++)
    for (int x = near; x < w - near; x++) {
      if (!m[(size_t)y * w + x]) continue;
      float most = 0.0f;
      for (int j = -near; j <= near; j++)
        for (int i = -near; i <= near; i++) most = std::max(most, real[(size_t)(y + j) * w + x + i]);
      sum += std::max(0.0f, own[(size_t)y * w + x] - most), n++;
    }
  return n ? sum / (double)n * 1000.0 : 0.0;
}
}  // namespace street

// Current pair, either map delayed, either missing, supplied vectors, then a current pair again.
int cameraPan() {
  constexpr int w = 800, h = 450;
  const street::Look look{w, h, 20.0f};
  const Frame a = street::frame(look, 0.0f), b = street::frame(look, 1.0f);
  const Frame first = street::depth(look, 0.0f), second = street::depth(look, 1.0f);
  std::vector<uint16_t> prior;
  gamemotion::prior(street::field(look, 1.0f), gamemotion::Reading{0, 1, 1}, 1.0f, Weft::kPriorW, Weft::kPriorH, prior);
  Bench bench;
  bench.start(w, h, true, 4, w, h, false);
  for (int mode : {0, 1, 2, 3, 4, 5, 0}) {
    bench.batchWith(a, b, 4, mode == 5 ? &prior : nullptr, 1, nullptr, nullptr, mode == 3 ? nullptr : &first,
                    mode == 4 ? nullptr : &second, mode != 1, mode != 2);
    const auto pan = bench.scene(1);
    const float wanted = mode == 0 ? -look.pan * bench.fg.flowWidth() / w : 0.0f;
    std::printf("pan case %d: %.2f texels, expected %.2f, support %.2f\n", mode, pan[0], wanted, pan[1]);
    const bool valid = mode == 0 ? std::abs(pan[0] - wanted) <= 3.0f && pan[1] > 0.12f : pan[0] == 0.0f && pan[1] == 0.0f;
    if (!valid) return 1;
  }
  return 0;
}

/* weft_test edges WIDTH HEIGHT OUTDIR [MULT] (see the head of this file) */
int edges(int w, int h, const std::string &out, int mult) {
  mult = std::max(2, std::min(8, mult));
  Bench bench;
  bench.start(w, h, false, (uint32_t)std::max(2, mult));
  /* (3.2.22) the ways with a depth map of each real frame. `divide`: the map's size, the frame's over this; `point`: reduced
     by taking one sample, not the block's average; `late`: each frame gets the map of the frame before it; `scale`: the
     newest frame's map as gain and offset of the true one (a reader that stretches each map on its own); `vectors`: with
     the game's vectors too, which is how a game that gives its depth comes */
  struct DepthWay {
    const char *name;
    int divide;
    bool point, late;
    float gain, offset;
    bool vectors;
  };
  const DepthWay depthWays[] = {
      {"Weft + depth", 1, false, false, 1.0f, 0.0f, false},
      {"Weft + depth + vectors", 1, false, false, 1.0f, 0.0f, true},
      {"depth at 1/2", 2, false, false, 1.0f, 0.0f, false},
      {"depth at 1/4", 4, false, false, 1.0f, 0.0f, false},
      {"depth at 1/4, one point", 4, true, false, 1.0f, 0.0f, false},
      {"depth at 1/8", 8, false, false, 1.0f, 0.0f, false},
      {"depth one frame late", 1, false, true, 1.0f, 0.0f, false},
      {"depth scaled anew", 1, false, false, 0.88f, 0.04f, false},
      {"1/4, point, scaled", 4, true, false, 0.88f, 0.04f, false},
      {"1/4, point, scaled + vectors", 4, true, false, 0.88f, 0.04f, true},
      {"1/4, point, late + vectors", 4, true, true, 1.0f, 0.0f, true},
  };
  constexpr int kPlain = 3, kDepthWays = (int)(sizeof depthWays / sizeof depthWays[0]), kWays = kPlain + kDepthWays;
  const char *plainWays[kPlain] = {"plain blend", "Weft", "Weft + game vectors"};
  auto nameOf = [&](int way) { return way < kPlain ? plainWays[way] : depthWays[way - kPlain].name; };
  /* one bench for each size of map, made when first used */
  std::map<int, std::unique_ptr<Bench>> deep;
  auto deepBench = [&](int divide) -> Bench & {
    std::unique_ptr<Bench> &slot = deep[divide];
    if (!slot) {
      slot = std::make_unique<Bench>();
      slot->start(w, h, true, (uint32_t)std::max(2, mult), w / divide, h / divide, false);
    }
    return *slot;
  };
  double sumBand[kWays] = {}, sumSpur[kWays] = {}, sumAll[kWays] = {}, sumOff[kWays] = {};
  std::printf("x%d, %dx%d; per way: PSNR dB of the frame · of the band around what moves in front · share of the band off by more than 40 · "
              "edges that are not in the true frame (per thousand px of the band, lower is better)\n", mult, w, h);
  const int reach = std::max(4, (int)std::lround(24.0 * h / 1080.0)), near = std::max(2, (int)std::lround(2.0 * h / 1080.0));
  const float pans[] = {0.01f, 0.025f, 0.05f};
  for (float share : pans) {
    const street::Look look{w, h, share * (float)w};
    const Frame a = street::frame(look, 0.0f), b = street::frame(look, 1.0f);
    const Frame depthBefore = street::depth(look, -1.0f), depthA = street::depth(look, 0.0f), depthB = street::depth(look, 1.0f);
    std::vector<Frame> truths;
    std::vector<std::vector<uint8_t>> bands;
    for (int k = 1; k < mult; k++) {
      std::vector<uint8_t> front;
      truths.push_back(street::frame(look, (float)k / (float)mult, &front));
      bands.push_back(grown(front, w, h, reach));
    }
    std::vector<uint16_t> prior;
    gamemotion::prior(street::field(look, 1.0f), gamemotion::Reading{0, 1, 1}, 1.0f, Weft::kPriorW, Weft::kPriorH, prior);
    std::vector<std::vector<Frame>> made(kWays);
    std::printf("turn of %4.1f %% of the width per real frame (%.0f px):\n", share * 100, look.pan);
    for (int way = 0; way < kWays; way++) {
      if (way == 0) {
        for (int k = 1; k < mult; k++) made[0].push_back(blendAt(a, b, (float)k / (float)mult));
      } else if (way < kPlain) {
        made[(size_t)way] = bench.batchWith(a, b, mult, way == 2 ? &prior : nullptr, 1, nullptr, nullptr);
      } else {
        const DepthWay &d = depthWays[way - kPlain];
        Frame mapA = d.late ? depthBefore : depthA, mapB = d.late ? depthA : depthB;
        if (d.divide > 1) mapA = street::reduced(mapA, w, h, d.divide, d.point), mapB = street::reduced(mapB, w, h, d.divide, d.point);
        if (d.gain != 1.0f || d.offset != 0.0f) mapB = street::rescaled(mapB, d.gain, d.offset);
        made[(size_t)way] = deepBench(d.divide).batchWith(a, b, mult, d.vectors ? &prior : nullptr, 1, nullptr, nullptr, &mapA, &mapB, !d.late, !d.late);
      }
      if (std::getenv("WEFT_FLOWDUMP") && (way == 1 || way == 2 || way == kPlain || way == kPlain + 1)) {
        /* the flow's error against the scene's own motion, as a picture: left the forward flow on the previous frame's grid,
           right the backward one on the newest's; grey = the layer (darker in front), red = off by more than 2 texels */
        Bench &from = way < kPlain ? bench : deepBench(1);
        const std::vector<float> flow = from.lastFlow();
        const int fw = from.fg.flowWidth(), fh = from.fg.flowHeight();
        const float toFlow = (float)fw / (float)w, s = (float)h / 1080.0f;
        Frame picture((size_t)fw * 2 * fh * 4, 255);
        for (int side = 0; side < 2; side++)
          for (int y = 0; y < fh; y++)
            for (int x = 0; x < fw; x++) {
              float rgb[3];
              int layer;
              street::sceneAt(look, (float)side, ((float)x + 0.5f) / toFlow, ((float)y + 0.5f) / toFlow, rgb, &layer);
              float tx = layer == 1 ? 6.0f * s : layer == 2 ? 0.5f * look.pan : -look.pan;
              tx *= toFlow * (side == 0 ? 1.0f : -1.0f);
              const float *v = &flow[((size_t)y * fw + x) * 4 + side * 2];
              const float err = std::hypot(v[0] - tx, v[1]);
              uint8_t *q = &picture[((size_t)y * fw * 2 + side * fw + x) * 4];
              const uint8_t grey = layer == 0 ? 200 : 90;
              q[0] = err > 2.0f ? 255 : grey, q[1] = err > 2.0f ? (uint8_t)std::max(0.0f, 160.0f - err * 8.0f) : grey, q[2] = err > 2.0f ? 0 : grey;
            }
        char name[64];
        std::snprintf(name, sizeof name, "/flowerr-%d-%03d.png", way, (int)std::lround(share * 1000));
        savePng(out + name, picture.data(), fw * 2, fh);
      }
      if (way == 1) {
        const std::vector<float> r = bench.regions();
        std::printf("  what each part of the picture does, forward (%% of the width; the street's is %.1f):", -share * 100);
        for (size_t i = 0; i < r.size() / 2; i += 4) std::printf(" %.1f", r[i] * 100);
        std::printf(" · share of each that agrees:");
        for (size_t i = r.size() / 2; i < r.size(); i += 4) std::printf(" %.2f", r[i]);
        std::printf("\n");
      }
      double all = 0, band = 0, off = 0, spur = 0;
      for (int k = 1; k < mult; k++) {
        const Frame &g = made[(size_t)way][(size_t)k - 1], &t = truths[(size_t)k - 1];
        const Region r = region(g, t, bands[(size_t)k - 1], 1);
        all += ::psnr(g, t) / (mult - 1), band += r.psnr / (mult - 1), off += r.off * 100.0 / (mult - 1);
        spur += street::spurious(g, t, bands[(size_t)k - 1], w, h, near) / (mult - 1);
      }
      std::printf("  %-28s %6.2f dB · band %6.2f dB · off %5.2f %% · false edges %6.2f\n", nameOf(way), all, band, off, spur);
      sumAll[way] += all, sumBand[way] += band, sumOff[way] += off, sumSpur[way] += spur;
    }
    /* the crops, halfway: a, the truth, the blend, Weft, with the vectors, with the depth, with both, with the map as a
       game's would come, b; around the walker and around the car */
    const int half = mult / 2 - 1;
    std::vector<const Frame *> row = {&a, &truths[(size_t)half]};
    for (int way : {0, 1, 2, kPlain, kPlain + 1, kPlain + 9}) row.push_back(&made[(size_t)way][(size_t)half]);
    row.push_back(&b);
    char name[64];
    const float s = (float)h / 1080.0f;
    const int cw = std::min(w / 4, (int)(520 * s)), ch = (int)(660 * s);
    std::snprintf(name, sizeof name, "/walker-%03d.png", (int)std::lround(share * 1000));
    crops(out + name, row, w, std::max(0, std::min(w - cw, (int)(street::walkerX(look, 0.5f) * s) - cw / 3)), (int)(290 * s), cw, ch);
    std::snprintf(name, sizeof name, "/car-%03d.png", (int)std::lround(share * 1000));
    crops(out + name, row, w, std::max(0, std::min(w - cw, (int)(street::carX(look, 0.5f) * s) - cw / 2)), (int)(600 * s), cw, (int)(330 * s));
    if (share == pans[1]) keep(out + "/depth", depthB, w, h);
  }
  std::printf("mean over the three turns:\n");
  for (int way = 0; way < kWays; way++)
    std::printf("  %-28s %6.2f dB · band %6.2f dB · off %5.2f %% · false edges %6.2f\n", nameOf(way), sumAll[way] / 3, sumBand[way] / 3, sumOff[way] / 3, sumSpur[way] / 3);
  const bool torn = sumSpur[1] > 1.15 * sumSpur[0], off = sumOff[1] > 0.5 * sumOff[0];
  if (torn) std::printf("FAIL: Weft draws %.2f times the false edges of a plain blend around what moves in front (at most 1.15)\n", sumSpur[1] / sumSpur[0]);
  if (off) std::printf("FAIL: Weft leaves %.2f of the pixels a plain blend leaves off around what moves in front (at most 0.5)\n", sumOff[1] / sumOff[0]);
  /* (3.2.22) with the game's depth and its vectors, against the vectors alone: the frame's own map, the same as a game's
     comes (a quarter of the size by points, in another scale), and a frame late */
  bool byDepth = false;
  const struct {
    int way;
    double edges, pixels;
  } asked[] = {{kPlain + 1, 0.9, 0.85}, {kPlain + 9, 0.93, 0.85}, {kPlain + 10, 1.0, 0.9}};
  for (const auto &a : asked) {
    const double e = sumSpur[a.way] / sumSpur[2], p = sumOff[a.way] / sumOff[2];
    std::printf("%s: %.2f of the false edges and %.2f of the pixels off of the vectors alone\n", nameOf(a.way), e, p);
    if (e > a.edges || p > a.pixels) std::printf("FAIL: at most %.2f and %.2f\n", a.edges, a.pixels), byDepth = true;
  }
  return torn || off || byDepth ? 1 : 0;
}

/* weft_test motion WIDTH HEIGHT OUTDIR [MULT] (see the head of this file) */
int motion(int w, int h, const std::string &out, int mult) {
  Bench bench;
  bench.start(w, h, false, (uint32_t)std::max(2, mult));
  /* (3.2.22) and with the game's depth of each real frame, a quarter of the frame's size, one sample of each block */
  constexpr int kDepthDivide = 4;
  Bench deep, deepMask;
  deep.start(w, h, true, (uint32_t)std::max(2, mult), w / kDepthDivide, h / kDepthDivide, false);
  deepMask.start(w, h, true, (uint32_t)std::max(2, mult), w / 2, h / 2, false);
  const float speeds[] = {0.02f, 0.04f, 0.07f, 0.10f, 0.15f};
  const char *ways[] = {"plain blend", "Weft before 3.1.4", "Weft, sources in frame", "Weft + game vectors", "vectors, sources anywhere", "Weft + depth",
                        "Weft + vectors + depth", "depth with the HUD's mask", "vectors + depth with mask"};
  constexpr int kWays = 9;
  gamemotion::Units units;
  bool worse = false;
  double sumPsnr[kWays] = {}, sumEdge[kWays] = {}, sumHud = 0.0, sumHudWay[kWays] = {};
  std::printf("x%d, %dx%d, motion blur over half a frame; per way: PSNR dB · edge error (0-255, lower is better) · HUD PSNR dB\n", mult, w, h);
  std::vector<double> analysisPlain, analysisPrior, batchPlain, batchPrior, analysisDepth, batchDepth, cpuPrior, cpuSpeed, cpuJudge;
  for (float speedShare : speeds) {
    const turn::Look look{w, h, speedShare * (float)w};
    std::vector<uint8_t> hud;
    const Frame a = turn::frame(look, 0.0f, true), b = turn::frame(look, 1.0f, true, &hud);
    std::vector<Frame> truths;
    for (int k = 1; k < mult; k++) truths.push_back(turn::frame(look, (float)k / (float)mult, true));
    const gamemotion::Field f = turn::field(look, 1.0f);
    /* and the same maps with the HUD stamped on them as the nearest thing there is, for a game whose layer sends its HUD's
       mask (capa/protocolo.h, 960 x 540 whatever the game's size): the reduced map at half the frame's size, and each of its
       points the HUD's wherever any pixel of its block is */
    const Frame depthA = street::reduced(turn::depth(look, 0.0f), w, h, kDepthDivide, true), depthB = street::reduced(turn::depth(look, 1.0f), w, h, kDepthDivide, true);
    const int mw = w / 2, mh = h / 2;
    Frame maskedA((size_t)mw * mh * 4, 255), maskedB = maskedA;
    for (int y = 0; y < mh; y++)
      for (int x = 0; x < mw; x++) {
        float rgb[3];
        const bool hudHere = turn::hudAt(look, 2 * x, 2 * y, rgb) || turn::hudAt(look, 2 * x + 1, 2 * y, rgb) || turn::hudAt(look, 2 * x, 2 * y + 1, rgb) ||
                             turn::hudAt(look, 2 * x + 1, 2 * y + 1, rgb);
        const size_t from = ((size_t)std::min(h / kDepthDivide - 1, 2 * y / kDepthDivide) * (w / kDepthDivide) + std::min(w / kDepthDivide - 1, 2 * x / kDepthDivide)) * 4;
        uint8_t *qa = &maskedA[((size_t)y * mw + x) * 4], *qb = &maskedB[((size_t)y * mw + x) * 4];
        qa[0] = qa[1] = qa[2] = hudHere ? 255 : depthA[from], qb[0] = qb[1] = qb[2] = hudHere ? 255 : depthB[from];
      }
    /* what the viewer does with the field before the analysis, timed */
    std::vector<uint16_t> prior;
    double t0 = now();
    gamemotion::prior(f, gamemotion::Reading{0, 1, 1}, 1.0f, Weft::kPriorW, Weft::kPriorH, prior);
    cpuPrior.push_back((now() - t0) * 1000);
    t0 = now();
    const float said = gamemotion::speedOf(f, gamemotion::Reading{0, 1, 1}, 1.0f);
    cpuSpeed.push_back((now() - t0) * 1000);
    double psnr[kWays] = {}, edge[kWays] = {}, hudPsnr[kWays] = {}, sidePsnr[kWays] = {};
    std::vector<uint8_t> sides((size_t)w * h, 0);   /* the strips a turn brings in and takes out: a tenth of the width on each side */
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) sides[(size_t)y * w + x] = (x < w / 10 || x >= w - w / 10) && !hud[(size_t)y * w + x];
    std::vector<std::vector<Frame>> made(kWays);
    for (int way = 0; way < kWays; way++) {
      if (way == 0) {
        for (int k = 1; k < mult; k++) made[0].push_back(blendAt(a, b, (float)k / (float)mult));
      } else if (way >= 5) {
        double am = 0, bm = 0;
        made[(size_t)way] = (way >= 7 ? deepMask : deep).batchWith(a, b, mult, way == 6 || way == 8 ? &prior : nullptr, 5, &am, &bm, way >= 7 ? &maskedA : &depthA,
                                                                    way >= 7 ? &maskedB : &depthB);
        analysisDepth.push_back(am), batchDepth.push_back(bm);
      } else {
        bench.fg.edgeSources(way == 2 || way == 3);
        double am = 0, bm = 0;
        made[(size_t)way] = bench.batchWith(a, b, mult, way >= 3 ? &prior : nullptr, 5, &am, &bm);
        (way >= 3 ? analysisPrior : analysisPlain).push_back(am), (way >= 3 ? batchPrior : batchPlain).push_back(bm);
        if (way == 2) {   /* the flow without the vectors: what the viewer compares them with to learn their units */
          int lw = 0, lh = 0;
          const std::vector<float> coarse = bench.coarseFlow(&lw, &lh);
          t0 = now();
          const gamemotion::Verdict v = gamemotion::judge(f, 1.0f, coarse.data(), lw, lh);
          cpuJudge.push_back((now() - t0) * 1000);
          const char *learnt = nullptr;
          units.see(v, &learnt);
          if (v.usable && v.best >= 0) {
            const gamemotion::Reading r = gamemotion::readingOf(v.best);
            std::printf("  units by the flow at %.0f %%: best %s %+d %+d (error %.4f of the motion %.4f)%s\n", speedShare * 100, gamemotion::unitName(r.unit), r.sx, r.sy,
                        v.error[v.best], v.motion, learnt ? " · learnt" : "");
          } else {
            std::printf("  units by the flow at %.0f %%: not enough motion to tell\n", speedShare * 100);
          }
        }
      }
      for (int k = 1; k < mult; k++) {
        const Frame &g = made[(size_t)way][(size_t)k - 1], &t = truths[(size_t)k - 1];
        psnr[way] += ::psnr(g, t) / (mult - 1), edge[way] += turn::edgeError(g, t, w, h) / (mult - 1);
        hudPsnr[way] += region(g, t, hud, 1).psnr / (mult - 1), sidePsnr[way] += region(g, t, sides, 1).psnr / (mult - 1);
      }
      sumPsnr[way] += psnr[way], sumEdge[way] += edge[way], sumHudWay[way] += hudPsnr[way];
    }
    sumHud += hudPsnr[2];
    std::printf("turn of %4.1f %% of the width per real frame (%.0f px; the vectors say %.1f %%):\n", speedShare * 100, look.speed, said * 100);
    for (int way = 0; way < kWays; way++)
      std::printf("  %-26s %6.2f dB · edges %5.2f · HUD %6.2f dB · side strips %6.2f dB\n", ways[way], psnr[way], edge[way], hudPsnr[way], sidePsnr[way]);
    if (psnr[3] + 0.3 < psnr[2] || edge[3] > edge[2] + 0.3) worse = true;
    if (speedShare >= 0.10f) {   /* the crops: a, the truth halfway, each way halfway, b */
      const int half = mult / 2 - 1;
      std::vector<const Frame *> row = {&a, &truths[(size_t)half]};
      for (int way = 0; way < kWays; way++) row.push_back(&made[(size_t)way][(size_t)half]);
      row.push_back(&b);
      char name[64];
      std::snprintf(name, sizeof name, "/turn-%02d.png", (int)std::lround(speedShare * 100));
      const int cw = w / 6, ch = h / 3;
      crops(out + name, row, w, w / 2 - cw / 2, h / 4, cw, ch);
      std::snprintf(name, sizeof name, "/hud-%02d.png", (int)std::lround(speedShare * 100));
      crops(out + name, row, w, 0, 0, w / 4, h / 6);
      std::snprintf(name, sizeof name, "/map-%02d.png", (int)std::lround(speedShare * 100));
      crops(out + name, row, w, 0, h - h / 3, w / 6, h / 3);
      std::snprintf(name, sizeof name, "/side-%02d.png", (int)std::lround(speedShare * 100));
      crops(out + name, row, w, w - w / 8, h / 3, w / 8, h / 3);
    }
  }
  std::printf("mean over the five turns:\n");
  for (int way = 0; way < kWays; way++) std::printf("  %-26s %6.2f dB · edges %5.2f · HUD %6.2f dB\n", ways[way], sumPsnr[way] / 5, sumEdge[way] / 5, sumHudWay[way] / 5);
  const gamemotion::Reading r = units.reading();
  const bool wrongUnits = !units.known() || !(r == gamemotion::Reading{0, 1, 1});
  std::printf("units learnt from the flow: %s\n",
              units.known() ? (std::string(gamemotion::unitName(r.unit)) + (r.sx < 0 ? ", x reversed" : "") + (r.sy < 0 ? ", y reversed" : "")).c_str() : "none");
  auto median = [](std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v.empty() ? 0.0 : v[v.size() / 2];
  };
  std::printf("card: analysis of a real frame %.2f ms without the vectors, %.2f ms with them, %.2f ms with the depth maps · a batch of %d %.2f / %.2f / %.2f ms\n",
              median(analysisPlain), median(analysisPrior), median(analysisDepth), mult - 1, median(batchPlain), median(batchPrior), median(batchDepth));
  std::printf("processor, per real frame: the prior %.3f ms, the speed %.3f ms, the units' verdict %.3f ms\n", median(cpuPrior), median(cpuSpeed), median(cpuJudge));
  /* (3.2.16) the still HUD over the turn, with the flow alone: 43.7 dB over the five turns while pass 3 took the smallest
     motion among equal seeds, 39.0 now that it takes the picture's around it, 37.9 without its standing-still exception */
  const bool hudLost = sumHud / 5 < 38.0;
  std::printf("the HUD with the flow alone, mean over the five turns: %.2f dB\n", sumHud / 5);
  if (hudLost) std::printf("FAIL: the still HUD goes with the picture around it (under 38 dB with the flow alone)\n");
  /* (3.2.22) the game's depth does not have the HUD: it must not take the HUD along with the scene under it */
  const bool hudByDepth = sumHudWay[5] < sumHudWay[2] - 7.5 || sumHudWay[6] < sumHudWay[3] - 7.5;
  std::printf("the HUD with the game's depth, which does not have it, mean over the five turns: %.2f dB (%.2f without the depth) · with the vectors too %.2f dB (%.2f)\n",
              sumHudWay[5] / 5, sumHudWay[2] / 5, sumHudWay[6] / 5, sumHudWay[3] / 5);
  std::printf("and with the HUD's mask stamped on the depth as the nearest surface: %.2f dB · with the vectors too %.2f dB\n", sumHudWay[7] / 5, sumHudWay[8] / 5);
  if (hudByDepth) std::printf("FAIL: with the game's depth the still HUD loses more than 1.5 dB\n");
  if (wrongUnits) std::printf("FAIL: the units were not learnt as render pixels, +x +y\n");
  if (worse) std::printf("FAIL: the game's vectors made a turn worse than the flow alone\n");
  return wrongUnits || worse || hudLost || hudByDepth ? 1 : 0;
}

/* weft_test motionviewer WIDTH HEIGHT: (3.1.4) FgVideo as the viewer drives it over a game, with the game's vectors handed
   in before each real frame (FgVideo::gameMotion): 26 real frames a second, x8, a slow turn, then a fast one, then calm.
   It fails unless FgVideo learns the vectors' units from its own read-back flow, analyses with them, takes the count down
   during the fast turn and gives it back once calm */
int motionViewer(int w, int h) {
  VkDev dev;
  std::string err;
  if (!dev.init({}, &err)) die("VkDev: " + err);
  int card = -1;
  if (const char *wanted = std::getenv("CARD"); wanted && *wanted) {
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(dev.instance(), &count, nullptr);
    std::vector<VkPhysicalDevice> cards(count);
    vkEnumeratePhysicalDevices(dev.instance(), &count, cards.data());
    for (uint32_t i = 0; i < count && card < 0; i++) {
      VkPhysicalDeviceProperties p{};
      vkGetPhysicalDeviceProperties(cards[i], &p);
      if (std::strstr(p.deviceName, wanted)) card = (int)i;
    }
    if (card < 0) die("CARD: no card with that in its name");
  }
  if (!dev.createDevice({}, VK_NULL_HANDLE, &err, card)) die("VkDev: " + err);
  std::printf("card: %s\n", dev.deviceName().c_str());
  Gpu g;
  g.phys = dev.phys(), g.device = dev.device(), g.family = dev.queueFamily(), g.queue = dev.queue();
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = g.family;
  VK(vkCreateCommandPool(g.device, &pci, nullptr, &g.pool));
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = g.pool, cai.commandBufferCount = 1;
  VK(vkAllocateCommandBuffers(g.device, &cai, &g.cb));
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VK(vkCreateFence(g.device, &fci, nullptr, &g.fence));
  const Image source = frameImage(g, w, h);
  Staging stage = staging(g, (VkDeviceSize)w * h * 4);
  bool first = true;
  auto put = [&](const Frame &f) {
    std::memcpy(stage.bytes, f.data(), f.size());
    begin(g);
    VkImageMemoryBarrier pre = barrier(source.image, first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT,
                                       VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyBufferToImage(g.cb, stage.buffer, source.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    VkImageMemoryBarrier post = barrier(source.image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
    first = false;
  };
  VkImg real;
  real.img = source.image, real.view = source.view, real.w = w, real.h = h;
  FgVideo fg;
  if (!fg.preparar(dev, w, h, 8, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft, false)) die("FgVideo: " + err);
  /* the turn: the content's offset (px) per real frame; the scene drawn at that offset, its vectors from the frame before */
  const turn::Look look{w, h, 1.0f};
  auto fieldBetween = [&](float before, float now) {
    gamemotion::Field f = turn::field(look, now);
    const float toRender = (float)f.renderW / (float)w;
    for (uint32_t j = 0; j < f.h; j++)
      for (uint32_t i = 0; i < f.w; i++) {
        const float x = ((float)i + 0.5f) / (float)f.w * (float)w, y = ((float)j + 0.5f) / (float)f.h * (float)h;
        float rgb[3];
        int layer;
        turn::sceneAt(look, now, x, y, rgb, &layer);
        const float px = layer == 1 ? turn::boxX(look, before) - turn::boxX(look, now) : now - before;
        const float py = layer == 1 ? turn::boxY(look, before) - turn::boxY(look, now) : 0.0f;
        f.xy[((size_t)j * f.w + i) * 2] = px * toRender, f.xy[((size_t)j * f.w + i) * 2 + 1] = py * toRender;
      }
    return f;
  };
  float offset = 0.0f, before = 0.0f;
  bool cappedFast = false, learnt = false;
  long priorsAtFast = 0;
  for (int i = 0; i < 48; i++) {
    const float share = i < 16 ? 0.05f : i < 28 ? 0.13f : 0.01f;   /* slow, fast, calm */
    before = offset, offset += share * (float)w;
    put(turn::frame(look, offset, false));
    const gamemotion::Field f = fieldBetween(before, offset);
    fg.gameMotion(true, i > 0 ? &f : nullptr, 1.0f, true);
    if (!fg.nuevoReal(real, (double)i / 26.0, &err)) die("nuevoReal: " + err);
    bool changed = false;
    fg.vista((double)i / 26.0 + 0.01, &changed);
    const FgVideo::MotionFigures m = fg.motionFigures();
    if (m.units >= 0 && !learnt) learnt = true, std::printf("  real frame %d: the units are learnt (%s)\n", i, gamemotion::unitName(gamemotion::readingOf(m.units).unit));
    if (i >= 18 && i < 28 && m.capping) cappedFast = true;
    if (i == 16) priorsAtFast = m.priors;
    if (i % 4 == 3)
      std::printf("  real frame %2d: turn %4.1f %% · speed seen %5.1f %% · %s · priors %ld · judged %ld\n", i, share * 100, m.speed * 100,
                  m.capping ? "fewer generated" : "the multiplier's", m.priors, m.judged);
  }
  vkDeviceWaitIdle(dev.device());
  const FgVideo::MotionFigures m = fg.motionFigures();
  const bool calm = !m.capping;
  fg.cerrar();
  std::printf("units %s · %ld real frames analysed with the vectors (%ld before the fast turn) · %ld with fewer generated · %s at the end\n",
              learnt ? "learnt" : "NOT learnt", m.priors, priorsAtFast, m.capped, calm ? "the multiplier's again" : "STILL CAPPED");
  const bool ok = learnt && m.priors > 0 && priorsAtFast > 0 && cappedFast && calm;
  if (!ok) std::printf("FAIL\n");
  releaseViewerTest(g, source, stage);
  return ok ? 0 : 1;
}

/* weft_test depthviewer WIDTH HEIGHT: (3.2.22) FgVideo as the viewer drives it over a game that gives its vectors AND its
   depth (FgVideo::gameMotion, FgVideo::gameDepth): the night street turning at 2.5 % of the width per real frame, x2, each
   generated frame against the scene drawn halfway. Three drives of the same frames: with the vectors alone, with each
   frame's own depth map as game_depth_reader.h gives it (480 x 270, one point of each block), and with the map of the
   frame before (a game whose depth comes a frame late). It fails unless FgVideo analyses with the maps when it is given
   them and never when it is not, and unless the frame's own maps draw fewer false edges and leave fewer pixels off
   around what moves in front than the vectors alone */
int depthViewer(int w, int h, bool fillOnly = false) {
  VkDev dev;
  std::string err;
  if (!dev.init({}, &err)) die("VkDev: " + err);
  int card = -1;
  if (const char *wanted = std::getenv("CARD"); wanted && *wanted) {
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(dev.instance(), &count, nullptr);
    std::vector<VkPhysicalDevice> cards(count);
    vkEnumeratePhysicalDevices(dev.instance(), &count, cards.data());
    for (uint32_t i = 0; i < count && card < 0; i++) {
      VkPhysicalDeviceProperties p{};
      vkGetPhysicalDeviceProperties(cards[i], &p);
      if (std::strstr(p.deviceName, wanted)) card = (int)i;
    }
    if (card < 0) die("CARD: no card with that in its name");
  }
  if (!dev.createDevice({}, VK_NULL_HANDLE, &err, card)) die("VkDev: " + err);
  std::printf("card: %s\n", dev.deviceName().c_str());
  Gpu g;
  g.phys = dev.phys(), g.device = dev.device(), g.family = dev.queueFamily(), g.queue = dev.queue();
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = g.family;
  VK(vkCreateCommandPool(g.device, &pci, nullptr, &g.pool));
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = g.pool, cai.commandBufferCount = 1;
  VK(vkAllocateCommandBuffers(g.device, &cai, &g.cb));
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VK(vkCreateFence(g.device, &fci, nullptr, &g.fence));
  const Image source = frameImage(g, w, h);
  Staging stage = staging(g, (VkDeviceSize)w * h * 4);
  bool first = true;
  auto put = [&](const Frame &f) {
    std::memcpy(stage.bytes, f.data(), f.size());
    begin(g);
    VkImageMemoryBarrier pre = barrier(source.image, first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT,
                                       VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyBufferToImage(g.cb, stage.buffer, source.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    VkImageMemoryBarrier post = barrier(source.image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
    first = false;
  };
  auto get = [&](VkImage image) {
    begin(g);
    VkImageMemoryBarrier pre = barrier(image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyImageToBuffer(g.cb, image, VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    VkImageMemoryBarrier post = barrier(image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
    Frame out((size_t)w * h * 4);
    std::memcpy(out.data(), stage.bytes, out.size());
    return out;
  };
  VkImg real;
  real.img = source.image, real.view = source.view, real.w = w, real.h = h;
  if (fillOnly) {
    FgVideo fg;
    bool ok = true;
    if (!fg.preparar(dev, w, h, 4, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft, true)) die("depthfill: " + err);
    fg.gameMotion(true, nullptr, 0.0f, false);
    gamedepth::Map map;
    map.sourceW = w, map.sourceH = h;
    map.near.resize((size_t)gamedepth::kMapW * gamedepth::kMapH);
    auto arrive = [&](int frame, int32_t pid, int late) {
      put(scene(w, h, 2.0f * frame));
      map.seq = frame + 1, map.pid = pid, map.late = late;
      std::fill(map.near.begin(), map.near.end(), (uint8_t)(32 + 16 * frame));
      fg.gameDepth(pid ? &map : nullptr);
      if (!fg.nuevoReal(real, 10.0 + frame / 60.0, &err)) die("depthfill: " + err);
    };
    auto check = [&](const char *event, long uploads, long late, bool guided) {
      if (fg.depthMaps() != uploads || fg.lateDepthMaps() != late || fg.depthPair() != guided) {
        std::printf("FAIL %s: maps %ld/%ld late %ld/%ld guided %d/%d\n", event, fg.depthMaps(), uploads, fg.lateDepthMaps(), late, fg.depthPair(), guided);
        ok = false;
      }
    };
    auto refresh = [&](int tick) {
      bool changed = false;
      const VkImageView view = fg.vistaRefresh(10.0 + tick / 165.0, 165.0, &changed);
      if (!changed || !view) die("depthfill: missing refresh");
    };
    arrive(0, 11, 0), check("first original", 1, 0, false);
    arrive(1, 11, 1), check("first pair", 2, 1, true);
    arrive(2, 11, 1), check("third original waits", 2, 1, true);
    arrive(3, 0, 0), check("arrival promotes the waiting map", 3, 2, true);
    refresh(10), check("refresh promotes an original without a map", 3, 2, false);
    arrive(4, 12, 0), check("next mapped original waits", 3, 2, false);
    arrive(5, 13, 1), check("one mapped side", 4, 2, false);
    arrive(6, 13, 0), check("both mapped but different producers", 5, 3, false);
    refresh(18), check("refresh promotes a matching pair", 6, 3, true);
    arrive(7, 14, 1), check("last fill original waits", 6, 3, true);
    fg.gameDepth(nullptr);   /* the arriving original's map cannot replace the pending one */
    if (!fg.preparar(dev, w, h, 4, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft, false)) die("depthfill: " + err);
    check("pending original becomes the first batch", 7, 4, false);
    arrive(8, 14, 0), check("first full batch pair", 8, 4, true);
    std::printf("depthfill: 9 originals at 60 fps, 165 Hz, %ld maps uploaded, %ld late; waiting, both promotions and first batch %s\n",
                fg.depthMaps(), fg.lateDepthMaps(), ok ? "ok" : "FAILED");
    fg.cerrar();
    releaseViewerTest(g, source, stage);
    return ok ? 0 : 1;
  }
  /* the frames, their truths halfway, their vectors and their depth as the reader hands it: once, for the three drives */
  constexpr int kFrames = 14, kFrom = 6;   /* the first ones only teach FgVideo the vectors' units */
  const street::Look look{w, h, 0.025f * (float)w};
  const int reach = std::max(4, (int)std::lround(24.0 * h / 1080.0)), near = std::max(2, (int)std::lround(2.0 * h / 1080.0));
  std::vector<Frame> frames, truths;
  std::vector<std::vector<uint8_t>> bands;
  std::vector<gamemotion::Field> fields;
  std::vector<gamedepth::Map> maps;
  for (int j = -1; j < kFrames; j++) {   /* maps[0] is the frame before the first one's, for the late drive */
    const Frame full = street::depth(look, (float)j);
    gamedepth::Map m;
    m.seq = (uint64_t)(j + 2), m.sourceW = (uint32_t)w, m.sourceH = (uint32_t)h, m.near.resize((size_t)gamedepth::kMapW * gamedepth::kMapH);
    for (int y = 0; y < gamedepth::kMapH; y++)
      for (int x = 0; x < gamedepth::kMapW; x++)
        m.near[(size_t)y * gamedepth::kMapW + x] =
            full[(((size_t)((y + 0.5) * h / gamedepth::kMapH)) * w + (size_t)((x + 0.5) * w / gamedepth::kMapW)) * 4];
    maps.push_back(std::move(m));
    if (j < 0) continue;
    frames.push_back(street::frame(look, (float)j));
    fields.push_back(street::field(look, (float)j));
    std::vector<uint8_t> front;
    truths.push_back(street::frame(look, (float)j - 0.5f, &front));
    bands.push_back(grown(front, w, h, reach));
  }
  struct Drive {
    double all = 0, band = 0, off = 0, spur = 0;
    long maps = 0, priors = 0;
  };
  auto drive = [&](int depthWay) {   /* 0 none · 1 each frame's own · 2 the frame before's */
    FgVideo fg;
    Drive r;
    const double interval = 1.0 / 30.0;
    int measured = 0;
    for (int j = 0; j < kFrames; j++) {
      const double now = 10.0 + j * interval;
      put(frames[(size_t)j]);
      if (!fg.preparar(dev, w, h, 2, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft)) die("FgVideo: " + err);
      fg.gameMotion(true, j > 0 ? &fields[(size_t)j] : nullptr, 1.0f, false);
      gamedepth::Map m = maps[(size_t)(depthWay == 2 ? j : j + 1)];
      m.late = depthWay == 2 ? 1 : 0;
      fg.gameDepth(depthWay ? &m : nullptr);
      if (!fg.nuevoReal(real, now, &err)) die("nuevoReal: " + err);
      bool changed = false;
      const VkImageView made = fg.vista(now, &changed);
      fg.vista(now + 0.75 * interval, &changed);
      if (j < kFrom || !made) continue;
      const Frame own = get(fg.imagenDe(made));
      const Frame &t = truths[(size_t)j];
      const Region reg = region(own, t, bands[(size_t)j], 1);
      r.all += ::psnr(own, t), r.band += reg.psnr, r.off += reg.off * 100.0, r.spur += street::spurious(own, t, bands[(size_t)j], w, h, near);
      measured++;
    }
    vkDeviceWaitIdle(dev.device());
    r.maps = fg.depthMaps(), r.priors = fg.motionFigures().priors;
    fg.cerrar();
    if (measured) r.all /= measured, r.band /= measured, r.off /= measured, r.spur /= measured;
    return r;
  };
  const char *names[3] = {"the game's vectors alone", "and each frame's own depth", "and the frame before's depth"};
  Drive runs[3];
  for (int way = 0; way < 3; way++) {
    runs[way] = drive(way);
    std::printf("  %-30s %6.2f dB · band %6.2f dB · off %5.2f %% · false edges %6.2f · %ld real frames analysed with the vectors, %ld with their depth map\n",
                names[way], runs[way].all, runs[way].band, runs[way].off, runs[way].spur, runs[way].priors, runs[way].maps);
  }
  bool ok = true;
  if (runs[0].maps != 0) std::printf("FAIL: depth maps counted in the drive that was given none\n"), ok = false;
  if (runs[0].priors < kFrames - kFrom) std::printf("FAIL: the vectors' units were not learnt in the first frames\n"), ok = false;
  if (runs[1].maps < kFrames || runs[2].maps < kFrames) std::printf("FAIL: FgVideo did not analyse every real frame with the map it was given\n"), ok = false;
  if (runs[1].spur > 0.92 * runs[0].spur || runs[1].off > 0.9 * runs[0].off)
    std::printf("FAIL: with each frame's own depth, %.2f of the false edges and %.2f of the pixels off of the vectors alone (at most 0.92 and 0.9)\n",
                runs[1].spur / runs[0].spur, runs[1].off / runs[0].off),
        ok = false;
  if (runs[2].spur > 1.03 * runs[0].spur || runs[2].off > 1.0 * runs[0].off)
    std::printf("FAIL: with the depth a frame late, worse than the vectors alone (%.2f of its false edges, %.2f of its pixels off)\n", runs[2].spur / runs[0].spur,
                runs[2].off / runs[0].off),
        ok = false;
  releaseViewerTest(g, source, stage);
  return ok ? 0 : 1;
}

/* weft_test depthreader: (3.2.22) no card: game_depth_reader.h against a region made here as the layer makes it
   (capa/protocolo.h): a 2560 x 1440 depth with a sky, a ground coming nearer and a near box, in each format and either way
   round. What it checks: near is bright and the sky 0; which number is read for the depth the game hands DLSS and for its
   most used buffer (the next one if the card has written it and the layer is not capped, the field's own if not, a frame
   late); a slot half written, a float image that is not a depth and a map with no scene are not given; and the pairing of
   gamemotion::Reader (the depth's number and its age, from the fields kept). And the processor's time for one map */
int depthReader() {
  const std::string name = "/spatialhub-test-depth-" + std::to_string((long)getpid());
  setenv("ODYSSEYVK_PROFUNDIDAD_SHM", name.c_str(), 1);
  const uint32_t w = 2560, h = 1440;
  const uint64_t slotSize = ((uint64_t)ODVK_PROF_DATOS + (uint64_t)w * h * 4 + 8 + 4095) / 4096 * 4096;
  const size_t total = ODVK_PROF_CABECERA + 3 * slotSize;
  const int fd = shm_open(name.c_str(), O_CREAT | O_RDWR | O_TRUNC, 0600);
  if (fd < 0 || ftruncate(fd, (off_t)total) != 0) die("depthreader: no shared memory");
  uint8_t *base = (uint8_t *)mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (base == MAP_FAILED) die("depthreader: mmap");
  OdvkProfCabecera *c = (OdvkProfCabecera *)base;
  auto header = [&](uint32_t format, uint32_t bpp, uint32_t origin) {
    std::memset(base, 0, ODVK_PROF_CABECERA);
    c->version = ODVK_PROF_VERSION, c->pid = (int32_t)getpid(), c->ancho = w, c->alto = h, c->formato = format, c->bytesPunto = bpp;
    c->huecos = 3, c->tamHueco = slotSize, c->origen = origin, c->magia = ODVK_PROF_MAGIA;
  };
  /* the scene's distance at a point, in metres: sky above, a ground from 60 m at the horizon to 2 m at the bottom, a box at
     3 m. `shift` moves the box, so that two depths can be told apart */
  auto distance = [&](uint32_t x, uint32_t y, int shift) -> float {
    if ((int)x > 900 + shift && (int)x < 1300 + shift && y > 500 && y < 1100) return 3.0f;
    if (y < 500) return 0.0f;   /* sky */
    return 60.0f - 58.0f * (float)(y - 500) / (float)(h - 500);
  };
  /* depth number `seq` into its slot; `whole` false leaves it as the card would half way through */
  auto write = [&](uint64_t seq, uint32_t format, bool reversed, int shift, bool whole = true, bool garbage = false, bool onlySky = false) {
    uint8_t *slot = base + ODVK_PROF_CABECERA + (seq % 3) * slotSize;
    std::memcpy(slot, &seq, 8);
    const float zn = 0.1f;
    for (uint32_t y = 0; y < h; y++)
      for (uint32_t x = 0; x < w; x++) {
        const float d = onlySky ? 0.0f : distance(x, y, shift);
        const float nearness = d > 0.0f ? zn / d : 0.0f;          /* reversed Z with the far plane at infinity */
        float v = reversed ? nearness : 1.0f - nearness;
        if (garbage && ((x + y) % 7) == 0) v = 3.0e38f;
        uint8_t *p = slot + ODVK_PROF_DATOS + ((size_t)y * w + x) * (format == 124 ? 2 : 4);
        if (format == 124) {
          const uint16_t u = (uint16_t)std::lround(v * 65535.0f);
          std::memcpy(p, &u, 2);
        } else if (format == 129) {
          const uint32_t u = (uint32_t)std::lround((double)v * 16777215.0);
          std::memcpy(p, &u, 4);
        } else {
          std::memcpy(p, &v, 4);
        }
      }
    if (whole) std::memcpy(slot + slotSize - 8, &seq, 8), c->ultimoSeq = seq;
  };
  bool ok = true;
  auto check = [&](bool good, const char *what) {
    if (!good) std::printf("FAIL: %s\n", what), ok = false;
  };
  auto at = [](const gamedepth::Map &m, double u, double v) { return (int)m.near[(size_t)(v * gamedepth::kMapH) * gamedepth::kMapW + (size_t)(u * gamedepth::kMapW)]; };
  {
    header(126, 4, 0);
    gamedepth::Reader reader;
    const auto game = depthdevice::pciId("0000:01:00.0"), other = depthdevice::pciId("0000:03:00.0");
    depthdevice::viewer.store(other);
    reader.poll(0, false, getpid() + 1);
    check(!c->readerPci, "foreign capture published a reader device");
    reader.poll(0, false, getpid());
    check(c->readerPci == other && c->readerPciAt && !c->lectorLatido, "passive Weft changed the depth request");
    reader.poll(0, true, getpid());
    check(depthdevice::separate(game, c, c->lectorLatido), "2D Weft depth request missing the actual reader device");
    depthdevice::viewer.store(game);
    reader.poll(0, false, getpid());
    check(c->readerPci == other, "passive Weft overrode the active depth reader");
    reader.poll(0, true, getpid());
    check(c->readerPci == game && !depthdevice::separate(game, c, c->lectorLatido), "same-device reader did not take over");
    depthdevice::viewer.store(0);
  }
  /* each format, either way round: the same nearness */
  const struct {
    uint32_t format, bpp;
    bool reversed;
    const char *name;
  } kinds[] = {{100, 4, true, "R32_SFLOAT"}, {130, 4, true, "D32_SFLOAT_S8_UINT"}, {126, 4, true, "D32_SFLOAT, reversed Z"}, {126, 4, false, "D32_SFLOAT"}, {129, 4, true, "D24_UNORM_S8_UINT, reversed Z"}, {124, 2, false, "D16_UNORM"}};
  for (const auto &k : kinds) {
    header(k.format, k.bpp, 0);
    write(5, k.format, k.reversed, 0);
    gamedepth::Reader reader;
    reader.poll(0.0, false, getpid());
    gamedepth::Map m;
    const bool got = reader.take(5, 0, m);
    std::printf("  %-30s %s", k.name, got ? "" : "no map\n");
    if (!got) {
      check(false, "a whole depth was not read");
      continue;
    }
    const int sky = at(m, 0.5, 0.1), far = at(m, 0.1, 0.40), middle = at(m, 0.1, 0.7), bottom = at(m, 0.1, 0.97), box = at(m, 0.43, 0.55);
    std::printf("sky %d · ground at the horizon %d, halfway %d, at the bottom %d · the box %d · %s · number %llu, %d late\n", sky, far, middle, bottom, box,
                m.reversed ? "far end at 0" : "far end at 1", (unsigned long long)m.seq, m.late);
    /* D16 has too few steps near its far end to tell the horizon from the sky: only its order is asked of it */
    check(sky == 0 && far <= middle && middle < bottom && box > middle + 20 && m.reversed == k.reversed && m.pid == getpid(), "the nearness is not the scene's");
    check(k.format == 124 || far > sky, "the ground at the horizon is not told from the sky");
  }
  for (unsigned origin : {0u, 1u}) {
    header(origin ? 129 : 126, 4, origin);
    gamedepth::Reader reader;
    gamedepth::Map m;
    reader.poll(0, false, getpid());
    write(5, c->formato, false, 0);
    check(!reader.takeTimed(110, 50, m), "an older layer has no depth timeline");
    depth_timeline::present(base, 10, 100);
    depth_timeline::recorded(base, 9 + origin, 5, origin);
    depth_timeline::present(base, 11, 140);
    check(!reader.takeTimed(95, 50, m) && !reader.takeTimed(141, 50, m), "future or skipped depth was used");
    check(reader.takeTimed(110, 50, m) && m.seq == 5 && !m.late, "the matching depth was missed without vectors");
    check(!reader.takeTimed(115, 50, m), "a repeated map was reused for another frame");
    depth_timeline::recorded(base, 10 + origin, 6, origin);
    write(6, c->formato, false, 0, false);
    check(!reader.takeTimed(145, 50, m), "a partial slot reached Weft");
    write(6, c->formato, false, 0);
    reader.poll(0.1, false, getpid() + 1);
    check(!reader.takeTimed(145, 50, m), "a different game's timed depth was used");
    reader.poll(0.2, false, getpid());
    check(!reader.takeTimed(195, 50, m) && reader.takeTimed(145, 50, m) && m.seq == 6,
          "a stale or current timed depth was misidentified");
    depth_timeline::present(base, 11 + depth_timeline::kCount, 200);
    check(!depth_timeline::find(base, 210, origin, 50), "a recycled entry kept the old depth");
  }
  /* which number: the depth the game hands DLSS is the field's own; older by a field it is a frame late; by two, none */
  {
    header(126, 4, 0);
    write(7, 126, true, 0), write(8, 126, true, 200);
    gamedepth::Reader reader;
    reader.poll(0.0, false, getpid());
    gamedepth::Map m;
    check(reader.take(8, 0, m) && m.seq == 8 && m.late == 0, "DLSS's depth: the field's own number, in step");
    check(reader.take(8, 1, m) && m.seq == 8 && m.late == 1, "DLSS's depth, the same number as the field before: a frame late");
    check(!reader.take(8, 2, m), "DLSS's depth two fields old must not be given");
    check(!reader.take(0, 0, m), "no number, no map");
    check(c->lectorLatido == 0, "default reads never ask the game to copy depth");
    reader.poll(0.1, true, getpid() + 1);
    check(!reader.take(8, 0, m) && !c->lectorLatido, "another game cannot supply a map or receive a depth heartbeat");
    reader.poll(0.2, true, 0);
    check(!reader.take(8, 0, m) && !c->lectorLatido, "unknown capture owner cannot use or request maps");
    reader.poll(0.3, true, getpid());
    check(reader.take(8, 0, m) && c->lectorLatido, "an explicit request reaches the captured producer");
    c->pid++;
    check(!reader.take(8, 0, m), "a producer switch after poll invalidates the map");
  }
  /* the most used buffer: the next number if the card has written it, the field's own (a frame late) if not or if capped */
  {
    header(126, 4, 1);
    write(7, 126, true, 0), write(8, 126, true, 200);
    gamedepth::Reader reader;
    reader.poll(0.0, false, getpid());
    gamedepth::Map m;
    c->presentes = 18;
    check(reader.take(7, 0, m, 17) && m.seq == 8 && m.late == 0 && at(m, 0.50, 0.55) > at(m, 0.37, 0.55) + 20, "most used buffer: the next number, the frame's own");
    check(reader.take(7, 0, m, 15) && m.seq == 7 && m.late == 1, "a later native map cannot be assigned by sequence alone");
    c->lectorTopeFps = 30;
    check(reader.take(7, 0, m, 17) && m.seq == 7 && m.late == 1, "most used buffer with the layer capped: the field's own number, a frame late");
    c->lectorTopeFps = 0;
    write(9, 126, true, 400, false);   /* the card has started on number 9 and not finished */
    check(reader.take(8, 0, m) && m.seq == 8 && m.late == 1, "most used buffer, the next number not written yet: the field's own, a frame late");
    check(!reader.take(8, 1, m), "most used buffer already a field old must not be given");
    write(10, 126, true, 0);   /* number 7's slot is written over */
    check(!reader.take(7, 0, m) || m.seq == 8, "a slot written over is not number 7 any more");
  }
  /* not a depth, and no scene */
  {
    header(126, 4, 0);
    write(4, 126, true, 0, true, true);
    gamedepth::Reader reader;
    reader.poll(0.0, false, getpid());
    gamedepth::Map m;
    check(!reader.take(4, 0, m), "a float image with values outside 0..1 is not a depth");
    write(5, 126, true, 0, true, false, true);
    check(!reader.take(5, 0, m), "a depth with nothing but sky gives no map");
  }
  /* the scale follows from map to map: two depths in a row give the box the same byte */
  {
    header(126, 4, 0);
    gamedepth::Reader reader;
    reader.poll(0.0, false, getpid());
    gamedepth::Map a, b;
    write(11, 126, true, 0), reader.take(11, 0, a);
    write(12, 126, true, 60), reader.take(12, 0, b);
    check(!a.near.empty() && !b.near.empty() && std::abs(at(a, 0.40, 0.9) - at(b, 0.40, 0.9)) <= 2, "the same ground changes value from one map to the next");
    /* the processor, per map */
    std::vector<double> took;
    for (int i = 0; i < 200; i++) {
      const double t0 = now();
      reader.take(12, 0, b);
      took.push_back((now() - t0) * 1000);
    }
    std::sort(took.begin(), took.end());
    std::printf("  processor: one map of %d x %d from a %u x %u depth (%.1f MB in the shared memory): median %.3f ms, p95 %.3f\n", gamedepth::kMapW, gamedepth::kMapH, w, h,
                (double)w * h * 4 / 1048576.0, took[took.size() / 2], took[took.size() * 95 / 100]);
  }
  munmap(base, total), close(fd), shm_unlink(name.c_str());
  /* the pairing: gamemotion::Reader says which depth a real frame's field carries and how many fields have carried it */
  {
    const std::string motionName = "/spatialhub-test-motion-" + std::to_string((long)getpid());
    setenv("SPATIALHUB_MOTION_SHM", motionName.c_str(), 1);
    const uint64_t slot = shMotionSlotSize(4096);
    const size_t size = SH_MOTION_HEADER + SH_MOTION_SLOTS * slot;
    const int mfd = shm_open(motionName.c_str(), O_CREAT | O_RDWR | O_TRUNC, 0600);
    if (mfd < 0 || ftruncate(mfd, (off_t)size) != 0) die("depthreader: no shared memory for the vectors");
    uint8_t *mb = (uint8_t *)mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0);
    ShMotionHeader *mh = (ShMotionHeader *)mb;
    mh->pid = getpid(), mh->magic = SH_MOTION_MAGIC, mh->version = SH_MOTION_VERSION, mh->slots = SH_MOTION_SLOTS, mh->slotSize = slot;
    auto field = [&](uint64_t seq, uint64_t depthSeq, uint64_t ageNs = 0) {
      uint8_t *s = mb + shMotionSlotOffset(mh, seq % SH_MOTION_SLOTS);
      ShMotionSlot head{};
      head.seqBefore = seq, head.renderW = 960, head.renderH = 540, head.fieldW = 480, head.fieldH = 270, head.sourceFormat = 83, head.flags = SH_MOTION_FROM_LAUNCH;
      head.depthSeq = depthSeq, head.recordNs = gamemotion::monotonicNs() - ageNs, head.presents = seq;
      std::memcpy(s, &head, sizeof head);
      std::memcpy(s + slot - 8, &seq, 8);
      mh->lastSeq = seq;
    };
    gamemotion::Reader motion;
    float steps = 0.0f;
    int old = -1;
    field(1, 40), motion.poll(1.000, true);
    motion.take(1.001, 1.0 / 60.0, &steps);
    check(motion.takenDepth(getpid(), &old) == 40 && old == 0, "the first field's depth number");
    field(2, 41), motion.poll(1.017, true);
    check(motion.take(1.018, 1.0 / 60.0, &steps) != nullptr && steps == 1.0f && motion.takenDepth(getpid(), &old) == 41 && old == 0, "a new depth with each field: in step");
    check(motion.takenDepth(getpid() + 1, &old) == 0 && motion.takenDepth(0, &old) == 0, "a field from another producer or an unknown window cannot name a depth");
    motion.take(1.019, 1.0 / 60.0, &steps);
    check(motion.takenDepth(getpid(), &old) == 0, "a repeated field cannot give a second original its depth");
    field(3, 41), motion.poll(1.034, true);
    motion.take(1.035, 1.0 / 60.0, &steps);
    check(motion.takenDepth(getpid(), &old) == 41 && old == 1, "the same depth as the field before: one field old");
    field(4, 41), motion.poll(1.051, true);
    motion.take(1.052, 1.0 / 60.0, &steps);
    check(motion.takenDepth(getpid(), &old) == 41 && old == 2, "and two fields old");
    motion.take(2.5, 1.0 / 60.0, &steps);
    check(motion.takenDepth(getpid(), &old) == 0, "no fresh field, no depth number");
    field(5, 42), field(6, 42), motion.poll(2.52, true);
    motion.take(2.52, 1.0 / 60.0, &steps);
    check(motion.takenDepth(getpid(), &old) == 42 && old == 1, "a skipped poll still counts the previous published field");
    field(7, 43, 1000000000ull), motion.poll(2.54, true);
    motion.take(2.54, 1.0 / 60.0, &steps);
    check(!motion.takenDepth(getpid(), &old), "opening an old publication does not make it a fresh field");
    mh->pid++;
    field(1, 70), motion.poll(2.56, true);
    motion.take(2.56, 1.0 / 60.0, &steps);
    check(!motion.takenDepth(getpid(), &old) && motion.takenDepth(mh->pid, &old) == 70 && old == 0, "a new producer starts a separate history");
    munmap(mb, size), close(mfd), shm_unlink(motionName.c_str());
  }
  std::printf(ok ? "the reader gives each real frame its own depth, or none\n" : "FAIL\n");
  return ok ? 0 : 1;
}

/* weft_test ribs WIDTH HEIGHT OUTDIR [PERIOD PAIRS]: x2, x4 and x6 between consecutive source frames of ribScene, each
   generated frame against the scene drawn at its moment, apart over the hand (grown by 16 px over the hand in the two real
   frames and the true one) and over the ribs (the rest). Next to it the plain blend and the nearest real frame (what the
   screen shows with no generation). And the flow over the ribs: the share of texels whose horizontal motion is off by more
   than a third of a rib from the true drift (a vector that took the wrong rib) */
int ribs(int w, int h, const std::string &out, float period, int pairs) {
  Bench bench;
  bench.start(w, h, false, 5);
  const float s = (float)h / 1080.0f;
  const int mults[3] = {2, 4, 6};
  for (int mi = 0; mi < 3; mi++) {
    const int mult = mults[mi];
    double hand = 0, handOff = 0, rib = 0, ribOff = 0, handBlend = 0, handBlendOff = 0, handNear = 0, ribBlend = 0, ms = 0;
    int n = 0;
    for (int j = 0; j < pairs; j++) {
      std::vector<uint8_t> ma, mb;
      const Frame a = ribScene(w, h, (float)j, period, &ma), b = ribScene(w, h, (float)j + 1, period, &mb);
      double took = 0.0;
      const std::vector<Frame> made = bench.batch(a, b, mult, mi == 0 && j == 0 ? 12 : 1, &took);
      ms += took;
      for (int k = 1; k < mult; k++) {
        const float t = (float)k / (float)mult;
        std::vector<uint8_t> mt;
        const Frame truth = ribScene(w, h, (float)j + t, period, &mt);
        for (size_t i = 0; i < mt.size(); i++) mt[i] = mt[i] | ma[i] | mb[i];
        const std::vector<uint8_t> m = grown(mt, w, h, (int)(16 * s));
        const Frame plain = blendAt(a, b, t);
        const Region gh = region(made[(size_t)k - 1], truth, m, 1), gr = region(made[(size_t)k - 1], truth, m, 0);
        const Region bh = region(plain, truth, m, 1), br = region(plain, truth, m, 0);
        const Region nh = region(t < 0.5f ? a : b, truth, m, 1);
        hand += gh.psnr, handOff += gh.off, rib += gr.psnr, ribOff += gr.off, handBlend += bh.psnr, handBlendOff += bh.off, ribBlend += br.psnr, handNear += nh.psnr;
        n++;
        if ((mult == 2 && (j == 0 || j == pairs / 2)) || (j == pairs / 2 && k == 1)) {
          char name[96];
          std::snprintf(name, sizeof name, "/x%d-t%d-of-%d-pair%d.png", mult, k, mult, j);
          const int cw = (int)(0.42f * h), ch = (int)(0.36f * h);
          const float cx = 0.5f * w + 0.12f * w * std::sin(2 * 3.14159265f * ((float)j + t) / 20.0f);
          const int x0 = std::max(0, std::min(w - cw, (int)cx - cw / 2)), y0 = std::max(0, std::min(h - ch, (int)(0.62f * h) - ch / 2));
          crops(out + name, {&a, &truth, &made[(size_t)k - 1], &plain, &b}, w, x0, y0, cw, ch);
        }
      }
    }
    std::printf("x%d over %d pairs (%d generated): batch %.3f ms · hand %.2f dB, %.1f %% off (blend %.2f dB, %.1f %% off; nearest real %.2f dB) · ribs %.2f dB, %.2f %% off (blend %.2f dB)\n",
                mult, pairs, n, ms / pairs, hand / n, 100 * handOff / n, handBlend / n, 100 * handBlendOff / n, handNear / n, rib / n, 100 * ribOff / n, ribBlend / n);
  }
  /* the flow over the ribs */
  double wrong = 0.0, total = 0.0;
  std::vector<float> found;
  float firstTruth = 0.0f;
  for (int j = 0; j < pairs; j++) {
    std::vector<uint8_t> ma, mb;
    const Frame a = ribScene(w, h, (float)j, period, &ma), b = ribScene(w, h, (float)j + 1, period, &mb);
    const std::vector<float> flow = bench.flowBetween(a, b);
    const int fw = bench.fg.flowWidth(), fh = bench.fg.flowHeight();
    const float pi = 3.14159265f;
    auto pan = [&](float t) { return 1.6f * s * t + 3.0f * s * std::sin(2 * pi * t / 31.0f); };
    /* the ribs drift left by pan's growth: a texel of a goes to x - dpan in b */
    const float truthX = -(pan((float)j + 1) - pan((float)j)) * (float)fw / (float)w;
    const float ribTexels = period * s * (float)fw / (float)w;
    if (j == 0) firstTruth = truthX;
    const std::vector<uint8_t> m = grown(ma, w, h, (int)(40 * s)), m2 = grown(mb, w, h, (int)(40 * s));
    for (int y = 0; y < fh; y++)
      for (int x = 0; x < fw; x++) {
        const size_t at = (size_t)((y + 0.5f) * h / fh) * w + (size_t)((x + 0.5f) * w / fw);
        if (m[at] || m2[at]) continue;
        total++;
        const float fx = flow[((size_t)y * fw + x) * 4];
        if (std::fabs(fx - truthX) > ribTexels / 3.0f) wrong++;
        if (j == 0) found.push_back(fx);
      }
  }
  std::sort(found.begin(), found.end());
  if (!found.empty())
    std::printf("first pair, horizontal flow over the ribs: true %.2f texels, measured 10th/50th/90th percentile %.2f / %.2f / %.2f\n", firstTruth,
                found[found.size() / 10], found[found.size() / 2], found[found.size() * 9 / 10]);
  std::printf("flow over the ribs: %.2f %% of texels off by more than a third of a rib (a rib is %.1f texels at the analysis size)\n",
              100.0 * wrong / std::max(1.0, total), period * s * (float)bench.fg.flowWidth() / (float)w);
  bench.saveFlow(out + "/flow.png");
  bench.times();
  return 0;
}
}  // namespace

/* ---- (2.7.21) the source's pace over distinct frames (fgpacing::Cadence), with no card ----
   A video of `fps` frames seen through a capture that delivers `arrive` buffers a second (each one the video's frame of its
   moment, so some are the same picture again), or a game's frames as they come (`arrive` 0: each one new, its frame time
   off by up to `wobble` of an interval). Some of the source's frames may be dropped (`drop`, a share). The viewer at `hz`
   in FIFO, as FgVideo drives it over a video: each buffer waits a turn (its rows compared), the repeats are let go, and the
   distinct frames are taken a turn after they came; over a game, taken at once. Measured after the first two seconds:
     pace       the source's rate as estimated, mean [lowest, highest]
     phase      how much the picture's delay behind the source wanders from one moment to the next: the standard deviation of
                (refresh - the source's moment of the picture on screen) against its own mean over the half second around it
                (a delay that drifts over seconds is not judder). Even phases keep it near what the refresh's own grain gives
     hold       the standard deviation of how long each new picture stays on screen
     step       how far each new picture moves the source on, against an even step (interval / multiplier): root mean square
     back       pictures that went back in time
   `old`: as 2.7.5 did it (the median of the last nine intervals, each batch from when its frame is taken). `ideal`: the same
   source taken with no beat from the capture at all (each distinct frame a fixed time after its own moment), and the true
   interval: the floor the screen's refreshes leave */
static double t_rate(double fps, double fps2, double changeAt, double at) { return fps2 > 0.0 && at >= changeAt ? fps2 : fps; }
struct OldCadence {   /* 2.7.5's, kept here to measure against */
  void add(double dt) {
    if (dt <= 1.0 / 240.0 || dt >= 0.25) return;
    ring[head] = dt, head = (head + 1) % 9, count = std::min(count + 1, 9);
  }
  double interval(double fallback) const {
    if (count < 3) return fallback;
    std::vector<double> v(ring, ring + count);
    std::sort(v.begin(), v.end());
    return v[(size_t)count / 2];
  }
  double ring[9] = {};
  int head = 0, count = 0;
};
struct CadenceRun {
  double paceMean = 0.0, paceLow = 1e9, paceHigh = 0.0, phase = 0.0, hold = 0.0, step = 0.0, meanLag = 0.0;
  long back = 0, takenFrames = 0, missed = 0;
  double lockAt = -1.0;   /* after a change of rate at `changeAt`: when the estimate came within 2 % of the new rate and stayed */
};
enum class CadenceWay { Old, New, Ideal };
static CadenceRun cadenceRun(CadenceWay way, double fps, double arrive, double hz, int mult, double drop, double wobble, double seconds,
                             double fps2 = 0.0, double changeAt = 1e9) {
  CadenceRun r;
  const double refresh = 1.0 / hz;
  const bool game = arrive <= 0.0;
  uint32_t noise = 2024u + (uint32_t)(fps * 1000.0) + (uint32_t)arrive;
  const auto rnd = [&] {
    noise = noise * 1664525u + 1013904223u;
    return (double)(noise >> 8) / 16777216.0;
  };
  /* the source's frames: their moments, and whether each was dropped (never shown by the source) */
  std::vector<double> moment;
  {
    double t = 0.0;
    while (t < seconds + 1.0) {
      moment.push_back(t);
      const double f = t >= changeAt && fps2 > 0.0 ? fps2 : fps;
      t += (1.0 / f) * (game ? 1.0 + wobble * (2.0 * rnd() - 1.0) : 1.0);
    }
  }
  std::vector<char> dropped(moment.size(), 0);
  for (size_t i = 1; i < moment.size(); i++) dropped[i] = drop > 0.0 && rnd() < drop;
  /* what reaches the viewer: (when, which frame) */
  struct Buf {
    double at;
    long frame;
  };
  std::vector<Buf> bufs;
  if (game || way == CadenceWay::Ideal) {
    for (size_t i = 0; i < moment.size(); i++)
      if (!dropped[i]) bufs.push_back({moment[i] + (game ? 0.0005 : 0.030), (long)i});
  } else {
    const double phase0 = 0.37 / arrive;
    size_t shown = 0;
    for (long k = 0;; k++) {
      const double t = phase0 + (double)k / arrive + 0.0008 * (rnd() - 0.5);
      if (t > seconds + 0.5) break;
      while (shown + 1 < moment.size() && moment[shown + 1] <= t) {
        shown++;
        if (dropped[shown]) continue;
      }
      size_t f = shown;
      while (f > 0 && dropped[f]) f--;
      bufs.push_back({t, (long)f});
    }
  }
  const bool trialTurn = !game && way != CadenceWay::Ideal;
  OldCadence old;
  fgpacing::Cadence cad;
  cad.smooth = !game;   /* as FgVideo: the beat only over a video */
  std::vector<fgpacing::Slot> plan;
  long a = -1, b = -1, pa = -1, pb = -1, lastFrame = -1;
  double interval = 1.0 / 24.0, last = -1.0;
  bool trial = false;
  long trialFrame = -1;
  const auto take = [&](long frame, double at) {
    r.takenFrames += at > 2.0;
    double start = at;
    if (way == CadenceWay::New) start = cad.taken(at), interval = cad.interval(interval);
    else if (way == CadenceWay::Old) {
      if (last > 0.0) old.add(at - last), interval = old.interval(interval);
    } else {
      interval = frame > 0 && b >= 0 ? (moment[(size_t)frame] - moment[(size_t)b]) / (double)(frame - b) : interval;
    }
    last = at;
    pa = a, pb = b, a = b, b = frame;
    if (a >= 0) {
      std::vector<fgpacing::Slot> fresh = fgpacing::plan(start, interval, mult - 1);
      plan = way == CadenceWay::New ? fgpacing::carry(plan, at, start, fresh) : fresh;
    }
    if (at > 2.0) {
      const double est = 1.0 / interval;
      r.paceMean += est, r.paceLow = std::min(r.paceLow, est), r.paceHigh = std::max(r.paceHigh, est);
    }
    if (at > changeAt && fps2 > 0.0) {
      const bool near = std::fabs(1.0 / interval - fps2) < (game ? 0.05 : 0.02) * fps2;
      if (!near) r.lockAt = -1.0;
      else if (r.lockAt < 0.0) r.lockAt = at - changeAt;
    }
  };
  size_t next = 0;
  double before = -1.0, holdStart = -1.0, lagSum = 0.0;
  std::vector<double> holds, steps, lagAt;
  long lags = 0;
  for (long tick = 1; (double)tick * refresh < seconds; tick++) {
    const double turn = (double)tick * refresh + 0.0003, vblank = (double)(tick + 1) * refresh;
    if (trial) {
      trial = false;
      if (trialFrame != lastFrame) take(trialFrame, turn), lastFrame = trialFrame;
    }
    while (next < bufs.size() && bufs[next].at <= turn) {
      const long f = bufs[next++].frame;
      if (!trialTurn) {
        if (f != lastFrame) take(f, turn), lastFrame = f;
        continue;
      }
      if (trial && trialFrame != lastFrame) take(trialFrame, turn), lastFrame = trialFrame;
      trial = true, trialFrame = f;
    }
    if (plan.empty()) continue;
    const fgpacing::Slot &slot = plan[fgpacing::slotAt(plan, fgpacing::lookAt(fgpacing::Present::Fifo, turn, hz, true))];
    const long x = slot.before ? pa : a, y = slot.before ? pb : b;
    if (x < 0 || y < 0) continue;
    const double m = slot.frame < 0 ? moment[(size_t)y] : moment[(size_t)x] + (double)(slot.frame + 1) / (double)mult * (moment[(size_t)y] - moment[(size_t)x]);
    if (vblank > 2.0) {
      const double lag = vblank - m;
      lagSum += lag, lags++, lagAt.push_back(lag);
      if (before >= 0.0 && m < before - 1e-9) r.back++;
      if (before >= 0.0 && m != before) {
        if (holdStart >= 0.0) holds.push_back(vblank - holdStart);
        const double f = t_rate(fps, fps2, changeAt, m);
        steps.push_back((m - before) * f * (double)mult - 1.0);
        holdStart = vblank;
      }
    }
    before = m;
  }
  const double n = (double)std::max(1L, r.takenFrames);
  r.paceMean /= n;
  r.meanLag = lags ? lagSum / (double)lags : 0.0;
  {
    const long half = std::lround(0.25 * hz), n = (long)lagAt.size();
    double q = 0.0;
    long k = 0;
    for (long i = half; i + half < n; i++, k++) {
      double m = 0.0;
      for (long j = i - half; j <= i + half; j++) m += lagAt[(size_t)j];
      m /= (double)(2 * half + 1);
      q += (lagAt[(size_t)i] - m) * (lagAt[(size_t)i] - m);
    }
    r.phase = k ? std::sqrt(q / (double)k) : 0.0;
  }
  const auto sd = [](const std::vector<double> &v) {
    double s = 0.0, q = 0.0;
    for (double x : v) s += x, q += x * x;
    const double k = (double)std::max<size_t>(1, v.size()), mean = s / k;
    return std::sqrt(std::max(0.0, q / k - mean * mean));
  };
  const auto rms = [](const std::vector<double> &v) {
    double q = 0.0;
    for (double x : v) q += x * x;
    return std::sqrt(q / (double)std::max<size_t>(1, v.size()));
  };
  r.hold = sd(holds), r.step = rms(steps), r.missed = cad.missed;
  return r;
}

int cadence() {
  const double hz = 165.0, seconds = 30.0;
  const struct {
    double fps, arrive, drop, wobble;
    const char *what;
  } cases[] = {{24, 35, 0, 0, "video"},       {24, 30, 0, 0, "video"},      {24, 60, 0, 0, "video"},      {23.976, 35, 0, 0, "video"},
               {23.976, 60, 0, 0, "video"},   {25, 35, 0, 0, "video"},      {25, 60, 0, 0, "video"},      {29.97, 35, 0, 0, "video"},
               {29.97, 60, 0, 0, "video"},    {30, 35, 0, 0, "video"},      {30, 60, 0, 0, "video"},      {50, 60, 0, 0, "video"},
               {50, 120, 0, 0, "video"},      {60, 60, 0, 0, "video"},      {60, 120, 0, 0, "video"},     {24, 35, 0.02, 0, "video, 2 % dropped"},
               {30, 60, 0.02, 0, "video, 2 % dropped"}, {30, 0, 0, 0.15, "game"}, {40, 0, 0, 0.15, "game"}, {45, 0, 0, 0.15, "game"},
               {48, 0, 0, 0.15, "game"},      {55, 0, 0, 0.15, "game"},     {60, 0, 0, 0.15, "game"},     {72, 0, 0, 0.15, "game"},
               {24, 0, 0, 0.0, "game (even)"}};
  bool bad = false;
  std::printf("source                                  | x  | way     | pace (fps) [low, high]   | phase sd | hold sd | step rms | back | delay\n");
  for (const auto &c : cases)
    for (int mult : {2, 6}) {
      CadenceRun runs[3];
      for (int w = 0; w < 3; w++) runs[w] = cadenceRun(w == 0 ? CadenceWay::Old : w == 1 ? CadenceWay::New : CadenceWay::Ideal, c.fps, c.arrive, hz, mult, c.drop, c.wobble, seconds);
      for (int w = 0; w < 3; w++) {
        const CadenceRun &r = runs[w];
        char source[64];
        if (c.arrive > 0.0) std::snprintf(source, sizeof source, "%6.3f fps in %3.0f/s, %s", c.fps, c.arrive, c.what);
        else std::snprintf(source, sizeof source, "%6.3f fps, %s", c.fps, c.what);
        /* as now: the pace within 1 % of the source's (3 % with frames dropped or a game's uneven ones), no picture back,
           and the phases and holds no worse than with no capture beat by more than 1 ms */
        const double within = c.drop > 0.0 || c.arrive <= 0.0 ? 0.03 : 0.01;
        const bool failed = w == 1 && (std::fabs(r.paceMean - c.fps) > within * c.fps || r.back > 0 || r.phase > runs[2].phase + 0.001 ||
                                       r.hold > runs[2].hold + 0.001);
        bad = bad || failed;
        std::printf("%-39s | x%d | %-5s | %6.2f [%6.2f, %6.2f] | %5.1f ms | %4.1f ms | %7.1f%% | %4ld | %5.1f ms%s\n", source, mult,
                    w == 0 ? "2.7.5" : w == 1 ? "now" : "no beat", r.paceMean, r.paceLow, r.paceHigh, r.phase * 1000.0, r.hold * 1000.0,
                    r.step * 100.0, r.back, r.meanLag * 1000.0, failed ? "  FAILED" : "");
      }
    }
  /* a change of rate: how long until the estimate is within 2 % of the new one and stays */
  std::printf("\nchange of rate (at 10 s; within 2 %%, a game's 5 %%) | way   | locked after\n");
  const struct {
    double a, b, arrive;
  } changes[] = {{24, 60, 60}, {60, 24, 60}, {24, 30, 35}, {60, 40, 0}, {40, 60, 0}};
  for (const auto &c : changes)
    for (int w = 0; w < 2; w++) {
      const CadenceRun r = cadenceRun(w ? CadenceWay::New : CadenceWay::Old, c.a, c.arrive, hz, 2, 0.0, c.arrive > 0.0 ? 0.0 : 0.15, 20.0, c.b, 10.0);
      const bool failed = w == 1 && (r.lockAt < 0.0 || r.lockAt > 1.0);
      bad = bad || failed;
      char what[48];
      std::snprintf(what, sizeof what, "%2.0f to %2.0f fps %s", c.a, c.b, c.arrive > 0.0 ? "(video in 60/s)" : "(game)");
      if (c.arrive > 0.0 && c.arrive != 60.0) std::snprintf(what, sizeof what, "%2.0f to %2.0f fps (video in %.0f/s)", c.a, c.b, c.arrive);
      if (r.lockAt < 0.0) std::printf("%-52s | %-5s | never%s\n", what, w ? "now" : "2.7.5", failed ? "  FAILED" : "");
      else std::printf("%-52s | %-5s | %.2f s%s\n", what, w ? "now" : "2.7.5", r.lockAt, failed ? "  FAILED" : "");
    }
  std::printf(bad ? "cadence: FAILED\n" : "cadence: ok\n");
  return bad ? 1 : 0;
}


/* ---- (2.7.21) Mailbox, past the refresh: how many distinct pictures the loop presents a second ----
   The viewer's loop in Mailbox as vkview.cpp drives it: a turn draws when the slot due by the clock changed, a turn costs
   `cost` when it draws and naps when it does not (2.7.5: 0.4 ms when a picture is owed, 1.5 ms when nothing is new; now
   until the next slot is due), and the screen shows at each refresh the newest picture presented before it. `now`: as
   2.7.21 does it (each slot presented when it comes due, fgpacing::mailboxMay; the pace over the distinct frames and, over a
   video, the beat); otherwise as 2.7.5 (one picture per refresh, fgpacing::nextTurn, and the median of nine intervals).
   A video: `fps` in 60 buffers a second, each a turn in trial; a game: its frames as they come, 10 % uneven */
struct MailboxRun {
  double presented = 0.0, screen = 0.0, spacing = 0.0, step = 0.0;
};
static MailboxRun mailboxRun(bool now, bool video, double fps, int mult, double hz, double seconds = 20.0) {
  MailboxRun r;
  const double refresh = 1.0 / hz, cost = 0.0021, arrive = 60.0;
  uint32_t noise = 77u + (uint32_t)(fps * 100.0) + (uint32_t)mult;
  const auto rnd = [&] {
    noise = noise * 1664525u + 1013904223u;
    return (double)(noise >> 8) / 16777216.0;
  };
  std::vector<double> moment;
  for (double t = 0.0; t < seconds + 1.0;) moment.push_back(t), t += (1.0 / fps) * (video ? 1.0 : 1.0 + 0.1 * (2.0 * rnd() - 1.0));
  struct Buf {
    double at;
    long frame;
  };
  std::vector<Buf> bufs;
  if (!video) {
    for (size_t i = 0; i < moment.size(); i++) bufs.push_back({moment[i] + 0.0005, (long)i});
  } else {
    size_t shown = 0;
    for (long k = 0;; k++) {
      const double t = 0.37 / arrive + (double)k / arrive + 0.0008 * (rnd() - 0.5);
      if (t > seconds + 0.5) break;
      while (shown + 1 < moment.size() && moment[shown + 1] <= t) shown++;
      bufs.push_back({t, (long)shown});
    }
  }
  OldCadence old;
  fgpacing::Cadence cad;
  cad.smooth = video;
  std::vector<fgpacing::Slot> plan;
  long a = -1, b = -1, pa = -1, pb = -1, lastFrame = -1, trialFrame = -1;
  bool trial = false;
  double interval = 1.0 / fps, last = -1.0;
  const auto take = [&](long frame, double at) {
    double start = at;
    if (now) start = cad.taken(at), interval = cad.interval(interval);
    else if (last > 0.0) old.add(at - last), interval = old.interval(interval);
    last = at;
    pa = a, pb = b, a = b, b = frame;
    if (a >= 0) {
      std::vector<fgpacing::Slot> fresh = fgpacing::plan(start, interval, mult - 1);
      plan = now ? fgpacing::carry(plan, at, start, fresh) : fresh;
    }
  };
  size_t next = 0;
  double t = 0.0, drawn = -1.0, shownPicture = -1.0, presentedPicture = -1.0, lastPresentAt = -1.0, screenBefore = -1.0;
  bool owed = false;
  long presents = 0, screens = 0;
  std::vector<std::pair<double, double>> queue;   /* (lands at, picture): what the swapchain has, newest wins */
  std::vector<double> gaps, steps;
  double nextVblank = refresh;
  while (t < seconds) {
    if (trial) {
      trial = false;
      if (trialFrame != lastFrame) take(trialFrame, t), lastFrame = trialFrame;
    }
    while (next < bufs.size() && bufs[next].at <= t) {
      const long f = bufs[next++].frame;
      if (!video) {
        if (f != lastFrame) take(f, t), lastFrame = f;
        continue;
      }
      if (trial && trialFrame != lastFrame) take(trialFrame, t), lastFrame = trialFrame;
      trial = true, trialFrame = f;
    }
    double nap = 0.0015;
    if (!plan.empty()) {
      const fgpacing::Slot &slot = plan[fgpacing::slotAt(plan, t)];
      const long x = slot.before ? pa : a, y = slot.before ? pb : b;
      const double m = x < 0 || y < 0 ? -1.0
                       : slot.frame < 0 ? moment[(size_t)y]
                                        : moment[(size_t)x] + (double)(slot.frame + 1) / (double)mult * (moment[(size_t)y] - moment[(size_t)x]);
      const bool changed = m >= 0.0 && m != shownPicture;
      if (changed) shownPicture = m;   /* FgVideo's own `cambio`: once per new slot */
      bool draw = changed || owed;
      if (draw) {
        const bool may = now ? fgpacing::mailboxMay(t, drawn, hz, changed) : drawn <= 0.0 || t >= fgpacing::nextTurn(drawn, hz);
        if (!may) owed = true, draw = false, nap = 0.0004;
      }
      if (draw) {
        owed = false, drawn = t;
        queue.push_back({t + cost, shownPicture});
        if (shownPicture != presentedPicture) {
          if (t > 2.0) {
            presents++;
            if (lastPresentAt >= 0.0) gaps.push_back(t - lastPresentAt);
            if (presentedPicture >= 0.0) steps.push_back((shownPicture - presentedPicture) * fps * (double)mult - 1.0);
          }
          presentedPicture = shownPicture, lastPresentAt = t;
        }
        t += cost;
        nap = 0.0;
      } else if (now && !owed) {
        const double due = fgpacing::nextDue(plan, t);
        if (due > t) nap = std::max(0.0001, std::min(0.0015, due - t));
      }
    }
    t += nap;
    while (nextVblank <= t) {   /* the screen: the newest picture landed before this refresh */
      double pic = -1.0;
      for (const auto &q : queue)
        if (q.first <= nextVblank) pic = q.second;
      while (queue.size() > 1 && queue[1].first <= nextVblank) queue.erase(queue.begin());
      if (pic >= 0.0 && pic != screenBefore && nextVblank > 2.0) screens++;
      if (pic >= 0.0) screenBefore = pic;
      nextVblank += refresh;
    }
  }
  const double span = seconds - 2.0;
  r.presented = (double)presents / span, r.screen = (double)screens / span;
  double gs = 0.0, gq = 0.0, sq = 0.0;
  for (double g : gaps) gs += g, gq += g * g;
  for (double x : steps) sq += x * x;
  const double gn = (double)std::max<size_t>(1, gaps.size());
  r.spacing = std::sqrt(std::max(0.0, gq / gn - (gs / gn) * (gs / gn)));
  r.step = std::sqrt(sq / (double)std::max<size_t>(1, steps.size()));
  return r;
}
int mailbox() {
  const double hz = 165.0;
  bool bad = false;
  std::printf("Mailbox on %.0f Hz            | real x N | 2.7.5: presented/s, on screen/s, spacing sd, step rms | now: presented/s, on screen/s, spacing sd, step rms\n", hz);
  for (int video = 0; video < 2; video++)
    for (double fps : {24.0, 30.0, 60.0})
      for (int mult : {2, 4, 6}) {
        const MailboxRun before = mailboxRun(false, video, fps, mult, hz), after = mailboxRun(true, video, fps, mult, hz);
        const double want = fps * (double)mult;
        /* now: every slot presented (within 1.5 %), and the screen still shows a new picture at (nearly) every refresh it can */
        const bool failed = std::fabs(after.presented - want) > 0.015 * want || after.screen < 0.9 * std::min(want, hz);
        bad = bad || failed;
        std::printf("%-5s %2.0f fps x%d           | %8.0f | %8.1f, %8.1f, %5.2f ms, %5.1f%%               | %8.1f, %8.1f, %5.2f ms, %5.1f%%%s\n",
                    video ? "video" : "game", fps, mult, want, before.presented, before.screen, before.spacing * 1000.0, before.step * 100.0,
                    after.presented, after.screen, after.spacing * 1000.0, after.step * 100.0, failed ? "  FAILED" : "");
      }
  std::printf(bad ? "mailbox: FAILED\n" : "mailbox: ok (real frames x N presented a second, past the refresh where the multiplier asks for it)\n");
  return bad ? 1 : 0;
}

/* ---- (3.0.12) the adaptive target, with no card (fgpacing::Adaptive): synthetic traces replayed against a screen ----
   A trace is the moments the source's distinct frames reach the viewer. The loop takes them as the viewer does (at its turn,
   the newest one; those in between are never shown), asks the way being measured for the batch's count, plans it with
   fgpacing::plan on Cadence's interval (a game's, smooth off, as FgVideo) and draws by the clock like pace() (FIFO once per
   refresh, just in time the same turns late in the refresh, Mailbox each slot when it comes due, mailboxMay). «Refresco» is
   fgpacing::Filler driven once per refresh. Each picture is known by its moment in the source: a generated frame i of a batch
   of n between the real frames at a and b is a + (i + 1) / (n + 1) * (b - a). Measured per way: pictures a second, judder
   and mean delay (as pace()), the generated share of the pictures shown, the multiplier's switches, and the frames generated
   across a hitch (an interval over 2.5 times the trace's own) and across a discontinuity (0.25 s or more). */
namespace adaptivetest {
enum class Way { Fixed, Fill, Adaptive };
struct Trace {
  const char *name;
  std::vector<double> at;   /* distinct frames' arrivals */
  double nominal = 0.0;     /* the trace's typical interval (its median) */
};
struct Run {
  double pictures = 0.0, judder = 0.0, lag = 0.0, share = 0.0, realShown = 0.0;
  long switches = 0, acrossHitch = 0, acrossPause = 0, inWarmup = 0, overCeiling = 0, backwards = 0, presented = 0, planned = 0;
  std::vector<int> decisions;
};
static uint32_t lcg(uint32_t &s) { return s = s * 1664525u + 1013904223u; }
static double unit(uint32_t &s) { return (double)(lcg(s) >> 8) / 16777216.0; }
static double median(std::vector<double> v) {
  if (v.empty()) return 0.0;
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}
static Trace make(const char *name, double seconds, uint32_t seed, double (*rate)(double), const std::vector<std::pair<double, double>> &gaps,
                  double burstEvery = 0.0) {
  Trace t{name, {}, 0.0};
  uint32_t s = seed;
  double at = 0.05, nextBurst = burstEvery;
  size_t g = 0;
  std::vector<double> iv;
  while (at < seconds) {
    t.at.push_back(at + 0.0012 * unit(s));
    double dt = 1.0 / rate(at);
    if (g < gaps.size() && at >= gaps[g].first) dt = gaps[g].second, g++;
    if (burstEvery > 0.0 && at >= nextBurst) {   /* a stall of 60 ms and the three frames it held, 1 ms apart */
      nextBurst += burstEvery;
      at += 0.060;
      for (int k = 0; k < 3; k++) t.at.push_back(at + 0.001 * k);
      at += 0.003 + dt;
      continue;
    }
    iv.push_back(dt);
    at += dt;
  }
  std::sort(t.at.begin(), t.at.end());
  t.nominal = median(iv);
  return t;
}

/* one way over a trace on a screen. `loadBase` > 0: a closed loop instead of the trace, where the source makes loadBase frames
   a second while at most x2 is generated and loadBase * (1 - loadDrop) above it (the generation costs the game's card) */
static Run run(const Trace &trace, Way way, fgpacing::Present present, bool jit, double hz, int ceiling, int fixedMult, double seconds,
               double loadBase = 0.0, double loadDrop = 0.0) {
  Run r;
  const double refresh = 1.0 / hz;
  fgpacing::Adaptive policy;
  policy.configure(hz, ceiling, present, hz);
  fgpacing::Cadence cadence;
  cadence.smooth = false;
  fgpacing::Filler filler;
  std::vector<double> arrivals = trace.at;
  size_t next = 0;
  double source = 1.0, before = -1.0, lastDraw = -1.0, turn = 0.0, drawnAt = -1.0, interval = trace.nominal > 0.0 ? trace.nominal : 1.0 / 60.0;
  double prevTaken = -1.0, lastFrom = -1.0, lastTo = -1.0;
  long steps = 0, lags = 0, shownGen = 0, shown = 0, framesSince = 0;
  bool drawnGen = false;
  std::vector<fgpacing::Slot> plan;
  int batchCount = 0;
  long reals = 0;
  std::vector<double> takenAt;   /* the filler's place → moment */
  const bool closed = loadBase > 0.0;
  double closedNext = 0.05;
  auto nextArrival = [&](double now) -> bool {
    if (closed) {
      if (closedNext > now) return false;
      return true;
    }
    return next < arrivals.size() && arrivals[next] <= now;
  };
  for (long tick = 1; (double)tick * refresh < seconds; tick++) {
    const double vblank = (double)tick * refresh;
    while (turn < vblank) {
      const double now = turn;
      /* the newest frame that arrived by this turn */
      double got = -1.0;
      while (nextArrival(now)) {
        if (closed) {
          got = closedNext;
          const int m = way == Way::Adaptive ? policy.multiplier() : fixedMult;
          closedNext += 1.0 / (loadBase * (m > 2 ? 1.0 - loadDrop : 1.0));
        } else {
          got = arrivals[next++];
        }
      }
      bool fresh = false;
      if (got >= 0.0) {
        fresh = true, reals++;
        const double from = prevTaken;
        prevTaken = got;
        takenAt.push_back(got);
        if (way == Way::Fill) {
          filler.arrived(now);
        } else {
          cadence.taken(now);
          interval = cadence.interval(interval);
          int count = 0;
          if (way == Way::Fixed) count = from >= 0.0 ? fixedMult - 1 : 0;
          else {
            count = policy.taken(now);
            static const char *log = std::getenv("WEFT_ADAPTIVE_LOG");
            if (log && std::strcmp(log, trace.name) == 0)
              std::printf("  %.3f %s %d · x%d at %.1f · %s\n", now, present == fgpacing::Present::Mailbox ? "mailbox" : jit ? "jit" : "fifo", count,
                          policy.multiplier(), policy.nativeRate(), policy.why());
          }
          r.decisions.push_back(count);
          if (count > ceiling - 1 && way == Way::Adaptive) r.overCeiling++;
          const double gap = from >= 0.0 ? got - from : 1e9;
          framesSince = gap >= 0.25 ? 0 : framesSince + 1;
          if (count > 0 && gap >= 0.25) r.acrossPause += count;
          else if (count > 0 && gap > 2.5 * trace.nominal) r.acrossHitch += count;
          if (count > 0 && framesSince < 3 && way == Way::Adaptive) r.inWarmup++;
          if (from < 0.0) count = 0;
          batchCount = count, lastFrom = from, lastTo = got;
          plan = count > 0 ? fgpacing::plan(now, interval, count) : std::vector<fgpacing::Slot>{{now, -1, false}};
          r.planned += count + 1;
        }
      }
      /* what this turn draws */
      double drawn = drawnAt;
      bool gen = drawnGen, drew = false;
      if (way == Way::Fill) {
        if (filler.fills(hz)) {
          const fgpacing::Filler::Turn t = filler.turn(now, hz, 1);
          if (t.fresh) {
            const long k = (long)std::floor(t.place);
            const double f = t.place - (double)k;
            if (k >= 0 && (size_t)(k + 1) < takenAt.size()) drawn = takenAt[(size_t)k] + f * (takenAt[(size_t)k + 1] - takenAt[(size_t)k]);
            else if (k >= 0 && (size_t)k < takenAt.size()) drawn = takenAt[(size_t)k];
            gen = t.kind == fgpacing::Filler::Between, drew = true;
          }
        } else if (fresh) {
          drawn = got, gen = false, drew = true;
        }
      } else if (!plan.empty()) {
        const bool mailbox = present == fgpacing::Present::Mailbox;
        const size_t at = fgpacing::slotAt(plan, fgpacing::lookAt(mailbox ? fgpacing::Present::Mailbox : fgpacing::Present::Fifo, now, hz, true));
        const fgpacing::Slot &slot = plan[at];
        const double moment = slot.frame < 0 || lastFrom < 0.0 ? lastTo : lastFrom + (double)(slot.frame + 1) / (double)(batchCount + 1) * (lastTo - lastFrom);
        const bool newSlot = moment != drawnAt;
        if (!mailbox || fgpacing::mailboxMay(now, lastDraw, hz, newSlot)) {
          drawn = moment, gen = slot.frame >= 0, drew = true;
          if (mailbox && newSlot) r.presented++;
        }
      }
      if (drew) {
        if (drawn < drawnAt - 1e-9) r.backwards++;
        drawnAt = drawn, drawnGen = gen, lastDraw = now;
      }
      /* the next turn: FIFO at the refresh (just in time, late in it), Mailbox at the next slot due or a short nap */
      if (present == fgpacing::Present::Mailbox && way != Way::Fill) {
        const double due = fgpacing::nextDue(plan, now);
        turn = std::max(now + 0.0004, std::min(due > now ? due : now + 0.002, now + 0.002));
      } else {
        turn = vblank + (jit ? refresh - 0.0025 : 1e-6);
      }
    }
    if (drawnAt < 0.0) continue;
    /* a pause of the source (a menu, a focus change) is not judder nor delay: what is judged is the motion around it */
    /* nor the jump of a hitch itself (a step of more than 2.5 of the source's intervals, generated across or not): it is the game's */
    const bool judged = vblank > 1.0 && before >= 0.0 && vblank - prevTaken < 0.25 && drawnAt - before < std::min(0.25, 2.5 * trace.nominal);
    if (drawnAt != before) {
      shown++, shownGen += drawnGen ? 1 : 0;
      if (judged) {
        const double off = (drawnAt - before - refresh) / refresh;
        r.judder += off * off, steps++;
      }
    } else if (judged) {
      r.judder += 1.0, steps++;   /* a refresh repeated: the picture stood still for it */
    }
    before = drawnAt;
    if (judged) r.lag += vblank - drawnAt, lags++;
  }
  (void)source;
  r.pictures = (double)shown / seconds;
  r.realShown = (double)reals / seconds;
  r.judder = steps ? std::sqrt(r.judder / (double)steps) : 0.0;
  r.lag = lags ? r.lag / (double)lags : 0.0;
  r.share = shown ? (double)shownGen / (double)shown : 0.0;
  r.switches = way == Way::Adaptive ? policy.switches : 0;
  if (present == fgpacing::Present::Mailbox && way != Way::Fill) r.pictures = (double)r.presented / seconds;
  return r;
}

static double varying(double t) { return 65.0 + 25.0 * std::sin(t * 2.0 * 3.14159265 / 8.0); }   /* 40 to 90 over 8 s */
static double sixty(double) { return 60.0; }
static double fiftyFive(double) { return 55.0; }
static double fifty(double) { return 50.0; }
static double video24(double) { return 24.0; }
static double video25(double) { return 25.0; }
static double fortyTwo(double) { return 42.0; }
static double eightyTwo(double) { return 82.5; }

/* a file of arrival moments, one a line (seconds) */
static bool load(const char *path, Trace &t) {
  std::ifstream f(path);
  double v;
  std::vector<double> iv;
  while (f >> v) {
    if (!t.at.empty()) iv.push_back(v - t.at.back());
    t.at.push_back(v);
  }
  t.nominal = median(iv);
  return t.at.size() > 2;
}
}  // namespace adaptivetest

/* ---- (3.0.22) how smooth a pan looks, per way of presenting: bars panning at constant speed ----
   Rodolfo: «en Mailbox se siente menos fluidez al mover cámara en NINJA GAIDEN que en FIFO», «en las columnas». No card: a
   game's real frames reach the viewer (`fps`, `jitter` of uneven pacing), each one's content being its moment (the scene's
   camera pans at a constant speed, so a picture's moment IS where its columns stand). The viewer's loop takes them, plans
   and presents as vkview.cpp does in each way, a present costing `cost` (± 0.3 ms) before it lands; the screen latches the
   newest landed picture `latch` before each refresh and shows it at the refresh (Mailbox), or the next one in the queue
   (FIFO, two deep). Measured over the refreshes: the bars' displacement from one refresh to the next (px, at `speed` px/s;
   its standard deviation is the unevenness Rodolfo sees on the columns), the root mean square of how far each step is from
   one refresh (judder, 0 = even, as weft_test adaptive), the share of steps more than a quarter off, the pictures presented
   a second and the mean delay from a picture's moment to the refresh that shows it. Each Mailbox row is the worst of eight
   phases of the screen against the loop's clock. */
namespace smoothtest {
enum class Way { Fifo, Jit, Mailbox, Locked };
struct Run {
  double sd = 0.0, judder = 0.0, off = 0.0, presented = 0.0, delay = 0.0;
  long moves = 0;   /* the locked grid moved off the latch (LockWatch) */
};
static Run run(Way way, double fps, double jitter, int mult, double hz, double phase, double latch = 0.002, double cost = 0.002, double seconds = 20.0,
               double speed = 1500.0, double takeCost = 0.0) {
  Run r;
  const double T = 1.0 / hz;
  (void)0;
  uint32_t s = 12345u + (uint32_t)(fps * 10) + (uint32_t)mult * 7u + (uint32_t)(phase * 1e6);
  auto rnd = [&] { return (double)((s = s * 1664525u + 1013904223u) >> 8) / 16777216.0; };
  std::vector<double> arr;
  for (double t = 0.05; t < seconds + 1.0; t += (1.0 / fps) * (1.0 + jitter * (2.0 * rnd() - 1.0))) arr.push_back(t);
  /* the screen: latch k at k T + phase − latch, shown at k T + phase */
  struct Landed {
    double first, second;
    uint64_t id;
  };
  std::vector<Landed> landed;                      /* (lands at, content, present number) */
  std::vector<std::pair<double, uint64_t>> doneAt; /* VK_KHR_present_wait: everything up to this number is done at this moment */
  fgpacing::LockWatch watch;
  uint64_t ids = 0, polled = 0;
  double lastPoll = -1.0;
  std::vector<double> shown;                       /* content per refresh */
  std::vector<double> shownAt;
  fgpacing::Cadence cad;
  cad.smooth = false;   /* locked: each batch on the source's beat (FgVideo), set below once it locks */
  fgpacing::Filler filler;
  std::vector<double> taken;   /* content of the frames taken, in order (the Filler's places) */
  std::vector<fgpacing::Slot> plan;
  double A = -1.0, B = -1.0, PA = -1.0, PB = -1.0, interval = 1.0 / fps, drawn = -1.0, lastContent = -1.0;
  size_t next = 0;
  int per = 0;
  long presents = 0;
  double t = 0.0;
  long k = 1;   /* next refresh */
  auto refreshAt = [&](long i) { return (double)i * T + phase; };
  /* FIFO's queue: pictures waiting, shown one per refresh */
  std::vector<double> fifo;
  double fifoBusyUntil = 0.0;
  auto takeNew = [&](double now) {
    double got = -1.0;
    while (next < arr.size() && arr[next] <= now) got = arr[next++];
    if (got < 0.0) return false;
    if (way == Way::Fifo || way == Way::Jit) {
      filler.arrived(now), taken.push_back(got);
      return true;
    }
    cad.smooth = per > 0;
    const double start = cad.taken(now);
    interval = cad.interval(interval);
    PA = A, PB = B, A = B, B = got;
    if (A < 0.0) return true;
    if (way == Way::Locked) per = fgpacing::lockedClasses(1.0 / interval, mult, hz, per, (cost + 0.0003 + takeCost) * 1000.0);   /* the slow turns (vkview.cpp: 90th percentile) */
    if (way == Way::Locked && per > 0) {
      std::vector<fgpacing::Slot> fresh = fgpacing::locked(start, interval, mult, T / per, watch.offset() * T / per, per, watch.keep());
      plan = fgpacing::carry(plan, now, fgpacing::lockedStart(fresh, start), fresh);
    }
    else plan = fgpacing::plan(start, interval, mult - 1);
    return true;
  };
  auto contentOf = [&](const fgpacing::Slot &slot) {
    if (slot.before) return slot.at >= 0.0f ? PA + (double)slot.at * (PB - PA) : PB;
    if (slot.at >= 0.0f) return A + (double)slot.at * (B - A);
    return slot.frame < 0 ? B : A + (double)(slot.frame + 1) / (double)mult * (B - A);
  };
  auto latchUpTo = [&](double until) {
    while (refreshAt(k) - latch <= until) {
      const double L = refreshAt(k) - latch;
      double c = shown.empty() ? -1.0 : shown.back();
      if (way == Way::Fifo || way == Way::Jit) {
        if (!fifo.empty() && fifo.front() >= 0.0) {
          /* the front of the queue, if it landed by the latch */
          c = fifo.front(), fifo.erase(fifo.begin());
        }
      } else {
        uint64_t id = 0;
        for (const auto &l : landed)
          if (l.first <= L) c = l.second, id = l.id;
        while (landed.size() > 1 && landed[1].first <= L) landed.erase(landed.begin());
        if (id) doneAt.push_back({refreshAt(k) + T, id});   /* the compositor says so a refresh after it shows it */
      }
      shown.push_back(c), shownAt.push_back(refreshAt(k));
      k++;
    }
  };
  auto fillContent = [&](const fgpacing::Filler::Turn &tr) {
    const long i = (long)std::floor(tr.place);
    const double f = tr.place - (double)i;
    if (i >= 0 && (size_t)(i + 1) < taken.size()) return taken[(size_t)i] + f * (taken[(size_t)i + 1] - taken[(size_t)i]);
    if (i >= 0 && (size_t)i < taken.size()) return taken[(size_t)i];
    return -1.0;
  };
  if (way == Way::Fifo || way == Way::Jit) {
    /* FIFO: a turn when the queue has room (two deep), right after a refresh frees it; just in time: one turn per refresh,
       starting so that its work lands a margin before the latch */
    for (long i = 1; refreshAt(i) < seconds; i++) {
      const double now = way == Way::Jit ? refreshAt(i) - latch - cost - 0.0008 - 0.0003 : std::max(refreshAt(i - 1) - latch + 1e-5, fifoBusyUntil);
      if (now < 0.0) continue;
      latchUpTo(now);
      takeNew(now);
      if (filler.fills(hz)) {
        const fgpacing::Filler::Turn tr = filler.turn(now, hz, 1);
        if (tr.fresh) {
          const double c = fillContent(tr);
          const double lands = now + cost + 0.0003 * (2.0 * rnd() - 1.0);
          latchUpTo(lands);
          if (c >= 0.0) {
            fifo.push_back(c), presents++;
            /* the queue holds two: the next turn waits for the latch that takes the older one */
            while (fifo.size() > 2) latchUpTo(refreshAt(k) - latch + 1e-6);
          }
          fifoBusyUntil = lands;
        }
      }
    }
    latchUpTo(seconds);
  } else {
    while (t < seconds) {
      latchUpTo(t);
      if (way == Way::Locked) {   /* the look at the swapchain each turn (vkview.cpp) */
        uint64_t upTo = polled;
        for (const auto &d : doneAt)
          if (d.first <= t) upTo = std::max(upTo, d.second);
        if (upTo > polled) watch.done(upTo, lastPoll >= 0.0 ? t - lastPoll : 0.0, T, per), polled = upTo;
        lastPoll = t;
      }
      if (takeNew(t) && takeCost > 0.0) t += takeCost;   /* the turn that takes a real frame does more (capture, Weft's batch) */
      double nap = 0.0015;
      if (!plan.empty()) {
        const fgpacing::Slot &slot = plan[fgpacing::slotAt(plan, t)];
        const double c = contentOf(slot);
        const bool changed = c != lastContent;
        if (changed && fgpacing::mailboxMay(t, drawn, hz, true)) {
          const double lands = t + cost + 0.0003 * (2.0 * rnd() - 1.0);
          landed.push_back({lands, c, ++ids}), presents++;
          watch.presented(ids, way == Way::Locked && slot.at >= 0.0f ? slot.point : -1);
          lastContent = c, drawn = t;
          latchUpTo(lands);
          t = lands;
          continue;
        }
      }
      if (!plan.empty()) {
        const double due = fgpacing::nextDue(plan, t);
        if (due > t) nap = std::max(0.0001, std::min(0.0015, due - t));
      }
      /* the loop wakes a little late, as a sleep does */
      t += nap + 0.00005 * rnd();
    }
  }
  /* the measures, after two seconds */
  double sum = 0.0, sq = 0.0, jud = 0.0, del = 0.0;
  long n = 0, off = 0;
  for (size_t i = 1; i < shown.size(); i++) {
    if (shownAt[i] < 2.0 || shown[i] < 0.0 || shown[i - 1] < 0.0) continue;
    const double step = shown[i] - shown[i - 1];
    const double px = step * speed;
    sum += px, sq += px * px, n++;
    const double e = (step - T) / T;
    jud += e * e, off += std::fabs(e) > 0.25 ? 1 : 0;
    del += shownAt[i] - shown[i];
  }
  if (n > 1) {
    const double mean = sum / (double)n;
    r.sd = std::sqrt(std::max(0.0, sq / (double)n - mean * mean));
    r.judder = std::sqrt(jud / (double)n), r.off = (double)off / (double)n, r.delay = del / (double)n;
  }
  r.presented = (double)presents / seconds;
  r.moves = watch.moves;
  if (std::getenv("SMOOTH_WATCH") && way == Way::Locked)
    std::printf("    watch: classes %d keep %d known %d moves %ld offset %.3f shares %.2f %.2f %.2f\n", per, watch.keep(), watch.known(), watch.moves, watch.offset(),
                watch.share(0), watch.share(1), watch.share(2));
  return r;
}
}  // namespace smoothtest

int smooth() {
  using namespace smoothtest;
  const double hz = 165.0;
  bool bad = false;
  std::printf("Bars panning at 1500 px/s (%.2f px a refresh) on %.0f Hz; the screen latches 2 ms before each refresh; a present costs 2 ms\n", 1500.0 / hz, hz);
  std::printf("%-18s | %-16s | %7s | %6s | %6s | %8s | %8s\n", "source", "way", "sd px", "judder", "off", "pict/s", "delay ms");
  for (double jitter : {0.02, 0.10})
    for (double fps : {60.0, 72.0, 45.0})
      for (int mult : {2, 3, 4, 6}) {
        const char *names[] = {"FIFO (filled)", "just in time", "Mailbox (old)", "Mailbox locked"};
        Run worst[4];
        for (int w = 0; w < 4; w++)
          for (int p = 0; p < 8; p++) {
            const Run x = run((Way)w, fps, jitter, mult, hz, (p + 0.37) / 8.0 / hz);
            if (p == 0 || x.sd > worst[w].sd) worst[w] = x;
            if (std::getenv("SMOOTH_PHASES")) std::printf("  phase %d way %d: sd %.2f judder %.3f pict %.1f delay %.1f moves %ld\n", p, w, x.sd, x.judder, x.presented, x.delay * 1000.0, x.moves);
          }
        /* where real x N is over the refresh, the locked Mailbox must be as even as filling and keep under its delay */
        const bool over = fps * mult >= 1.03 * hz;
        for (int w = 0; w < 4; w++) {
          const Run &x = worst[w];
          bool failed = false;
          if (w == 3 && over)
            failed = x.judder > std::max(worst[0].judder, worst[1].judder) + 0.08 || x.judder > 0.6 * worst[2].judder || x.delay > worst[1].delay ||
                     x.presented < 0.97 * std::min(std::min(worst[2].presented, fps * mult), hz * std::floor(1.0 / hz / 0.0023));
          bad = bad || failed;
          char src[32];
          std::snprintf(src, sizeof src, "%2.0f fps ±%2.0f%% x%d", fps, jitter * 100.0, mult);
          std::printf("%-18s | %-16s | %7.2f | %6.3f | %5.1f%% | %8.1f | %8.1f%s\n", w == 0 ? src : "", names[w], x.sd, x.judder, x.off * 100.0, x.presented,
                      x.delay * 1000.0, failed ? "  FAILED" : "");
        }
      }
  /* NINJA GAIDEN 2 as MEASURED live (7 Dec 2026): 44 real frames, uneven; a present 3.3 ms and some 3 ms more in the turn that
     takes a real frame, then a heavier loop. SMOOTH_LIVE="fps jitter present_ms take_ms" runs another */
  std::printf("\nA slow loop (x6, worst of eight phases)       | FIFO     | just in time | old Mailbox | locked: judder, pict/s, delay\n");
  std::vector<std::array<double, 4>> slow = {{44, 0.1, 3.3, 3.0}, {44, 0.1, 4.5, 4.0}, {60, 0.02, 2.5, 3.0}};
  if (const char *e = std::getenv("SMOOTH_LIVE")) {
    std::array<double, 4> c{};
    if (std::sscanf(e, "%lf %lf %lf %lf", &c[0], &c[1], &c[2], &c[3]) == 4) slow = {c};
  }
  for (const auto &c : slow) {
    Run worst[4];
    for (int w = 0; w < 4; w++)
      for (int p = 0; p < 8; p++) {
        const Run x = run((Way)w, c[0], c[1], 6, hz, (p + 0.37) / 8.0 / hz, 0.002, c[2] / 1000.0, 20.0, 1500.0, c[3] / 1000.0);
        if (p == 0 || x.judder > worst[w].judder) worst[w] = x;
      }
    const bool failed = worst[3].judder > 0.7 * worst[2].judder;
    bad = bad || failed;
    std::printf("%2.0f fps ±%2.0f%%, a present %.1f ms (+%.1f taking) | %6.3f   | %6.3f       | %6.3f      | %6.3f, %5.1f, %5.1f ms%s\n", c[0], c[1] * 100.0, c[2], c[3],
                worst[0].judder, worst[1].judder, worst[2].judder, worst[3].judder, worst[3].presented, worst[3].delay * 1000.0, failed ? "  FAILED" : "");
  }
  /* where the compositor latches and what a present costs are not known: NINJA GAIDEN 2's case under other ones */
  std::printf("\n60 fps ±2%% x6, other screens and loops (worst of eight phases) | old Mailbox: judder, delay | locked: judder, delay, pict/s\n");
  for (double latch : {0.0005, 0.002, 0.004})
    for (double cost : {0.0008, 0.002, 0.0035}) {
      Run o, l;
      for (int p = 0; p < 8; p++) {
        const Run a = run(Way::Mailbox, 60.0, 0.02, 6, hz, (p + 0.37) / 8.0 / hz, latch, cost), b = run(Way::Locked, 60.0, 0.02, 6, hz, (p + 0.37) / 8.0 / hz, latch, cost);
        if (p == 0 || a.judder > o.judder) o = a;
        if (p == 0 || b.judder > l.judder) l = b;
      }
      const bool failed = l.judder > 0.6 * o.judder || l.presented < 0.97 * std::min(o.presented, hz * std::max(1.0, std::floor(1.0 / hz / (cost + 0.0003))));
      bad = bad || failed;
      std::printf("latch %.1f ms before, a present %.1f ms   | %6.3f, %5.1f ms | %6.3f, %5.1f ms, %5.1f%s\n", latch * 1000.0, cost * 1000.0, o.judder, o.delay * 1000.0,
                  l.judder, l.delay * 1000.0, l.presented, failed ? "  FAILED" : "");
    }
  std::printf(bad ? "smooth: FAILED\n" : "smooth: ok (Mailbox locked to the refresh as even as filling, with less delay than just in time)\n");
  return bad ? 1 : 0;
}

int adaptive(const char *traceFile) {
  using namespace adaptivetest;
  const double seconds = 20.0;
  std::vector<Trace> traces;
  if (traceFile) {
    Trace t{traceFile, {}, 0.0};
    if (!load(traceFile, t)) die(std::string("no trace in ") + traceFile);
    traces.push_back(t);
  } else {
    traces.push_back(make("game 40-90 varying", seconds, 11, varying, {}));
    traces.push_back(make("game 60, hitches 100-200 ms", seconds, 12, sixty, {{2.5, 0.10}, {5.0, 0.15}, {7.5, 0.20}, {10.0, 0.12}, {12.5, 0.18}, {15.0, 0.10}}));
    traces.push_back(make("game 55, menu pauses 0.5-3 s", seconds, 13, fiftyFive, {{3.0, 0.5}, {8.0, 1.0}, {13.0, 3.0}}));
    traces.push_back(make("game 50, fast-present bursts", seconds, 14, fifty, {}, 1.7));
    traces.push_back(make("game 42 steady", seconds, 15, fortyTwo, {}));
    traces.push_back(make("game 82.5 (half of 165)", seconds, 16, eightyTwo, {}));
    traces.push_back(make("video 24", seconds, 17, video24, {}));
    traces.push_back(make("video 25", seconds, 18, video25, {}));
    traces.push_back(make("video 60", seconds, 19, sixty, {}));
  }
  bool bad = false;
  std::printf("trace                        | screen  | way           | before/after       | pictures/s | real/s | judder | delay ms | generated | switches | across hitch | across pause\n");
  for (const Trace &t : traces)
    for (const double hz : {165.0, 75.0})
      for (int pw = 0; pw < 3; pw++) {
        const fgpacing::Present present = pw == 2 ? fgpacing::Present::Mailbox : fgpacing::Present::Fifo;
        const bool jit = pw == 1;
        const char *wayName = pw == 0 ? "FIFO" : pw == 1 ? "just in time" : "Mailbox";
        const int ceiling = 4;
        struct Row {
          const char *label;
          Run r;
        };
        std::vector<Row> rows;
        rows.push_back({"fixed x2", run(t, Way::Fixed, present, jit, hz, ceiling, 2, seconds)});
        rows.push_back({"fixed x4", run(t, Way::Fixed, present, jit, hz, ceiling, 4, seconds)});
        if (pw != 2) rows.push_back({"Refresco (fill)", run(t, Way::Fill, present, jit, hz, ceiling, 2, seconds)});
        const Run a = run(t, Way::Adaptive, present, jit, hz, ceiling, 0, seconds);
        const Run b = run(t, Way::Adaptive, present, jit, hz, ceiling, 0, seconds);
        rows.push_back({"ADAPTIVE x4", a});
        std::string why;
        if (a.decisions != b.decisions) why += " not deterministic;";
        if (a.backwards) why += " went back;";
        if (a.overCeiling) why += " over the ceiling;";
        if (a.inWarmup) why += " generated in warm-up;";
        if (a.acrossPause) why += " generated across a pause;";
        if (present == fgpacing::Present::Mailbox && a.presented < (long)(0.97 * (double)a.planned)) why += " Mailbox not real x N;";
        for (const Row &row : rows)
          std::printf("%-28s | %3.0f Hz  | %-13s | %-18s | %10.1f | %6.1f | %6.2f | %8.1f | %8.0f %% | %8ld | %12ld | %12ld%s\n", t.name, hz, wayName, row.label,
                      row.r.pictures, row.r.realShown, row.r.judder, row.r.lag * 1000.0, row.r.share * 100.0, row.r.switches, row.r.acrossHitch, row.r.acrossPause,
                      &row == &rows.back() && !why.empty() ? ("  FAILED:" + why).c_str() : "");
        bad = bad || !why.empty();
      }
  if (!traceFile) {
    // Model the arrival rate at the viewer when a game switches from
    // native frames to 2x or 6x. The viewer has a six-picture budget.
    for (auto how : {fgpacing::Present::Fifo, fgpacing::Present::Mailbox}) {
      for (int source : {2, 6}) {
        fgpacing::Adaptive a;
        a.configure(165.0, 6, how, 165.0);
        double now = 0.0;
        for (int i = 0; i < 100; i++) a.taken(now += 1.0 / 27.5);
        const int before = a.multiplier();
        for (int i = 0; i < 3; i++) a.taken(now += 1.0 / (27.5 * source));
        const bool held = a.multiplier() == before;
        a.taken(now += 1.0 / 27.5); // Interrupt the short burst.
        for (int i = 0; i < 4; i++) a.taken(now += (i % 2 ? 1.01 : 0.99) / (27.5 * source));
        const bool ok = before == 6 && held && a.multiplier() == 6 / source &&
                        std::fabs(a.nativeRate() - 27.5 * source) < 0.1;
        std::printf("source x%d on 165 Hz (%s): Weft x%d -> x%d, short burst %s %s\n", source,
                    how == fgpacing::Present::Fifo ? "FIFO" : "Mailbox", before, a.multiplier(),
                    held ? "held" : "changed", ok ? "OK" : "FAILED");
        bad = bad || !ok;
      }
    }
    /* the load probe: x3 costs the game's card so much that it drops from 70 to 60 real frames (14 %). Mailbox on 165 Hz asks
       for x3 at 70 (210 pictures); taking it would leave 60 real frames. Adaptive must try it, see the drop and go back to x2 */
    Trace none{"closed loop: 70 real, 60 above x2", {}, 1.0 / 70.0};
    const Run fixed3 = run(none, Way::Fixed, fgpacing::Present::Mailbox, false, 165.0, 4, 3, seconds, 70.0, 0.14);
    const Run fixed2 = run(none, Way::Fixed, fgpacing::Present::Mailbox, false, 165.0, 4, 2, seconds, 70.0, 0.14);
    const Run a =run(none, Way::Adaptive, fgpacing::Present::Mailbox, false, 165.0, 4, 0, seconds, 70.0, 0.14);
    std::printf("\nload probe (Mailbox, 165 Hz, x3 drops the source 70 -> 60)  | pictures/s | real/s | generated | switches\n");
    std::printf("  fixed x2                                                  | %10.1f | %6.1f | %8.0f %% | %ld\n", fixed2.pictures, fixed2.realShown, fixed2.share * 100.0, fixed2.switches);
    std::printf("  fixed x3                                                  | %10.1f | %6.1f | %8.0f %% | %ld\n", fixed3.pictures, fixed3.realShown, fixed3.share * 100.0, fixed3.switches);
    std::printf("  ADAPTIVE x4                                               | %10.1f | %6.1f | %8.0f %% | %ld\n", a.pictures, a.realShown, a.share * 100.0, a.switches);
    /* the policy alone, on the same loop, to count its rejected probes */
    fgpacing::Adaptive p;
    p.configure(165.0, 4, fgpacing::Present::Mailbox, 165.0);
    double at = 0.05;
    while (at < seconds) {
      p.taken(at);
      at += 1.0 / (70.0 * (p.multiplier() > 2 ? 0.86 : 1.0));
    }
    const bool probeOk = p.rejectedProbes >= 1 && a.realShown > 66.0 && p.rejectedProbes <= (long)(seconds / fgpacing::Adaptive::kCooldown) + 1;
    std::printf("  probes rejected: %ld (cool-down %.0f s), real frames kept at %.1f a second: %s\n", p.rejectedProbes, fgpacing::Adaptive::kCooldown, a.realShown,
                probeOk ? "ok" : "FAILED");
    bad = bad || !probeOk;
    /* single decisions, each idea on its own */
    int fails = 0;
    const auto expect = [&](const char *what, bool ok) {
      if (!ok) fails++;
      std::printf("%s  %s\n", ok ? "ok   " : "FAIL ", what);
    };
    std::printf("\n");
    {
      fgpacing::Adaptive q;
      q.configure(165.0, 4, fgpacing::Present::Mailbox, 165.0);
      const int a0 = q.taken(0.0), a1 = q.taken(1.0 / 40), a2 = q.taken(2.0 / 40);
      expect("three-frame warm-up: the first three real frames generate nothing", a0 == 0 && a1 == 0 && a2 == 0 && q.warmups == 1);
      int last = 0;
      std::vector<int> ramp;
      for (int i = 3; i < 80; i++) {
        const int n = q.taken((double)i / 40.0);
        if (ramp.empty() || n != ramp.back()) ramp.push_back(n);
        last = n;
      }
      bool oneStep = true;
      for (size_t i = 1; i < ramp.size(); i++) oneStep = oneStep && ramp[i] == ramp[i - 1] + 1;
      expect("40 real in Mailbox to 165: ramps one step at a time up to x4 (165 / 40 = 4.1, the ceiling)", last == 3 && oneStep && q.multiplier() == 4);
      const int before = q.multiplier();
      const int h = q.taken(80.0 / 40.0 + 0.15);   /* a hitch of 150 ms */
      const int after = q.taken(80.0 / 40.0 + 0.15 + 1.0 / 40);
      expect("short hitch: the frame after it real, the multiplier kept and resumed", h == 0 && q.multiplier() == before && after == before - 1 && q.hitches == 1);
      const double t0 = 2.5;
      const int p0 = q.taken(t0 + 1.0), p1 = q.taken(t0 + 1.0 + 1.0 / 40), p2 = q.taken(t0 + 1.0 + 2.0 / 40), p3 = q.taken(t0 + 1.0 + 3.0 / 40);
      expect("a 1 s menu: warm-up again, then conservative (from real frames, not straight back to x4)", p0 == 0 && p1 == 0 && p2 == 0 && p3 == 0 && q.warmups == 2 && q.multiplier() == 1);
    }
    {
      fgpacing::Adaptive q;
      q.configure(165.0, 4, fgpacing::Present::Fifo, 165.0);
      for (int i = 0; i < 60; i++) q.taken((double)i / 170.0);
      expect("native already over the target: real frames only", q.multiplier() == 1 && q.taken(60.0 / 170.0) == 0);
      fgpacing::Adaptive s;
      s.configure(165.0, 4, fgpacing::Present::Fifo, 165.0);
      for (int i = 0; i < 80; i++) s.taken((double)i / 55.5);
      expect("smooth cadence: 55.5 on 165 Hz FIFO is x3 (165 / 55.5 = 2.97, near a whole number)", s.multiplier() == 3);
      fgpacing::Adaptive u;
      u.configure(165.0, 4, fgpacing::Present::Fifo, 165.0);
      for (int i = 0; i < 80; i++) u.taken((double)i / 64.0);
      expect("64 on 165 Hz FIFO (2.58, no whole number near): x3, so that no refresh repeats a picture", u.multiplier() == 3);
      fgpacing::Adaptive m;
      m.configure(165.0, 4, fgpacing::Present::Mailbox, 165.0);
      for (int i = 0; i < 80; i++) m.taken((double)i / 64.0);
      expect("64 on 165 Hz Mailbox: x3, the least that reaches the target", m.multiplier() == 3);
    }
    {
      fgpacing::Adaptive q;
      q.configure(165.0, 4, fgpacing::Present::Fifo, 165.0);
      double at = 0.0;
      for (int i = 0; i < 60; i++) q.taken(at), at += 1.0 / 50.0;
      const double rate = q.nativeRate();
      const int b0 = q.taken(at - 1.0 / 50.0 + 0.001), b1 = q.taken(at - 1.0 / 50.0 + 0.002);
      expect("fast-present burst: shown real and kept out of the rate", b0 == 0 && b1 == 0 && q.bursts == 2 && std::fabs(q.nativeRate() - rate) < 1e-9);
      fgpacing::Adaptive c;
      c.configure(165.0, 4, fgpacing::Present::Fifo, 165.0);
      at = 0.0;
      for (int i = 0; i < 40; i++) c.taken(at), at += 1.0 / 90.0;
      for (int i = 0; i < 40; i++) c.taken(at), at += 1.0 / 30.0;
      expect("a real change of rate (90 to 30) is relearnt, not taken as hitches forever", c.hitches < fgpacing::Adaptive::kRelearn && std::fabs(c.nativeRate() - 30.0) < 1.0);
      fgpacing::Adaptive v;
      v.configure(165.0, 4, fgpacing::Present::Fifo, 165.0);
      int flips = 0, prev = -1;
      at = 0.0;
      uint32_t s = 5;
      for (int i = 0; i < 400; i++) {
        const int n = v.taken(at);
        if (i > 20 && n != prev) flips++;
        prev = n;
        at += 1.0 / (54.0 + 3.0 * unit(s));   /* 54 to 57: on the edge of x3's smooth band */
      }
      expect("a source on an edge does not flip every frame (validation)", flips <= 6);
    }
    std::printf("adaptive decisions: %s\n", fails ? "FAILED" : "ok");
    bad = bad || fails;
  }
  std::printf("adaptive: %s\n", bad ? "FAILED" : "ok");
  return bad ? 1 : 0;
}

// Each refresh must advance exactly one picture when there is space for
// the batch but the next original can arrive before the last rounded slot.
int latencyTest() {
  for (double hz : {60.0, 119.88, 144.0, 165.0, 166.0, 240.0}) {
    for (int n = 2; n <= fgpacing::kWeftMost; ++n) {
      for (double extra : {0.0, 0.2, 0.6, 0.8, 0.99}) {
        const double gap = (n + extra) / hz;
        const auto batch = fgpacing::plan(1.0, fgpacing::latencyInterval(gap, n - 1, hz), n - 1);
        if ((int)batch.size() != n) return 1;
        for (int tick = 0; tick < n; ++tick) {
          const double lookup = fgpacing::lookAt(fgpacing::Present::Fifo, 1.0 + tick / hz, hz, true);
          const int picture = batch[fgpacing::slotAt(batch, lookup)].frame;
          if (picture != (tick == n - 1 ? -1 : tick)) return 1;
        }
        if (fgpacing::latencyInterval(gap, n - 1, 0.0) != gap) return 1;
      }
      for (double turns : {n - 0.3, n + 1.0, n + 1.1, n + 3.0}) {
        const double gap = turns / hz;
        if (fgpacing::latencyInterval(gap, n - 1, hz) != gap) return 1;
      }
    }
  }
  std::puts("Weft Latency: passed FIFO deadlines and unchanged sparse, oversubscribed and disabled plans");
  return 0;
}

int main(int argc, char **argv) {
  const std::string mode = argc > 1 ? argv[1] : "";
  if (mode == "pacing") return pacing();
  if (mode == "latency") return latencyTest();
  if (mode == "cadence") return cadence();
  if (mode == "mailbox") return mailbox();
  if (mode == "smooth") return smooth();
  if (mode == "launch") return launch();
  if (mode == "route") return route();
  if (mode == "adaptive") return adaptive(argc > 2 ? argv[2] : nullptr);
  if (mode == "profile") {
    weftprofile::Game g;
    g.selected = true, g.on = false, g.multiplier = 3, g.justInTime = true, g.target = 2;
    bool ok = weftprofile::store("Game-Win64-Shipping.exe", g) && weftprofile::store("Other.exe", weftprofile::Game{});
    const weftprofile::Game back = weftprofile::of("Game-Win64-Shipping.exe");
    ok = ok && back.selected && !back.on && back.multiplier == 3 && back.justInTime && !back.mailbox && back.target == 2;
    /* MAKO stays out of a game whose model is Weft, on or off; it does not of one that went back to MAKO's (a line saying
       `other`). (3.0.12) A game never seen gets Weft in x0, whatever MAKO's profile says; the adaptive target is kept */
    const weftprofile::Game unseen = weftprofile::of("Unseen.exe");
    ok = ok && weftprofile::makoStaysOut("Game-Win64-Shipping.exe") && !weftprofile::makoStaysOut("Other.exe") && weftprofile::makoStaysOut("Unseen.exe") &&
         weftprofile::makoStaysOut("") && unseen.selected && !unseen.on && !unseen.stored && back.stored && weftprofile::rules(unseen);
    g.target = 3;
    ok = ok && weftprofile::store("Game-Win64-Shipping.exe", g) && weftprofile::of("Game-Win64-Shipping.exe").target == 3;
    g.selected = false, g.on = true;
    ok = ok && weftprofile::store("Game-Win64-Shipping.exe", g) && !weftprofile::makoStaysOut("Game-Win64-Shipping.exe") &&
         weftprofile::of("Game-Win64-Shipping.exe").multiplier == 3;
    std::printf("profile (%s): %s\n", weftprofile::path().c_str(), ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
  }
  if (mode == "share") return share();
  if (mode == "compose" && argc >= 7)
    return composeBench(std::atoi(argv[2]), std::atoi(argv[3]), std::atof(argv[4]), std::atof(argv[5]), std::atoi(argv[6]),
                        argc > 7 && std::string(argv[7]) == "mailbox", argc > 8 ? std::atof(argv[8]) : 6.0);
  if (mode == "viewer-ring") return viewer(256,144,160,40,false,false,false,-1,true);
  if (mode == "viewer-x6" && argc >= 6) {
    const std::string present = argc > 6 ? argv[6] : "fifo";
    if (present != "fifo" && present != "mailbox" && present != "jit") die("choose fifo, jit or mailbox");
    return viewer(std::atoi(argv[2]), std::atoi(argv[3]), std::atof(argv[4]), std::atof(argv[5]), false, false, false,
                  present == "jit" ? 2 : present == "mailbox" ? 1 : 0);
  }
  if (mode == "viewer-adaptive" && argc >= 6)
    return viewer(std::atoi(argv[2]), std::atoi(argv[3]), std::atof(argv[4]), std::atof(argv[5]), false, true,
                  argc > 6 && std::string(argv[6]) == "mailbox");
  if ((mode == "viewer" || mode == "offload") && argc >= 4)
    return viewer(std::atoi(argv[2]), std::atoi(argv[3]), argc > 4 ? std::atof(argv[4]) : 75.0, argc > 5 ? std::atof(argv[5]) : 30.0, mode == "offload");
  if (mode == "png" && argc >= 5) {
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    for (int i = 4; i < argc; i++) {
      const std::string path = argv[i];
      const Frame f = load(path, w, h);
      savePng((path.size() > 5 && path.substr(path.size() - 5) == ".rgba" ? path.substr(0, path.size() - 5) : path) + ".png", f.data(), w, h);
    }
    return 0;
  }
  if (mode == "compare" && argc >= 6) {
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    const Frame a = load(argv[4], w, h), b = load(argv[5], w, h);
    std::printf("PSNR %.2f dB · SSIM %.4f\n", psnr(a, b), ssim(a, b, w, h));
    return 0;
  }
  if (mode == "synth" && argc >= 5) {
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    const std::string out = argv[4];
    const char *wantDepth = std::getenv("WEFT_DEPTH");
    const bool guided = wantDepth && std::atoi(wantDepth) != 0;
    Bench bench;
    bench.start(w, h, guided);
    Frame depthA, depthTruth, depthB, depthOwn;
    const Frame a = scene(w, h, 0.0f, &depthA), truth = scene(w, h, 1.0f, &depthTruth), b = scene(w, h, 2.0f, &depthB);
    const Frame own = bench.middle(a, b, 30, &depthA, &depthB, &depthOwn), plain = blend(a, b);
    keep(out + "/a", a, w, h), keep(out + "/b", b, w, h), keep(out + "/truth", truth, w, h), keep(out + "/own", own, w, h), keep(out + "/blend", plain, w, h);
    bench.saveFlow(out + "/flow.png");
    std::printf("Weft: PSNR %.2f dB · SSIM %.4f\n", psnr(own, truth), ssim(own, truth, w, h));
    std::printf("plain blend:   PSNR %.2f dB · SSIM %.4f\n", psnr(plain, truth), ssim(plain, truth, w, h));
    if (!depthOwn.empty()) {
      /* the generated frame's depth map: Weft's, against using the newest real frame's as it is (what a viewer without this does) */
      keep(out + "/depth-own", depthOwn, w, h), keep(out + "/depth-truth", depthTruth, w, h);
      std::printf("depth map of the generated frame: Weft's PSNR %.2f dB · the newest real frame's %.2f dB · the two blended %.2f dB\n",
                  psnr(depthOwn, depthTruth), psnr(depthB, depthTruth), psnr(blend(depthA, depthB), depthTruth));
    }
    bench.times();
    return 0;
  }
  if (mode == "motionviewer" && argc >= 4) return motionViewer(std::atoi(argv[2]), std::atoi(argv[3]));
  if (mode == "depthviewer" && argc >= 4) return depthViewer(std::atoi(argv[2]), std::atoi(argv[3]));
  if (mode == "depthfill" && argc >= 4) return depthViewer(std::atoi(argv[2]), std::atoi(argv[3]), true);
  if (mode == "depthreader") return depthReader();
  if (mode == "pan") return cameraPan();
  if (mode == "edges" && argc >= 5) return edges(std::atoi(argv[2]), std::atoi(argv[3]), argv[4], argc > 5 ? std::atoi(argv[5]) : 6);
  if (mode == "motion" && argc >= 5) return motion(std::atoi(argv[2]), std::atoi(argv[3]), argv[4], argc > 5 ? std::atoi(argv[5]) : 8);
  if (mode == "ribs" && argc >= 5)
    return ribs(std::atoi(argv[2]), std::atoi(argv[3]), argv[4], argc > 5 ? (float)std::atof(argv[5]) : 26.0f, argc > 6 ? std::atoi(argv[6]) : 8);
  if (mode == "multi" && argc >= 5) {
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    const std::string out = argv[4];
    const float span = argc > 5 ? (float)std::atof(argv[5]) : 2.0f;
    Bench bench;
    bench.start(w, h, false, 5);
    const Frame a = scene(w, h, 0.0f), b = scene(w, h, span);
    double worstOwn = 99.0, sumOwn = 0.0, sumBlend = 0.0;
    int frames = 0;
    for (int mult = 2; mult <= 6; mult++) {
      double ms = 0.0;
      const std::vector<Frame> made = bench.batch(a, b, mult, 12, &ms);
      std::printf("x%d: batch of %d generated %.2f ms (%.3f each) ·", mult, mult - 1, ms, ms / (mult - 1));
      for (int k = 1; k < mult; k++) {
        const Frame truth = scene(w, h, span * (float)k / (float)mult);
        const Frame plain = blendAt(a, b, (float)k / (float)mult);
        const double own = psnr(made[(size_t)k - 1], truth), flat = psnr(plain, truth);
        std::printf(" t=%d/%d %.2f dB (SSIM %.4f, blend %.2f)", k, mult, own, ssim(made[(size_t)k - 1], truth, w, h), flat);
        worstOwn = std::min(worstOwn, own), sumOwn += own, sumBlend += flat, frames++;
        if (mult == 6) {
          char name[64];
          std::snprintf(name, sizeof name, "/x6-%d", k);
          keep(out + name, made[(size_t)k - 1], w, h), keep(out + name + "-truth", truth, w, h);
        }
      }
      std::printf("\n");
    }
    std::printf("mean over %d generated frames: Weft %.2f dB, plain blend %.2f dB · the worst %.2f dB\n", frames, sumOwn / frames, sumBlend / frames, worstOwn);
    bench.saveFlow(out + "/flow.png");
    bench.times();
    return 0;
  }
  if (mode == "carry" && argc >= 6) {
    const std::string raw = argv[2];
    const int frames = std::atoi(argv[3]), w = std::atoi(argv[4]), h = std::atoi(argv[5]);
    Bench bench;
    bench.start(w, h);
    const int fw = bench.fg.flowWidth(), fh = bench.fg.flowHeight();
    auto path = [&](int i) {
      char name[600];
      std::snprintf(name, sizeof name, "%s/%03d.rgba", raw.c_str(), i);
      return std::string(name);
    };
    double sumCarried = 0, sumStill = 0, sumWorse = 0, sumSpeed = 0;
    int n = 0;
    Frame before = load(path(1), w, h);
    for (int i = 2; i <= frames; i++, n++) {
      const Frame now = load(path(i), w, h);
      const std::vector<float> flow = bench.flowBetween(before, now);
      double carried = 0, still = 0, speed = 0;
      long worse = 0;
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
          /* this texel's flow (the nearest of the flow's own grid), in parts of the picture, as the pass uses it */
          const int fx = std::min(fw - 1, x * fw / w), fy = std::min(fh - 1, y * fh / h);
          const float *f = &flow[((size_t)fy * fw + fx) * 4];
          const float px = (float)x + f[2] * (float)w / (float)fw, py = (float)y + f[3] * (float)h / (float)fh;
          speed += std::sqrt(f[2] * f[2] + f[3] * f[3]) * (double)w / fw;
          const float cx = std::min((float)w - 1.001f, std::max(0.0f, px)), cy = std::min((float)h - 1.001f, std::max(0.0f, py));
          const int x0 = (int)cx, y0 = (int)cy;
          const float ax = cx - (float)x0, ay = cy - (float)y0;
          double dc = 0, ds = 0;
          for (int k = 0; k < 3; k++) {
            const auto at = [&](int xx, int yy) { return (float)before[((size_t)yy * w + xx) * 4 + (size_t)k]; };
            const float was = (at(x0, y0) * (1 - ax) + at(x0 + 1, y0) * ax) * (1 - ay) + (at(x0, y0 + 1) * (1 - ax) + at(x0 + 1, y0 + 1) * ax) * ay;
            const float is = (float)now[((size_t)y * w + x) * 4 + (size_t)k];
            dc += std::fabs(was - is), ds += std::fabs((float)before[((size_t)y * w + x) * 4 + (size_t)k] - is);
          }
          carried += dc / 3, still += ds / 3;
          if (dc > ds + 3.0) worse++;
        }
      const double pixels = (double)w * h;
      std::printf("frames %03d-%03d: carried along the flow %.3f · not carried %.3f (of 255) · worse than still on %.2f %% of the texels · mean speed %.2f texels\n", i - 1, i,
                  carried / pixels, still / pixels, 100.0 * (double)worse / pixels, speed / pixels);
      sumCarried += carried / pixels, sumStill += still / pixels, sumWorse += 100.0 * (double)worse / pixels, sumSpeed += speed / pixels;
      before = now;
    }
    if (n == 0) die("not enough frames");
    std::printf("mean of %d pairs: carried along the flow %.3f · not carried %.3f (of 255) · worse than still on %.2f %% of the texels · mean speed %.2f texels\n", n,
                sumCarried / n, sumStill / n, sumWorse / n, sumSpeed / n);
    bench.times();
    return 0;
  }
  if (mode == "clip" && argc >= 7) {
    const std::string raw = argv[2], out = argv[6];
    const int frames = std::atoi(argv[3]), w = std::atoi(argv[4]), h = std::atoi(argv[5]);
    const int saveFrom = argc > 7 ? std::atoi(argv[7]) : 2, saveCount = argc > 8 ? std::atoi(argv[8]) : 1;
    Bench bench;
    bench.start(w, h);
    auto path = [&](int i) {
      char name[600];
      std::snprintf(name, sizeof name, "%s/%03d.rgba", raw.c_str(), i);
      return std::string(name);
    };
    double ownP = 0, ownS = 0, plainP = 0, plainS = 0;
    int n = 0, saved = 0;
    for (int i = 2; i + 1 <= frames; i += 2, n++) {
      const Frame a = load(path(i - 1), w, h), truth = load(path(i), w, h), b = load(path(i + 1), w, h);
      const Frame own = bench.middle(a, b, 4), plain = blend(a, b);
      const double p = psnr(own, truth), s = ssim(own, truth, w, h), pp = psnr(plain, truth), ps = ssim(plain, truth, w, h);
      std::printf("frame %03d: Weft %.2f dB %.4f · plain blend %.2f dB %.4f\n", i, p, s, pp, ps);
      ownP += p, ownS += s, plainP += pp, plainS += ps;
      if (i >= saveFrom && saved < saveCount) {
        const std::string tag = out + "/" + std::to_string(i);
        keep(tag + "-a", a, w, h), keep(tag + "-b", b, w, h), keep(tag + "-truth", truth, w, h), keep(tag + "-own", own, w, h), keep(tag + "-blend", plain, w, h);
        bench.saveFlow(tag + "-flow.png");
        saved++;
      }
    }
    if (n == 0) die("not enough frames");
    std::printf("mean of %d: Weft PSNR %.2f dB · SSIM %.4f | plain blend PSNR %.2f dB · SSIM %.4f\n", n, ownP / n, ownS / n, plainP / n, plainS / n);
    bench.times();
    return 0;
  }
  /* a recorded clip (weft_record), every other real frame held out: each held-out frame against the one Weft makes at t = 1/2
     from its two neighbours. One line per frame with what tells its kind apart (the mean luminance of both neighbours, how much
     they differ, the nearest frame's and the plain blend's score) for sorting the misses by kind, pass 5b's verdict, and
     (3.2.16) the false edges of Weft's frame and of the plain blend (street::spurious, over the whole frame, the two real
     neighbours counting as true); WEFT_REGIONS=1 adds the share of each window of pass 5c that agrees. WEFT_SAVE=12,40 keeps those
     frames, with a map of the error (grey: |Weft - truth| x4; red where it is over 40 of 255) */
  /* the same with STRIDE - 1 real frames held out between each two kept (3 to 6): FgVideo's batch of xSTRIDE at 1/STRIDE,
     2/STRIDE..., each against its real frame. With a game's 30 frames a second the kept pairs are 10 to 5 a second apart, so
     the motion is that many times a real pair's: a hard test of the generated frames' moments, not a likeness of x3 to x6 */
  if (mode == "replaymult" && argc >= 6) {
    const std::string raw = argv[2];
    const int w = std::atoi(argv[3]), h = std::atoi(argv[4]), stride = std::max(2, std::min(6, std::atoi(argv[5])));
    const int from = argc > 6 ? std::atoi(argv[6]) : 1, to = argc > 7 ? std::atoi(argv[7]) : 100000;
    auto path = [&](int i) {
      char name[600];
      std::snprintf(name, sizeof name, "%s/%03d.rgba", raw.c_str(), i);
      return std::string(name);
    };
    Bench bench;
    bench.start(w, h, false, (uint32_t)stride);
    std::vector<double> own((size_t)stride, 0.0), flat((size_t)stride, 0.0);
    int n = 0;
    for (int i = std::max(1, from); i + stride <= to && std::ifstream(path(i + stride)).good(); i += stride, n++) {
      const Frame a = load(path(i), w, h), b = load(path(i + stride), w, h);
      const std::vector<Frame> made = bench.batch(a, b, stride, 1, nullptr);
      for (int k = 1; k < stride; k++) {
        const Frame truth = load(path(i + k), w, h);
        own[(size_t)k] += psnr(made[(size_t)k - 1], truth), flat[(size_t)k] += psnr(blendAt(a, b, (float)k / (float)stride), truth);
      }
    }
    if (n == 0) die("not enough frames");
    double so = 0, sf = 0;
    for (int k = 1; k < stride; k++) {
      std::printf("t=%d/%d: Weft %.2f dB · plain blend %.2f dB\n", k, stride, own[(size_t)k] / n, flat[(size_t)k] / n);
      so += own[(size_t)k] / n, sf += flat[(size_t)k] / n;
    }
    std::printf("x%d over %d pairs: Weft %.2f dB · plain blend %.2f dB\n", stride, n, so / (stride - 1), sf / (stride - 1));
    return 0;
  }
  if (mode == "replay" && argc >= 6) {
    const std::string raw = argv[2], out = argv[5];
    const int w = std::atoi(argv[3]), h = std::atoi(argv[4]);
    const int from = argc > 6 ? std::atoi(argv[6]) : 2, to = argc > 7 ? std::atoi(argv[7]) : 100000;
    std::vector<int> wanted;
    if (const char *e = std::getenv("WEFT_SAVE"))
      for (const char *c = e; *c;) {
        wanted.push_back(std::atoi(c));
        while (*c && *c != ',') c++;
        if (*c) c++;
      }
    auto path = [&](int i) {
      char name[600];
      std::snprintf(name, sizeof name, "%s/%03d.rgba", raw.c_str(), i);
      return std::string(name);
    };
    auto exists = [&](int i) { return std::ifstream(path(i)).good(); };
    auto luma = [](const Frame &f) {
      double s = 0;
      for (size_t i = 0; i < f.size(); i += 4) s += 0.299 * f[i] + 0.587 * f[i + 1] + 0.114 * f[i + 2];
      return s / (double)(f.size() / 4);
    };
    auto apart = [](const Frame &a, const Frame &b) {
      double s = 0;
      for (size_t i = 0; i < a.size(); i += 4) s += std::abs((int)a[i + 1] - (int)b[i + 1]);
      return s / (double)(a.size() / 4);
    };
    Bench bench;
    bench.start(w, h);
    double ownP = 0, ownS = 0, plainP = 0, holdP = 0, ownE = 0, plainE = 0;
    int n = 0;
    const std::vector<uint8_t> whole((size_t)w * h, 1);
    const int near = std::max(2, (int)std::lround(2.0 * h / 1080.0));
    std::printf("frame lumaA lumaB apart hold blend weft ssim | agree change rest same | false-edges weft blend%s\n",
                std::getenv("WEFT_REGIONS") ? " | share of each window of pass 5c that agrees" : "");
    for (int i = std::max(2, from); i <= to && exists(i + 1); i += 2, n++) {
      const Frame a = load(path(i - 1), w, h), truth = load(path(i), w, h), b = load(path(i + 1), w, h);
      const Frame own = bench.middle(a, b, 1), plain = blend(a, b);
      const double p = psnr(own, truth), s = ssim(own, truth, w, h), pp = psnr(plain, truth), hp = std::max(psnr(a, truth), psnr(b, truth));
      const std::array<float, 4> sc = bench.scene();
      /* (3.2.16) edges that are in the generated frame and in none of the three real ones, per thousand pixels (street::spurious) */
      const double fe = street::spurious(own, truth, whole, w, h, near, &a, &b), fb = street::spurious(plain, truth, whole, w, h, near, &a, &b);
      ownE += fe, plainE += fb;
      std::printf("%03d %.1f %.1f %.2f %.2f %.2f %.2f %.4f | %.3f %.3f %.3f %.2f | %.3f %.3f", i, luma(a), luma(b), apart(a, b), hp, pp, p, s, sc[0], sc[1], sc[2], sc[3], fe, fb);
      if (std::getenv("WEFT_REGIONS")) {   /* pass 5c: the share of each window that agrees on its motion */
        const std::vector<float> r = bench.regions();
        std::printf(" |");
        for (size_t k = r.size() / 2; k < r.size(); k += 4) std::printf(" %.2f", r[k]);
      }
      std::printf("\n");
      ownP += p, ownS += s, plainP += pp, holdP += hp;
      if (std::find(wanted.begin(), wanted.end(), i) != wanted.end()) {
        const std::string tag = out + "/" + std::to_string(i);
        keep(tag + "-truth", truth, w, h), keep(tag + "-own", own, w, h), savePng(tag + "-blend.png", plain.data(), w, h);
        Frame map(own.size());
        for (size_t k = 0; k < own.size(); k += 4) {
          int e = 0;
          for (int c = 0; c < 3; c++) e = std::max(e, std::abs((int)own[k + c] - (int)truth[k + c]));
          const uint8_t g = (uint8_t)std::min(255, e * 4);
          map[k] = e > 40 ? 255 : g, map[k + 1] = e > 40 ? 0 : g, map[k + 2] = e > 40 ? 0 : g, map[k + 3] = 255;
        }
        savePng(tag + "-error.png", map.data(), w, h);
        bench.saveFlow(tag + "-flow.png");
      }
    }
    if (n == 0) die("not enough frames");
    std::printf("mean of %d: Weft PSNR %.2f dB · SSIM %.4f | plain blend %.2f dB | nearest real frame %.2f dB | false edges: Weft %.3f, plain blend %.3f\n", n,
                ownP / n, ownS / n, plainP / n, holdP / n, ownE / n, plainE / n);
    bench.times();
    return 0;
  }
  die("usage: weft_test synth W H OUTDIR | multi W H OUTDIR [SPAN] | ribs W H OUTDIR [PERIOD PAIRS] | motion W H OUTDIR [MULT] | edges W H OUTDIR [MULT] | "
      "motionviewer W H | clip RAWDIR FRAMES W H OUTDIR [SAVE_FROM SAVE_COUNT] | replay RAWDIR W H OUTDIR [FROM TO] | replaymult RAWDIR W H STRIDE [FROM TO] | "
      "compare W H A.rgba B.rgba | png W H FILE.rgba... | viewer W H [HZ FPS] | offload W H [HZ FPS] | pacing | latency | route | cadence | mailbox | adaptive (see the head of the file)");
}
