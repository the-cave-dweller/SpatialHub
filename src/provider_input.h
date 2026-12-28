// Host side. Only the per-machine RAM directory is shared. The lease
// lives one level above it where the guest cannot grant itself access.
#pragma once
#include "provider_depth.h"
#include "virtualhub.h"
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace providerdepth {
class Input {
  std::string path_, game_;
  Bytes bytes_;
  Freshness fresh_;
  struct File {
    int fd;
    explicit File(int f) : fd(f) {}
    ~File() { if (fd >= 0) ::close(fd); }
    File(const File &) = delete;
  };
  static bool held(const std::string &name) {
    File lease(::open(name.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK));
    struct stat s{};
    return lease.fd >= 0 && !::fstat(lease.fd,&s) && S_ISREG(s.st_mode) && s.st_uid == ::getuid() &&
           !(s.st_mode & 0077) && s.st_nlink == 1 && ::flock(lease.fd, LOCK_SH | LOCK_NB) < 0 && errno == EWOULDBLOCK;
  }
  bool read(const std::string &lease) {
    auto split = lease.rfind('.');
    if (split == std::string::npos) return false;
    auto key = lease.substr(split+1);
    if (key.empty() || !held(lease + ".provider") || !held(lease)) return false;
    File folder(::open((lease.substr(0,split)+".@maps").c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    struct stat st{};
    if (folder.fd < 0 || ::fstat(folder.fd,&st) || st.st_uid != ::getuid() || (st.st_mode & 0077)) return false;
    constexpr int flags = O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW;
    if (key == "@screen") {
      // The screen alone is not permission to use a map. Require both
      // the screen and the foreground executable to have their own lease.
      File marker(::openat(folder.fd,"@foreground",flags));
      char data[96];
      if (marker.fd < 0 || ::fstat(marker.fd,&st) || !S_ISREG(st.st_mode) || st.st_nlink != 1 ||
          st.st_size < 1 || st.st_size > 96 || ::pread(marker.fd,data,sizeof data,0) != st.st_size) return false;
      key.assign(data,size_t(st.st_size));
      if (key != slug(key)) return false;
      const std::string gameLease = lease.substr(0,split+1) + key;
      if (!held(gameLease) || !held(gameLease+".provider")) return false;
    }
    if (key != slug(key)) return false;
    if (key != game_) { game_ = key; fresh_ = {}; }
    File file(::openat(folder.fd, (key+".shdepth").c_str(), flags));
    if (file.fd < 0 || ::fstat(file.fd,&st) || !S_ISREG(st.st_mode) || st.st_nlink != 1 ||
        st.st_size != (off_t)packetSize) return false;
    bytes_.resize(packetSize);
    return ::pread(file.fd,bytes_.data(),packetSize,0) == (ssize_t)packetSize && valid(bytes_);
  }
public:
  // Publish the exact accent used by the active viewer, independent
  // of the depth network. Keep both permission locks outside the share.
  static bool publishView(const std::string &lease, const virtualhub::View &view) {
    // A live follow lease authorizes the screen palette only. Depth
    // still needs its own per-executable permission in read().
    const std::string suffix = ".@screen.follow";
    const bool follow = lease.size() > suffix.size() && lease.compare(lease.size()-suffix.size(), suffix.size(), suffix) == 0;
    const auto split = follow ? lease.size()-suffix.size() : lease.rfind('.');
    if (split == std::string::npos || !view.pulse) return false;
    const auto key = follow ? std::string("@screen") : lease.substr(split+1);
    if (!virtualhub::validKey(key) || !held(lease) || (!follow && !held(lease+".provider"))) return false;
    File folder(::open((lease.substr(0,split)+".@maps").c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    struct stat st{};
    if (folder.fd < 0 || ::fstat(folder.fd,&st) || st.st_uid != ::getuid() || (st.st_mode & 0077)) return false;
    const auto name = virtualhub::prefix + key;
    File old(::openat(folder.fd,name.c_str(),O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW));
    if (old.fd >= 0) {
      Bytes previous(virtualhub::recordSize);
      virtualhub::View accepted;
      if (::fstat(old.fd,&st) || !S_ISREG(st.st_mode) || st.st_nlink != 1 || st.st_uid != ::getuid() ||
          st.st_size != off_t(previous.size()) || ::read(old.fd,previous.data(),previous.size()) != ssize_t(previous.size()) ||
          !virtualhub::decode(previous,accepted)) return false;
    } else if (errno != ENOENT) return false;
    const auto tmp = ".vh-" + std::to_string(view.pulse);
    const auto bytes = virtualhub::encode(view);
    File out(::openat(folder.fd,tmp.c_str(),O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,0600));
    if (out.fd < 0) return false;
    if (::write(out.fd, bytes.data(), bytes.size()) == ssize_t(bytes.size()) &&
        !::renameat(folder.fd,tmp.c_str(),folder.fd,name.c_str())) return true;
    ::unlinkat(folder.fd,tmp.c_str(),0);
    return false;
  }

  bool poll(const std::string &lease, std::vector<float> &out) {
    if (path_ != lease) { path_ = lease; fresh_ = {}; }
    if (lease.empty()) return false;
    if (!read(lease)) { fresh_ = {}; return false; }
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (!fresh_.advance(get(bytes_,24,8),get(bytes_,32,8),now)) return false;
    out.resize(pixels);
    for (size_t i=0; i<pixels; ++i) out[i] = bytes_[header+i] / 255.0f;
    return true;
  }
};
}
