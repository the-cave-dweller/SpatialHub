#pragma once

// Disposable panel data. Source identity is checked on every read. Nothing here
// authorizes a launch or supplies a command, an install path or a profile.
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <iomanip>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace panelcache {
inline bool tracing() { return std::getenv("SPATIALHUB_FILL_TRACE") != nullptr; }
inline uint64_t tag(std::string_view bytes) {
  return std::hash<std::string_view>{}(bytes);
}
inline std::string stamp(const std::string &path) {
  struct stat st{};
  if (path.empty() || stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return {};
  return std::to_string(tag(path)) + "/" + std::to_string(st.st_dev) + "/" + std::to_string(st.st_ino) +
         "/" + std::to_string(st.st_size) + "/" + std::to_string(st.st_mtim.tv_sec) + "." +
         std::to_string(st.st_mtim.tv_nsec) + "/" + std::to_string(st.st_ctim.tv_sec) + "." +
         std::to_string(st.st_ctim.tv_nsec);
}

inline std::string directory() {
  if (std::getenv("SPATIALHUB_NO_PANEL_CACHE")) return {};
  const char *xdg = std::getenv("XDG_CACHE_HOME"), *home = std::getenv("HOME");
  std::string root;
  if (xdg && *xdg == '/') root = xdg;
  else if (home && *home == '/') root = std::string(home) + "/.cache";
  else return {};
  root += "/spatialhub/panel-v1";
  std::error_code ec;
  std::filesystem::create_directories(root, ec);
  struct stat s{};
  if (ec || lstat(root.c_str(), &s) || !S_ISDIR(s.st_mode) || s.st_uid != geteuid()) return {};
  if ((s.st_mode & 0077) && chmod(root.c_str(),0700)) return {};
  return root + "/";
}

inline std::string slot(const std::string &name) {
  // One lookup per process. A failed setup leaves the normal loaders enabled.
  static const std::string root = directory();
  return root.empty() ? std::string() : root + name;
}

inline bool read(const std::string &file, size_t limit, std::string &bytes, int maxAge = 0) {
  if (file.empty()) return false;
  int fd = open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
  if (fd < 0) return false;
  struct stat st{};
  bool ok = !fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() &&
            st.st_size >= 8 && uint64_t(st.st_size) <= limit + 8;
  if (ok && maxAge) {
    double age = difftime(time(nullptr), st.st_mtime);
    ok = age >= 0 && age < maxAge;
  }
  if (ok) {
    bytes.resize(size_t(st.st_size));
    for (size_t pos=0; pos<bytes.size();) {
      auto n = ::read(fd, bytes.data()+pos, bytes.size()-pos);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) { ok=false; break; }
      pos += size_t(n);
    }
  }
  close(fd);
  if (!ok) return false;
  uint64_t expected;
  std::memcpy(&expected,bytes.data()+bytes.size()-8,8);
  bytes.resize(bytes.size()-8);
  return tag(bytes) == expected;
}

inline bool save(const std::string &file, const std::string &bytes) {
  if (file.empty()) return false;
  std::string tmp = file + ".XXXXXX";
  int fd = mkostemp(tmp.data(), O_CLOEXEC);
  if (fd < 0) return false;
  const uint64_t sum = tag(bytes);
  auto send = [&](const char *p,size_t left) {
    while (left) {
      auto n = ::write(fd,p,left);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) return false;
      p += n;
      left -= size_t(n);
    }
    return true;
  };
  bool ok = send(bytes.data(),bytes.size()) && send(reinterpret_cast<const char*>(&sum),8);
  if (close(fd) || !ok || rename(tmp.c_str(),file.c_str())) {
    unlink(tmp.c_str());
    return false;
  }
  return true;
}

// One small index rather than one open per manifest. Iterating steamapps and
// checking each file stamp also catches removals, replacements and in-place edits.
struct Title {
  std::string id, name;
  long long last = 0;
  int flags = 0;
};

