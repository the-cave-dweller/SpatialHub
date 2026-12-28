#include "capture.h"
#include "plugin_desktop.h"
#include "capture_cadence.h"
#include "util.h"

#include "zkde-screencast-unstable-v1-client-protocol.h"

#include <pipewire/pipewire.h>
#include <spa/buffer/buffer.h>
#include <spa/buffer/meta.h>
#include <spa/param/buffers.h>
#include <spa/param/video/format-utils.h>
#include <wayland-client.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <mutex>
#include <new>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/eventfd.h>
#include <sys/mman.h>

namespace {
void initPipeWireOnce() {
  static std::once_flag once;
  std::call_once(once, [] { pw_init(nullptr, nullptr); });
}
}  // namespace

struct CapturedFrame::Buffer {
  explicit Buffer(int descriptor) : fd(descriptor) {}
  ~Buffer() { ::close(fd); }
  const int fd;
};

struct CapturedFrame::Memory {
  std::unique_ptr<uint8_t[]> bytes;
  size_t capacity = 0;
  size_t size = 0;
  std::atomic<bool> leased{false};
};

// A returned snapshot can die on the viewer thread or after this stream has gone away.
struct DmaOrigin {
  pw_buffer *buffer = nullptr;
  bool ready = false;
};
struct DmaReturns {
  std::mutex mutex;
  pw_loop *loop = nullptr;
  spa_source *event = nullptr;
  pw_stream *stream = nullptr;
  std::vector<std::shared_ptr<DmaOrigin>> origins;

  static void collect(void *data, uint64_t) {
    auto &self = *static_cast<DmaReturns *>(data);
    // Only the PipeWire thread touches the stream. Buffer removal runs on this thread too.
    for (auto &origin : self.origins) {
      pw_buffer *buffer = nullptr;
      {
        std::lock_guard<std::mutex> lock(self.mutex);
        if (origin->ready) buffer = origin->buffer;
        origin->ready = false;
      }
      if (buffer) pw_stream_queue_buffer(self.stream, buffer);
    }
  }
  void close() {
    std::lock_guard<std::mutex> lock(mutex);
    if (event) pw_loop_destroy_source(loop, event);
    event = nullptr;
    for (auto &origin : origins) origin->buffer = nullptr;
    origins.clear();
  }
};
struct DmaSnapshotLease {
  std::shared_ptr<DmaReturns> returns;
  std::shared_ptr<DmaOrigin> origin;
  DmaSnapshotLease(const std::shared_ptr<DmaReturns> &r, const std::shared_ptr<DmaOrigin> &o) : returns(r), origin(o) {}
  ~DmaSnapshotLease() {
    std::lock_guard<std::mutex> lock(returns->mutex);
    if (!origin->buffer || !returns->event) return;
    origin->ready = true;
    pw_loop_signal_event(returns->loop, returns->event);
  }
};

struct WindowCapture::Impl {
  // Keep the user's authorized session alive only while its stream is in use.
  desktopplugin::Adapter adapter;
  int remote = -1;
  bool alternate(uint32_t op, const std::string &target) {
    if (!adapter.open()) return false;
    ShdStream source{};
    if (!adapter.capture(op, target, source)) { adapter.reset(); return false; }
    remote = source.remote_fd;
    stCreated(this, nullptr, source.node_id);
    if (startPipeWire()) return true;
    closeAll();
    return false;
  }
  explicit Impl(bool hold) : retainDma(hold) {}
  const bool retainDma;
  /* (3.5.14) written once per published frame (capture.h, wakeFd) */
  const int wake = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
  std::shared_ptr<DmaReturns> dmaReturns;
  /* ---- Wayland ---- */
  wl_display *dpy = nullptr;
  wl_registry *registry = nullptr;
  zkde_screencast_unstable_v1 *cast = nullptr;
  /* (2.0) the screens, by their names (only looked for with startOutput) */
  struct Out { wl_output *obj = nullptr; std::string name; };
  std::vector<std::unique_ptr<Out>> outs;
  bool wantOuts = false;
  zkde_screencast_stream_unstable_v1 *stream = nullptr;
  std::string uuid;
  std::chrono::steady_clock::time_point createdAt;

  /* ---- PipeWire ---- */
  pw_thread_loop *loop = nullptr;
  pw_context *context = nullptr;
  pw_core *core = nullptr;
  pw_stream *pwStream = nullptr;
  pw_registry *pwRegistry = nullptr;
  spa_hook pwHook{};
  spa_hook pwRegHook{};
  struct Port { uint32_t globalId; uint32_t nodeId; std::string name; };
  std::vector<Port> ports;
  uint64_t objectSerial = 0;
  uint32_t nodeId = 0;
  uint32_t ourNodeId = 0;
  pw_proxy *linkProxy = nullptr;
  bool linkMade = false;
  int fmtW = 0, fmtH = 0;
  WindowCapture::MemoryConsumer memoryConsumer;
  unsigned memoryMaxFps = 0;
  uint32_t preferredW = 1920, preferredH = 1080;
  bool boundedMemoryFormat = false;
  std::atomic<bool> memoryStreamEnded{false};
  std::chrono::steady_clock::time_point memoryFrameAt;
  uint64_t fmtModifier = 0;
  uint32_t fmtFourcc = 0;
  uint64_t frameCount = 0;
  uint64_t invalidBuffers = 0, unchangedBuffers = 0;
  uint64_t dmaBufReuses = 0, memoryBytesCopied = 0, memoryDrops = 0;
  const bool traceCadence = [] {
    const char *value = std::getenv("SHADERHUB_TRACE_CAPTURE_CADENCE");
    return value && std::strcmp(value, "1") == 0;
  }();
  capture_cadence::Tracker cadence;
  bool reportedInvalidFrame = false;
  std::array<std::chrono::steady_clock::time_point, 256> arrivals;
  size_t arrivalCount = 0;
  bool soloMemoria = false;   /* (v1.18) see capture.h */
  std::vector<uint64_t> modificadores;   /* (v1.18) the ones the viewer's card can import */
  std::string fmtName;
  std::string nodeName, nodeSerial, nodeClass, pwState, streamClass = "Stream/Input/Video";
  bool created = false;
  bool pwStarted = false;

  /* ---- frame ---- */
  // Allow an older reader, the latest frame and one write in flight. The limit covers padded 8K BGRA.
  static constexpr size_t kMaxMemoryFrameBytes = 144 * 1024 * 1024;
  using MemorySlots = std::array<CapturedFrame::Memory, 3>;
  const std::shared_ptr<MemorySlots> memorySlots = std::make_shared<MemorySlots>();
  mutable std::mutex mtx;
  CapturedFrame latest;
  struct FrameWatch {
    frame_trace::Boundary boundary;
    frame_trace::Publication first;
  };
  std::array<FrameWatch, frame_trace::EventCount> frameWatches;
  unsigned frameWatchesPending = 0;
  bool shmSeen = false, dmabufSeen = false;
  std::string note;

