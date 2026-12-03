// CPU-only regression for the viewer's v6 reader. See docs/RUNTIME-PERFORMANCE.md.
#include "../src/profjuego.h"
#include "../src/game_depth_alignment.h"
#include "../capa/protocolo.h"
#ifdef HAVE_ORT
#include "../src/depth.h"
#endif

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <thread>

namespace {
using Clock = game_depth::GuideCapture::Clock;
void require(bool ok, const std::string &message) {
  if (!ok) throw std::runtime_error(message);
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

class Ring {
  const std::string name_ =
      "/spatialhub-test-depth-" + std::to_string(getpid()) + "-" + std::to_string(Clock::now().time_since_epoch().count());
  static constexpr size_t stride = ((ODVK_PROF_DATOS + 1068 * 604 * 4 + 8 + 4095) / 4096) * 4096;
  static constexpr size_t bytes = ODVK_PROF_CABECERA + ODVK_PROF_HUECOS * stride;
  uint8_t *base_;

public:
  OdvkProfCabecera &header() { return *reinterpret_cast<OdvkProfCabecera *>(base_); }
  uint8_t *slot(uint64_t id) { return base_ + ODVK_PROF_CABECERA + (id % ODVK_PROF_HUECOS) * stride; }
  uint64_t seq() { return header().ultimoSeq; }
  void marker(uint64_t id, bool start, uint64_t value) {
    *reinterpret_cast<uint64_t *>(slot(id) + (start ? 0 : stride - 8)) = value;
  }
  Ring() {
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
    h.huecos = ODVK_PROF_HUECOS;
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
  Fixture() { setSource(2); }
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
  const auto other = game_depth::motionSoftness(1, false);
  const auto locked = game_depth::motionSoftness(1, true);
  require(other.map == 1 && other.shader == 1 && locked.map == .25f && locked.shader == .0625f, "fast-motion policy");
  for (float raw : {0.f, .12f, .54f}) {
    const auto fallback = game_depth::motionSoftness(raw, false), match = game_depth::motionSoftness(raw, true);
    require(fallback.map == raw && fallback.shader == raw && match.map == std::min(raw, .25f) &&
                match.shader == match.map * match.map,
            "motion knob and envelope");
  }
  auto soft = image(192, 192, {}), sharp = soft;
  game_depth::softenMotion(soft, 192, other.map);
  game_depth::softenMotion(sharp, 192, locked.map);
  const int edge = 48 * 192 + 23;
  require(sharp[edge] - sharp[edge - 1] > 2 * (soft[edge] - soft[edge - 1]), "filtered silhouette slope");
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

int main(int argc, char **argv) {
  try {
    Fixture f;
    if (argc == 1) {
      exerciseSource(f, 2);
      exerciseSource(f, 1);
      safety(f);
      boundaries(f);
      precision();
    }
#ifdef HAVE_ORT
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
