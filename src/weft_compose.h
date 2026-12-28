#pragma once
/* weft_compose.h — (3.0.28) Weft WHOLE on another card: the «Weft: composición» row of Ajustes › Offload (offload.h).

   Rodolfo, 7 Dec 2026, with Weft in Mailbox, uncapped, real×N: the RTX 4090 draws the game and also composes every generated
   frame, so the game's own frame rate drops, while the RTX 5080 (driving the CRT) is mostly idle. «debe haber una opción para
   la otra tarjeta por si conectamos el monitor a la misma, en todo offload». weft_remote.h moves the analysis only and keeps
   composing on the display card, because carrying a generated frame back costs a whole frame upload (33 MB at 3840x2160).
   This moves the composing too, and pays that upload only for frames that will be SHOWN:

       display card (the viewer's device)                          the other card (a second device, this class's)
       real frame → ordinary memory (copy engine)  ─── 1 frame ──→  its upload, the analysis, the generated frames
       upload (copy engine) → ring → weave, present ←── k frames ──  each generated frame that will be shown, read back

   k is decided by the display card when the real frame is taken (FgVideo, offload::keptMoments): at most one generated frame
   per refresh. In Mailbox the newest of each refresh, so the frames Mailbox would drop are never composed nor carried; in FIFO
   and just in time, the ones each refresh presents. With x4 at 60 real frames on 165 Hz that is 105 frames a second back
   instead of 180 composed on the display card.

   Two NVIDIA cards share no memory (weft_remote.h, `weft_test share`): every crossing goes through pages of ordinary memory
   that both cards take by their address (VK_EXT_external_memory_host), so what one card reads back the other uploads with
   nothing copied in between. On the display card the read-back and the uploads go on its copy queue (VkDev::copyQueue), the
   copy engines that run beside the drawing, so that the game's card spends no drawing time on them; the frames it shares with
   that queue are made VK_SHARING_MODE_CONCURRENT by FgVideo.

   A picture's upload to the display card is started by the thread as soon as it is back in ordinary memory (the display
   card's queue is shared under the lock). The display card polls: a picture is shown once its upload's fence has signalled, and until then the turn shows what it
   showed (FgVideo::vista). Nothing waits on the viewer's thread. A picture that is not back by its turn is not shown late: the
   turn after shows the next one. If the other card stops, or 120 real frames in a row have none of their pictures back in
   time, FgVideo goes back to composing on its own card (it keeps each real frame's luminance there for that).

   How. `open` makes what lives on the viewer's device and starts a thread; the thread opens the other card (an instance and
   a device of its own) and is the only one that touches it.
     reserve   before the submission that writes the real frame: a job, and the semaphore that submission signals for the
               copy queue (VK_NULL_HANDLE without a copy queue: the read-back then follows on the viewer's own queue)
     send      that frame, read back into the job's pages, with the moments to compose and the ring images they go to. The
               ticket of the batch, or 0 when none will come (the first frame, a gap, no room)
     here      picture i of a batch is in its ring image: polls, and starts the uploads of the pictures that came back
     forget    the batch is over: its pictures not shown are not uploaded */
#include "vkdev.h"
#include "weft.h"
#include "weft_remote.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class WeftCompose {
public:
  /* smoothed, in milliseconds */
  struct Figures {
    double up = 0.0;       /* from `send` to the real frame in ordinary memory (the display card's read-back) */
    double there = 0.0;    /* the other card: the upload, the analysis, the composing and the read-backs of the batch */
    double first = 0.0;    /* from `send` to the batch's first picture in its ring image: what a batch comes later by */
    double pictureMs = 0.0;   /* one picture's read-back there, and its upload here */
    long batches = 0, pictures = 0, shown = 0, late = 0, skipped = 0;
  };
  static constexpr int kMaxPictures = 12;   /* pictures of ordinary memory: in flight across batches */

  WeftCompose() = default;
  ~WeftCompose() { close(false); }
  WeftCompose(const WeftCompose &) = delete;
  WeftCompose &operator=(const WeftCompose &) = delete;

  /* `here`: the viewer's device. `pciThere`: the other card (`index` >= 0, the test: that Vulkan device by its number).
     `most`: generated frames a batch can have */
  bool open(VkDev &here, const std::string &pciThere, int w, int h, const Weft::Options &options, uint32_t most, std::string *err, int index = -1);
  void close(bool deviceAlive = true);
  bool opened() const { return here_ != nullptr; }
  bool working() const { return up_.load(); }
  bool failed(std::string *why);
  std::string cardName() const;
  /* the display card's side goes through its copy queue */
  bool copyEngine() const { return here_ && here_->copyQueue() != VK_NULL_HANDLE; }
  bool sharesMemory() const { return up_.load() && shared_; }

  /* ---- the viewer's thread ---- */
  bool reserve(VkSemaphore *signal);
  uint64_t send(VkImage frame, int slot, const std::vector<float> &moments, const std::vector<VkImage> &rings, bool gameEdges = true);
  bool here(uint64_t ticket, size_t i);
  /* the pictures back from the other card go up to their ring images now (once a turn, whatever is shown) */
  void pump() {
    std::lock_guard<std::mutex> lock(mutex_);
    pumpLocked();
  }
  /* the picture was shown (for the figures) */
  void shown() {
    std::lock_guard<std::mutex> lock(mutex_);
    figures_.shown++;
  }
  void late() {
    std::lock_guard<std::mutex> lock(mutex_);
    figures_.late++;
  }
  void forget(uint64_t ticket);
  /* a real frame not sent (composed on the display card): it still counts, so the other card knows it missed one */
  void skip() { sequence_++; }
  /* every picture of the batch is back and uploaded (or was never coming) */
  bool batchDone(uint64_t ticket);
  Figures figures() const;
  /* (3.6.30) how fast the picture moved between the last two real frames the other card analysed (the median of its coarse
     flow, in widths per real frame: what the guard against fast motion goes by, game_motion.h), and in `measured` how many
     have been measured since it was opened. < 0 before the first */
  float speed(uint64_t *measured) const;