  ~Impl() {
    closeAll();
    if (wake >= 0) ::close(wake);
  }

  void setNote(const std::string &s) {
    std::lock_guard<std::mutex> g(mtx);
    note = s;
  }

  void closeAll() {
    if (loop) pw_thread_loop_lock(loop);
    if (dmaReturns) dmaReturns->close();
    if (pwStream) {
      pw_stream_destroy(pwStream);
      pwStream = nullptr;
    }
    dmaReturns.reset();
    if (linkProxy) {
      pw_proxy_destroy(linkProxy);
      linkProxy = nullptr;
    }
    if (pwRegistry) {
      pw_proxy_destroy(reinterpret_cast<pw_proxy *>(pwRegistry));
      pwRegistry = nullptr;
    }
    if (core) {
      pw_core_disconnect(core);
      core = nullptr;
    }
    if (loop) {
      pw_thread_loop_unlock(loop);
      pw_thread_loop_stop(loop);
      /* (4.0) The context has a data loop of its own, with an event queue and its wakeup descriptor. It was never
         destroyed, so every closed capture kept both. Full 3D reopens its picture of the desktop about once a second:
         MEASURED on 23 Dec, the viewer gained one of each per second, reached its limit of 1024 descriptors in six
         minutes, the DMA-BUF imports then failed as «out of device memory» and the watchdog restarted the viewer. */
      if (context) {
        pw_context_destroy(context);
        context = nullptr;
      }
      pw_thread_loop_destroy(loop);
      loop = nullptr;
    }
    if (remote >= 0) ::close(std::exchange(remote, -1));
    adapter.reset();
    if (stream) {
      zkde_screencast_stream_unstable_v1_destroy(stream);
      stream = nullptr;
    }
    if (cast) {
      zkde_screencast_unstable_v1_destroy(cast);
      cast = nullptr;
    }
    for (auto &o : outs)
      if (o->obj) wl_output_destroy(o->obj);
    outs.clear();
    if (registry) {
      wl_registry_destroy(registry);
      registry = nullptr;
    }
    /* Start from scratch: the link counter and the previous node were kept, so maybeLink believed there already was a link
       and the new stream never connected. That was the reason the image stayed frozen after a cut (retries that revived
       nothing). pwStarted was missing, and with that flag set the damage was total: readyToConnect() says "I am already
       connected" and connectToNode() never ran again, so the new PipeWire stream was not created even after many retries.
       Measured on 23 Nov: after a minimise and restore, the viewer's counter got stuck at 3361 frames while `ctl capture-rate`
       measured 65.6 fps on the same window; that is, the video was there, what did not exist was our stream. */
    linkMade = false;
    pwStarted = false;
    objectSerial = 0;
    nodeId = 0;
    ourNodeId = 0;
    nodeSerial.clear();
    nodeName.clear();
    nodeClass.clear();
    ports.clear();
    created = false;
    memoryStreamEnded = false;
    wantOuts = false;
    uuid.clear();
    if (dpy) {
      wl_display_disconnect(dpy);
      dpy = nullptr;
    }
    /* PipeWire is stopped. Keep the lifetime counter and import preferences, but release the last frame
       and any metadata that belongs to the old source. */
    CapturedFrame previous;
    std::lock_guard<std::mutex> g(mtx);
    previous = std::move(latest);
    latest = {};
    shmSeen = dmabufSeen = false;
    fmtW = fmtH = 0;
    fmtModifier = fmtFourcc = 0;
    fmtName.clear();
    reportedInvalidFrame = false;
    cadence = {};
    arrivalCount = 0;
    pwState.clear();
    note.clear();
  }

  /* ------- events of KWin's stream (XML order) ------- */
  static void stClosed(void *data, zkde_screencast_stream_unstable_v1 *) {
    auto *s = static_cast<Impl *>(data);
    s->memoryStreamEnded = true;
    s->setNote("el compositor cerró el flujo");
  }
  static void stCreated(void *data, zkde_screencast_stream_unstable_v1 *, uint32_t node) {
    Impl *s = static_cast<Impl *>(data);
    s->nodeId = node;
    s->created = true;
    s->createdAt = std::chrono::steady_clock::now();
  }
  static void stFailed(void *data, zkde_screencast_stream_unstable_v1 *, const char *error) {
    auto *s = static_cast<Impl *>(data);
    s->memoryStreamEnded = true;
    s->setNote("el compositor rechazó el flujo: " + std::string(error ? error : "?"));
  }
  static void stSerial(void *data, zkde_screencast_stream_unstable_v1 *, uint32_t hi, uint32_t lo) {
    Impl *s = static_cast<Impl *>(data);
    s->objectSerial = (static_cast<uint64_t>(hi) << 32) | lo;
  }
  static const zkde_screencast_stream_unstable_v1_listener streamListener;

  /* ------- Wayland registry ------- */
  static void onGlobal(void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t version) {
    Impl *s = static_cast<Impl *>(data);
    if (!s->cast && std::strcmp(iface, "zkde_screencast_unstable_v1") == 0)
      s->cast = static_cast<zkde_screencast_unstable_v1 *>(
          wl_registry_bind(reg, name, &zkde_screencast_unstable_v1_interface, std::min({version, 6u, (uint32_t)zkde_screencast_unstable_v1_interface.version})));
    if (s->wantOuts && version >= 4 && std::strcmp(iface, wl_output_interface.name) == 0) {
      s->outs.push_back(std::make_unique<Out>());
      Out *o = s->outs.back().get();
      o->obj = static_cast<wl_output *>(wl_registry_bind(reg, name, &wl_output_interface, 4));
      static const wl_output_listener l = {[](void *, wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t) {},
                                           [](void *, wl_output *, uint32_t, int32_t, int32_t, int32_t) {},
                                           [](void *, wl_output *) {},
                                           [](void *, wl_output *, int32_t) {},
                                           [](void *d, wl_output *, const char *n) { static_cast<Out *>(d)->name = n ? n : ""; },
                                           [](void *, wl_output *, const char *) {}};
      wl_output_add_listener(o->obj, &l, o);
    }
  }
  static void onGlobalRemove(void *, wl_registry *, uint32_t) {}

