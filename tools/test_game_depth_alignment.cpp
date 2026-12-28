// CPU-only regression for the viewer's v6 reader. See docs/RUNTIME-PERFORMANCE.md.
#include "../src/profjuego.h"
#include "../src/game_depth_alignment.h"
#include "../src/game_depth_area.h"
#include "../capa/protocolo.h"
#include "../capa/present_map.h"
#ifdef HAVE_ORT
#include "../src/depth.h"
#endif

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <thread>

namespace {
using Clock = game_depth::GuideCapture::Clock;
void require(bool ok, const std::string &message) {
  if (!ok) throw std::runtime_error(message);
}

// Original per-pixel overlap oracle, including float rounding between passes.
void areaAverages() {
  auto reference = [](const float *src, size_t index, size_t extent, size_t side, size_t stride) {
    const double a = double(index) * extent / side, b = double(index + 1) * extent / side;
    const size_t end = std::min(size_t(std::ceil(b)), extent);
    double sum = 0.0, weight = 0.0;
    for (size_t k = size_t(a); k < end; ++k) {
      const double p = std::min(b, double(k) + 1) - std::max(a, double(k));
      sum += src[k * stride] * p;
      weight += p;
    }
    return weight > 0.0 ? float(sum / weight) : 0.0f;
  };
  std::vector<float> rows, map;
  struct Shape { size_t w, h, side; };
  for (const Shape shape : {Shape{2, 3, 9}, {13, 13, 13}, {65, 25, 33}, {144, 96, 48}, {641, 359, 392},
                            {2560, 1440, 518}, {3840, 2160, 518}}) {
    const auto [w, h, side] = shape;
    std::vector<float> depth(w * h), expectedRows(h * side), expected(side * side);
    uint32_t seed = 81;
    for (size_t i = 0; i < depth.size(); ++i) {
      seed = seed * 1664525u + 1013904223u;
      depth[i] = i % 17 == 0 ? -0.0f : i % 11 == 0 ? 1.0f : float(seed >> 8) / 16777215.0f;
    }
    for (size_t y = 0; y < h; ++y)
      for (size_t x = 0; x < side; ++x)
        expectedRows[y * side + x] = reference(depth.data() + y * w, x, w, side, 1);
    for (size_t y = 0; y < side; ++y)
      for (size_t x = 0; x < side; ++x)
        expected[y * side + x] = reference(expectedRows.data() + x, y, h, side, side);
    game_depth::averageAreas(depth.data(), w, h, side, rows, map);
    require(rows.size() == expectedRows.size() && !std::memcmp(rows.data(), expectedRows.data(), rows.size() * sizeof(float)),
            "area average horizontal samples");
    require(map.size() == expected.size() && !std::memcmp(map.data(), expected.data(), map.size() * sizeof(float)),
            "area average vertical samples");
  }
}

struct Pose {
  float x = 0, y = 0;
};
bool foreground(float x, float y, Pose pose) {
  x -= pose.x;
  y -= pose.y;
  return (x > .12f && x < .30f && y > .11f && y < .55f) || (x > .44f && x < .68f && y > .28f && y < .78f) ||
         (x > .72f && x < .88f && y > .41f && y < .90f) || (x > .13f && x < .38f && y > .68f && y < .87f);
}
std::vector<float> image(int w, int h, Pose pose) {
  std::vector<float> out(size_t(w) * h);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) out[size_t(y) * w + x] = foreground((x + .5f) / w, (y + .5f) / h, pose) ? .86f : .14f;
  return out;
}
Pose poseOf(uint64_t id) {
  const int phase = int(id % 3) - 1;
  return {phase * .055f, phase * .041f};
}

