/* profjuego.cpp — see profjuego.h and capa/protocolo.h */
#include "profjuego.h"
#include "game_depth_alignment.h"
#include "game_depth_area.h"
#include "gamescope_mode.h"
#include "motas.h"
#include "depth_reduce.h"

#include "../capa/depth_device.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace {
std::string nombreShm() {
  if (const char *e = std::getenv("ODYSSEYVK_PROFUNDIDAD_SHM")) return e;
  return "/odysseyvk-profundidad-" + std::to_string((long)getuid());
}
uint64_t monotonoNs() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}
double segundos() { return (double)monotonoNs() / 1e9; }
/* the depth VkFormats (without including Vulkan here) */
const char *nombreFormato(uint32_t f) {
  switch (f) {
    case 124: return "D16_UNORM";
    case 125: return "X8_D24_UNORM";
    case 126: return "D32_SFLOAT";
    case 128: return "D16_UNORM_S8_UINT";
    case 129: return "D24_UNORM_S8_UINT";
    case 130: return "D32_SFLOAT_S8_UINT";
    default: return "formato desconocido";
  }
}
}  // namespace

namespace {
std::atomic<unsigned> g_topeCapa{0};
}  // namespace
std::atomic<int> g_depthSource{2};   /* (v1.48) the native one by default: Rodolfo, «que sea en orden nativa, dlss y neural» */
GameDepth gameDepthMode() {
  static const GameDepth kMode = [] {
    const char *e = std::getenv("ODYSSEYVK_GAME_DEPTH");
    return e && std::strcmp(e, "new") == 0 ? GameDepth::kNew : e && std::strcmp(e, "before") == 0 ? GameDepth::kBefore : GameDepth::kNow;
  }();
  return kMode;
}
void ponerFuenteJuego(int source) { g_depthSource.store(source < 0 || source > 2 ? 2 : source); }
int fuenteJuego() { return g_depthSource.load(); }
uint64_t gameDepthSeq() {
  const int fd = shm_open(nombreShm().c_str(), O_RDONLY, 0);
  if (fd < 0) return 0;
  OdvkProfCabecera h{};
  const bool ok = ::pread(fd, &h, sizeof h, 0) == (ssize_t)sizeof h;
  ::close(fd);
  return ok && h.magia == ODVK_PROF_MAGIA && h.version == ODVK_PROF_VERSION ? h.ultimoSeq : 0;
}
bool gameLayerPresent() {
  const int fd = shm_open(nombreShm().c_str(), O_RDONLY, 0);
  if (fd < 0) return false;
  OdvkProfCabecera h{};
  const bool ok = ::pread(fd, &h, sizeof h, 0) == (ssize_t)sizeof h;
  ::close(fd);
  return ok && h.magia == ODVK_PROF_MAGIA && h.version == ODVK_PROF_VERSION && h.pid > 0 && !(::kill((pid_t)h.pid, 0) != 0 && errno == ESRCH);
}
float GamePresentRate::sample(long capturePid, long gamePid, long long gameStart, double now) {
  auto unavailable = [&]() { *this = {}; return -1.0f; };
  if (capturePid <= 0 || gamePid <= 0 || gameStart <= 0) return unavailable();

  // Bind rates to the captured process or its selected game inside Gamescope, never to the global page alone.
  if (capturePid != gamePid) {
    if (!gsmode::isGamescope(capturePid)) return unavailable();
    long parent = gamePid;
    for (int hop = 0; hop < 40 && parent > 1 && parent != capturePid; ++hop) parent = gsmode::parentOf(parent);
    if (parent != capturePid) return unavailable();
  }
  const int fd = shm_open(nombreShm().c_str(), O_RDONLY | O_CLOEXEC, 0);
  if (fd < 0) return unavailable();
  struct stat st{};
  OdvkProfCabecera header{};
  constexpr size_t end = offsetof(OdvkProfCabecera, presentes) + sizeof(header.presentes);
  const bool valid = fstat(fd, &st) == 0 && st.st_nlink && st.st_size >= ODVK_PROF_CABECERA &&
                     pread(fd, &header, end, 0) == (ssize_t)end && header.magia == ODVK_PROF_MAGIA &&
                     header.version >= 4 && header.version <= ODVK_PROF_VERSION && header.pid == gamePid;
  close(fd);
  if (!valid) return unavailable();
  const uint64_t count = header.presentes;
  if (capturePid != capture_ || gamePid != game_ || gameStart != gameStart_ || uint64_t(st.st_dev) != device_ ||
      uint64_t(st.st_ino) != inode_ || uint64_t(st.st_size) != size_ || count < previous_ || now < polled_ || now - polled_ > 2.0) {
    capture_ = capturePid, game_ = gamePid, gameStart_ = gameStart;
    device_ = st.st_dev, inode_ = st.st_ino, size_ = st.st_size;
    baseline_ = previous_ = count;
    since_ = polled_ = changed_ = now;
    return fps_ = -1.0f;
  }
  polled_ = now;
  if (count != previous_) changed_ = now;
  previous_ = count;
  if (now - changed_ >= 1.0) {
    // A paused game can leave the page and its PID alive indefinitely.
    baseline_ = count, since_ = now;
    return fps_ = -1.0f;
  }
  if (now - since_ >= 1.0) {
    fps_ = float((count - baseline_) / (now - since_));
    baseline_ = count, since_ = now;
  }
  return fps_;
}
void ponerTopeCapa(unsigned fps) { g_topeCapa.store(fps > 500 ? 500 : fps); }
std::atomic<int> g_hudPlano{-1};   /* -1 = what the environment says */
void ponerHudPlano(bool si) { g_hudPlano.store(si ? 1 : 0); }
static std::atomic<int> excludeSmallOverride{-1};
void setExcludeSmallHud(bool enabled) { excludeSmallOverride.store(enabled ? 1 : 0); }
bool excludeSmallHud() {
  static const bool initial = [] {
    const char *value = std::getenv("SPATIALHUB_EXCLUDE_SMALL_HUD");
    return !value || value[0] != '0';
  }();
  const int value = excludeSmallOverride.load();
  return value < 0 ? initial : value != 0;
}
bool hudPlano() {
  static const bool kEntorno = [] {
    const char *e = std::getenv("ODYSSEYVK_HUD_PLANO");
    return !(e && e[0] == '0');
  }();
  const int v = g_hudPlano.load();
  return v < 0 ? kEntorno : v != 0;
}