  /* ------- PipeWire ------- */
  bool startPipeWire() {
    if (loop) return core != nullptr;
    initPipeWireOnce();
    loop = pw_thread_loop_new("spatialhub-capture", nullptr);
    if (!loop) {
      setNote("no se pudo crear el bucle de PipeWire");
      return false;
    }
    pw_thread_loop_start(loop);
    pw_thread_loop_lock(loop);
    context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0);
    if (context) core = remote >= 0 ? pw_context_connect_fd(context, std::exchange(remote, -1), nullptr, 0)
                                    : pw_context_connect(context, nullptr, 0);
    if (core) {
      pwRegistry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
      static const pw_registry_events re = {PW_VERSION_REGISTRY_EVENTS, &Impl::pwGlobal, &Impl::pwGlobalRemove};
      if (pwRegistry) pw_registry_add_listener(pwRegistry, &pwRegHook, &re, this);
    }
    pw_thread_loop_unlock(loop);
    if (!core) setNote("no hay conexión con el servidor de PipeWire");
    return core != nullptr;
  }

  bool readyToConnect() {
    if (!created || pwStarted) return false;
    {
      std::lock_guard<std::mutex> g(mtx);
      if (!nodeSerial.empty() || !nodeName.empty()) return true;
    }
    return std::chrono::steady_clock::now() - createdAt > std::chrono::milliseconds(600);
  }

  void connectToNode() {
    if (pwStarted || !created) return;
    if (!startPipeWire()) return;
    pw_thread_loop_lock(loop);
    std::string target, targetKind;
    {
      std::lock_guard<std::mutex> g(mtx);
      if (!nodeSerial.empty()) { target = nodeSerial; targetKind = "serial"; }
      else if (!nodeName.empty()) { target = nodeName; targetKind = "nombre"; }
    }
    pw_properties *props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CLASS, streamClass.c_str(),
                                             PW_KEY_MEDIA_CATEGORY, "Playback", PW_KEY_NODE_DONT_RECONNECT, "true",
                                             nullptr);
    if (!target.empty()) pw_properties_set(props, PW_KEY_TARGET_OBJECT, target.c_str());
    pwStream = pw_stream_new(core, hubidentity::kAppId, props);
    if (!pwStream) {
      pw_thread_loop_unlock(loop);
      setNote("no se pudo crear el flujo de PipeWire");
      return;
    }
    if (retainDma && !soloMemoria && !memoryConsumer) {
      dmaReturns = std::make_shared<DmaReturns>();
      dmaReturns->stream = pwStream;
      dmaReturns->loop = pw_thread_loop_get_loop(loop);
      dmaReturns->event = pw_loop_add_event(dmaReturns->loop, DmaReturns::collect, dmaReturns.get());
      if (!dmaReturns->event) {
        dmaReturns.reset();
        soloMemoria = true;
        setNote("DMA-BUF release event unavailable; requesting memory frames");
      }
    }
    /* order: version, destroy, state_changed, control_info, io_changed, param_changed,
       add_buffer, remove_buffer, process, drained, command, trigger_done */
    static const pw_stream_events ev = {PW_VERSION_STREAM_EVENTS,
                                        nullptr,
                                        &Impl::pwStateChanged,
                                        nullptr,
                                        nullptr,
                                        &Impl::pwParamChanged,
                                        &Impl::pwAddBuffer,
                                        &Impl::pwRemoveBuffer,
                                        &Impl::pwProcess,
                                        &Impl::pwDrained,
                                        nullptr,
                                        nullptr};
    pw_stream_add_listener(pwStream, &pwHook, &ev, this);
    const uint32_t tid = target.empty() ? nodeId : PW_ID_ANY;
    /* (v1.18) in memory: the format, stated without a modifier (so the compositor does not send DMA-BUF) */
    uint8_t almacen[1024];
    struct spa_pod_builder pb = SPA_POD_BUILDER_INIT(almacen, sizeof almacen);
    const struct spa_pod *params[1] = {nullptr};
    if (soloMemoria) {
      struct spa_rectangle tam = SPA_RECTANGLE(preferredW, preferredH), tamMin = SPA_RECTANGLE(1, 1), tamMax = SPA_RECTANGLE(16384, 16384);
      struct spa_fraction fr = SPA_FRACTION(60, 1), frMin = SPA_FRACTION(0, 1), frMax = SPA_FRACTION(1000, 1);
      params[0] = (const struct spa_pod *)spa_pod_builder_add_object(
          &pb, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
          SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
          SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
          SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(5, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA,
                                                          SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBA),
          SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&tam, &tamMin, &tamMax),
          SPA_FORMAT_VIDEO_framerate, SPA_POD_CHOICE_RANGE_Fraction(&fr, &frMin, &frMax));
      if (memoryConsumer) {
        spa_pod_builder pbCapped = SPA_POD_BUILDER_INIT(almacen, sizeof almacen);
        const struct spa_fraction zero = SPA_FRACTION(0, 1), limit = SPA_FRACTION(memoryMaxFps, 1);
        params[0] = (const struct spa_pod *)spa_pod_builder_add_object(
            &pbCapped, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
            SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
            SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
            SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(3, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBA),
            SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&tam, &tamMin, &tamMax),
            SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&zero),
            SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_Fraction(&limit));
      }
    }
    /* (v1.18) with modifiers: BGRA and BGRx with the list of those the card imports (mandatory, not fixed: the compositor
       fixes it when allocating) and, behind, the two without a modifier (normal memory) */
    uint8_t almacen2[4096];
    struct spa_pod_builder pb2 = SPA_POD_BUILDER_INIT(almacen2, sizeof almacen2);
    const struct spa_pod *ofertas[4] = {nullptr, nullptr, nullptr, nullptr};
    uint32_t nOfertas = 0;
    if (!soloMemoria && !modificadores.empty()) {
      struct spa_rectangle tam = SPA_RECTANGLE(1920, 1080), tamMin = SPA_RECTANGLE(1, 1), tamMax = SPA_RECTANGLE(16384, 16384);
      struct spa_fraction fr = SPA_FRACTION(60, 1), frMin = SPA_FRACTION(0, 1), frMax = SPA_FRACTION(1000, 1);
      for (int conMod = 1; conMod >= 0; conMod--)
        for (uint32_t fmt : {(uint32_t)SPA_VIDEO_FORMAT_BGRA, (uint32_t)SPA_VIDEO_FORMAT_BGRx}) {
          struct spa_pod_frame f0, f1;
          spa_pod_builder_push_object(&pb2, &f0, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
          spa_pod_builder_add(&pb2, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), 0);
          spa_pod_builder_add(&pb2, SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), 0);
          spa_pod_builder_add(&pb2, SPA_FORMAT_VIDEO_format, SPA_POD_Id(fmt), 0);
          if (conMod) {
            spa_pod_builder_prop(&pb2, SPA_FORMAT_VIDEO_modifier, SPA_POD_PROP_FLAG_MANDATORY | SPA_POD_PROP_FLAG_DONT_FIXATE);
            spa_pod_builder_push_choice(&pb2, &f1, SPA_CHOICE_Enum, 0);
            spa_pod_builder_long(&pb2, (int64_t)modificadores[0]);   /* the preferred one, and then all of them */
            for (uint64_t m : modificadores) spa_pod_builder_long(&pb2, (int64_t)m);
            spa_pod_builder_pop(&pb2, &f1);
          }
          spa_pod_builder_add(&pb2, SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&tam, &tamMin, &tamMax),
                              SPA_FORMAT_VIDEO_framerate, SPA_POD_CHOICE_RANGE_Fraction(&fr, &frMin, &frMax), 0);
          ofertas[nOfertas++] = (const struct spa_pod *)spa_pod_builder_pop(&pb2, &f0);
        }
    }
    const int r = nOfertas ? pw_stream_connect(pwStream, PW_DIRECTION_INPUT, tid, PW_STREAM_FLAG_MAP_BUFFERS, ofertas, nOfertas)
                           : pw_stream_connect(pwStream, PW_DIRECTION_INPUT, tid, PW_STREAM_FLAG_MAP_BUFFERS, soloMemoria ? params : nullptr,
                                               soloMemoria ? 1 : 0);
    pwStarted = (r >= 0);
    if (pwStarted) ourNodeId = pw_stream_get_node_id(pwStream);
    if (r < 0) setNote(std::string("el nodo de captura rechazó la conexión: ") + std::strerror(-r));
    pw_thread_loop_unlock(loop);
  }

  /* PipeWire registry: the compositor's node and the ports that have to be linked */
  static void pwGlobal(void *data, uint32_t id, uint32_t, const char *type, uint32_t, const spa_dict *props) {
    Impl *s = static_cast<Impl *>(data);
    if (!props || !type) return;
    const char *nodeIdProp = spa_dict_lookup(props, "node.id");
    const char *portName = spa_dict_lookup(props, "port.name");
    if (!portName) portName = spa_dict_lookup(props, "port.id");
    std::string t = type;
    if (t.find("Port") != std::string::npos && nodeIdProp && portName) {
      Port p;
      p.globalId = id;
      p.nodeId = static_cast<uint32_t>(std::strtoul(nodeIdProp, nullptr, 10));
      p.name = portName;
      std::lock_guard<std::mutex> g(s->mtx);
      s->ports.push_back(p);
      return;
    }
    if (id != s->nodeId) return;
    std::string info = std::string("nodo ") + t;
    for (uint32_t i = 0; i < props->n_items; ++i) {
      const char *k = props->items[i].key;
      const char *v = props->items[i].value;
      if (!k || !v) continue;
      if (!std::strcmp(k, PW_KEY_MEDIA_CLASS) || !std::strcmp(k, "node.name") ||
          !std::strcmp(k, PW_KEY_OBJECT_SERIAL) || !std::strcmp(k, PW_KEY_MEDIA_NAME))
        info += std::string(" [") + k + "=" + v + "]";
    }
    std::lock_guard<std::mutex> g(s->mtx);
    if (const char *v = spa_dict_lookup(props, "node.name")) s->nodeName = v;
    if (const char *v = spa_dict_lookup(props, PW_KEY_OBJECT_SERIAL)) s->nodeSerial = v;
    if (const char *v = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS)) s->nodeClass = v;
    s->note = info;
  }
  static void pwGlobalRemove(void *, uint32_t) {}

  /* the session manager does not link video streams by itself: the link has to be requested */
  void maybeLink() {
    if (linkMade || !core || !nodeId) return;
    if (ourNodeId == 0 || ourNodeId == PW_ID_ANY) {
      pw_thread_loop_lock(loop);
      ourNodeId = pw_stream_get_node_id(pwStream);
      pw_thread_loop_unlock(loop);
    }
    if (ourNodeId == 0 || ourNodeId == PW_ID_ANY) return;
    uint32_t outPort = 0, inPort = 0;
    {
      std::lock_guard<std::mutex> g(mtx);
      for (const Port &p : ports) {
        if (p.nodeId == nodeId && p.name.compare(0, 6, "output") == 0) outPort = p.globalId;
        if (p.nodeId == ourNodeId && p.name.compare(0, 5, "input") == 0) inPort = p.globalId;
      }
    }
    if (!outPort || !inPort) return;
    char b[16], e[16];
    std::snprintf(b, sizeof b, "%u", outPort);
    std::snprintf(e, sizeof e, "%u", inPort);
    pw_properties *props = pw_properties_new(PW_KEY_LINK_OUTPUT_PORT, b, PW_KEY_LINK_INPUT_PORT, e, nullptr);
    pw_thread_loop_lock(loop);
    linkProxy = static_cast<pw_proxy *>(
        pw_core_create_object(core, "link-factory", PW_TYPE_INTERFACE_Link, 0, &props->dict, 0));
    pw_properties_free(props);
    pw_thread_loop_unlock(loop);
    linkMade = linkProxy != nullptr;
    if (!linkMade) setNote("el servidor de PipeWire rechazó el enlace entre el compositor y nosotros");
  }

  static void pwStateChanged(void *data, pw_stream_state, pw_stream_state state, const char *error) {
    Impl *s = static_cast<Impl *>(data);
    if (state == PW_STREAM_STATE_ERROR) s->memoryStreamEnded = true;
    std::lock_guard<std::mutex> g(s->mtx);
    s->pwState = pw_stream_state_as_string(state);
    if (error) s->note = std::string("error del flujo de PipeWire: ") + error;
  }
  static void pwParamChanged(void *data, uint32_t id, const spa_pod *param) {
    Impl *s = static_cast<Impl *>(data);
    if (!param || id != SPA_PARAM_Format) return;
    spa_video_info_raw vi{};
    if (spa_format_video_raw_parse(param, &vi) < 0) return;
    std::lock_guard<std::mutex> g(s->mtx);
    s->fmtW = static_cast<int>(vi.size.width);
    s->fmtH = static_cast<int>(vi.size.height);
    s->fmtModifier = vi.modifier;
    s->fmtFourcc = drmFourccFor(vi.format);
    s->boundedMemoryFormat = vi.max_framerate.num > 0 && vi.max_framerate.denom > 0 &&
        vi.max_framerate.num <= (uint64_t)s->memoryMaxFps * vi.max_framerate.denom;
    if (s->memoryConsumer && !s->boundedMemoryFormat) s->memoryStreamEnded = true;
    char cc[8];
    const uint32_t f = vi.format;
    if (f >= 0x20202020u && f <= 0x7e7e7e7eu)
      std::snprintf(cc, sizeof cc, "%c%c%c%c", int(f >> 24) & 0xff, int(f >> 16) & 0xff, int(f >> 8) & 0xff,
                    int(f) & 0xff);
    else
      std::snprintf(cc, sizeof cc, "#%u", f);
    s->fmtName = cc;
    std::fprintf(stderr, "[captura] formato del flujo: %s %dx%d modificador 0x%016llx\n", cc, s->fmtW,
                 s->fmtH, (unsigned long long)s->fmtModifier);
    if (s->pwStream && (s->wantOuts || s->traceCadence)) {
      uint8_t store[512];
      struct spa_pod_builder pb = SPA_POD_BUILDER_INIT(store, sizeof store);
      const struct spa_pod *meta[2];
      unsigned count = 0;
      if (s->wantOuts)
        meta[count++] = (const struct spa_pod *)spa_pod_builder_add_object(
            &pb, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_VideoDamage), SPA_PARAM_META_size,
            SPA_POD_CHOICE_RANGE_Int((int)sizeof(struct spa_meta_region) * 16, (int)sizeof(struct spa_meta_region), (int)sizeof(struct spa_meta_region) * 64));
      if (s->traceCadence)
        meta[count++] = (const struct spa_pod *)spa_pod_builder_add_object(
            &pb, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header),
            SPA_PARAM_META_size, SPA_POD_Int((int)sizeof(spa_meta_header)));
      pw_stream_update_params(s->pwStream, meta, count);
    }
  }
  struct DmaBufSlot {
    // Descriptor caching and the lease of a particular frame have independent lifetimes.
    std::shared_ptr<DmaOrigin> origin;
    int64_t sourceFd = -1;
    std::shared_ptr<const CapturedFrame::Buffer> descriptor;
  };

  static bool cacheableDmaBuf(const spa_buffer &buf) {
    if (buf.n_datas != 1) return false;
    const spa_data &plane = buf.datas[0];
    return plane.type == SPA_DATA_DmaBuf && !(plane.flags & SPA_DATA_FLAG_DYNAMIC) && !plane.data;
  }

  static void pwAddBuffer(void *data, pw_buffer *buffer) {
    auto *s = static_cast<Impl *>(data);
    if (!s->memoryConsumer && buffer->buffer && (s->dmaReturns || cacheableDmaBuf(*buffer->buffer))) {
      auto *slot = new DmaBufSlot;
      if (s->dmaReturns) {
        slot->origin = std::make_shared<DmaOrigin>();
        slot->origin->buffer = buffer;
        s->dmaReturns->origins.push_back(slot->origin);
      }
      buffer->user_data = slot;
    }
  }

  static void pwRemoveBuffer(void *data, pw_buffer *buffer) {
    // Snapshots can keep the descriptor open after the stream removes its buffer.
    auto *s = static_cast<Impl *>(data);
    auto *slot = static_cast<DmaBufSlot *>(buffer->user_data);
    if (slot && slot->origin && s->dmaReturns) {
      auto &returns = *s->dmaReturns;
      std::lock_guard<std::mutex> lock(returns.mutex);
      slot->origin->buffer = nullptr;
      returns.origins.erase(std::remove(returns.origins.begin(), returns.origins.end(), slot->origin), returns.origins.end());
    }
    delete slot;
    buffer->user_data = nullptr;
  }
  static void pwDrained(void *data) {
    static_cast<Impl *>(data)->setNote("el flujo de PipeWire se quedó sin datos");
  }
  /* DRM fourcc: the characters go in reverse order to the memory's */
  static uint32_t fourccOf(char a, char b, char c, char d) {
    return static_cast<uint32_t>(static_cast<unsigned char>(a)) |
           (static_cast<uint32_t>(static_cast<unsigned char>(b)) << 8) |
           (static_cast<uint32_t>(static_cast<unsigned char>(c)) << 16) |
           (static_cast<uint32_t>(static_cast<unsigned char>(d)) << 24);
  }
  static uint32_t drmFourccFor(enum spa_video_format f) {
    switch (f) {
      case SPA_VIDEO_FORMAT_BGRA: return fourccOf('X', 'R', '2', '4'); /* memory B,G,R,X */
      case SPA_VIDEO_FORMAT_BGRx: return fourccOf('X', 'R', '2', '4');
      case SPA_VIDEO_FORMAT_RGBA: return fourccOf('X', 'B', '2', '4'); /* memory R,G,B,X */
      case SPA_VIDEO_FORMAT_RGBx: return fourccOf('X', 'B', '2', '4');
      case SPA_VIDEO_FORMAT_xRGB: return fourccOf('X', 'B', 'G', 'R');
      case SPA_VIDEO_FORMAT_xBGR: return fourccOf('X', 'R', 'G', 'B');
      case SPA_VIDEO_FORMAT_ABGR: return fourccOf('A', 'R', '2', '4');
      case SPA_VIDEO_FORMAT_ARGB: return fourccOf('A', 'B', 'G', 'R');
      case SPA_VIDEO_FORMAT_NV12: return fourccOf('N', 'V', '1', '2');
      case SPA_VIDEO_FORMAT_BGR:  return fourccOf('0', '0', 'B', 'A'); /* RGB888 */
      default: return 0;
    }
  }

  std::shared_ptr<const CapturedFrame::Memory> copyMemory(const uint8_t *src, size_t bytes) {
    if (bytes > kMaxMemoryFrameBytes) return {};
    // Only the PipeWire thread claims slots. The last reader releases a lease, including readers from an earlier source.
    for (auto &slot : *memorySlots) {
      if (slot.leased.load(std::memory_order_acquire)) continue;
      if (slot.capacity < bytes) {
        slot.bytes.reset();
        slot.capacity = 0;
        slot.bytes.reset(new (std::nothrow) uint8_t[bytes]);
        if (!slot.bytes) return {};
        slot.capacity = bytes;
      }
      slot.leased.store(true, std::memory_order_relaxed);
      try {
        auto lease = std::shared_ptr<CapturedFrame::Memory>(&slot, [pool = memorySlots](CapturedFrame::Memory *p) {
          p->leased.store(false, std::memory_order_release);
        });
        std::memcpy(slot.bytes.get(), src, bytes);
        slot.size = bytes;
        return lease;
      } catch (const std::bad_alloc &) {
        // The shared_ptr constructor released the lease through its deleter.
        return {};
      }
    }
    return {};
  }

  void publish(CapturedFrame frame, size_t bytes, bool reusedDmaBuf) {
    // Retire the previous lease after unlocking.
    CapturedFrame previous;
    std::lock_guard<std::mutex> g(mtx);
    frame.w = latest.w;
    frame.h = latest.h;
    if (fmtW > 0 && fmtH > 0) {
      frame.w = fmtW;
      frame.h = fmtH;
      if (frame.stride <= 0 && fmtW <= INT32_MAX / 4) frame.stride = fmtW * 4;
    }
    if (frame.w <= 0 && frame.stride > 4 && bytes % static_cast<size_t>(frame.stride) == 0) {
      frame.w = frame.stride / 4;
      frame.h = static_cast<int>(bytes / static_cast<size_t>(frame.stride));
    }
    if (frame.w <= 0 && frame.stride <= 0) {
      const int side = static_cast<int>(std::sqrt(static_cast<double>(bytes / 4)) + 0.5);
      if (static_cast<size_t>(side) * side * 4 == bytes) {
        frame.w = frame.h = side;
        frame.stride = side * 4;
      }
    }
    if (frame.dmabuf) {
      dmabufSeen = true;
      dmaBufReuses += reusedDmaBuf;
    } else {
      shmSeen = true;
      memoryBytesCopied += bytes;
    }
    frame.valid = true;
    frame.sequence = ++frameCount;
    previous = std::move(latest);
    latest = std::move(frame);
    if (wake >= 0) {   /* after the count: a reader that drains and then looks at it misses nothing */
      const uint64_t one = 1;
      [[maybe_unused]] const ssize_t written = ::write(wake, &one, sizeof one);
    }
    if (arrivalCount < arrivals.size() || frameWatchesPending) {
      const auto published = std::chrono::steady_clock::now();
      if (arrivalCount < arrivals.size()) arrivals[arrivalCount++] = published;
      if (frameWatchesPending) {
        const frame_trace::Capture stamp{latest.sequence, latest.processingStartedAt};
        for (unsigned i = 0; i < frameWatches.size(); ++i) {
          auto &watch = frameWatches[i];
          if ((frameWatchesPending & (1u << i)) && watch.boundary.includes(stamp)) {
            watch.first = {stamp, published};
            frameWatchesPending &= ~(1u << i);
          }
        }
      }
    }
  }

  static void pwProcess(void *data) {
    Impl *s = static_cast<Impl *>(data);
    if (!s->pwStream) return;
    pw_buffer *b = pw_stream_dequeue_buffer(s->pwStream);
    if (!b) return;
    spa_buffer *buf = b->buffer;
    if (buf && buf->n_datas > 0) {
      const auto *header = static_cast<const spa_meta_header *>(spa_buffer_find_meta_data(buf, SPA_META_Header, sizeof(spa_meta_header)));
      if (s->traceCadence) {
        const capture_cadence::Sample sample{capture_cadence::Clock::now(), header ? header->pts : -1,
                                             header ? header->seq : 0, header != nullptr};
        if (s->cadence.observe(sample, header && (header->flags & SPA_META_HEADER_FLAG_DISCONT))) {
          const auto &gap = s->cadence.longest;
          std::fprintf(stderr, "[capture cadence] node=%u route=%s longest delivery=%.2f ms paired PTS=%.2f ms seq=%llu..%llu headers=%d/%d\n",
                       s->nodeId, s->wantOuts ? "monitor" : "window", gap.arrivalMs(), gap.sourceMs(),
                       (unsigned long long)gap.first.sequence, (unsigned long long)gap.last.sequence,
                       int(gap.first.hasHeader), int(gap.last.hasHeader));
          s->cadence.reported();
        }
      }
      const spa_chunk *chunk = buf->datas[0].chunk;
      // KWin can deliver metadata updates with no valid image. Keep the previous frame in that case.
      if ((header && (header->flags & (SPA_META_HEADER_FLAG_CORRUPTED | SPA_META_HEADER_FLAG_GAP))) ||
          (chunk && (chunk->flags & (SPA_CHUNK_FLAG_CORRUPTED | SPA_CHUNK_FLAG_EMPTY)))) {
        if (!s->memoryConsumer) {
          std::lock_guard<std::mutex> g(s->mtx);
          ++s->invalidBuffers;
        }
        if (!s->reportedInvalidFrame) {
          s->reportedInvalidFrame = true;
          std::fprintf(stderr, "[captura] PipeWire marked a frame invalid; keeping the last usable image\n");
        }
        pw_stream_queue_buffer(s->pwStream, b);
        return;
      }
    }
    if (s->memoryConsumer) {
      if (s->boundedMemoryFormat && buf && buf->n_datas == 1) {
        const spa_data &d = buf->datas[0];
        const auto now = std::chrono::steady_clock::now();
        if (d.data && d.chunk && s->fmtW > 0 && s->fmtH > 0 &&
            d.chunk->stride >= (int64_t)s->fmtW * 4 &&
            d.chunk->offset <= d.maxsize &&
            (uint64_t)d.chunk->stride * (s->fmtH - 1u) + 4ull * s->fmtW <=
                std::min(d.chunk->size, d.maxsize - d.chunk->offset) &&
            now - s->memoryFrameAt >= std::chrono::milliseconds(1000) / s->memoryMaxFps) {
          s->memoryFrameAt = now;
          s->memoryConsumer(static_cast<const uint8_t *>(d.data) + d.chunk->offset,
                            s->fmtW, s->fmtH, d.chunk->stride, s->fmtFourcc);
        }
      }
      pw_stream_queue_buffer(s->pwStream, b);
      return;
    }
    /* (2.0) a whole screen's frames come also when only our own window, which is not in them, was drawn: with nothing changed in them. Taking
       them as new, the viewer and the compositor fed each other: MEASURED on 1 Dec in a separate KWin 6.8, with nothing moving on the
       desktop, 60 frames per second, 1163 of 1164 of them without changes */
    if (buf && s->wantOuts && s->latest.valid)
      if (struct spa_meta *m = spa_buffer_find_meta(buf, SPA_META_VideoDamage)) {
        struct spa_meta_region *r;
        bool changed = false;
        spa_meta_for_each(r, m) {
          if (!spa_meta_region_is_valid(r)) break;
          changed = true;
        }
        if (!changed) {
          {
            std::lock_guard<std::mutex> g(s->mtx);
            ++s->unchangedBuffers;
          }
          pw_stream_queue_buffer(s->pwStream, b);
          return;
        }
      }
    bool published = false;
    bool memoryDropped = false;
    bool held = false;
    if (buf && buf->n_datas > 0) {
      if (buf->n_datas > 1) {
        static int avisan = 3;
        if (avisan-- > 0)
          std::fprintf(stderr, "[captura] el fotograma trae %u planos (no es RGBA directo)\n", buf->n_datas);
      }
      CapturedFrame frame;
      frame.processingStartedAt = std::chrono::steady_clock::now();
      const spa_data &d = buf->datas[0];
      size_t bytes = d.chunk && d.chunk->size ? d.chunk->size : d.maxsize;
      frame.stride = d.chunk ? d.chunk->stride : 0;
      bool reusedDmaBuf = false;
      auto *slot = static_cast<DmaBufSlot *>(b->user_data);
      const bool cacheDescriptor = slot && cacheableDmaBuf(*buf);
      if (slot && (!cacheDescriptor || slot->sourceFd != d.fd))
        slot->descriptor.reset();
      if (d.data) {
        const size_t offset = d.chunk ? d.chunk->offset : 0;
        if (offset < d.maxsize) {
          const size_t available = d.maxsize - offset;
          if (!d.chunk || !d.chunk->size) bytes = available;
          if (bytes <= available) {
            frame.memory = s->copyMemory(static_cast<const uint8_t *>(d.data) + offset, bytes);
            memoryDropped = !frame.memory;
          }
        }
      } else if (d.fd >= 0) {
        if (slot && slot->descriptor) {
          frame.buffer = slot->descriptor;
          reusedDmaBuf = true;
        } else {
          const int own = fcntl(d.fd, F_DUPFD_CLOEXEC, 0);
          if (own >= 0) {
            frame.buffer = std::make_shared<const CapturedFrame::Buffer>(own);
            if (cacheDescriptor) {
              slot->sourceFd = d.fd;
              slot->descriptor = frame.buffer;
            }
          }
        }
        if (frame.buffer && s->dmaReturns) {
          if (!slot || !slot->origin) frame.buffer.reset();
          else {
            frame.dmaLease_ = std::make_shared<DmaSnapshotLease>(s->dmaReturns, slot->origin);
            held = true;
          }
        }
        if (frame.buffer) {
          frame.dmabuf = true;
          frame.fd = frame.buffer->fd;
          frame.offset = static_cast<int>(d.mapoffset);
        }
      }
      if (frame.memory || frame.buffer) {
        frame.modifier = s->fmtModifier;
        frame.fourcc = s->fmtFourcc;
        s->publish(std::move(frame), bytes, reusedDmaBuf);
        published = true;
      }
    }
    if (!published) {
      std::lock_guard<std::mutex> g(s->mtx);
      if (memoryDropped) ++s->memoryDrops;
      else ++s->invalidBuffers;
    }
    if (!held) pw_stream_queue_buffer(s->pwStream, b);
  }
};

