#pragma once
/* net_process.h — (3.2.40) the depth network in a process of its own, and when.

   WHAT IT COMES FROM. Rodolfo, 12 Dec 2026, an hour after 3.2.38 sent the network's heavy part to the viewer's own card (the
   RTX 5080, so that the RTX 4090 is left to the game): «se puso en modo 3d sbs». The viewer had said
     [E:onnxruntime … cudnn_fe_call.cc:39] execute(…) failed with message: cuKernelSetAttribute returned error invalid
     argument (1) … CUDNN_STATUS_EXECUTION_FAILED_CUDA_DRIVER … while running Attention node. Name:'attn_fused_0'
   and, as after any failed session, opened no other in that process: no converter, so the game's remembered «video normal a
   3D» fell to side by side.

   MEASURED that day, in a KWin of its own, the real viewer over a test window, driver 620.85.02, ONNX Runtime 1.29, cuDNN 9.28:
     viewer on   module   network on   model                           result
     RTX 4090    loaded   RTX 4090     mde_large.onnx                  opens, 17.2 ms a map
     RTX 5080    loaded   RTX 5080     mde_large.onnx                  FAILS as above
     RTX 5080    none     RTX 5080     mde_large.onnx                  opens
     RTX 5080    loaded   RTX 5080     depth_anything_v2_small.onnx    opens
   and `spatialhub depthmap` (another process) on the RTX 5080 with mde_large.onnx, while the real viewer had the module's
   device on that card: 13.4 ms a map. So it takes three things in ONE process: the neural plugin's viewer module, which has the
   viewer's device made with VK_NV_cuda_kernel_launch on; the network on that same card; and a network whose attention is one of
   cuDNN's kernels compiled at run time (mde_large.onnx has 12 Attention nodes; ours has Softmax). Neither side is ours to mend.

   WHAT IS DONE. A network that would open on the card of a device carrying those kernel launches opens in a process of its own
   (`spatialhub net-worker`, started and ended by DepthNet): the same network on the same card, beside the module instead of
   inside its process. The frame goes in and the map comes out through memory both map; a byte each way says «go» and «done».
   A network that fails there fails in that process, and the viewer can still open another: no session is «burnt».

   Pure: no ONNX Runtime, no Vulkan. tools/test_net_process.cpp walks it; DepthNet (depth.cpp) does the rest. */
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