// `slots`: the depth ring's length (3; 3.5.6 lets the layer make it longer for Neural Forge's finished frames).
class Ring {
  const std::string name_ =
      "/spatialhub-test-depth-" + std::to_string(getpid()) + "-" + std::to_string(Clock::now().time_since_epoch().count());
  static constexpr size_t stride = ((ODVK_PROF_DATOS + 1068 * 604 * 4 + 8 + 4095) / 4096) * 4096;
  const uint32_t slots_;
  const size_t bytes;
  uint8_t *base_;

public:
  OdvkProfCabecera &header() { return *reinterpret_cast<OdvkProfCabecera *>(base_); }
  uint8_t *slot(uint64_t id) { return base_ + ODVK_PROF_CABECERA + (id % slots_) * stride; }
  uint64_t seq() { return header().ultimoSeq; }
  void marker(uint64_t id, bool start, uint64_t value) {
    *reinterpret_cast<uint64_t *>(slot(id) + (start ? 0 : stride - 8)) = value;
  }
  explicit Ring(uint32_t slots = ODVK_PROF_HUECOS) : slots_(slots), bytes(ODVK_PROF_CABECERA + slots * stride) {
    const int fd = shm_open(name_.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
    require(fd >= 0, "create private shared memory");
    require(ftruncate(fd, bytes) == 0, "size private shared memory");
    base_ = static_cast<uint8_t *>(mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
    close(fd);
    require(base_ != MAP_FAILED, "map private shared memory");
    require(setenv("ODYSSEYVK_PROFUNDIDAD_SHM", name_.c_str(), 1) == 0, "select private shared memory");
    auto &h = header();
    h.magia = ODVK_PROF_MAGIA;
    h.version = ODVK_PROF_VERSION;
    h.pid = getpid();
    h.ancho = h.alto = 192;
    h.formato = 130;
    h.bytesPunto = sizeof(float);
    h.huecos = slots_;
    h.tamHueco = stride;
  }
  ~Ring() {
    munmap(base_, bytes);
    shm_unlink(name_.c_str());
  }
  void publish(Pose pose, bool flat = false) {
    auto &h = header();
    const uint64_t id = seq() + 1;
    const auto frame = image(h.ancho, h.alto, pose);
    marker(id, true, id);
    uint8_t *data = slot(id) + ODVK_PROF_DATOS;
    for (size_t i = 0; i < frame.size(); ++i) {
      const float v = flat ? 0 : frame[i];
      if (h.bytesPunto == 2)
        reinterpret_cast<uint16_t *>(data)[i] = uint16_t(v * 65535);
      else if (h.formato == 129)
        reinterpret_cast<uint32_t *>(data)[i] = uint32_t(v * 16777215);
      else
        reinterpret_cast<float *>(data)[i] = v;
    }
    marker(id, false, id);
    std::atomic_thread_fence(std::memory_order_release);
    h.ultimoSeq = id;
  }
  void advance() { publish(poseOf(seq() + 1)); }
};

struct Fixture {
  Ring ring; // constructed first; the reader can only see our fixture
  ProfundidadJuego reader;
  int side = 192, source = 2;
  game_depth::CaptureSize size{768, 768};
  uint64_t profile = 1;
  std::vector<float> map;
  explicit Fixture(uint32_t slots = ODVK_PROF_HUECOS) : ring(slots) { setSource(2); }
  void setSource(int value) {
    source = value;
    ponerFuenteJuego(source);
    ring.header().origen = source == 2 ? 1 : 0;
  }
  game_depth::GuideCapture capture() { return {size, source, profile, Clock::now()}; }
  bool read(const std::vector<float> &guide, game_depth::GuideCapture copy, bool changed = true) {
    return reader.leer(map, side, nullptr, &guide, copy, changed);
  }
  void check(const std::vector<float> &guide, int back, bool aligned, const std::string &why) {
    require(read(guide, capture()), why + ": no map");
    require(reader.framesBack() == back && reader.aligned() == aligned,
            why + ": selected back=" + std::to_string(reader.framesBack()) +
                ", aligned=" + std::to_string(reader.aligned()));
    if (!aligned) require(!reader.localized(), why + ": retained sharpness");
  }
  auto guide(int back) { return image(side, side, poseOf(ring.seq() - back)); }
  void warm() {
    for (int i = 0; i < 3; ++i) {
      ring.advance();
      check(guide(1), 0, false, "new ring quarantine");
    }
    ring.advance();
  }
};

void exerciseSource(Fixture &f, int source) {
  f.reader.resetAlignment();
  f.setSource(source);
  f.warm();
  for (int back : {0, 1, 2}) {
    // Obtain an independent full decode while the target slot is latest.
    f.ring.advance();
    const auto color = f.guide(0);
    ProfundidadJuego newest;
    std::vector<float> reference;
    require(newest.leer(reference, f.side), "reference decode");
    for (int i = 0; i < back; ++i) f.ring.advance();
    f.check(color, back, true, source == 1 ? "DLSS lag" : "native lag");
    require(f.map == reference && f.reader.localized(), "selected pixels and localized edges");
    constexpr int smaller = 140;
    require(f.reader.leer(f.map, smaller, nullptr, &color, f.capture(), true, f.side), "reduced depth with a full guide");
    require(f.map.size() == smaller * smaller && f.reader.aligned() && f.reader.framesBack() == back,
            "smaller output preserves the color guide and selected frame");
  }
}

void boundaries(Fixture &f) {
  // CPU origin can lead GPU publication. New dimensions are deliberately absent.
  const int nextSource = f.source == 1 ? 2 : 1;
  ponerFuenteJuego(nextSource);
  require(!f.read(f.guide(2), f.capture()), "wrong header source accepted");
  f.setSource(nextSource);
  for (int i = 0; i < 3; ++i) {
    f.check(f.guide(2), 0, false, "CPU origin ahead of GPU");
    f.ring.advance();
  }
  f.check(f.guide(2), 2, true, "full post-switch ring");
  auto quarantine = [&](const char *reason) {
    for (int i = 0; i < 3; ++i) {
      f.check(f.guide(1), 0, false, reason);
      f.ring.advance();
    }
    f.check(f.guide(1), 1, true, reason);
  };
  f.ring.header().ancho = 216;
  f.ring.header().alto = 160;
  f.ring.advance();
  quarantine("Z geometry changed");
  f.side = 160;
  quarantine("guide grid changed");
  ++f.size.width;
  quarantine("capture geometry changed");
  ++f.profile;
  quarantine("profile changed");
  f.ring.header().formato = 129;
  f.ring.advance();
  quarantine("packed D24");
  f.ring.header().formato = 124;
  f.ring.header().bytesPunto = 2;
  f.ring.advance();
  quarantine("D16");
  f.ring.header().ultimoSeq = 0;
  require(!f.read(f.guide(0), f.capture()), "empty producer");
  f.ring.advance();
  quarantine("producer restarted");
  std::this_thread::sleep_for(std::chrono::milliseconds(510));
  require(!f.read(f.guide(1), f.capture()) && !f.reader.aligned(), "stale depth");
  f.ring.advance();
  quarantine("producer resumed");
}

void safety(Fixture &f) {
  const auto guide = f.guide(1);
  const auto copy = f.capture();
  require(f.read(guide, copy) && f.reader.aligned(), "first fresh copy");
  require(f.read(guide, copy) && !f.reader.aligned() && !f.reader.framesBack(), "repeated guide");
  require(f.read(guide, f.capture(), false) && !f.reader.aligned(), "same RGB in another capture");
  auto stale = f.capture();
  stale.received -= std::chrono::seconds(1);
  require(f.read(guide, stale) && !f.reader.aligned() && !f.reader.framesBack(), "expired guide");
  for (bool start : {false, true}) {
    const auto lost = f.ring.seq() - 1;
    f.ring.marker(lost, start, start ? lost + 3 : 0);
    f.check(guide, 0, false, "overwritten historical slot");
    f.ring.marker(lost, start, lost);
  }
  const auto seq = f.ring.seq();
  f.ring.marker(seq, false, 0);
  require(!f.read(guide, f.capture()) && !f.reader.aligned(), "incomplete newest");
  f.ring.marker(seq, false, seq);
  f.warm();
  f.check(image(f.side, f.side, {.25f, -.20f}), 0, false, "unrelated RGB edges");
  f.check(std::vector<float>(size_t(f.side) * f.side, .5f), 0, false, "flat guide");
  for (int i = 0; i < 3; ++i) f.ring.publish({});
  f.check(image(f.side, f.side, {}), 0, false, "identical depths");
  f.ring.publish({}, true);
  f.check(image(f.side, f.side, {}), 0, false, "empty scene");
  require(f.reader.flat(), "flat map");
  f.warm();
  // Corrupt more than 0.1% in the corner beyond the scan lines. The full copy
  // must still reject an attractive old float slot and retry the newest.
  float *z = reinterpret_cast<float *>(f.ring.slot(f.ring.seq() - 1) + ODVK_PROF_DATOS);
  for (int y = 0; y < 7; ++y)
    std::fill(z + y * f.ring.header().ancho, z + y * f.ring.header().ancho + 7, std::numeric_limits<float>::quiet_NaN());
  f.check(f.guide(1), 0, false, "invalid full historical copy");
  f.reader.setEngineScale(true, .96f, false);
  f.check(f.guide(2), 0, false, "OEM forced-source isolation");
  f.reader.setEngineScale(false, .96f, false);
  f.warm();
  auto invalid = f.capture();
  invalid.size = {};
  require(f.read(f.guide(1), invalid) && !f.reader.trackingAlignment(), "ineligible viewer job");
}

void precision() {
  constexpr int side = 518, w = 1068, h = 604;
  const game_depth::CaptureSize screen{3840, 2160};
  const auto z = image(w, h, {});
  const auto target = image(side, side, {});
  for (int axis = 0; axis < 2; ++axis) {
    std::printf("4K fixture %s, delay in slots for known middle:", axis ? "Y" : "X");
    for (int px : {4, 8, 16, 32, 48}) {
      const Pose offset = axis ? Pose{0, float(px) / screen.height} : Pose{float(px) / screen.width, 0};
      const game_depth::EdgeGuide edges(target.data(), side, w, h, screen);
      std::array<game_depth::EdgeScore, 3> scores;
      for (int lag = 0; lag < 3; ++lag) {
        const auto candidate = image(w, h, {offset.x * (lag - 1), offset.y * (lag - 1)});
        scores[lag] = edges.score([&](size_t i) { return candidate[i]; });
      }
      const int selected = game_depth::choose(scores, -1);
      std::printf(" %dpx=%d", px, selected);
      require(selected == 1 || selected == -1, "fine motion must abstain or select the true slot");
      if (px >= 48) require(selected == 1, "distributed moving contours");
    }
    std::putchar('\n');
  }
  for (Pose offset : {Pose{}, Pose{8.f / 3840, 0}, Pose{-8.f / 3840, 0}, Pose{0, 8.f / 2160}, Pose{0, -8.f / 2160}}) {
    const auto guide = image(side, side, offset);
    const game_depth::EdgeGuide edges(guide.data(), side, w, h, screen);
    require(edges.localized(z.data()) == (offset.x == 0 && offset.y == 0), "4K localization with known residual");
  }
  auto bent = target;
  for (int y = side / 3; y < 2 * side / 3; ++y)
    for (int x = side * 2 / 5; x < side * 7 / 10; ++x)
      bent[size_t(y) * side + x] = foreground((x + .5f) / side, (y + .5f) / side, {8.f / 3840, 0}) ? .86f : .14f;
  const game_depth::EdgeGuide partial(bent.data(), side, w, h, screen);
  require(!partial.localized(z.data()), "one displaced section among aligned contours");
  // A small foreground object fits between the shortlist's scan lines. Keep
  // every large background contour fixed and displace only this object in RGB.
  auto withActor = [](int w, int h, float shift) {
    auto pixels = image(w, h, {});
    for (int y = 0; y < h; ++y) {
      const float v = (y + .5f) / h - .5f;
      if (std::fabs(v) > 68.f / 2160) continue;
      const float cx = .333f + v * .085f + shift;
      for (int x = 0; x < w; ++x)
        if (std::fabs((x + .5f) / w - cx) < 79.f / 3840) pixels[size_t(y) * w + x] = .94f;
    }
    return pixels;
  };
  const auto actorZ = withActor(w, h, 0);
  for (int dx : {0, -8, 8}) {
    const auto actorColor = withActor(side, side, dx / 3840.f);
    const game_depth::EdgeGuide edges(actorColor.data(), side, w, h, screen);
    require(edges.localized(actorZ.data()) == (dx == 0), "compact locally displaced foreground");
  }

  // A strong moving graphic has no Z; the actual geometry is visible behind
  // it with a small luminance step. Competing support should cause abstention.
  std::array<std::vector<float>, 3> alternatives;
  for (int i = 0; i < 3; ++i) alternatives[i] = image(side, side, {float(i - 1) * .075f, float(i - 1) * .05f});
  std::vector<float> overlay(target.size());
  for (size_t i = 0; i < overlay.size(); ++i)
    overlay[i] = alternatives[0][i] > .5f ? .90f : alternatives[1][i] > .5f ? .19f : .135f;
  const game_depth::EdgeGuide decoy(overlay.data(), side, side, side, screen);
  std::array<game_depth::EdgeScore, 3> distractors;
  for (int k = 0; k < 3; ++k) distractors[k] = decoy.score([&](size_t i) { return alternatives[k][i]; });
  require(game_depth::choose(distractors, -1) != 0 && game_depth::choose(distractors, 0) != 0,
          "color-only overlay must not confirm the distractor");
  for (const Pose pose : {Pose{}, Pose{.05f, 0.f}}) {
    const auto original = image(192, 192, pose);
    auto still = original, moving = original;
    game_depth::softenMotion(still, 192, 0);
    game_depth::softenMotion(moving, 192, 1);
    require(still == original, "preserve stationary edges");
    const int row = 48 * 192;
    int edge = row + 1;
    while (edge < row + 192 && original[edge] == original[edge - 1]) ++edge;
    require(edge < row + 192 && moving[edge] - moving[edge - 1] < .5f * (original[edge] - original[edge - 1]),
            "soften the moving silhouette at its current position");
  }
  const std::array<game_depth::EdgeScore, 3> scores{{{.60f, true}, {.72f, true}, {.10f, true}}};
  require(game_depth::choose(scores, -1) == -1 && game_depth::choose(scores, 1) == 1, "bounded hysteresis");
  const auto now = Clock::now();
  game_depth::GuideCapture view{screen, 2, 7}, guide = view;
  guide.record(screen, now, true);
  require(guide.currentFor(view) && guide.received == now, "captured source identity");
  auto changed = view;
  ++changed.profile;
  require(!guide.currentFor(changed), "old profile at upload");
  changed = view;
  changed.source = 1;
  require(!guide.currentFor(changed), "source changed during worker job");
  guide.record({1920, 1080}, now, true);
  require(!guide.currentFor(view), "resize before recording");
  guide = view;
  guide.record(screen, now, false);
  require(!guide.currentFor(view), "partial source readback");
  guide = view;
  guide.record(screen, now - std::chrono::seconds(1), true);
  require(!guide.currentFor(view), "old texture in a new readback");
}

#ifdef HAVE_ORT
// Exercise the actual converter, including its fifteen-map cooldown.
void videoContinuity() {
  setenv("ODYSSEYVK_MAPA", "224", 1);
  setenv("ODYSSEYVK_SIN_RED", "imagen", 1);
  DepthNet net;
  std::string error;
  require(net.init("/nonexistent/test.onnx", &error), "image estimator");
  net.setVideoPlayback(true);
  net.setPasoFijo(1.0 / 30.0);
  net.setUsarJuego(false);
  const int side = net.size();
  std::vector<uint8_t> frame(size_t(side) * side * 4), map;
  auto show = [&](int value) {
    std::fill(frame.begin(), frame.end(), value);
    require(net.estimate(frame.data(), side, side, map, &error), "video estimate: " + error);
    require(std::isfinite(net.autoPlane()) && net.autoPlane() >= 0 && net.autoPlane() <= 1, "bounded screen plane");
  };
  show(210);
  show(30);
  require(net.lastCut(), "a strong visual cut uses new geometry immediately");
  show(30);
  show(30);
  show(210);
  require(net.videoReturn() && !net.lastCut(), "recover a flash inside the cooldown");
  show(210);
  require(!net.videoReturn(), "return event lasts one map");
  net.olvidar();
  show(210);
  show(30);
  for (int i = 0; i < 9; ++i) show(30);
  show(210);
  require(!net.videoReturn(), "do not reuse a stale reference");
  net.olvidar();
  show(210);
  show(30);
  net.reset();
  show(210);
  require(!net.videoReturn(), "a reset drops the prior shot");
  net.setVideoPlayback(false);
  net.olvidar();
  show(210);
  show(30);
  show(210);
  require(!net.videoReturn(), "off-video control");
  std::puts("PASS video: flash, cut, expiry, reset and non-video control");
}

// Match the 007 title screen: one native publication, many reads, then a stale slot.
void menuContinuity(Fixture &f, bool downloaded) {
  setenv("ODYSSEYVK_SIN_RED", "imagen", 1);
  setenv("ODYSSEYVK_MAPA", "224", 1);
  DepthNet net;
  std::string error;
  require(net.init("/nonexistent/test.onnx", &error), "performance estimator");
  net.setPermitirJuego(true);
  net.setUsarJuego(true);
  net.setPasoFijo(1.0 / 30.0);
  const int side = net.size();
  std::vector<uint8_t> map, frame(size_t(side) * side * 4, 128);
  auto read = [&] {
    require(net.estimate(frame.data(), side, side, map, &error, f.capture()), "menu estimate: " + error);
  };
  auto blank = [&] { f.ring.publish(poseOf(1), true); read(); };
  read();
  require(net.menuActive() == downloaded && net.gameMissing(), "menu model selection");
  require(!net.usandoJuego() && *std::max_element(map.begin(), map.end()) > *std::min_element(map.begin(), map.end()),
          "initial inferred relief");
  int switches = 0;
  for (int i = 0; i < 2; ++i) {
    blank();
    for (int j = 0; j < 8; ++j) {
      read();
      switches += net.usandoJuego() || net.menuActive() != downloaded;
    }
    require(f.ring.header().lectorTopeFps == 4, "preserve the layer's low-rate probes");
    usleep(530000);
    read();
    require(!net.usandoJuego(), "stale map released");
  }
  std::printf("Empty native reads selected: %d/16, source/shot changes: %ld\n", switches, net.cutCount());
  require(!switches && !net.cutCount(), "an isolated empty slot must not replace inferred relief");
  for (int j = 0; j < 4; ++j) {
    blank();
    require(!net.usandoJuego() && net.menuActive() == downloaded, "persistent menu keeps inferred depth");
  }
  std::fill(frame.begin(), frame.end(), 230);
  read();
  require(net.missingCuts() == 1, "a visual cut with no valid depth schedules a retry");
  f.ring.advance();
  std::fill(frame.begin(), frame.end(), 30);
  read();
  require(net.usandoJuego() && !net.gameFlat() && !net.menuActive(), "real native geometry returns immediately");
  require(net.missingCuts() == 1, "a valid scene never schedules source changes");
  blank();
  require(!net.usandoJuego() && net.menuActive() == downloaded, "back to inferred menu after gameplay");
  net.setUsarJuego(false);
  read();
  net.setUsarJuego(true);
  f.ring.advance();
  read();
  require(net.usandoJuego() && !net.gameFlat(), "direct entry into a valid native scene");
  net.setUsarJuego(false);
  read();
  net.setUsarJuego(true);
  f.setSource(1);
  blank();
  require(!net.usandoJuego() && net.menuActive() == downloaded, "blank DLSS menu");
  f.ring.advance();
  read();
  require(net.usandoJuego() && !net.menuActive() && fuenteJuego() == 1, "DLSS scene takes over");
  net.setUsarJuego(false);
  read();
  f.setSource(2);
  net.setUsarJuego(true);
  net.setOem(true, .96f);
  ponerFuenteJuego(0);
  blank();
  require(!net.usandoJuego() && !net.oemMap() && net.menuActive() == downloaded, "blank OEM menu");
  f.ring.advance();
  read();
  require(net.usandoJuego() && net.oemMap() && !net.menuActive(), "valid OEM scene takes over");
  read();
  require(f.ring.header().lectorFuente == 2, "OEM keeps working native geometry");
  blank();
  read();
  require(f.ring.header().lectorFuente == 0, "OEM can search after losing its source");
  f.ring.header().origen = 0;
  f.ring.advance();
  read();
  read();
  require(net.usandoJuego() && net.oemMap() && f.ring.header().lectorFuente == 1, "OEM keeps working DLSS geometry");
  std::printf("Fallback test: %s\n", downloaded ? "downloaded model" : "image depth");
}

void worker(Fixture &f, const char *model) {
  require(setenv("ODYSSEYVK_GPU", "-1", 1) == 0 && setenv("ODYSSEYVK_PROVEEDOR", "cpu", 1) == 0 &&
              setenv("ODYSSEYVK_MAPA", "224", 1) == 0,
          "CPU worker setup");
  DepthNet net;
  std::string error;
  const bool opened = net.init(model, &error);
  require(opened, "CPU test model: " + error);
  net.setPermitirJuego(true);
  net.setUsarJuego(true);
  f.side = net.size();
  f.ring.header().ancho = f.ring.header().alto = f.side;
  auto estimate = [&](const std::vector<float> &guide, game_depth::GuideCapture capture) {
    std::vector<uint8_t> rgba(guide.size() * 4), map;
    for (size_t i = 0; i < guide.size(); ++i) {
      std::fill_n(rgba.data() + 4 * i, 3, uint8_t(255 * guide[i]));
      rgba[4 * i + 3] = 255;
    }
    const bool ok = net.estimate(rgba.data(), f.side, f.side, map, &error, capture);
    require(ok && map.size() == guide.size(), "production worker: " + error);
  };
  auto warm = [&] {
    for (int i = 0; i < 5; ++i) {
      f.ring.advance();
      estimate(f.guide(1), f.capture());
      require(net.usandoJuego() && net.associatedGameFrame() == (i >= 3) && net.localizedGameFrame() == (i >= 3),
              "worker quarantine / confidence at publication " + std::to_string(i));
    }
  };
  for (int source : {2, 1}) {
    f.setSource(source);
    warm();
  }
  estimate(f.guide(1), f.capture());
  require(!net.associatedGameFrame() && !net.localizedGameFrame(), "duplicate RGB in the worker");
  f.ring.advance();
  estimate(f.guide(1), f.capture());
  require(net.localizedGameFrame(), "worker recovered after duplicate");
  net.invalidateGameAlignment(); // the collector's failed-upload path
  require(!net.associatedGameFrame() && !net.localizedGameFrame(), "discarded upload");
  warm();
  net.reset();
  require(!net.associatedGameFrame(), "worker reset");
  warm();
  estimate(std::vector<float>(size_t(f.side) * f.side, 1.0f), f.capture());
  require(!net.associatedGameFrame(), "scene cut");
  warm();
  net.setOem(true, .96f);
  f.ring.advance();
  estimate(f.guide(1), f.capture());
  require(net.usandoJuego() && !net.associatedGameFrame(), "OEM isolation");
  net.setOem(false, .96f);
  net.setUsarJuego(false);
  estimate(f.guide(1), f.capture());
  require(!net.usandoJuego() && !net.localizedGameFrame(), "neural route");
  require(setenv("ODYSSEYVK_SIN_RED", "imagen", 1) == 0, "performance setup");
  DepthNet performance;
  require(performance.init(model, &error), "performance initialization");
  performance.setPermitirJuego(true);
  performance.setUsarJuego(true);
  std::vector<uint8_t> rgb(size_t(f.side) * f.side * 4, 128), map;
  for (int i = 0; i < 5; ++i) {
    f.ring.advance();
    require(performance.estimate(rgb.data(), f.side, f.side, map, &error, f.capture()) && performance.usandoJuego() &&
                !performance.associatedGameFrame(),
            "performance route");
  }
}
#endif

void legacy(Fixture &f, const std::string &mode) {
  int forced = -1;
  if (const char *pair = std::getenv("ODYSSEYVK_DEPTH_PAIR")) forced = std::atoi(pair);
  for (int i = 0; i < 5; ++i) f.ring.advance();
  if (mode == "manual") require(forced >= 0 && forced <= 2, "set ODYSSEYVK_DEPTH_PAIR to 0, 1 or 2");
  if (mode == "before") require(gameDepthMode() == GameDepth::kBefore, "set ODYSSEYVK_GAME_DEPTH=before");
  if (mode == "new") require(gameDepthMode() == GameDepth::kNew, "set ODYSSEYVK_GAME_DEPTH=new");
  if (forced >= 0 || mode == "before") {
    f.check(f.guide(2), std::max(0, forced), false, "manual/legacy selection");
    if (forced > 0) {
      f.ring.marker(f.ring.seq() - forced, false, 0);
      f.check(f.guide(2), 0, false, "manual fallback");
    }
  } else {
    for (int i = 0; i < 6; ++i) {
      f.ring.advance();
      require(f.read(f.guide(1), f.capture()) && !f.reader.trackingAlignment(), "legacy three-vote path");
    }
    require(f.reader.framesBack() == 1, "legacy frame vote");
  }
}
} // namespace

// The lead a sure pairing measured, in numbers: no ring, no clock.
void holdMath() {
  game_depth::LeadHold hold;
  require(hold.framesBack(.020, .012, 1.0, 2) == -1, "nothing measured, nothing held");
  hold.measure(2, .020, .005, 10.0);
  require(std::fabs(hold.lead - .035) < 1e-9, "two depths back, seen 5 ms after its image arrived");
  require(hold.framesBack(.020, .012, 10.5, 2) == 1, "23 ms of lead at 20 ms a depth");
  require(hold.framesBack(0.0, .012, 10.5, 2) == -1, "unknown interval");
  require(hold.framesBack(.020, .012, 12.1, 2) == -1 && !hold.valid(12.1), "a measurement expires");
  hold.measure(2, .020, .005, 20.0);   // an expired lead is replaced, not averaged
  require(std::fabs(hold.lead - .035) < 1e-9 && hold.framesBack(.020, .012, 20.0, 2) == 1, "fresh measurement");
  require(hold.framesBack(.020, .004, 20.1, 2) == 1, "1.55 depths: within reach of the held answer");
  require(hold.framesBack(.020, .001, 20.1, 2) == 2, "1.70 depths: the answer moves");
  hold.measure(2, .020, 0.0, 20.2);   // averaged with the one before: (35 + 40) / 2
  require(std::fabs(hold.lead - .0375) < 1e-9, "two close measurements are averaged");
  game_depth::LeadHold far;
  far.measure(2, .100, 0.0, 1.0);
  require(far.framesBack(.010, .012, 1.0, 2) == 2, "a lead longer than the ring: its last slot");
  game_depth::LeadHold newest;
  newest.measure(0, .020, .010, 1.0);
  require(newest.framesBack(.020, .012, 1.0, 2) == 0, "the image already shows the newest depth");
  newest.measure(-1, .020, .010, 1.0);
  newest.measure(1, 0.0, .010, 1.0);
  require(newest.lead < 0.0, "an abstention or an unknown interval measures nothing");
}

// Depths 12 ms apart and sure pairings two back; then an image without edges, where the matcher abstains.
void hold(bool enabled) {
  Fixture f;
  f.warm();
  for (int i = 0; i < 5; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(12));
    f.ring.advance();
    f.check(f.guide(2), 2, true, "sure pairing two depths back");
    require(!f.reader.heldLag(), "a sure pairing is not a held one");
  }
  const std::vector<float> plain(size_t(f.side) * f.side, .5f);
  std::this_thread::sleep_for(std::chrono::milliseconds(12));
  f.ring.advance();
  require(f.read(plain, f.capture()) && !f.reader.aligned() && !f.reader.localized(), "no edges, no sure pairing");
  if (enabled) {
    require(f.reader.heldLag() && f.reader.framesBack() >= 1 && f.reader.framesBack() <= 2,
            "the measured lead is held: back=" + std::to_string(f.reader.framesBack()));
    std::this_thread::sleep_for(std::chrono::milliseconds(12));
    f.ring.advance();
    require(f.read(plain, f.capture(), false) && !f.reader.heldLag() && !f.reader.framesBack(), "a still image holds nothing");
    const auto copy = f.capture();
    require(f.read(plain, copy) && f.reader.heldLag(), "a new moving image holds the lead again");
    require(f.read(plain, copy) && !f.reader.heldLag() && !f.reader.framesBack(), "a repeated guide holds nothing");
  } else {
    require(!f.reader.heldLag() && f.reader.framesBack() == 0, "ODYSSEYVK_DEPTH_HOLD=0 keeps the newest depth");
  }
  f.reader.resetAlignment();
  std::this_thread::sleep_for(std::chrono::milliseconds(12));
  f.ring.advance();
  require(f.read(plain, f.capture()) && !f.reader.heldLag() && !f.reader.framesBack(), "a reset forgets the lead");
}