/* (2.0) `serial` is of version 6: only with an XML that has it (and the screencast is asked for no more than its version) */
const zkde_screencast_stream_unstable_v1_listener WindowCapture::Impl::streamListener = {
    &Impl::stClosed,
    &Impl::stCreated,
    &Impl::stFailed,
#ifdef ZKDE_SCREENCAST_STREAM_UNSTABLE_V1_SERIAL_SINCE_VERSION
    &Impl::stSerial,
#endif
};

/* ---------------- public API ---------------- */

WindowCapture::WindowCapture(bool retainDma) : d(new Impl(retainDma)) {}
WindowCapture::~WindowCapture() = default;

bool WindowCapture::start(const std::string &uuid, std::string *err) {
  if (running()) stop();
  err_.clear();
  d->uuid = uuid;
  d->dpy = wl_display_connect(nullptr);
  if (!d->dpy) {
    err_ = "no se pudo conectar con el compositor";
    if (err) *err = err_;
    return false;
  }
  d->registry = wl_display_get_registry(d->dpy);
  static const wl_registry_listener rl = {&Impl::onGlobal, &Impl::onGlobalRemove};
  wl_registry_add_listener(d->registry, &rl, d.get());
  wl_display_roundtrip(d->dpy);
  if (!d->cast) {
    if (d->alternate(SHD_CAPTURE_WINDOW, uuid)) return true;
    stop();
    err_ = "No authorized window stream from KWin or a desktop adapter";
    if (err) *err = err_;
    return false;
  }
  d->stream = zkde_screencast_unstable_v1_stream_window(d->cast, uuid.c_str(),
                                                        ZKDE_SCREENCAST_UNSTABLE_V1_POINTER_HIDDEN);
  zkde_screencast_stream_unstable_v1_add_listener(d->stream, &Impl::streamListener, d.get());
  wl_display_flush(d->dpy);
  return true;
}

