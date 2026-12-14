#include "video_previews.h"
#include "wallpaper.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <fcntl.h>
#include <map>
#include <mutex>
#include <sys/stat.h>
#include <thread>
#ifdef _WIN32
/* (Windows) the previews are ffmpeg's frames through a pipe: not on Windows yet (startReader answers none), so what reads
   them only has to compile */
struct pollfd {
  int fd;
  short events, revents;
};
#define POLLIN 1
static int poll(pollfd *, unsigned, int) { return -1; }
static pid_t waitpid(pid_t, int *, int) { return -1; }
#define WIFEXITED(status) 0
#define WEXITSTATUS(status) 0
#else
#include <poll.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
#endif

namespace media {
namespace {
using Clock = std::chrono::steady_clock;
constexpr int animationFrames = 2 * PreviewClip::framesPerSecond;

bool sameFile(const struct stat &a, const struct stat &b) {
  return a.st_dev == b.st_dev && a.st_ino == b.st_ino && a.st_size == b.st_size &&
         a.st_mtim.tv_sec == b.st_mtim.tv_sec && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec &&
         a.st_ctim.tv_sec == b.st_ctim.tv_sec && a.st_ctim.tv_nsec == b.st_ctim.tv_nsec;
}

struct Request {
  const std::atomic<uint64_t> &generation, &selection;
  uint64_t menu, clip;
  bool animated;
  int width, height;
  bool cancelled() const { return generation.load() != menu || (animated && selection.load() != clip); }
};

int startReader(std::vector<std::string> &args, pid_t &child) {
#ifdef _WIN32
  (void)args, child = -1;
  return -1;
#endif
  std::vector<char *> argv;
  for (auto &arg : args) argv.push_back(arg.data());
  argv.push_back(nullptr);
#ifndef _WIN32
  int pipeFds[2];
  if (pipe2(pipeFds, O_CLOEXEC) != 0) return -1;
  posix_spawn_file_actions_t actions;
  int error = posix_spawn_file_actions_init(&actions);
  if (!error) {
    error = posix_spawn_file_actions_adddup2(&actions, pipeFds[1], STDOUT_FILENO);
    if (!error) error = posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    if (!error) error = posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    if (!error) error = posix_spawnp(&child, argv.front(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
  }
  close(pipeFds[1]);
  if (error) {
    close(pipeFds[0]);
    return -1;
  }
  return pipeFds[0];
#endif
}

AudioTrack probeAudio(const std::string &path, const Request &request) {
  std::vector<std::string> args{"ffprobe", "-v", "error", "-protocol_whitelist", "file,pipe", "-select_streams", "a:0",
                                "-show_entries", "stream=index", "-of", "csv=p=0", "-i", path};
  pid_t child = -1;
  const int output = startReader(args, child);
  if (output < 0) return AudioTrack::Unknown;
  const auto deadline = Clock::now() + std::chrono::seconds(2);
  bool found = false, finished = false;
  while (!request.cancelled() && Clock::now() < deadline) {
    pollfd fd{output, POLLIN, 0};
    const int ready = poll(&fd, 1, 40);
    if (ready < 0 && errno != EINTR) break;
    if (ready <= 0) continue;
    char buffer[64];
    const ssize_t n = read(output, buffer, sizeof(buffer));
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) {
      finished = n == 0;
      break;
    }
    found = true;
  }
  if (!finished) kill(child, SIGKILL);
  close(output);
  int status;
  pid_t waited;
  do { waited = waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
  if (!finished || waited != child || !WIFEXITED(status) || WEXITSTATUS(status)) return AudioTrack::Unknown;
  return found ? AudioTrack::Present : AudioTrack::Absent;
}

std::shared_ptr<PreviewClip> decode(const std::string &path, const Request &request, bool seek) {
  if (request.cancelled()) return {};
  auto result = std::make_shared<PreviewClip>();
  result->width = request.width, result->height = request.height;
  const int count = request.animated ? animationFrames : 1;
  const bool stereo = wallpaper::namedStereo(path.substr(path.rfind('/') + 1));
  const std::string aspect = stereo ? "if(lt(dar,1.2),2*dar,dar)" : "dar";
  std::string filter = stereo ? "crop=iw/2:ih:0:0," : "";
  if (request.animated) filter += "fps=" + std::to_string(PreviewClip::framesPerSecond) + ":start_time=0:eof_action=pass,";
  const auto width = std::to_string(result->width), height = std::to_string(result->height);
  const std::string fitWidth = "max(1,round(min(" + width + "," + height + "*" + aspect + ")))";
  const std::string fitHeight = "max(1,round(min(" + height + "," + width + "/" + aspect + ")))";
  filter += "scale='" + fitWidth + "':'" + fitHeight + "',pad=" + width + ":" + height +
            ":(ow-iw)/2:(oh-ih)/2,setsar=1";
  std::vector<std::string> args = {"ffmpeg", "-nostdin", "-v", "error", "-protocol_whitelist", "file,pipe",
                                   "-threads", "1", "-filter_threads", "1"};
  if (seek) args.insert(args.end(), {"-ss", "1"});
  args.insert(args.end(), {"-i", path, "-map", "0:v:0", "-an", "-sn", "-dn", "-vf", filter, "-frames:v", std::to_string(count),
                           "-threads", "1", "-pix_fmt", "rgba", "-f", "rawvideo", "pipe:1"});
  pid_t child = -1;
  const int output = startReader(args, child);
  if (output < 0) return {};
  const size_t frameBytes = static_cast<size_t>(result->width) * result->height * 4;
  const auto deadline = Clock::now() + std::chrono::seconds(5);
  bool eof = false;
  size_t offset = 0;
  std::vector<uint8_t> frame(frameBytes);
  while (!request.cancelled() && Clock::now() < deadline) {
    pollfd fd{output, POLLIN, 0};
    const int ready = poll(&fd, 1, 40);
    if (ready < 0 && errno != EINTR) break;
    if (ready <= 0) continue;
    const ssize_t bytes = read(fd.fd, frame.data() + offset, frameBytes - offset);
    if (bytes < 0 && errno == EINTR) continue;
    if (bytes <= 0) {
      eof = bytes == 0;
      break;
    }
    offset += static_cast<size_t>(bytes);
    if (offset == frameBytes) {
      if (result->frames.size() == static_cast<size_t>(count)) break;
      result->frames.emplace_back(std::move(frame));
      frame.resize(frameBytes);
      offset = 0;
    }
  }
  if (!eof) kill(child, SIGKILL);
  close(output);
  int status = 0;
  pid_t waited;
  do { waited = waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
  if (!eof || waited != child || !WIFEXITED(status) || WEXITSTATUS(status) || result->frames.empty()) return {};
  if (request.animated) result->audio = probeAudio(path, request);
  return result;
}
}  // namespace

struct PreviewCache::Impl {
  struct Entry {
    std::shared_ptr<const PreviewClip> image;
    std::shared_ptr<const PreviewClip> poster;
    struct stat version{};
    Clock::time_point checked{};
    uint64_t use = 0, id = 0;
    bool queued = false, busy = false, sampled = false;
  };
  std::mutex mutex;
  std::condition_variable wake;
  std::map<std::string, Entry> entries;
  std::string selected;
  uint64_t uses = 0;
  std::atomic<uint64_t> generation{0}, selection{0};
  bool quit = false;
  const int width, height;
  std::thread worker;

  Impl(int width, int height) : width(width), height(height), worker([this] { run(); }) {}
  ~Impl() {
    {
      std::lock_guard guard(mutex);
      quit = true;
      ++generation;
    }
    wake.notify_one();
    worker.join();
  }

  void run() {
#ifndef _WIN32
    setpriority(PRIO_PROCESS, 0, 8);
#endif
    std::unique_lock lock(mutex);
    while (!quit) {
      auto job = entries.find(selected);
      if (job == entries.end() || !job->second.queued)
        job = std::find_if(entries.begin(), entries.end(), [](const auto &item) { return item.second.queued; });
      if (job == entries.end()) {
        wake.wait(lock);
        continue;
      }
      const std::string path = job->first;
      const auto old = job->second;
      job->second.queued = false;
      job->second.busy = true;
      const Request request{generation, selection, generation.load(), selection.load(), selected == path, width, height};
      lock.unlock();

      struct stat version{};
      const bool available = stat(path.c_str(), &version) == 0 && S_ISREG(version.st_mode);
      auto image = old.image;
      auto poster = old.poster;
      bool sampled = old.sampled;
      if (!available) {
        image.reset();
        poster.reset();
        sampled = false;
      } else if (!image || !sameFile(old.version, version) || (request.animated && !sampled)) {
        image = decode(path, request, true);
        if (!image && !request.cancelled()) image = decode(path, request, false);
        if (image && image->frames.size() > 1) {
          auto still = std::make_shared<PreviewClip>();
          still->width = image->width, still->height = image->height;
          still->frames.push_back(image->frames.front());
          poster = std::move(still);
        } else {
          poster = image;
        }
        sampled = request.animated;
      }

      lock.lock();
      const auto current = entries.find(path);
      if (current == entries.end() || current->second.id != old.id) continue;
      Entry &entry = current->second;
      entry.busy = false;
      if (!request.cancelled()) {
        entry.image = std::move(image);
        entry.poster = std::move(poster);
        entry.version = version;
        entry.sampled = sampled;
        entry.checked = Clock::now();
      }
    }
  }
};

PreviewCache::PreviewCache(int width, int height, size_t capacity)
    : width_(std::max(16, width)), height_(std::max(16, height)), capacity_(std::max<size_t>(2, capacity)) {}
PreviewCache::~PreviewCache() = default;

std::shared_ptr<const PreviewClip> PreviewCache::lookup(const std::string &path, bool animated) {
  if (path.empty() || path.front() != '/') return {};
  if (!impl_) impl_ = std::make_unique<Impl>(width_, height_);
  auto &cache = *impl_;
  std::lock_guard lock(cache.mutex);
  if (animated && cache.selected != path) {
    if (auto previous = cache.entries.find(cache.selected); previous != cache.entries.end()) {
      previous->second.image = previous->second.poster;
      previous->second.sampled = false;
    }
    cache.selected = path;
    ++cache.selection;
  }
  auto it = cache.entries.find(path);
  if (it == cache.entries.end()) {
    if (!wallpaper::isVideo(path.substr(path.rfind('/') + 1))) return {};
    if (cache.entries.size() >= capacity_) {
      auto oldest = cache.entries.end();
      for (auto i = cache.entries.begin(); i != cache.entries.end(); ++i)
        if (i->first != cache.selected && (oldest == cache.entries.end() || i->second.use < oldest->second.use)) oldest = i;
      if (oldest != cache.entries.end()) cache.entries.erase(oldest);
    }
    it = cache.entries.try_emplace(path).first;
    it->second.id = ++cache.uses;
  }
  auto &entry = it->second;
  entry.use = ++cache.uses;
  if (!entry.busy && !entry.queued && (entry.checked == Clock::time_point{} ||
      (animated && !entry.sampled && entry.image) || Clock::now() - entry.checked > std::chrono::seconds(10))) {
    entry.queued = true;
    cache.wake.notify_one();
  }
  return entry.image;
}

std::shared_ptr<const PreviewClip> PreviewCache::peek(const std::string &path) const {
  if (!impl_) return {};
  std::lock_guard lock(impl_->mutex);
  const auto it = impl_->entries.find(path);
  return it == impl_->entries.end() ? nullptr : it->second.image;
}

bool PreviewCache::unavailable(const std::string &path) const {
  if (!impl_) return false;
  std::lock_guard lock(impl_->mutex);
  const auto it = impl_->entries.find(path);
  return it != impl_->entries.end() && it->second.checked != Clock::time_point{} && !it->second.image;
}

void PreviewCache::clear() {
  if (!impl_) return;
  std::lock_guard lock(impl_->mutex);
  if (impl_->entries.empty()) return;
  ++impl_->generation;
  impl_->entries.clear();
  impl_->selected.clear();
}

}  // namespace media
