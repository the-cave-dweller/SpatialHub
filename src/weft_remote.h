#pragma once
/* weft_remote.h — (2.6.20) Weft's analysis on another card: the «Weft» option of the Offload section (offload.h).
   Rodolfo: «que en ambos casos unicamente se corran en la tarjeta opuesta a la que hace el render actual, asi se puede tener
   el juego corriendo a full frame sin cortarlo a la mitad», with his rule: only the card the monitor hangs from presents, the
   other one only computes and hands its result over once, and nothing goes back.

   What crosses, and why this and not the frames. Two cards share no image (an opaque handle needs the same device), so a
   crossing is a read-back into ordinary memory on one card's link and an upload on the other's. A whole 3840x2160 frame is
   33.2 MB: 5 ms on a PCIe 4.0 x4 link, and the upload of every generated frame would cost the display card about what
   composing it there does. So no frame crosses, in either direction:

       display card (the viewer's device)                        the other card (a second device, this class's)
       real frame → luminance, 960x540 R16F  ──── 1.0 MB ────→   pyramid, block matching, medians, filling (Weft::recordFlow)
       project + compose + weave + present   ←─── 4.1 MB ─────   the flow, 960x540 RGBA16F, once

   The display card keeps pass 1 (it has the frame) and passes 6 and 7 (the generated frame, from the two real frames it
   already holds); the search, which is where Weft's time goes, is the other card's. By the links' arithmetic the two
   crossings add about 1 ms to a real frame between a PCIe 4.0 x16 card and a 4.0 x4 one (offload::weftCrossingMs), against
   6.2 ms for one frame; the other card's own work and the two waits are on top.
   MEASURED on 5 Dec 2026 on Rodolfo's computer, without a window and with no 3D session (the desktop in use: the RTX 5080
   at 77 % with it), tools/weft_test.cpp:
     - `synth 3840 2160`, what there is to move: on the RTX 4090 the analysis of a real frame takes 0.49 ms and a generated
       frame 0.15 ms (0.65 ms for x2); on the RTX 5080, 0.82 and 0.55 ms. Three quarters of Weft's x2 cost is the analysis;
     - `offload 3840 2160 75 30`, the viewer's part on the RTX 4090 (PCIe 4.0 x16) and the analysis on the RTX 5080 (4.0 x4):
       a real frame's flow is back in ordinary memory 3.6 to 3.7 ms after the frame is taken (0.4 to 1.0 ms on the display
       card, its queue and the luminance's read-back; 2.7 to 3.1 ms on the other one, the upload, the analysis and the
       flow's read-back). The same at 1920x1080 (3.1 to 3.6 ms: what crosses is the same size);
     - `offload 1600 1200 75 60`, the other way round (the CRT's case: the RTX 5080 shows, the RTX 4090 analyses): 2.8 to
       3.1 ms;
     - in all of them the frames FgVideo gives are bit for bit the ones made with the analysis on its own card, with every
       flow waited for and with every flow late (two different cards measure the same flow), and with the viewer's own wait
       of 10 ms every flow of a batch came in time.
     - with the two cards holding the same pages against a buffer each and a copy (ODYSSEYVK_OFFLOAD_SHARED=0), two rounds of
       `offload 1280 720 75 60` (a bigger analysis: 1280x720): 4.2 to 5.3 ms against 5.0 to 5.8 ms. The pages spare 0.3 to
       0.9 ms. That day the RTX 5080 was also drawing the desktop, which is most of what is left.
   So in batches the first generated frame of each real one comes out about 3.5 ms later than with the analysis on the
   display card; filling to the refresh, nothing later (the flow is there before it is needed). NOT MEASURED: any of it
   under the viewer with a game filling the display card, which is where its queue's wait would show.
   EXPECTED, not measured, on the board Rodolfo is moving to (the RTX 5080 at PCIe 5.0 x8, the RTX 4090 at 4.0 x8): the
   two crossings go from 1.0 to 0.6 ms by the links' arithmetic, so about 3 ms in all with the other card as busy as it
   was; less with the desktop drawn on the display card, as the KWin bench recommends, because then the other card and
   its link have nothing else to do.
   What would take the rest away, and is not built: in batches the flow could be asked for before the turn that shows it
   (the viewer peeks at the newest captured frame before its just-in-time sleep and sends its luminance then), which would
   hide the whole wait behind that sleep as filling to the refresh already hides it; and the queue of the other card's device
   could go first on it (a global priority), which needs the permission the viewer drops once its own device is made.
   The same path on the CPU driver, both devices on it, with the validation layer and its synchronization check: nothing
   reported.

   Straight from one card to the other? No, asked of the driver on 5 Dec 2026 (`weft_test share`, NVIDIA 620.85.02): the two
   cards are two device groups of one, and a buffer of either exported as a DMA-BUF is refused by the other («no kind of
   memory takes it»), in both directions. What both do take is the same ordinary memory by its address
   (VK_EXT_external_memory_host), at once: so each job's two buffers are pages of our own that both cards hold, and what one
   reads back is what the other uploads. The data still goes through the computer's memory, which is the only road there is
   between them, but nothing copies it there.

   How. `open` only makes what lives on the viewer's device and starts a thread; the thread opens the other card (a Vulkan
   instance and device of its own, which takes a moment the viewer's loop must not wait for), and from then on it is the only
   one that touches it. Until it is up, and whenever its flow does not come, the viewer's own Weft measures the flow itself
   (it is a whole Weft: it only skips the search while the other card answers), so nothing here can stop the picture.
     send      the luminance of a real frame, read back on the viewer's queue (a small submission of its own, after the one
               that made it) and handed to the thread: 0 if no flow will come of it (the first frame, a gap, no room)
     wait      whether that frame's flow is in ordinary memory yet, waiting for it up to a limit
     receive   its upload into the viewer's flow image, on the viewer's queue, before whatever generates from it
   The other card keeps each frame's luminance in turn, like the viewer's Weft: a flow is only good if the frame before it
   went there too, which is checked here before a flow is promised. */