bool WindowCapture::startOutput(const std::string &connector, std::string *err) {
  if (running()) stop();
  err_.clear();
  d->wantOuts = true;
  const auto fail = [&](const std::string &why) {
    stop();
    err_ = why;
    if (err) *err = why;
    return false;
  };
  d->dpy = wl_display_connect(nullptr);
  if (!d->dpy) return fail("no compositor to connect to");
  d->registry = wl_display_get_registry(d->dpy);
  static const wl_registry_listener rl = {&Impl::onGlobal, &Impl::onGlobalRemove};
  wl_registry_add_listener(d->registry, &rl, d.get());
  wl_display_roundtrip(d->dpy);
  wl_display_roundtrip(d->dpy);   /* the screens' names */
  if (!d->cast) {
    if (d->alternate(SHD_CAPTURE_OUTPUT, connector)) return true;
    return fail("No authorized output stream from KWin or a desktop adapter");
  }
  wl_output *out = nullptr;
  for (const auto &o : d->outs)
    if (o->name == connector) out = o->obj;
  if (!out) return fail("no screen is called " + connector);
  d->stream = zkde_screencast_unstable_v1_stream_output(d->cast, out, ZKDE_SCREENCAST_UNSTABLE_V1_POINTER_HIDDEN);
  zkde_screencast_stream_unstable_v1_add_listener(d->stream, &Impl::streamListener, d.get());
  wl_display_flush(d->dpy);
  return true;
}