ProfundidadJuego::~ProfundidadJuego() { cerrar(); }

void ProfundidadJuego::cerrar() {
  if (base_) munmap(base_, tam_);
  if (fd_ >= 0) ::close(fd_);
  base_ = nullptr;
  fd_ = -1;
  tam_ = 0;
  inodo_ = 0;
  ultimoSeq_ = 0;
  engineSource_ = 0;
  flat_ = false;
  recovery_ = {};
  resetAlignment();
}

bool ProfundidadJuego::abrir() {
  const std::string nombre = nombreShm();
  /* open: is it still the same one? (the game remakes it if the size changes, and deletes it on closing) */
  if (base_) {
    struct stat st{};
    const std::string ruta = "/dev/shm" + nombre;
    if (::stat(ruta.c_str(), &st) == 0 && (uint64_t)st.st_ino == inodo_ && (size_t)st.st_size == tam_) return true;
    cerrar();
  }
  /* without a game, it is not looked at more than once per second */
  const double t = segundos();
  if (t - ultimoIntento_ < 1.0) return false;
  ultimoIntento_ = t;
  fd_ = shm_open(nombre.c_str(), O_RDWR, 0);
  if (fd_ < 0) return false;
  struct stat st{};
  if (fstat(fd_, &st) != 0 || (size_t)st.st_size < ODVK_PROF_CABECERA) {
    cerrar();
    return false;
  }
  tam_ = (size_t)st.st_size;
  inodo_ = (uint64_t)st.st_ino;
  void *p = mmap(nullptr, tam_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
  if (p == MAP_FAILED) {
    base_ = nullptr;
    cerrar();
    return false;
  }
  base_ = (uint8_t *)p;
  return true;
}

/* (v1.45) Which of the last three depths is the one of this image. The image reaches us later than the depth: the frame
   generation holds each real frame until the next one, and then it goes through the compositor and the capture; the depth
   comes out as soon as the frame is done. Reading always the last one, depth and image were of different frames, and in motion
   the edge of each object came out where it was not: teeth on the moving posts (Rodolfo, with Raji, 30 Nov: «en movimiento no es
   tan limpia», and it got better with the network, whose depth is of the very same image).
   The score of each one is how strong the image's edges are where that depth has its own (the same number of points for the
   three, the steepest 4 %); it takes the best one, and changes only if another wins for three maps in a row */
int ProfundidadJuego::pairFrame(uint64_t seq, uint32_t w, uint32_t h, uint32_t bpp, uint32_t huecos, uint64_t tamHueco, uint32_t formato,
                                int lado, const std::vector<float> &guide) {
  const size_t L = (size_t)lado, n = L * L;
  if (guide.size() != n || L < 64) return 0;
  std::vector<float> edges(n, 0.0f);
#pragma omp parallel for schedule(static)
  for (long y = 1; y < (long)L - 1; y++)
    for (size_t x = 1; x < L - 1; x++) {
      const float gx = guide[(size_t)y * L + x + 1] - guide[(size_t)y * L + x - 1];
      const float gy = guide[((size_t)y + 1) * L + x] - guide[((size_t)y - 1) * L + x];
      edges[(size_t)y * L + x] = std::min(0.25f, std::fabs(gx) + std::fabs(gy));
    }
  float score[3] = {-1.0f, -1.0f, -1.0f};
  for (int k = 0; k < 3; k++) {
    if (seq <= (uint64_t)k) break;
    const uint64_t s = seq - (uint64_t)k;
    const uint8_t *hueco = base_ + ODVK_PROF_CABECERA + (s % huecos) * tamHueco;
    std::atomic_thread_fence(std::memory_order_acquire);
    if (*(volatile const uint64_t *)(hueco + tamHueco - 8) != s) continue;
    const uint8_t *data = hueco + ODVK_PROF_DATOS;
    std::vector<float> dep(n);
#pragma omp parallel for schedule(static)
    for (long y = 0; y < (long)L; y++) {
      const size_t sy = std::min<size_t>(h - 1, ((size_t)y * 2 + 1) * h / (2 * L));
      for (size_t x = 0; x < L; x++) {
        const size_t i = sy * w + std::min<size_t>(w - 1, (x * 2 + 1) * w / (2 * L));
        float v;
        if (bpp == 2) v = ((const uint16_t *)data)[i] / 65535.0f;
        else if (formato == 125 || formato == 129) v = (((const uint32_t *)data)[i] & 0xFFFFFFu) / 16777215.0f;
        else v = ((const float *)data)[i];
        dep[(size_t)y * L + x] = v >= 0.0f && v <= 1.0f ? v : 0.0f;
      }
    }
    std::atomic_thread_fence(std::memory_order_acquire);
    if (*(volatile const uint64_t *)hueco != s) continue;   /* the card was already stepping on it */
    std::vector<float> slope(n, 0.0f);
#pragma omp parallel for schedule(static)
    for (long y = 2; y < (long)L - 2; y++)
      for (size_t x = 2; x < L - 2; x++) {
        const float gx = dep[(size_t)y * L + x + 1] - dep[(size_t)y * L + x - 1];
        const float gy = dep[((size_t)y + 1) * L + x] - dep[((size_t)y - 1) * L + x];
        slope[(size_t)y * L + x] = std::fabs(gx) + std::fabs(gy);
      }
    std::vector<float> sorted;
    sorted.reserve(n / 4 + 1);
    for (size_t i = 0; i < n; i += 4) sorted.push_back(slope[i]);
    const size_t cut = sorted.size() - sorted.size() / 25;   /* the steepest 4 % */
    std::nth_element(sorted.begin(), sorted.begin() + (long)cut, sorted.end());
    const float thr = sorted[cut];
    if (!(thr > 0.0f)) continue;
    double sum = 0.0;
    size_t count = 0;
    for (size_t i = 0; i < n; i++)
      if (slope[i] >= thr) sum += edges[i], count++;
    if (count < n / 200) continue;
    score[k] = (float)(sum / (double)count);
  }
  for (int k = 0; k < 3; k++)
    if (score[k] >= 0.0f) pairScore_[k] = pairScore_[k] > 0.0f ? pairScore_[k] * 0.7f + score[k] * 0.3f : score[k];
  int best = pairBack_;
  for (int k = 0; k < 3; k++)
    if (score[k] >= 0.0f && pairScore_[k] > pairScore_[best] * 1.02f) best = k;
  if (best == pairBack_) {
    pairVotes_ = 0, pairNext_ = best;
  } else if (best != pairNext_) {
    pairNext_ = best, pairVotes_ = 1;
  } else if (++pairVotes_ >= 3) {
    pairBack_ = best, pairVotes_ = 0;
    std::printf("[pair] the game's depth is taken %d frames back: its edges fall on the image's (%.4f / %.4f / %.4f for 0, 1 and 2)\n",
                pairBack_, pairScore_[0], pairScore_[1], pairScore_[2]);
    std::fflush(stdout);
  }
  return pairBack_;
}

// One slot of the ring scored against the image's edges; false when the slot no longer holds copy `id` (or was being written).
bool ProfundidadJuego::scoreSlot(uint64_t id, uint32_t bpp, uint64_t stride, uint32_t format, uint32_t slots,
                                 const game_depth::EdgeGuide &edges, game_depth::EdgeScore &out) const {
  const uint8_t *slot = base_ + ODVK_PROF_CABECERA + (id % slots) * stride;
  if (*reinterpret_cast<const volatile uint64_t *>(slot + stride - 8) != id) return false;
  std::atomic_thread_fence(std::memory_order_acquire);
  const uint8_t *data = slot + ODVK_PROF_DATOS;
  if (bpp == 2) {
    const auto *z = reinterpret_cast<const uint16_t *>(data);
    out = edges.score([z](size_t i) { return z[i] / 65535.0f; });
  } else if (format == 125 || format == 129) {
    const auto *z = reinterpret_cast<const uint32_t *>(data);
    out = edges.score([z](size_t i) { return (z[i] & 0xffffffu) / 16777215.0f; });
  } else {
    const auto *z = reinterpret_cast<const float *>(data);
    out = edges.score([z](size_t i) { return z[i]; });
  }
  std::atomic_thread_fence(std::memory_order_acquire);
  return *reinterpret_cast<const volatile uint64_t *>(slot) == id;
}

// The newest three are scored whatever the ring's length (`slots`, 3 or more since 3.5.6).
int ProfundidadJuego::matchSlots(uint64_t seq, uint32_t bpp, uint64_t stride, uint32_t format, uint32_t slots,
                                 const game_depth::EdgeGuide &edges) const {
  std::array<game_depth::EdgeScore, ODVK_PROF_HUECOS> scores{};
  for (unsigned back = 0; back < scores.size(); ++back)
    if (!scoreSlot(seq - back, bpp, stride, format, slots, edges, scores[back]) || !scores[back].comparable) return -1;
  return game_depth::choose(scores, history_.previousLag);
}

std::atomic<uint64_t> g_forgeDepthPaired{0}, g_forgeDepthTotal{0};

uint64_t ProfundidadJuego::presentDepth(int32_t pid, uint32_t origin, const game_depth::GuideCapture &capture, uint64_t latest,
                                        uint32_t slots) {
  /* SPATIALHUB_FORGE_DEPTH_OFFSET (-2..2): copies later (+) or earlier (-) than the map says, to calibrate it live */
  static const int kOffset = [] {
    const char *e = std::getenv("SPATIALHUB_FORGE_DEPTH_OFFSET");
    const int v = e ? std::atoi(e) : 0;
    return std::max(-2, std::min(2, v));
  }();
  constexpr uint64_t kMaxAge = 1000000000ull;
  const uint64_t present = capture.sourcePresent;
  /* a new lineage or a new generation: the counts start again, or the extent changes */
  if (present < presentLast_ || capture.sourceW != presentW_ || capture.sourceH != presentH_)
    presentOff_ = false, presentSaid_ = false, presentTraced_ = 0;
  presentLast_ = present, presentW_ = capture.sourceW, presentH_ = capture.sourceH;
  if (presentOff_ || pid <= 0) return 0;
  const volatile ShPresentMapHead *map = presentMap_.open(pid);
  if (!map) return 0;
  const uint64_t now = monotonoNs();
  ShPresentEntry atP{}, atNext{};
  if (!shPresentFind(map, present, capture.sourceW, capture.sourceH, now, kMaxAge, &atP)) {
    /* our count behind Neural Forge's (its number is above all of ours), or ahead of it: its number is missing although its
       entry would still be in the map (present_map.h, shPresentAhead) */
    ShPresentEntry newest{};
    const bool behind = shPresentNewest(map, capture.sourceW, capture.sourceH, now, kMaxAge, &newest) && newest.present < present;
    if (behind || shPresentAhead(map, present, capture.sourceW, capture.sourceH, capture.sourceArrivedNs, now, kMaxAge, &newest)) {
      presentOff_ = true;
      std::printf("[forge-sink] present counts disagree (ours %llu, Neural Forge %llu, ours %s): depth paired by image\n",
                  (unsigned long long)newest.present, (unsigned long long)present, behind ? "behind" : "ahead");
      std::fflush(stdout);
    }
    return 0;
  }
  const bool next = origin == 1 && shPresentFind(map, present + 1, capture.sourceW, capture.sourceH, now, kMaxAge, &atNext) &&
                    atNext.epoch == atP.epoch;
  const uint64_t found = shDepthSeqFor(origin, &atP, next ? &atNext : nullptr);
  if (!found) return 0;
  const uint64_t seq = (uint64_t)((int64_t)found + kOffset);
  if (!shSlotHolds(seq, latest, slots)) return 0;
  if (!presentSaid_) {
    presentSaid_ = true;
    std::printf("[forge-sink] present map: source_present %llu is our swapchain present (epoch %u, %ux%u), depth seq %llu, "
                "%.1f ms after the game's present\n",
                (unsigned long long)present, atP.epoch, capture.sourceW, capture.sourceH, (unsigned long long)seq,
                now >= atP.presentNs ? (now - atP.presentNs) / 1e6 : 0.0);
    std::fflush(stdout);
  }
  return seq;
}

/* (2.6.19) SHADERHUB_TRACE_DEPTH_PAIR=1: every five seconds, how the maps were paired with the image. «sure» = the matcher
   chose that many depths back; «held» = it abstained and the measured lead was held; «newest» = it abstained with nothing
   to hold; «not tried» = no new image, a still one, or the ring too young. No output without the variable */
void ProfundidadJuego::tracePair(double now, uint64_t seq, bool tried, int match, bool held, int back) {
  static const bool kTrace = [] {
    const char *e = std::getenv("SHADERHUB_TRACE_DEPTH_PAIR");
    return e && e[0] == '1';
  }();
  if (!kTrace) return;
  PairTrace &p = trace_;
  if (p.since <= 0.0 || seq < p.seq) p = PairTrace{}, p.since = now, p.seq = seq;
  p.maps++;
  if (match >= 0 && match < 3) p.sure[match]++;
  else if (held && back >= 0 && back < 3) p.held[back]++;
  else if (tried) p.abstained++;
  else p.untried++;
  const double span = now - p.since;
  if (span < 5.0) return;
  const game_depth::LeadHold &h = history_.hold;
  char lead[96];
  if (h.valid(now))
    std::snprintf(lead, sizeof lead, "depth %.0f ms ahead of its image (measured %.1f s ago)", h.lead * 1000.0, now - h.measuredAt);
  else
    std::snprintf(lead, sizeof lead, "no sure pairing in the last %.0f s", game_depth::LeadHold::kValidFor);
  std::printf("[pair] %.1f s · %.1f depths/s (%.1f ms apart) · %u maps: sure 0/1/2 back %u/%u/%u · held 1/2 back %u/%u · "
              "newest %u · not tried %u · %s\n",
              span, (double)(seq - p.seq) / span, interval_ * 1000.0, p.maps, p.sure[0], p.sure[1], p.sure[2], p.held[1],
              p.held[2], p.abstained, p.untried, lead);
  std::fflush(stdout);
  p = PairTrace{}, p.since = now, p.seq = seq;
}

bool ProfundidadJuego::leer(std::vector<float> &cercania, int lado, FineDepth *fine, const std::vector<float> *guide,
                            game_depth::GuideCapture capture, bool imageChanged, int guideSide) {
  if (guideSide == 0) guideSide = lado;
  const int lastLag = history_.confirmed;
  history_.confirmed = -1;
  history_.localized = false;
  readBack_ = 0;
  heldRead_ = false;
  auto unavailable = [this] { resetAlignment(); return false; };
  if (lado < 2 || !abrir()) return unavailable();
  volatile OdvkProfCabecera *c = (volatile OdvkProfCabecera *)base_;
  if (c->magia != ODVK_PROF_MAGIA || c->version != ODVK_PROF_VERSION) return unavailable();
  /* the game is alive. If it died without deleting it (Cyberpunk exits without destroying its Vulkan device: MEASURED, 24 MB
     were left in /dev/shm), the viewer deletes it */
  if (c->pid <= 0 || (::kill((pid_t)c->pid, 0) != 0 && errno == ESRCH)) {
    cerrar();
    shm_unlink(nombreShm().c_str());
    return false;
  }
  const uint64_t readAt = monotonoNs();
  depthdevice::publish(c, readAt);
  c->lectorLatido = readAt;   /* «I am reading»: the layer copies while this is less than 2 s old */
  /* (protocol v5) and whether I want the HUD mask: `hud_plano = no` in the settings (ODYSSEYVK_HUD_PLANO=0) turns it off in
     the game too (the layer does not even touch its HUD image) */
  c->lectorQuiereHud = hudPlano() ? 1u : 0u;
  /* (protocol v6) the layer's cap. (3.0.24) While the game's depth has no scene (flat_: a menu or a loading screen, and the
     viewer is on the network), the layer only copies a few per second, enough to see the scene come back: MEASURED on 7 Dec
     2026, Spyro Reignited Trilogy's menu gave «sin escena» while the layer went on copying 2560x1440 on every frame */
  {
    const unsigned cap = g_topeCapa.load();
    const unsigned wanted = flat_ ? (cap && cap < kFlatProbeFps ? cap : kFlatProbeFps) : cap;
    if (flat_ != flatCapped_) {
      std::printf(flat_ ? "[depth] no scene in the game's depth: the layer copies %u per second until it comes back\n"
                        : "[depth] the game's depth has a scene again: the layer copies at its usual rate (cap %u)\n",
                  wanted);
      std::fflush(stdout);
      flatCapped_ = flat_;
    }
    c->lectorTopeFps = wanted;
  }
  /* (v1.45) DLSS's or the most used buffer, as the button says. What is already in the memory may still be from the other
     one: it is not taken */
  const int source = g_depthSource.load();
  if (!engine_ || source != 0) engineSource_ = 0;
  c->lectorFuente = source == 0 ? engineSource_ : uint32_t(source);
  const uint32_t origin = c->origen;
  if (c->ultimoSeq != 0 && ((source == 1 && origin != 0) || (source == 2 && origin != 1))) return unavailable();
  const uint32_t w = c->ancho, h = c->alto, bpp = c->bytesPunto, huecos = c->huecos;
  const uint64_t tamHueco = c->tamHueco;
  const uint32_t formato = c->formato;
  const int32_t pid = c->pid;
  if (w < 2 || h < 2 || (bpp != 2 && bpp != 4) || huecos == 0 ||
      tamHueco < ODVK_PROF_DATOS + 8 || tamHueco % 8 || tamHueco > (tam_ - ODVK_PROF_CABECERA) / huecos ||
      (uint64_t)w * h > (tamHueco - ODVK_PROF_DATOS - 8) / bpp)
    return unavailable();
  const uint64_t seq = c->ultimoSeq;
  const double t = segundos();
  /* (protocol v4) the FPS of the game and of the layer, per second: what their two counters advanced */
  {
    const uint64_t pres = c->presentes;
    if (tasaDesde_ <= 0.0 || seq < tasaSeq0_ || pres < tasaPres0_ || t - tasaDesde_ > 5.0) {
      tasaDesde_ = t, tasaSeq0_ = seq, tasaPres0_ = pres;
    } else if (t - tasaDesde_ >= 1.0) {
      fpsCapa_ = (float)((double)(seq - tasaSeq0_) / (t - tasaDesde_));
      fpsJuego_ = (float)((double)(pres - tasaPres0_) / (t - tasaDesde_));
      tasaDesde_ = t, tasaSeq0_ = seq, tasaPres0_ = pres;
    }
  }
  if (seq == 0) return unavailable();
  /* (2.6.19) how far apart the depths come, from one map to the next: what turns a pairing in depths into milliseconds */
  if (intervalSeq_ == 0 || seq < intervalSeq_ || t - intervalAt_ > 1.0) {
    if (intervalSeq_ == 0 || seq < intervalSeq_) interval_ = 0.0;   /* another producer */
    intervalSeq_ = seq, intervalAt_ = t;
  } else if (seq > intervalSeq_) {
    const double step = (t - intervalAt_) / (double)(seq - intervalSeq_);
    if (step >= 0.002 && step <= 0.25) interval_ = interval_ > 0.0 ? 0.7 * interval_ + 0.3 * step : step;
    intervalSeq_ = seq, intervalAt_ = t;
  }
  const bool stale = t - cuandoCambio_ > 0.5;
  if (seq != ultimoSeq_) {
    ultimoSeq_ = seq;
    cuandoCambio_ = t;
  } else if (stale) {
    engineSource_ = 0;
    return unavailable();   /* nothing new in half a second: the game is paused or the layer stopped copying */
  }
  /* that number's slot, with its check (see protocolo.h) */
  const size_t n = (size_t)w * h;
  dep_.resize(n);
  /* (v1.47) straight from the shared memory to floats, in four threads: 12 ms in one went for copying the 15 MB, then making
     them floats, then walking over them again. In a float depth, only what is in 0..1 is valid: see below */
  auto take = [&](uint64_t s, size_t &bad) {
    const uint8_t *hueco = base_ + ODVK_PROF_CABECERA + (s % huecos) * tamHueco;
    if (*(volatile const uint64_t *)(hueco + tamHueco - 8) != s) return false;
    std::atomic_thread_fence(std::memory_order_acquire);
    const uint8_t *data = hueco + ODVK_PROF_DATOS;
    size_t malos = 0;
    if (bpp == 2) {
      const uint16_t *src = (const uint16_t *)data;
#pragma omp parallel for schedule(static)
      for (long i = 0; i < (long)n; i++) dep_[(size_t)i] = src[i] / 65535.0f;
    } else if (formato == 125 || formato == 129) {
      const uint32_t *src = (const uint32_t *)data;
#pragma omp parallel for schedule(static)
      for (long i = 0; i < (long)n; i++) dep_[(size_t)i] = (src[i] & 0xFFFFFFu) / 16777215.0f;
    } else {
      /* (v1.13) in float, only what is in 0..1 is valid: a real depth does not leave it (D3D12 and Vulkan clip it on writing).
         MEASURED in Cyberpunk, 26 Nov 15:54: in the frame in which DLSS remade its images (new numbers 32 to 39), the depth
         one the layer copied was unwritten memory: 10 595 NaN, values of +-3.4e38 and 1.7 million points outside 0..1. The
         viewer took it («Z normal») and crashed in DepthNet::estimate (SIGSEGV): a NaN that goes through the clamps. Such a
         frame is thrown away whole (for that map the network comes back) and the few odd points of a good one go to the
         background. */
      const float *src = (const float *)data;
#pragma omp parallel for schedule(static) reduction(+ : malos)
      for (long i = 0; i < (long)n; i++) {
        const float v = src[i];
        const bool bueno = v >= 0.0f && v <= 1.0f;   /* false for NaN too */
        malos += !bueno;
        dep_[(size_t)i] = bueno ? v : 0.0f;
      }
    }
    std::atomic_thread_fence(std::memory_order_acquire);
    if (*(volatile const uint64_t *)hueco != s) return false;   /* the card was already stepping on it */
    bad = malos;
    return true;
  };
  /* (v1.45) ODYSSEYVK_DEPTH_PAIR: auto (by default, with ODYSSEYVK_GAME_DEPTH=new) · 0, 1 or 2 = always that many frames back */
  static const int kPair = [] {
    const char *e = std::getenv("ODYSSEYVK_DEPTH_PAIR");
    return e && e[0] >= '0' && e[0] <= '2' && e[1] == '\0' ? e[0] - '0' : -1;
  }();
  const bool knownDepth = bpp == 2 ? formato == 124 || formato == 128 :
                          formato == 125 || formato == 126 || formato == 129 || formato == 130;
  const bool associate = kPair < 0 && gameDepthMode() == GameDepth::kNow && !engine_ && source != 0 && knownDepth &&
                         capture.size.valid() && capture.source == source && guide && guideSide >= 64 && guide->size() == size_t(guideSide) * guideSide &&
                         w >= 64 && h >= 64 && huecos >= ODVK_PROF_HUECOS;   /* (3.5.6) a longer ring pairs too */
  /* (2.6.19) BETWEEN TWO SURE PAIRINGS, THE LEAD THE LAST ONE MEASURED. The depth leaves the game before the image of its
     frame arrives (the rest of the frame, Neural Forge's pass, the frame generation's hold, the compositor, the capture),
     and the matcher only tells the three slots apart when the picture moves a lot (tools/test_game_depth_alignment.cpp, the
     4K fixture: it abstains under 16 to 32 px per frame). Abstaining meant the newest depth: one or two frames ahead of
     the image with a game at 60, more with Neural Forge holding each frame and the game at 24 to 50. Rodolfo: «sus efectos
     tienen un delay (sombras arrastradas)». A sure pairing now also measures that lead in seconds, and while it is fresh
     (2 s) a map the matcher abstains on is read as many depths back as the lead says for the moment it reaches the screen.
     The ring still has three slots: more than two back cannot be read. ODYSSEYVK_DEPTH_HOLD=0 turns it off;
     ODYSSEYVK_DEPTH_AHEAD_MS=<ms> is how long a map takes from here to the screen (12 by default: the rest of the map and
     its upload). NOT MEASURED IN A GAME YET (5 Dec: a Full 3D session was on); SHADERHUB_TRACE_DEPTH_PAIR=1 logs it */
  static const bool kHold = [] {
    const char *e = std::getenv("ODYSSEYVK_DEPTH_HOLD");
    return !(e && e[0] == '0');
  }();
  static const double kAhead = [] {
    const char *e = std::getenv("ODYSSEYVK_DEPTH_AHEAD_MS");
    const double v = e ? std::atof(e) : 12.0;
    return (v >= 0.0 && v <= 100.0 ? v : 12.0) / 1000.0;
  }();
  /* (3.5.6) NEURAL FORGE'S FINISHED FRAME: the depth of that very present, by the layer's present map (capa/present_map.h),
     instead of pairing by the image's edges. The colour reaches us 3-5 frames after the game's present, so the layer keeps a
     longer ring in that route (SPATIALHUB_DEPTH_SLOTS). When the map cannot say, the edges pair as before */
  const uint64_t byPresent = capture.sourcePresent ? presentDepth(pid, origin, capture, seq, huecos) : 0;
  if (capture.sourcePresent) g_forgeDepthTotal.fetch_add(1, std::memory_order_relaxed);
  static const bool kForgeTrace = [] {
    const char *e = std::getenv("SPATIALHUB_FORGE_DEPTH_TRACE");
    return e && e[0] == '1';
  }();
  if (byPresent && kForgeTrace && presentTraced_ < 20 && guide && guideSide >= 64 && guide->size() == size_t(guideSide) * guideSide &&
      capture.size.valid() && w >= 64 && h >= 64) {
    /* SPATIALHUB_FORGE_DEPTH_TRACE=1: the first 20 maps of each lineage, the edges of the copies around the one the map
       names; the best agreement is the real offset (DXVK's asynchronous present included) */
    presentTraced_++;
    const game_depth::EdgeGuide traceEdges(guide->data(), guideSide, w, h, capture.size);
    float agree[3] = {-1.0f, -1.0f, -1.0f};
    for (int k = 0; k < 3; k++) {
      const uint64_t id = byPresent + (uint64_t)k - 1;
      game_depth::EdgeScore score;
      if (shSlotHolds(id, seq, huecos) && scoreSlot(id, bpp, tamHueco, formato, huecos, traceEdges, score) && score.comparable)
        agree[k] = score.agreement;
    }
    std::printf("[forge-sink] depth trace: source_present %llu -> copy %llu (newest %llu): edge agreement %.4f / %.4f / %.4f for -1, 0, +1\n",
                (unsigned long long)capture.sourcePresent, (unsigned long long)byPresent, (unsigned long long)seq, agree[0], agree[1],
                agree[2]);
    std::fflush(stdout);
  }
  int match = -1, back = 0;
  bool tried = false, held = false;
  std::optional<game_depth::EdgeGuide> edges;
  if (byPresent) {
    back = (int)(seq - byPresent);
  } else if (associate) {
    const std::array<uint64_t, 11> layout = {uint32_t(pid), origin, w, h, bpp, formato, tamHueco, uint32_t(guideSide),
                                             uint32_t(capture.size.width), uint32_t(capture.size.height), capture.profile};
    // v6 publishes origin on the CPU before the GPU can publish its depth. It
    // labels no individual slot. Quarantine the entire ring at this boundary.
    if (history_.layout != layout || seq < history_.latest || stale) {
      resetAlignment();
      history_.layout = layout;
      history_.first = seq;
    } else if (seq > history_.latest) {
      history_.previousLag = seq - history_.latest <= ODVK_PROF_HUECOS ? lastLag : -1;
    }
    history_.latest = seq;
    if (capture.received > history_.lastGuide && capture.fresh()) {
      if (historyReady() && imageChanged) {
        edges.emplace(guide->data(), guideSide, w, h, capture.size);
        match = matchSlots(seq, bpp, tamHueco, formato, huecos, *edges);
        tried = true;
      }
      history_.lastGuide = capture.received;
    }
    if (match >= 0) {
      back = match;
      const double guideAge = std::chrono::duration<double>(game_depth::GuideCapture::Clock::now() - capture.received).count();
      history_.hold.measure(match, interval_, guideAge, t);
    } else {
      history_.previousLag = -1;
      if (tried && kHold) {
        const int keep = history_.hold.framesBack(interval_, kAhead, t, (int)ODVK_PROF_HUECOS - 1);
        if (keep > 0) back = keep, held = true;
      }
    }
  } else {
    resetAlignment();
    if (kPair >= 0) back = kPair;
    else if (guide && gameDepthMode() == GameDepth::kNew && seq > 2)
      back = pairFrame(seq, w, h, bpp, huecos, tamHueco, formato, guideSide, *guide);
  }
  size_t malos = 0;
  bool presentRead = byPresent != 0;
  if (seq <= (uint64_t)back || !take(seq - (uint64_t)back, malos) || ((match > 0 || held || byPresent) && malos > n / 1000)) {
    presentRead = false;
    if (back == 0 || !take(seq, malos)) return unavailable();
    back = 0;
    held = false;
    match = history_.previousLag = -1;
  }
  if (presentRead) g_forgeDepthPaired.fetch_add(1, std::memory_order_relaxed);
  if (associate && (c->origen != origin || c->pid != pid || c->ancho != w || c->alto != h || c->formato != formato ||
                    c->bytesPunto != bpp || c->tamHueco != tamHueco || c->huecos != huecos ||
                    c->ultimoSeq < seq || g_depthSource.load() != source)) {
    return unavailable();
  }
  const bool damaged = malos > n / 1000;
  const bool ready = !engine_ || recovery_.accept(pid, origin, seq - uint64_t(back), t, !damaged);
  if (damaged) {
    descartados_++;
    const double ahora = segundos();
    if (ahora - avisoDescarte_ > 5.0) {
      avisoDescarte_ = ahora;
      std::printf("[red] the game's depth is discarded: %zu of %zu points outside 0..1 (a half made DLSS image; "
                  "%llu frames like this so far)\n",
                  malos, n, (unsigned long long)descartados_);
      std::fflush(stdout);
    }
    return unavailable();
  }
  if (!ready) return unavailable();
  sampledSource = {seq, seq - uint64_t(back), uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
      game_depth::GuideCapture::Clock::now().time_since_epoch()).count()), capture.profile, pid, int(w), int(h), int(formato), int(origin)};
  readBack_ = back;
  heldRead_ = held;
  tracePair(t, seq, tried, match, held, back);
  const std::vector<float> &dep = dep_;
  /* reversed or normal Z: the sky is cleared to the far end (0 with reversed Z, 1 with normal); without sky, the ground
     (below) is usually nearer than what is above. Both are linear in 1/distance, like the disparity the network gives: the
     near and far planes are not needed. */
  size_t ceros = 0, unos = 0;
