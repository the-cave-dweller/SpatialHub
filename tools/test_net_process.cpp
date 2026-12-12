/* test_net_process.cpp — (3.2.40) src/net_process.h: when the depth network opens in a process of its own, and the memory it
   shares with the viewer. No ONNX Runtime, no Vulkan, no card: tools/test_net_process.sh builds and runs it. What the two
   processes do with it for real is walked by tools/test_net_worker.sh, with the program and a card. */
#include <cstdio>

#include "../src/net_process.h"

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                              \
  do {                                                                        \
    g_checks++;                                                               \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

using netproc::Header;
using netproc::Why;

static Header ready(int inW, int inH, int window) {
  Header h{};
  h.magic = netproc::kMagic, h.version = netproc::kVersion, h.state = netproc::kReady;
  h.inW = inW, h.inH = inH, h.window = window;
  h.inFloats = netproc::inputFloats(inW, inH, window), h.outCapacity = netproc::outputCapacity(inW, inH, window);
  h.total = netproc::totalBytes(inW, inH, window, h.outCapacity);
  return h;
}

int main() {
  {   /* 12 Dec 2026: the viewer's device on the RTX 5080 carries the plugin's kernel launches and the network goes to that card */
    const netproc::Decision d = netproc::decide(nullptr, true, true, false, false, false);
    CHECK(d.own && d.why == Why::BesideKernels);
    CHECK(netproc::text(d.why)[0] != 0);
    /* the network on the other card, or the viewer without the plugin: as always */
    CHECK(!netproc::decide(nullptr, true, false, false, false, false).own);
    CHECK(netproc::decide(nullptr, true, false, false, false, false).why == Why::InProcess);
    /* on the CPU there is no card to share */
    CHECK(!netproc::decide(nullptr, false, true, false, false, false).own);
    CHECK(!netproc::decide("1", false, true, false, false, false).own);
    CHECK(!netproc::decide(nullptr, false, false, true, false, false).own);
    /* the network's process never starts another: its own network opens in it */
    CHECK(!netproc::decide(nullptr, true, true, false, false, true).own);
    CHECK(!netproc::decide("1", true, true, true, false, true).own);
    /* said outright, either way */
    CHECK(netproc::decide("1", true, false, false, false, false).own && netproc::decide("1", true, false, false, false, false).why == Why::Said);
    CHECK(!netproc::decide("0", true, true, false, false, false).own && netproc::decide("0", true, true, false, false, false).why == Why::SaidNot);
    CHECK(!netproc::decide("0", true, true, true, false, false).own);   /* «never» holds after a refusal too */
    CHECK(netproc::decide("", true, true, false, false, false).own);     /* an empty variable says nothing */
    CHECK(!netproc::decide("", true, false, false, false, false).own);
  }
  {   /* that afternoon's ladder: refused in a worker on the viewer's card, the viewer goes on to «GPU 1» and then to ours. The
         other card is not beside any kernels, but the next attempts stay out of the viewer's process all the same */
    const netproc::Decision next = netproc::decide(nullptr, true, false, true, false, false);
    CHECK(next.own && next.why == Why::AfterRefusal);
    CHECK(netproc::text(next.why)[0] != 0);
    /* beside the kernels that reason stands, refused before or not */
    CHECK(netproc::decide(nullptr, true, true, true, false, false).why == Why::BesideKernels);
  }
  {   /* (3.2.42) a session already failed inside the viewer: a fresh process, on a card or on the CPU, unless said never */
    const netproc::Decision b = netproc::decide(nullptr, true, false, false, true, false);
    CHECK(b.own && b.why == Why::AfterBurn && netproc::text(b.why)[0] != 0);
    CHECK(netproc::decide(nullptr, false, false, false, true, false).own);      /* the CPU too: another session there aborted */
    CHECK(!netproc::decide("0", true, true, true, true, false).own);
    CHECK(!netproc::decide(nullptr, true, true, true, true, true).own);         /* never from the worker itself */
  }
  {   /* only the kernel launches make a device one the network leaves */
    CHECK(netproc::isKernelLaunch("VK_NV_cuda_kernel_launch"));
    CHECK(!netproc::isKernelLaunch("VK_KHR_cooperative_matrix"));
    CHECK(!netproc::isKernelLaunch("VK_KHR_swapchain"));
    CHECK(!netproc::isKernelLaunch(""));
  }
  {   /* the image networks: 518 x 518 in, a map of 518 x 518 out */
    CHECK(netproc::inputFloats(518, 518, 0) == 3ull * 518 * 518);
    CHECK(netproc::outputCapacity(518, 518, 0) == 2ull * 518 * 518);
    CHECK(netproc::inputOffset() == 4096);
    CHECK(netproc::outputOffset(518, 518, 0) % 4096 == 0);
    CHECK(netproc::outputOffset(518, 518, 0) >= 4096 + 3ull * 518 * 518 * 4);
    CHECK(netproc::totalBytes(518, 518, 0, netproc::outputCapacity(518, 518, 0)) % 4096 == 0);
    CHECK(netproc::totalBytes(518, 518, 0, netproc::outputCapacity(518, 518, 0)) >= netproc::outputOffset(518, 518, 0) + 2ull * 518 * 518 * 4);
    /* the video network: 32 frames of 504 x 280 in, 32 maps out */
    CHECK(netproc::inputFloats(504, 280, 32) == 32ull * 3 * 504 * 280);
    CHECK(netproc::outputCapacity(504, 280, 32) >= 32ull * 504 * 280);
    CHECK(netproc::totalBytes(504, 280, 32, netproc::outputCapacity(504, 280, 32)) < (1ull << 28));   /* some 90 MiB, most of it never touched */
    /* nothing overflows at the largest input a network may have */
    CHECK(netproc::plausible(1400, 1400, netproc::kMaxWindow));
    CHECK(netproc::totalBytes(1400, 1400, netproc::kMaxWindow, netproc::outputCapacity(1400, 1400, netproc::kMaxWindow)) >
          netproc::outputOffset(1400, 1400, netproc::kMaxWindow));
    CHECK(!netproc::plausible(518, 0, 0) && !netproc::plausible(518, 518, -1) && !netproc::plausible(518, 518, netproc::kMaxWindow + 1));
    /* (3.2.42) a model's own fixed input larger than DepthNet's 1400 opens in the viewer's process: here too */
    CHECK(netproc::plausible(1536, 1536, 0) && netproc::plausible(4096, 4096, 0));
    CHECK(!netproc::plausible(4097, 518, 0));
    CHECK(!netproc::plausible(4096, 4096, netproc::kMaxWindow));      /* a window that large passes the input's bound */
    CHECK(!netproc::plausible(-518, -518, 0));
  }
  {   /* what the viewer takes of a header the worker wrote */
    Header h = ready(518, 518, 0);
    CHECK(netproc::readyHeaderOk(h, h.total));
    CHECK(netproc::readyHeaderOk(h, h.total + 4096));
    CHECK(!netproc::readyHeaderOk(h, h.total - 1));          /* the file is shorter than it says */
    Header bad = h;
    bad.state = netproc::kStarting;
    CHECK(!netproc::readyHeaderOk(bad, h.total));
    bad = h, bad.magic = 0;
    CHECK(!netproc::readyHeaderOk(bad, h.total));
    bad = h, bad.version = netproc::kVersion + 1;
    CHECK(!netproc::readyHeaderOk(bad, h.total));
    bad = h, bad.inW = 5000;
    CHECK(!netproc::readyHeaderOk(bad, h.total));
    bad = h, bad.inFloats = h.inFloats + 1;                   /* a size that is not the layout's */
    CHECK(!netproc::readyHeaderOk(bad, h.total));
    bad = h, bad.total = h.total - 4096;
    CHECK(!netproc::readyHeaderOk(bad, h.total));
    bad = h, bad.outCapacity = ~0ull;
    CHECK(!netproc::readyHeaderOk(bad, ~0ull));
  }
  {   /* (3.2.42) the output area follows the network's first answer */
    const uint64_t least = netproc::outputCapacity(518, 518, 0);
    CHECK(netproc::outputFor(518, 518, 0, 518ull * 518) == least);              /* the usual map: the least area */
    CHECK(netproc::outputFor(518, 518, 0, 4ull * 518 * 518) >= 4ull * 518 * 518);   /* an upsampled answer: room for it */
    CHECK(netproc::outputFor(518, 518, 0, netproc::kMaxOutputFloats) == 0);    /* more than is carried: refused, said */
    Header big = ready(518, 518, 0);
    big.outCapacity = netproc::outputFor(518, 518, 0, 4ull * 518 * 518);
    big.total = netproc::totalBytes(518, 518, 0, big.outCapacity);
    CHECK(netproc::readyHeaderOk(big, big.total));
    Header small = big;
    small.outCapacity = least - 1, small.total = netproc::totalBytes(518, 518, 0, small.outCapacity);
    CHECK(!netproc::readyHeaderOk(small, small.total));                         /* less than the least area */
    Header huge = big;
    huge.outCapacity = netproc::kMaxOutputFloats + 1, huge.total = netproc::totalBytes(518, 518, 0, huge.outCapacity);
    CHECK(!netproc::readyHeaderOk(huge, huge.total));
    Header lie = big;
    lie.total = netproc::totalBytes(518, 518, 0, least);                        /* a total that is not its area's */
    CHECK(!netproc::readyHeaderOk(lie, lie.total + (1u << 30)));
  }
  {   /* and of an answer */
    Header h = ready(518, 518, 0);
    h.outFloats = 518ull * 518, h.outDims = 3, h.outShape[0] = 1, h.outShape[1] = 518, h.outShape[2] = 518;
    CHECK(netproc::answerOk(h));
    h.outDims = 4, h.outShape[0] = 1, h.outShape[1] = 1, h.outShape[2] = 518, h.outShape[3] = 518;
    CHECK(netproc::answerOk(h));
    h.outFloats = 0;
    CHECK(!netproc::answerOk(h));                              /* no map */
    h.outFloats = h.outCapacity + 1;
    CHECK(!netproc::answerOk(h));                              /* more than the area holds */
    h.outFloats = 518ull * 518, h.outShape[3] = 517;
    CHECK(!netproc::answerOk(h));                              /* a count its shape does not give */
    h.outShape[3] = -518;
    CHECK(!netproc::answerOk(h));
    h.outShape[3] = 518, h.outDims = 9;
    CHECK(!netproc::answerOk(h));
    h.outDims = 4, h.outShape[0] = 1ll << 62, h.outShape[1] = 4;   /* a product past 64 bits is not followed */
    CHECK(!netproc::answerOk(h));
    Header v = ready(504, 280, 32);                             /* the video network: one map a frame of its window */
    v.outFloats = 32ull * 280 * 504, v.outDims = 4, v.outShape[0] = 1, v.outShape[1] = 32, v.outShape[2] = 280, v.outShape[3] = 504;
    CHECK(netproc::answerOk(v));
  }
  {   /* the texts both write into the header */
    char box[8];
    netproc::put(box, sizeof box, "NVIDIA");
    CHECK(netproc::get(box, sizeof box) == "NVIDIA");
    netproc::put(box, sizeof box, "much too long for it");
    CHECK(netproc::get(box, sizeof box) == "much to");        /* cut, and closed */
    char open[4] = {'a', 'b', 'c', 'd'};                        /* a text nobody closed is not read past its box */
    CHECK(netproc::get(open, sizeof open) == "abcd");
  }
  std::printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "PASS", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