namespace netproc {

/* ------------------------------------------------------------------------------------------------------- when */

enum class Why {
  InProcess,       /* as always */
  Said,            /* SPATIALHUB_NET_PROCESS=1: every network on a card (the tests') */
  SaidNot,         /* SPATIALHUB_NET_PROCESS=0: never */
  BesideKernels,   /* the card is one of a device of this process that has CUDA kernel launches on */
  AfterRefusal,    /* a network of this process was already refused in a process of its own: the next ones open there too */
  AfterBurn        /* (3.2.42) a session already failed INSIDE this process, which opens no other: a fresh process still can */
};

struct Decision {
  bool own = false;
  Why why = Why::InProcess;
};

/* `said`: SPATIALHUB_NET_PROCESS, or null. `onCard`: the network opens on a card and not on the CPU. `besideKernels`: that card
   is in the list the viewer gave (DepthNet::ownProcessOn). `afterRefusal`: a worker of this process already said no to a
   network; the viewer goes on to another card or another network (its ladder), and one of THOSE failing inside the viewer
   would leave it unable to open any (MEASURED 12 Dec 2026: refused on the viewer's card, tried «GPU 1» in the viewer, which
   failed, and ours was then not even tried). `burnt`: (3.2.42) a session already failed inside this process, which then opens
   no other (DepthNet::quemada: another one used to abort inside ONNX Runtime); on a card or on the CPU, a fresh process is the
   way left. `worker`: this IS the network's process */
inline Decision decide(const char *said, bool onCard, bool besideKernels, bool afterRefusal, bool burnt, bool worker) {
  Decision d;
  if (worker) return d;
  if (said && said[0] == '0') {
    d.why = Why::SaidNot;
    return d;
  }
  if (burnt) {
    d.own = true, d.why = Why::AfterBurn;
    return d;
  }
  if (!onCard) return d;
  if (said && said[0] == '1') {
    d.own = true, d.why = Why::Said;
    return d;
  }
  if (besideKernels) d.own = true, d.why = Why::BesideKernels;
  else if (afterRefusal) d.own = true, d.why = Why::AfterRefusal;
  return d;
}

inline const char *text(Why w) {
  switch (w) {
    case Why::Said: return "SPATIALHUB_NET_PROCESS=1";
    case Why::SaidNot: return "SPATIALHUB_NET_PROCESS=0";
    case Why::BesideKernels:
      return "the viewer's device on that card carries the neural plugin's CUDA kernels, and a network with kernels compiled at run "
             "time fails beside them in one process";
    case Why::AfterRefusal:
      return "a network was just refused in a process of its own: this one opens there too, so that one more failure still leaves "
             "the viewer able to try another";
    case Why::AfterBurn:
      return "a session already failed inside the viewer, which opens no other: a process of its own still can";
    default: return "";
  }
}

/* the Vulkan extension that makes a device one the network does not share a process with */
inline bool isKernelLaunch(const std::string &extension) { return extension == "VK_NV_cuda_kernel_launch"; }

/* ------------------------------------------------------------------------------------------- the shared memory */

constexpr uint32_t kMagic = 0x574e4853u;   /* "SHNW" */
constexpr uint32_t kVersion = 1u;
constexpr uint64_t kHeaderBytes = 4096u;
/* (3.2.42) as large as a model's own fixed input may be: in the viewer's process `abrir` takes it unbounded, and a network that
   opens there must not be refused here only for its size */
constexpr int kMaxSide = 4096;
constexpr uint64_t kMaxInputFloats = 1ull << 29;    /* 2 GiB of input; a video network's window at 4096 x 4096 would pass it */
constexpr uint64_t kMaxOutputFloats = 1ull << 29;
constexpr int kMaxWindow = 64;             /* frames a video network looks at at once (Video Depth Anything: 32) */

/* Header::state, written by the worker */
constexpr int32_t kStarting = 0, kReady = 1, kFailed = 2;

/* the bytes each way on the control socket */
constexpr char kGo = 'G';       /* viewer: the input is in place, run it */
constexpr char kDone = 'D';     /* worker: the output is in place */
constexpr char kError = 'E';    /* worker: this run failed, `error` says why; the session lives */
constexpr char kIsReady = 'R';  /* worker: the session is open, the header says with what */
constexpr char kNoSession = 'F';/* worker: no session, `error` says why; it ends */

struct Header {
  uint32_t magic, version;
  /* written by the worker before kIsReady */
  int32_t state;
  int32_t gpu;            /* the engine's number it opened on; -1 = the CPU */
  int32_t inW, inH;       /* the network's input */
  int32_t window;         /* frames it looks at at once; 0 = one */
  int32_t pad0;
  uint64_t inFloats;      /* the input's size: max(1, window) * 3 * inW * inH */
  uint64_t outCapacity;   /* floats the output area holds */
  uint64_t total;         /* the whole region, in bytes */
  char device[16];        /* "NVIDIA", "AMD", "DirectML" (Windows), "CPU" */
  char model[1024];       /* the file it opened (on the CPU the FP16 one becomes the FP32) */
  /* written by the worker after each run */
  int32_t outDims;
  int32_t pad1;
  int64_t outShape[8];
  uint64_t outFloats;
  char error[1024];       /* of the session (kNoSession) or of the last run (kError) */
};
static_assert(sizeof(Header) <= kHeaderBytes, "the header fits its page");

/* (Windows) There is no control socket: two events say «look» each way and this says what, at the end of the header's page.
   The viewer writes `toWorker` (kGo, kStop) and the worker `toViewer` (kIsReady, kNoSession, kDone, kError) before setting its
   event. On Linux the socket carries the same bytes and this stays unused */
constexpr char kStop = 'S';     /* (Windows) viewer: let go and end; on Linux, closing the socket says it */
struct Mailbox {
  std::atomic<int32_t> toWorker, toViewer;
};
constexpr uint64_t kMailboxOffset = kHeaderBytes - 64;
static_assert(sizeof(Header) <= kMailboxOffset && sizeof(Mailbox) <= 64, "the mailbox fits after the header");
inline Mailbox *mailbox(void *headerPage) {
  return reinterpret_cast<Mailbox *>(static_cast<uint8_t *>(headerPage) + kMailboxOffset);
}
/* (Windows) A section cannot grow as the memfd does: it is reserved at this size and committed as far as the worker needs
   (SEC_RESERVE). A network that needs more opens in the viewer's process, as one that answers larger than this build carries */
constexpr uint64_t kWindowsSectionBytes = 512ull << 20;

/* the input area: one frame, or a video network's whole window */
inline uint64_t inputFloats(int inW, int inH, int window) {
  return (uint64_t)(window > 0 ? window : 1) * 3u * (uint64_t)(inW > 0 ? inW : 0) * (uint64_t)(inH > 0 ? inH : 0);
}
inline bool plausible(int inW, int inH, int window) {
  return inW >= 14 && inH >= 14 && inW <= kMaxSide && inH <= kMaxSide && window >= 0 && window <= kMaxWindow &&
         inputFloats(inW, inH, window) <= kMaxInputFloats;
}
/* The least output area: these networks answer one map a frame at the input's size, or smaller, and twice that is left. The
   worker makes it larger when the network's first answer is (outputFor) */
inline uint64_t outputCapacity(int inW, int inH, int window) {
  return 2u * (uint64_t)(window > 0 ? window : 1) * (uint64_t)(inW > 0 ? inW : 0) * (uint64_t)(inH > 0 ? inH : 0);
}
/* (3.2.42) the area for a network whose answer measured `answered` floats: the least one, or that answer with room to spare.
   0 = it does not fit any area this build carries */
inline uint64_t outputFor(int inW, int inH, int window, uint64_t answered) {
  const uint64_t least = outputCapacity(inW, inH, window), want = answered > least ? answered + answered / 4u : least;
  return want <= kMaxOutputFloats ? want : 0;
}
inline uint64_t roundPage(uint64_t v) { return (v + 4095u) / 4096u * 4096u; }
inline uint64_t inputOffset() { return kHeaderBytes; }
inline uint64_t outputOffset(int inW, int inH, int window) { return kHeaderBytes + roundPage(inputFloats(inW, inH, window) * sizeof(float)); }
inline uint64_t totalBytes(int inW, int inH, int window, uint64_t outCapacity) {
  return outputOffset(inW, inH, window) + roundPage(outCapacity * sizeof(float));
}

/* what the viewer checks of a header it did not write before it maps the rest */
inline bool readyHeaderOk(const Header &h, uint64_t fileBytes) {
  if (h.magic != kMagic || h.version != kVersion || h.state != kReady) return false;
  if (!plausible(h.inW, h.inH, h.window)) return false;
  if (h.inFloats != inputFloats(h.inW, h.inH, h.window)) return false;
  if (h.outCapacity < outputCapacity(h.inW, h.inH, h.window) || h.outCapacity > kMaxOutputFloats) return false;
  return h.total == totalBytes(h.inW, h.inH, h.window, h.outCapacity) && fileBytes >= h.total;
}
/* and of an answer: its count is what its shape says, and it fits */
inline bool answerOk(const Header &h) {
  if (h.outFloats == 0 || h.outFloats > h.outCapacity || h.outDims < 0 || h.outDims > 8) return false;
  uint64_t n = 1;
  for (int i = 0; i < h.outDims; i++) {
    if (h.outShape[i] <= 0 || (uint64_t)h.outShape[i] > h.outCapacity) return false;
    n *= (uint64_t)h.outShape[i];
    if (n > h.outCapacity) return false;
  }
  return h.outDims == 0 || n == h.outFloats;
}

inline void put(char *to, size_t room, const std::string &text) {
  const size_t n = text.size() < room - 1 ? text.size() : room - 1;
  std::memcpy(to, text.data(), n);
  to[n] = 0;
}
inline std::string get(const char *from, size_t room) { return std::string(from, strnlen(from, room)); }

}  // namespace netproc