private:
  enum class Stage { Free, Reserved, Queued, Working, Done, Lost };
  enum class Pic { Free, Waiting, Ready, Uploading, Here, Lost };
  struct Picture {
    WeftRemote::Buffer host, there;   /* the display card's pages, and the other card's buffer over them (or its own) */
    VkCommandBuffer uploadCb = VK_NULL_HANDLE;
    VkFence uploaded = VK_NULL_HANDLE;
    /* under mutex_ */
    Pic state = Pic::Free;
    uint64_t ticket = 0;
    size_t index = 0;
    VkImage ring = VK_NULL_HANDLE;
    bool wanted = false;
    double began = 0.0, readyAt = 0.0;
  };
  struct Job {
    WeftRemote::Buffer frame, frameThere;
    VkSemaphore ready = VK_NULL_HANDLE;   /* signalled by the submission that wrote the frame (with a copy queue) */
    VkCommandBuffer sendCb = VK_NULL_HANDLE;
    VkFence sent = VK_NULL_HANDLE;
    /* under mutex_ */
    Stage stage = Stage::Free;
    uint64_t ticket = 0;
    int slot = 0;
    bool good = false;
    bool gameEdges = false;
    std::vector<float> moments;
    std::vector<int> pictures;
    double began = 0.0;
  };
  static constexpr int kJobs = 3;

  void run();
  bool openThere(std::string *err);
  void closeThere();
  bool work(Job &job, double *upMs);
  void broke(const std::string &why);
  void pumpLocked();
  VkQueue hereQueue() const { return here_->copyQueue() != VK_NULL_HANDLE ? here_->copyQueue() : here_->queue(); }

  VkDev *here_ = nullptr;
  std::string pciThere_;
  int index_ = -1, w_ = 0, h_ = 0;
  uint32_t most_ = 0;
  Weft::Options options_;
  VkDeviceSize frameBytes_ = 0;
  VkCommandPool poolHere_ = VK_NULL_HANDLE, poolUploads_ = VK_NULL_HANDLE;
  Job jobs_[kJobs];
  Picture pictures_[kMaxPictures];
  int reserved_ = -1;
  /* the viewer's thread only */
  uint64_t sequence_ = 0, tickets_ = 0, lastQueued_ = 0;
  int lastSlot_ = -1;

  std::thread thread_;
  mutable std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<int> queue_;
  bool stop_ = false;
  std::atomic<bool> up_{false};
  bool failed_ = false, failureTold_ = false, shared_ = false;
  std::string failure_, cardName_;
  Figures figures_;

  /* the thread's own: the other card */
  VkDev there_;
  Weft weftThere_;
  struct Input {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
  } inputs_[2];
  VkCommandPool poolThere_ = VK_NULL_HANDLE;
  std::vector<VkCommandBuffer> cbsThere_;   /* [0] the frame up and the composing, then one read-back per picture */
  std::vector<VkFence> fencesThere_;
  /* (3.6.30) the coarse flow of each analysis, read back there for its speed: a few kilobytes that do not cross */
  WeftRemote::Buffer coarseThere_;
  int coarseLevel_ = -1;
  /* under mutex_ */
  float speed_ = -1.0f;
  uint64_t speeds_ = 0;
};