#pragma omp parallel for schedule(static) reduction(+ : ceros, unos)
  for (long k = 0; k < (long)((n + 6) / 7); k++) {
    const size_t i = (size_t)k * 7;
    ceros += dep[i] <= 0.0f;
    unos += dep[i] >= 1.0f;
  }
  bool invertida;
  if (std::max(ceros, unos) * 7 > n / 500 && ceros != unos) {
    invertida = ceros > unos;
  } else {
    double ab = 0.0, ar = 0.0;
    for (uint32_t x = 0; x < w; x += 4) ab += dep[(size_t)(h - 1 - h / 8) * w + x], ar += dep[(size_t)(h / 8) * w + x];
    invertida = ab > ar;
  }
  /* (v1.13) first to the map's grid, by areas (each point, the average of what falls inside: a thin thing does not disappear
     between two samples), and then the nearness and its scale on the small grid: the scale is linear, so it comes to the
     same, and it is 268,000 points instead of 2 million. MEASURED in Cyberpunk doing it the other way round: 15 ms per map,
     most of it here. */
  const size_t L = (size_t)lado;
  /* (v1.43) The average by areas again. 1.42 gave a cell across an edge one of its two depths (depth_reduce.h), and Rodolfo
     saw it: «bordes un poco irregulares / raspados». MEASURED with the weave's own refining (probe 15): the line of a post's
     edge wanders 1.78 px with it and 0.87 with the average, which keeps inside the cell where the edge is, and the refining
     pass already decides the side by colour. The invented depth of the average does not reach the screen; what was measured
     in 1.42 was the map alone. ODYSSEYVK_DEPTH_EDGES=<share> (0.25 was 1.42's) tries it again */
  static const float kNearShare = [] {
    const char *e = std::getenv("ODYSSEYVK_DEPTH_EDGES");
    const float v = e ? (float)std::atof(e) : 0.0f;
    return v >= 0.0f && v <= 1.0f ? v : 0.0f;
  }();
  if (kNearShare > 0.0f) {
    depthreduce::Settings edges;
    edges.nearShare = kNearShare;
    depthreduce::reduce(dep.data(), w, h, L, invertida, edges, cercania);
  } else {
    game_depth::averageAreas(dep.data(), w, h, L, fila_, cercania);
  }
  /* the nearness (1 = near) and its scale, with percentiles 1 and 99 of what is not background */
  const size_t m = L * L;
  std::vector<float> muestra;
  muestra.reserve(m / 3 + 1);
  for (size_t k = 0; k < m; k += 3) {
    const float v = invertida ? cercania[k] : 1.0f - cercania[k];
    if (v > 0.0f) muestra.push_back(v);
  }
  /* (v1.43) almost all sky: a menu or a loading screen, with no scene behind. Everything fell on the far limit, 54 px apart
     between the eyes with the strong preset (Rodolfo, with Stray's save menu). It is said and the map goes flat. Out at 14 %
     so that it does not come and go */
  const float scene = (float)muestra.size() / (float)(m / 3 + 1);
  flat_ = scene < (flat_ ? 0.14f : 0.08f);
  if (flat_) {
    engineSource_ = 0;
    if (associate) resetAlignment();
    porUso_ = (associate ? origin : c->origen) == 1;   /* (2.6.12) also unassociated, so that the log names the right source */
    std::fill(cercania.begin(), cercania.end(), 0.0f);
    desc_ = std::to_string(w) + "x" + std::to_string(h) + " " + nombreFormato(formato) + ", sin escena";
    engineCut_ = engine_;   /* (v1.48) when the menu closes, the screen's plane is the scene's at once */
    return true;
  }
  if (muestra.size() < 64) return unavailable();
  const auto nearnessAt = [&muestra](size_t k) {
    std::nth_element(muestra.begin(), muestra.begin() + (long)k, muestra.end());
    return muestra[k];
  };
  float lo, hi;
  if (engine_) {   /* (v1.48) the OEM mode: the engine's scale, that of what is left on the screen (oem.h) */
    const float median = nearnessAt(muestra.size() / 2), near = nearnessAt((size_t)((float)(muestra.size() - 1) * engineBehind_));
    conv_.follow(oem::wantedConvergence(near, median), engineAt_ > 0.0 ? t - engineAt_ : 0.0, engineCut_);
    engineAt_ = t, engineCut_ = false;
    lo = 0.0f, hi = std::max(oem::kSpan * conv_.dc, 1e-9f);
  } else {
    lo = nearnessAt(muestra.size() / 100);
    hi = std::max(nearnessAt(muestra.size() - 1 - muestra.size() / 100), lo + 1e-9f);
  }
  const float inv = 1.0f / (hi - lo);
  for (size_t k = 0; k < m; k++) {
    const float v = invertida ? cercania[k] : 1.0f - cercania[k];
    const float q = (v - lo) * inv;
    cercania[k] = v <= 0.0f ? 0.0f : (q < 0.0f ? 0.0f : (q > 1.0f ? 1.0f : q));
  }
  /* (v1.32) the specks (motas.h). ODYSSEYVK_MOTAS=<points>: up to how many it is a speck (default 12; 0 = not removed) */
  static const int kMotas = [] {
    const char *e = std::getenv("ODYSSEYVK_MOTAS");
    const int v = e ? std::atoi(e) : 12;
    return v >= 0 && v <= 200 ? v : 12;
  }();
  motas::quitar(cercania, lado, kMotas);
  /* (v1.43) the same nearness, with more points: for the edges of a still image (see DepthNet::fineMap) */
  if (fine) {
    const size_t k = std::max<size_t>(1, (w + 640) / 1282);
    const size_t fw = w / k, fh = h / k;
    fine->w = (int)fw, fine->h = (int)fh;
    fine->v.resize(fw * fh);
    const float part = 1.0f / (float)(k * k);
#pragma omp parallel for schedule(static)
    for (long yy = 0; yy < (long)fh; yy++)
      for (size_t x = 0; x < fw; x++) {
        float sum = 0.0f;
        for (size_t j = 0; j < k; j++) {
          const float *src = &dep[((size_t)yy * k + j) * w + x * k];
          for (size_t i = 0; i < k; i++) sum += src[i];
        }
        const float v = invertida ? sum * part : 1.0f - sum * part;
        const float q = (v - lo) * inv;
        fine->v[(size_t)yy * fw + x] = v <= 0.0f ? 0.0f : (q < 0.0f ? 0.0f : (q > 1.0f ? 1.0f : q));
      }
  }
  desc_ = std::to_string(w) + "x" + std::to_string(h) + " " + nombreFormato(formato) + ", Z " +
          (invertida ? "invertida" : "normal");
  history_.confirmed = match >= 0 && capture.fresh() ? match : -1;
  history_.localized = aligned() && edges->localized(dep_.data());
  porUso_ = (associate ? origin : c->origen) == 1;
  if (engine_ && source == 0) engineSource_ = porUso_ ? 2u : 1u;
  return true;
}

