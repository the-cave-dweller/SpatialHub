/* Capture of a given window using KWin's protocol (zkde_screencast_unstable-v1) and PipeWire. Wayland does not let one
   look at another application's pixels: only the compositor can give them, and KWin does so through this protocol
   (KDE-specific, unstable: it may change with each Plasma version). */
#pragma once

#include "frame_trace.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <utility>

/* Metadata of the last frame. When the compositor delivers it as dmabuf it has to be imported on the GPU
   (eglCreateImageKHR); mapping it with the CPU does not work on NVIDIA. */
struct CapturedFrame {
  bool valid = false;
  bool dmabuf = false;
  uint64_t sequence = 0;
  int w = 0, h = 0;
  int stride = 0;         /* bytes per line */
  int fd = -1;            /* valid for the lifetime of this snapshot */
  int offset = 0;
  uint64_t modifier = 0;  /* DRM modifier the compositor uses */
  uint32_t fourcc = 0;    /* DRM format (fourcc) */
  std::chrono::steady_clock::time_point processingStartedAt;  /* local time before copying or duplicating */

  // Kept by an asynchronous GPU copy until it has finished reading this exact PipeWire buffer.
  std::shared_ptr<const void> dmaLease() const { return dmaLease_; }

  /* Use this snapshot's CPU pixels for the duration of the callback. */
  bool withPixels(const std::function<void(const uint8_t *, int, int, int, uint32_t)> &f) const;

private:
  friend class WindowCapture;
  struct Buffer;
  struct Memory;
  std::shared_ptr<const void> dmaLease_;
  std::shared_ptr<const Buffer> buffer;
  std::shared_ptr<const Memory> memory;
};

class WindowCapture {
public:
  explicit WindowCapture(bool retainDma = false);
  ~WindowCapture();
  WindowCapture(const WindowCapture &) = delete;
  WindowCapture &operator=(const WindowCapture &) = delete;

  /* Stream class in PipeWire; if the compositor does not connect, another one can be tried. */
  void setStreamClass(const std::string &pwClass);

  /* Asks the compositor for a window stream (uuid from `ctl windows`), replacing the previous source. */
  bool start(const std::string &uuid, std::string *err = nullptr);
  /* (2.0) The same of a whole screen, by its connector: the desktop as it is seen, without the pointer and without the windows whose
     `exclude_from_capture` is set (ours, or it would see itself) */
  bool startOutput(const std::string &connector, std::string *err = nullptr);
  // Called on the capture owner's thread before a stop or reconnect tears down borrowed GPU buffers.
  void beforeStop(std::function<void()> callback) { beforeStop_ = std::move(callback); }
  void stop();
  bool running() const;

  /* The stream lives on the Wayland socket: it has to be pumped by the service's loop. */
  int fd() const;
  void pump();

  bool streamCreated() const;   /* the compositor has already created the PipeWire node */
  bool framesFlowing() const;   /* at least one frame arrived from the current source */
  uint64_t frameCount() const;  /* how many frames have arrived over the lifetime of the capture */
  uint64_t currentFrameCount() const;  /* latest lifetime sequence, or zero before the current source publishes */
  /* (3.5.14) A descriptor that turns readable when a frame is published (an eventfd that lives as long as this object,
     whatever the source), for a loop to sleep on; drainWake() empties it, before the loop looks at the frame count again */
  int wakeFd() const;
  void drainWake();
  frame_trace::Boundary armFrameTrace(frame_trace::Event event, frame_trace::Time start,
                                     frame_trace::Publication *previous = nullptr);
  frame_trace::Publication finishFrameTrace(frame_trace::Event event);
  struct BufferCounts {
    /* Lifetime totals for the frame snapshot path. */
    uint64_t received = 0;
    uint64_t usable = 0;
    uint64_t invalid = 0;
    uint64_t unchanged = 0;
    uint64_t dmaBufReuses = 0;  /* published frames that reused an owned DMA-BUF descriptor */
    uint64_t memoryBytesCopied = 0;  /* bytes copied from PipeWire into the latest-frame cache */
    uint64_t memoryDrops = 0;  /* frames declined when the bounded CPU storage cannot accept them */
  };
  BufferCounts bufferCounts() const;
  /* (v1.70) when the ones since the last call arrived, as how many seconds ago (noted in PipeWire's thread: whoever asks is late) */
  void takeArrivals(std::vector<double> &ago);
  bool dmabufOnly() const;      /* the stream comes as dmabuf (we do not know how to use it yet) */
  /* (v1.48) pauses and resumes our side of the stream: the compositor starts sending again, with a frame of now, over the same
     buffers (under a millisecond; asking for the stream again takes half a second). False if there is no stream */
  bool nudge();
  /* (v1.18) Ask for the frames in normal memory and not in DMA-BUF (before `start`): the compositor is offered the format
     without a modifier, which is how PipeWire says "no DMA-BUF". For a card that cannot import what the compositor
     delivers: MEASURED on 28 Nov, NVIDIA announces no modifier in Vulkan («B8G8R8A8_UNORM: sin modificadores DRM») and the
     frame imported without one only comes out right at 3840x2160; at 2048x1536 or 750x792, scrambled in blocks */
  void soloMemoria(bool si);
  /* A bounded memory stream whose callback consumes only the pixels it needs, before PipeWire reuses the buffer. */
  using MemoryConsumer = std::function<void(const uint8_t *, int, int, int, uint32_t)>;
  /* (3.6.32) the size a memory capture asks for first. KWin gives a real monitor's as it is, but a virtual output is RESIZED to
     what is asked: with the 1920 x 1080 of the default, watching a 4K one made it Full HD */
  void preferSize(int w, int h);
  void setMemoryConsumer(unsigned maxFps, MemoryConsumer consumer);
  /* (v1.18) The DRM modifiers (the memory layout) the viewer's card can import, to offer them to the compositor (before
     `start`). Without this the compositor chooses its own and it may be one Vulkan does not understand: MEASURED on 28 Nov,
     KWin delivers 0x0300000000e08014 and NVIDIA imports in Vulkan 0x0300000000606010 to …15 and the linear one. Those are
     offered (BGRA and BGRx) and, behind them, the same without a modifier (normal memory) in case there is none in common */
  void modificadores(const std::vector<uint64_t> &lista);

  /* State of our side of the PipeWire stream (error, paused, streaming...). */
  std::string stateText() const;

  /* Last frame in memory, as BGRA bytes (or whatever the compositor gives). */
  bool copyFrame(std::vector<uint8_t> &out, int &w, int &h, int &stride);
  /* Use the latest snapshot's CPU pixels while capture continues. */
  bool conCuadro(const std::function<void(const uint8_t *px, int w, int h, int stride, uint32_t fourcc)> &f);
  /* Get the latest frame of the current source, with its lifetime sequence and owned payload. */
  bool lastFrame(CapturedFrame &out) const;
  // Drop the publication's ownership once the reader has adopted the lease or discarded this frame.
  void releaseDma(uint64_t sequence);

  /* Diagnostics for the command line. */
  std::string describe() const;
  const std::string &lastError() const { return err_; }

private:
  struct Impl;
  std::unique_ptr<Impl> d;
  std::function<void()> beforeStop_;
  std::string err_;
};