#include "vkdev.h"
#include "weft.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

class WeftRemote {
public:
  enum class State { Ready, Late, Lost };
  /* smoothed, in milliseconds: the whole way from `send` to the flow in ordinary memory, and its two parts */
  struct Figures {
    double total = 0.0;   /* what a real frame's flow takes to be back */
    double here = 0.0;    /* the display card's part: its queue and the luminance's read-back */
    double there = 0.0;   /* the other card's: the upload, the analysis and the flow's read-back */
    long done = 0, lost = 0;
  };

  WeftRemote() = default;
  ~WeftRemote() { close(false); }
  WeftRemote(const WeftRemote &) = delete;
  WeftRemote &operator=(const WeftRemote &) = delete;

  /* `here`: the viewer's device. `local`: its Weft, already made (the sizes are its). `pciThere`: the other card.
     `index` >= 0 (the test): that Vulkan device by its number, whatever its address */
  bool open(VkDev &here, const Weft &local, const std::string &pciThere, int w, int h, const Weft::Options &options, std::string *err,
            int index = -1);
  /* `deviceAlive`: the viewer's device is still there (its side is destroyed; if not, only forgotten) */
  void close(bool deviceAlive = true);
  bool opened() const { return here_ != nullptr; }
  /* the other card is up. False while it is still being opened and once it has failed: the analysis stays on the viewer's */
  bool working() const { return up_.load(); }
  /* it could not be opened or it stopped: true once, with the reason */
  bool failed(std::string *why);
  /* the other card's name, once it is up */
  std::string cardName() const;

  /* ---- the viewer's thread ---- */
  /* a real frame's luminance (`luma`, in GENERAL, made by a command buffer already submitted) into slot `slot` of the other
     card. The ticket of its flow, or 0 when none will come: whoever calls measures that flow itself */
  uint64_t send(VkImage luma, int slot, bool gameEdges = false);
  State wait(uint64_t ticket, double waitMs);
  /* the flow of a ticket that is Ready into `flow` (in GENERAL); submitted on the viewer's queue. The ticket is spent */
  bool receive(uint64_t ticket, VkImage flow);
  /* (3.6.30) how fast the picture moved by the flow of a ticket that is Ready (the median, in widths per real frame: what the
     guard against fast motion goes by, game_motion.h). Read from the flow in ordinary memory; < 0 while it is not in */
  float speed(uint64_t ticket);
  /* that flow is not wanted any more */
  void forget(uint64_t ticket);
  /* a real frame that is not sent (its flow is measured on the viewer's card): it counts all the same, so that the next one
     that goes knows the other card missed one */
  void skip() { sequence_++; }
  Figures figures() const;