void WindowCapture::setStreamClass(const std::string &pwClass) { d->streamClass = pwClass; }

void WindowCapture::preferSize(int w, int h) {
  if (w > 0 && h > 0) d->preferredW = (uint32_t)w, d->preferredH = (uint32_t)h;
}

void WindowCapture::setMemoryConsumer(unsigned maxFps, MemoryConsumer consumer) {
  d->memoryMaxFps = std::max(1u, maxFps);
  d->memoryConsumer = std::move(consumer);
  d->soloMemoria = true;
}

void WindowCapture::stop() {
  if (beforeStop_) beforeStop_();
  d->closeAll();
}

bool WindowCapture::running() const { return d->dpy != nullptr; }

int WindowCapture::fd() const { return d->adapter ? d->adapter.fd() : d->dpy ? wl_display_get_fd(d->dpy) : -1; }

void WindowCapture::pump() {
  if (!d->dpy) return;
  if (d->adapter && (d->adapter.dispatch(0) < 0 || d->memoryStreamEnded.load())) { stop(); return; }
  /* non-blocking pattern: reserve the read, flush what goes out, see whether there is incoming data and only then read it
     (the frame comes through PipeWire) */
  while (wl_display_prepare_read(d->dpy) != 0)
    if (wl_display_dispatch_pending(d->dpy) < 0) { stop(); return; }
  wl_display_flush(d->dpy);
  struct pollfd pfd{wl_display_get_fd(d->dpy), POLLIN, 0};
  if (poll(&pfd, 1, 0) > 0)
    wl_display_read_events(d->dpy);
  else
    wl_display_cancel_read(d->dpy);
  while (wl_display_dispatch_pending(d->dpy) > 0) { /* drain */ }
  if (d->memoryConsumer && d->memoryStreamEnded.load()) { stop(); return; }
  if (d->readyToConnect()) d->connectToNode();
  if (d->pwStarted) d->maybeLink();
}