// (3.5.6) Neural Forge's finished frame names its present: the layer's present map gives that present's depth copy, which is
// read from the longer ring whatever the image's edges say; a present the map cannot say falls back to the edges.
void presentPairing() {
  Fixture f(8);
  f.warm();
  for (int i = 0; i < 6; ++i) f.ring.advance();
  const uint64_t seq = f.ring.seq();
  char name[64];
  shPresentMapName(getpid(), name, sizeof name);
  shm_unlink(name);
  const int fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
  require(fd >= 0 && ftruncate(fd, SH_PRESENT_MAP_BYTES) == 0, "present map region");
  auto *head = static_cast<ShPresentMapHead *>(mmap(nullptr, SH_PRESENT_MAP_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
  close(fd);
  require(head != MAP_FAILED, "map the present map");
  head->version = SH_PRESENT_MAP_VERSION, head->pid = getpid(), head->entries = SH_PRESENT_MAP_ENTRIES;
  head->magic = SH_PRESENT_MAP_MAGIC;
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  const uint64_t now = uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
  auto entry = [&](uint64_t present, uint64_t depth) {
    ShPresentEntry e{};
    e.present = present, e.depthSeq = depth, e.presentNs = now, e.epoch = 1, e.width = 1920, e.height = 1080;
    shPresentWrite(head, &e);
  };
  entry(41, seq - 5);
  entry(42, seq - 4);
  auto tagged = [&](uint64_t present) {
    auto c = f.capture();
    c.sourcePresent = present, c.sourceW = 1920, c.sourceH = 1080;
    return c;
  };
  const uint64_t paired0 = g_forgeDepthPaired.load();
  // origin 1 (the most used buffer, a frame late): present 41's depth is the copy recorded by present 42
  require(f.read(f.guide(1), tagged(41)) && f.reader.framesBack() == 4, "origin 1: present 41 reads copy seq-4, back=" +
                                                                             std::to_string(f.reader.framesBack()));
  require(g_forgeDepthPaired.load() == paired0 + 1, "counted as paired");
  // origin 0 (DLSS's depth): its own present's copy
  f.setSource(1);
  require(f.read(f.guide(1), tagged(41)) && f.reader.framesBack() == 5, "origin 0: present 41 reads copy seq-5");
  require(f.read(f.guide(1), tagged(42)) && f.reader.framesBack() == 4, "origin 0: present 42 reads copy seq-4");
  // a copy the ring no longer holds: the edges decide
  entry(43, seq - 8);
  require(f.read(f.guide(0), tagged(43)) && f.reader.framesBack() != 8, "out of the ring: not read by the map");
  // Neural Forge counting ahead of us: the map is not used for that lineage any more
  require(f.read(f.guide(0), tagged(90)) && f.reader.framesBack() <= 2, "counts disagree: paired by image");
  require(f.read(f.guide(1), tagged(91)) && f.reader.framesBack() <= 2, "and it stays off for the lineage");
  // a new lineage (the count restarts) is looked up again
  entry(1, seq - 3);
  require(f.read(f.guide(1), tagged(1)) && f.reader.framesBack() == 3, "a new lineage uses the map again");
  // our count AHEAD of Neural Forge's (presents of ours it never saw): its number is missing although a fresh frame's entry would
  // still be in the map. The map's entries span the last 660 ms, numbered 1000..1011, with Neural Forge's 6 and 8 among them
  clock_gettime(CLOCK_MONOTONIC, &ts);
  const uint64_t later = uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
  for (uint64_t k = 0; k < 12; ++k) {
    ShPresentEntry e{};
    e.present = 1000 + k, e.depthSeq = seq - 2, e.presentNs = later - (11 - k) * 60000000ull, e.epoch = 1, e.width = 1920, e.height = 1080;
    shPresentWrite(head, &e);
  }
  for (uint64_t p : {6, 8}) {
    ShPresentEntry e{};
    e.present = p, e.depthSeq = seq - 3, e.presentNs = later, e.epoch = 1, e.width = 1920, e.height = 1080;
    shPresentWrite(head, &e);
  }
  auto arrived = [&](uint64_t present, uint64_t ns) {
    auto c = tagged(present);
    c.sourceArrivedNs = ns;
    return c;
  };
  // a frame that waited two seconds (a paused source) says nothing: the map stays on
  require(f.read(f.guide(0), arrived(5, later - 2000000000ull)) && f.reader.framesBack() <= 2, "a frame that waited: paired by image");
  require(f.read(f.guide(1), arrived(6, later)) && f.reader.framesBack() == 3, "and the map is still used");
  // a fresh frame whose number is missing: ours runs ahead, the map is off for the lineage
  require(f.read(f.guide(0), arrived(7, later)) && f.reader.framesBack() <= 2, "ours ahead: paired by image");
  require(f.read(f.guide(0), arrived(8, later)) && f.reader.framesBack() <= 2, "and it stays off for the lineage");
  munmap(head, SH_PRESENT_MAP_BYTES);
  shm_unlink(name);
}

// SHADERHUB_TRACE_DEPTH_PAIR=1: five seconds of maps, two sure pairings in three, so that the line comes out once.
void trace() {
  Fixture f;
  f.warm();
  const std::vector<float> plain(size_t(f.side) * f.side, .5f);
  const auto start = Clock::now();
  for (int i = 0; Clock::now() - start < std::chrono::milliseconds(5300); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(12));
    f.ring.advance();
    require(f.read(i % 3 ? f.guide(2) : plain, f.capture()), "a map for every depth");
  }
}

int main(int argc, char **argv) {
  try {
    Fixture f;
    if (argc == 1) {
      areaAverages();
      exerciseSource(f, 2);
      exerciseSource(f, 1);
      safety(f);
      boundaries(f);
      precision();
      holdMath();
      hold(true);
      {
        // (3.5.6) an 8-slot ring (SPATIALHUB_DEPTH_SLOTS=8) still pairs on its newest three. Last: a fixture selects its ring
        // for the whole process
        Fixture eight(8);
        exerciseSource(eight, 2);
        exerciseSource(eight, 1);
      }
      presentPairing();
    } else if (argc == 2 && std::string(argv[1]) == "nohold") {
      const char *off = std::getenv("ODYSSEYVK_DEPTH_HOLD");
      require(off && off[0] == '0', "set ODYSSEYVK_DEPTH_HOLD=0");
      hold(false);
    } else if (argc == 2 && std::string(argv[1]) == "trace") {
      trace();
    }
#ifdef HAVE_ORT
    else if (argc == 2 && std::string(argv[1]) == "video")
      videoContinuity();
    else if (argc == 2 && (std::string(argv[1]) == "menus" || std::string(argv[1]) == "downloaded"))
      menuContinuity(f, std::string(argv[1]) == "downloaded");
    else if (argc == 3 && std::string(argv[1]) == "worker")
      worker(f, argv[2]);
#endif
    else if (argc == 2 &&
             (std::string(argv[1]) == "manual" || std::string(argv[1]) == "before" || std::string(argv[1]) == "new"))
      legacy(f, argv[1]);
    else
      throw std::runtime_error("unknown fixture mode");
    std::puts("PASS game depth alignment");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