  /* (3.0.28) ordinary memory both cards can take, shared with WeftCompose (weft_compose.h) */
  struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void *mapped = nullptr;
    /* pages of ordinary memory of our own that the card took by their address (VK_EXT_external_memory_host), and their size:
       the other card can take the same ones (takePages), and then nothing is copied between the two */
    void *pages = nullptr;
    size_t pagesSize = 0;
    bool owned = false;   /* the pages are this buffer's to free */
  };
  static bool makeBuffer(VkDev &dev, VkDeviceSize size, VkBufferUsageFlags usage, Buffer &out, std::string *err);
  /* a buffer of `dev` over pages that are already somebody's (another card's buffer made by makeBuffer) */
  static bool takePages(VkDev &dev, void *pages, size_t pagesSize, VkDeviceSize size, VkBufferUsageFlags usage, Buffer &out);
  static void dropBuffer(VkDevice device, Buffer &b);

private:
  enum class Stage { Free, Queued, Working, Ready, Lost };
  struct Job {
    /* on the viewer's device */
    Buffer luma, flow;   /* the luminance read back, and the flow to upload */
    VkCommandBuffer sendCb = VK_NULL_HANDLE, receiveCb = VK_NULL_HANDLE;
    VkFence sent = VK_NULL_HANDLE, received = VK_NULL_HANDLE;
    /* under mutex_ */
    Stage stage = Stage::Free;
    uint64_t ticket = 0, sequence = 0;
    int slot = 0;
    bool gameEdges = false;
    bool good = false;     /* the frame before it went too: a flow can be measured (decided when it is sent) */
    bool wanted = false;   /* and somebody still waits for that flow */
    double began = 0.0;
  };
  static constexpr int kJobs = 4;

  void run();
  bool openThere(std::string *err);
  void closeThere();
  bool work(Job &job, bool good, double *hereMs, double *thereMs);
  void broke(const std::string &why);
  Job *byTicket(uint64_t ticket);

  VkDev *here_ = nullptr;
  std::string pciThere_;
  int index_ = -1, w_ = 0, h_ = 0;
  Weft::Options options_;
  int lumaW_ = 0, lumaH_ = 0, flowW_ = 0, flowH_ = 0;
  VkDeviceSize lumaBytes_ = 0, flowBytes_ = 0;
  VkCommandPool poolHere_ = VK_NULL_HANDLE;
  Job jobs_[kJobs];
  /* the viewer's thread only */
  uint64_t sequence_ = 0, tickets_ = 0;
  uint64_t lastQueued_ = 0;   /* the sequence of the last frame that went (0 = none yet) */
  int lastSlot_ = -1;

  std::thread thread_;
  mutable std::mutex mutex_;
  std::condition_variable wake_, done_;
  std::deque<int> queue_;
  bool stop_ = false;
  std::atomic<bool> up_{false};
  bool failed_ = false, failureTold_ = false;
  std::string failure_, cardName_;
  Figures figures_;

  /* the thread's own: the other card */
  VkDev there_;
  Weft weftThere_;
  Buffer lumaThere_, flowThere_;
  VkCommandPool poolThere_ = VK_NULL_HANDLE;
  VkCommandBuffer cbThere_ = VK_NULL_HANDLE;
  VkFence fenceThere_ = VK_NULL_HANDLE;
  /* each job's two buffers of the viewer's device, taken here too by their pages: with them, no copy between the cards */
  Buffer lumaShared_[kJobs], flowShared_[kJobs];
  bool shared_ = false;

public:
  /* both cards take the same ordinary memory: what one reads back is what the other uploads (once it is up) */
  bool sharesMemory() const { return up_.load() && shared_; }
};