bool WindowCapture::streamCreated() const { return d->created; }

bool WindowCapture::framesFlowing() const {
  return currentFrameCount() != 0;
}

uint64_t WindowCapture::frameCount() const {
  std::lock_guard<std::mutex> g(d->mtx);
  return d->frameCount;
}

uint64_t WindowCapture::currentFrameCount() const {
  std::lock_guard<std::mutex> g(d->mtx);
  return d->latest.sequence;
}

int WindowCapture::wakeFd() const { return d->wake; }

void WindowCapture::drainWake() {
  if (d->wake < 0) return;
  uint64_t n = 0;   /* one read empties an eventfd that is not a semaphore */
  [[maybe_unused]] const ssize_t got = ::read(d->wake, &n, sizeof n);
}

frame_trace::Boundary WindowCapture::armFrameTrace(frame_trace::Event event, frame_trace::Time start,
                                                  frame_trace::Publication *previous) {
  std::lock_guard<std::mutex> g(d->mtx);
  auto &watch = d->frameWatches[event];
  if (previous) *previous = watch.first;
  watch = {{start, d->frameCount}, {}};
  d->frameWatchesPending |= 1u << event;
  return watch.boundary;
}

frame_trace::Publication WindowCapture::finishFrameTrace(frame_trace::Event event) {
  std::lock_guard<std::mutex> g(d->mtx);
  d->frameWatchesPending &= ~(1u << event);
  return d->frameWatches[event].first;
}