bool ProfundidadJuego::leerHud(std::vector<uint8_t> &alfa, int &w, int &h) {
  if (!base_) return false;
  volatile OdvkProfCabecera *c = (volatile OdvkProfCabecera *)base_;
  if (c->magia != ODVK_PROF_MAGIA || c->version != ODVK_PROF_VERSION) return false;
  const uint32_t hw = c->hudAncho, hh = c->hudAlto, bpp = c->hudBytesPunto, huecos = c->hudHuecos;
  const uint32_t capasMax = c->hudCapasMax;
  const uint64_t inicio = c->hudInicio, tamHueco = c->hudTamHueco;
  if (hw < 2 || hh < 2 || bpp != 4 || huecos == 0 || capasMax == 0 || capasMax > 8 || inicio < ODVK_PROF_CABECERA ||
      inicio + (uint64_t)huecos * tamHueco > tam_ || ODVK_PROF_DATOS + (uint64_t)capasMax * hw * hh * 4 + 8 > tamHueco)
    return false;
  const uint64_t seq = c->hudUltimoSeq;
  const double t = segundos();
  if (seq == 0) return false;
  if (seq != hudSeq_) {
    hudSeq_ = seq;
    hudCambio_ = t;
  } else if (t - hudCambio_ > 0.5) {
    return false;   /* the game no longer draws its HUD (or is paused) */
  }
  const uint8_t *hueco = base_ + inicio + (seq % huecos) * tamHueco;
  std::atomic_thread_fence(std::memory_order_acquire);
  if (*(volatile const uint64_t *)(hueco + tamHueco - 8) != seq) return false;
  const size_t n = (size_t)hw * hh;
  /* (version 3) the layers of the same frame (in Cyberpunk's menus, the HUD and the menu): their union */
  uint32_t capas = *(volatile const uint32_t *)(hueco + ODVK_HUD_CUANTAS);
  capas = capas < 1 ? 1 : (capas > capasMax ? capasMax : capas);
  alfa.assign(n, 0);
  for (uint32_t k = 0; k < capas; k++) {
    const uint8_t *s = hueco + ODVK_PROF_DATOS + (size_t)k * n * 4 + 3;   /* RGBA8: alpha is the fourth */
    for (size_t i = 0; i < n; i++) alfa[i] = std::max(alfa[i], s[i * 4]);
  }
  std::atomic_thread_fence(std::memory_order_acquire);
  if (*(volatile const uint64_t *)hueco != seq) return false;   /* the card was already stepping on it */
  w = (int)hw, h = (int)hh;
  return true;
}

void ProfundidadJuego::fuenteHud(int &w, int &h) const {
  w = h = 0;
  if (!base_) return;
  const volatile OdvkProfCabecera *c = (const volatile OdvkProfCabecera *)base_;
  w = (int)c->hudFuenteAncho, h = (int)c->hudFuenteAlto;
}