class Index {
  using Rows = std::map<std::string,Title>;
  Rows previous, current;
  int hits = 0;
  static constexpr size_t limit = 8u << 20;
  const std::string path = slot("steam.index");
  std::string original;
 public:
  Index() {
    if (!read(path,limit,original)) { original.clear(); return; }
    std::istringstream input(original);
    std::string key;
    Title t;
    while (input >> key >> std::quoted(t.id) >> std::quoted(t.name) >> t.last >> t.flags)
      previous.emplace(key,t);
  }
  template<class Parse>
  bool get(const std::string &file, Title &t, Parse parse, uint64_t &revision) {
    const auto key = stamp(file);
    revision = tag(key);
    auto found = previous.find(key);
    if (found != previous.end()) {
      t = found->second;
      ++hits;
    } else {
      if (!parse(t)) return false;
      if (key.empty() || key != stamp(file)) return true;
    }
    current.emplace(key,t);
    return true;
  }
  void finish() {
    if (tracing()) std::fprintf(stderr,"[cache] manifests reused=%d total=%zu\n",hits,current.size());
    if (path.empty() || (size_t(hits)==current.size() && current.size()==previous.size())) return;
    std::ostringstream stream;
    for (const auto &[key,t] : current)
      stream << key << ' ' << std::quoted(t.id) << ' ' << std::quoted(t.name) << ' ' << t.last << ' ' << t.flags << '\n';
    auto bytes=stream.str();
    if (bytes.size() <= limit && bytes != original) save(path,bytes);
  }
};

// The two RGBA planes are already scaled to the dimensions used by the UI.
// Validate dimensions and exact byte counts before publishing either plane.
struct Artwork {
  std::string path, source, version;
  int width, height;
  Artwork(const std::string &file, int w=280, int h=420, const std::string &recipe={})
      : path(slot(std::to_string(tag(recipe.empty() ? file : recipe+"|"+file)) + "-" + std::to_string(w) + ".thumb")),
        source(file), version(file.empty() ? recipe : stamp(file)), width(w), height(h) {}
  template<class Game> bool get(Game &game) const {
    std::string bytes;
    if (version.empty() || !read(path, 1u<<20,bytes)) return false;
    const auto split=bytes.find('\n');
    if (split==std::string::npos || split>512) return false;
    std::istringstream header(bytes.substr(0,split));
    std::string stored;
    int w,h,x,y;
    if (!(header >> stored >> w >> h >> x >> y) || stored!=version || w!=width || h!=height ||
        x<0 || y<0 || x>w || y>h || ((x==0)!=(y==0))) return false;
    const size_t middle=split+1+size_t(w)*h*4;
    if (middle + size_t(x)*y*4 != bytes.size()) return false;
    using Pixels=std::vector<uint8_t>;
    game.cara=std::make_shared<Pixels>(bytes.begin()+split+1,bytes.begin()+middle);
    game.caraW=w; game.caraH=h;
    game.originalW=x; game.originalH=y;
    game.originalAspect.reset();
    if (x) game.originalAspect=std::make_shared<Pixels>(bytes.begin()+middle,bytes.end());
    return true;
  }
  template<class Game> bool put(const Game &game) const {
    if (path.empty() || version.empty() || (!source.empty() && version!=stamp(source)) || !game.cara ||
        game.caraW!=width || game.caraH!=height) return false;
    std::string bytes=version+" "+std::to_string(width)+" "+std::to_string(height)+" "+
                      std::to_string(game.originalW)+" "+std::to_string(game.originalH)+"\n";
    auto add=[&](const auto &pixels) {
      if (pixels) bytes.append(reinterpret_cast<const char*>(pixels->data()),pixels->size());
    };
    add(game.cara);
    add(game.originalAspect);
    return bytes.size() <= (1u<<20) && save(path,bytes);
  }
};

inline void trim(uint64_t budget=256u<<20) {
  const auto root=slot("");
  if (root.empty()) return;
  std::error_code ec;
  struct Entry { time_t used; std::string file; uint64_t size; };
  std::vector<Entry> files;
  uint64_t total=0;
  for (std::filesystem::directory_iterator it(root,ec),end; !ec && it!=end; it.increment(ec)) {
    const auto &path=it->path();
    if (path.extension()!=".thumb") continue;
    struct stat st{};
    if (lstat(path.c_str(),&st) || !S_ISREG(st.st_mode)) continue;
    files.push_back({std::max(st.st_atime,st.st_mtime),path.string(),uint64_t(st.st_size)});
    total+=st.st_size;
  }
  if (total<=budget) return;
  std::sort(files.begin(),files.end(),[](const auto &a,const auto &b){return a.used<b.used;});
  for (const auto &file:files) {
    if (total<=budget) break;
    if (!unlink(file.file.c_str())) total-=file.size;
  }
}
struct Batch {
  size_t reused=0, decoded=0, saved=0;
  ~Batch() {
    if (saved) trim();
    if (tracing()) std::fprintf(stderr,"[cache] covers reused=%zu decoded=%zu saved=%zu\n",reused,decoded,saved);
  }
};
inline thread_local Batch *active=nullptr;
struct BatchScope {
  Batch counters;
  Batch *prior=active;
  BatchScope() { active=&counters; }
  ~BatchScope() { active=prior; }
};
}  // namespace panelcache