WindowCapture::BufferCounts WindowCapture::bufferCounts() const {
  std::lock_guard<std::mutex> g(d->mtx);
  return {d->frameCount + d->invalidBuffers + d->unchangedBuffers + d->memoryDrops, d->frameCount,
          d->invalidBuffers, d->unchangedBuffers, d->dmaBufReuses, d->memoryBytesCopied, d->memoryDrops};
}

void WindowCapture::takeArrivals(std::vector<double> &ago) {
  ago.clear();
  std::lock_guard<std::mutex> g(d->mtx);
  if (!d->arrivalCount) return;
  const auto now = std::chrono::steady_clock::now();
  for (size_t i = 0; i < d->arrivalCount; ++i)
    ago.push_back(std::chrono::duration<double>(now - d->arrivals[i]).count());
  d->arrivalCount = 0;
}

bool WindowCapture::nudge() {
  if (!d->pwStarted || !d->pwStream || !d->loop) return false;
  pw_thread_loop_lock(d->loop);
  const bool ok = pw_stream_set_active(d->pwStream, false) >= 0 && pw_stream_set_active(d->pwStream, true) >= 0;
  pw_thread_loop_unlock(d->loop);
  return ok;
}

bool WindowCapture::dmabufOnly() const {
  std::lock_guard<std::mutex> g(d->mtx);
  return d->dmabufSeen && !d->shmSeen;
}

bool WindowCapture::copyFrame(std::vector<uint8_t> &out, int &w, int &h, int &stride) {
  CapturedFrame frame;
  {
    std::lock_guard<std::mutex> g(d->mtx);
    frame = d->latest;
    if (!frame.memory) {
      if (frame.dmabuf && d->note.empty())
        d->note = "los fotogramas llegan en DMA-BUF: hay que usarlos en la GPU (ctl capture-gl)";
      return false;
    }
  }
  const uint8_t *pixels = frame.memory->bytes.get();
  out.assign(pixels, pixels + frame.memory->size);
  w = frame.w;
  h = frame.h;
  stride = frame.stride;
  return true;
}

void WindowCapture::soloMemoria(bool si) { d->soloMemoria = si; }
void WindowCapture::modificadores(const std::vector<uint64_t> &lista) { d->modificadores = lista; }

bool WindowCapture::conCuadro(const std::function<void(const uint8_t *, int, int, int, uint32_t)> &f) {
  CapturedFrame frame;
  return lastFrame(frame) && frame.withPixels(f);
}

bool CapturedFrame::withPixels(const std::function<void(const uint8_t *, int, int, int, uint32_t)> &f) const {
  auto pixels = memory;
  if (!pixels || w <= 0 || h <= 0 || stride < int64_t(w) * 4 ||
      pixels->size < static_cast<uint64_t>(stride) * h)
    return false;
  f(pixels->bytes.get(), w, h, stride, fourcc);
  return true;
}

bool WindowCapture::lastFrame(CapturedFrame &out) const {
  CapturedFrame frame;
  {
    std::lock_guard<std::mutex> g(d->mtx);
    frame = d->latest;
  }
  out = std::move(frame);
  return out.valid;
}

void WindowCapture::releaseDma(uint64_t sequence) {
  std::shared_ptr<const void> done;
  std::lock_guard<std::mutex> lock(d->mtx);
  if (d->latest.sequence == sequence && d->latest.dmaLease_) {
    done = std::move(d->latest.dmaLease_);
    d->latest.buffer.reset();
    d->latest.fd = -1;
  }
}

std::string WindowCapture::stateText() const {
  std::lock_guard<std::mutex> g(d->mtx);
  std::string s = d->pwState.empty() ? "sin estado" : d->pwState;
  if (!d->note.empty()) s += " · " + d->note;
  return s;
}

std::string WindowCapture::describe() const {
  std::lock_guard<std::mutex> g(d->mtx);
  std::string s = "nodo PipeWire: " + std::to_string(d->nodeId);
  s += d->created ? " (creado)" : " (esperando)";
  if (!d->nodeClass.empty()) s += " clase " + d->nodeClass;
  if (!d->nodeName.empty()) s += " nombre " + d->nodeName;
  if (!d->nodeSerial.empty()) s += " serial " + d->nodeSerial;
  s += d->pwStarted ? ", flujo conectado" : ", flujo sin conectar";
  if (!d->pwState.empty()) s += " (" + d->pwState + ")";
  if (d->linkMade) s += ", enlazado";
  else s += ", sin enlazar";
  s += " | nuestro nodo " + std::to_string(d->ourNodeId) + ", puertos vistos " + std::to_string(d->ports.size());
  for (const Impl::Port &p : d->ports)
    if (p.nodeId == d->nodeId || p.nodeId == d->ourNodeId)
      s += " [" + p.name + "@" + std::to_string(p.nodeId) + "=" + std::to_string(p.globalId) + "]";
  if (!d->fmtName.empty()) s += ", formato " + d->fmtName + " " + std::to_string(d->fmtW) + "x" + std::to_string(d->fmtH);
  {
    char buf[160];
    std::snprintf(buf, sizeof buf, ", modificador 0x%llx, cuatrocc %c%c%c%c, paso %d",
                  static_cast<unsigned long long>(d->fmtModifier),
                  static_cast<char>(d->fmtFourcc & 0xff), static_cast<char>((d->fmtFourcc >> 8) & 0xff),
                  static_cast<char>((d->fmtFourcc >> 16) & 0xff), static_cast<char>((d->fmtFourcc >> 24) & 0xff),
                  d->latest.stride);
    s += buf;
  }
  if (d->shmSeen)
    s += ", en memoria compartida " + std::to_string(d->latest.w) + "x" + std::to_string(d->latest.h) + " paso " +
         std::to_string(d->latest.stride);
  if (d->dmabufSeen) s += ", en dmabuf";
  if (d->latest.memory) s += ", último fotograma " + std::to_string(d->latest.memory->size) + " bytes";
  if (!d->note.empty()) s += " | " + d->note;
  return s;
}
