/* screensavers.cpp — what of the screen savers touches the system: what is chosen, the drawings there are, and bringing the others (screensavers.h) */
#include "../screensavers.h"
#include "../meshes.h"
#include "../sha256.h"

#include "../util.h"
#include "../wallpaper.h"
#include "ball_spv.h"
#include "bubbles_spv.h"
#include "lights_spv.h"
#include "recorded_spv.h"
#include "snow_spv.h"
#include "stars_spv.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <spawn.h>
#include <sstream>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char **environ;

namespace screensavers {
namespace fs = std::filesystem;
namespace {
std::string env(const char *k) {
  const char *v = std::getenv(k);
  return v ? v : "";
}
std::string readAll(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
std::string folder() {
  const std::string x = env("XDG_DATA_HOME");
  return (!x.empty() ? x : env("HOME") + "/.local/share") + "/odysseyvk/screensavers/" + std::to_string(kAbi);
}
std::string fileOf(const std::string &id) { return folder() + "/" + id + ".spv"; }
std::string solidsOf(const std::string &id) { return folder() + "/" + id + ".mesh"; }
bool hasSolids(const std::string &id) { return folkOf(id) == 6; }
struct Inside {
  const char *id;
  const unsigned char *bytes;
  unsigned n;
};
const Inside kInside[] = {{"bubbles", bubblesSpv, bubblesSpv_len}, {"snow", snowSpv, snowSpv_len}, {"stars", starsSpv, starsSpv_len},
                          {"lights", lightsSpv, lightsSpv_len},    {"ball", ballSpv, ballSpv_len}, {kX, recordedSpv, recordedSpv_len}};
bool get(const std::string &url, const std::string &to) {
  std::vector<std::string> a = {"curl", "-fsSL", "--proto", "=https,file", "--max-time", "60", "--max-filesize", "600000", "-o", to, "--", url};
  std::vector<char *> v;
  for (std::string &s : a) v.push_back(s.data());
  v.push_back(nullptr);
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  for (int f = 0; f < 3; f++) posix_spawn_file_actions_addopen(&fa, f, "/dev/null", O_RDWR, 0);
  pid_t p = 0;
  const int r = posix_spawnp(&p, "curl", &fa, nullptr, v.data(), environ);
  posix_spawn_file_actions_destroy(&fa);
  int st = 0;
  return r == 0 && ::waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) == 0;
}
std::mutex g_lock;
std::string g_now, g_failed;   /* the one being brought; why the last one did not come */
}  // namespace

std::string base() {
  const std::string t = env("ODYSSEYVK_SCREENSAVERS_RAW");   /* tests */
  return t.empty() ? "https://raw.githubusercontent.com/the-cave-dweller/SpatialHub/main/screensavers/" + std::to_string(kAbi) + "/" : t;
}

std::string keptFile() { return rutaConfigOdyssey("screensaver"); }
Choice of(const std::string &key) {
  const auto kept = parse(readAll(keptFile()));
  const auto it = kept.find(key);
  return it == kept.end() ? Choice{} : it->second;
}
bool choose(const std::string &key, const Choice &c, std::string *err) {
  auto kept = parse(readAll(keptFile()));
  kept[key] = c;
  std::string text;
  for (const auto &[k, v] : kept) text += lineOf(k, v) + "\n";
  const std::string to = keptFile(), part = to + ".part";
  std::error_code ec;
  fs::create_directories(fs::path(to).parent_path(), ec);
  {
    std::ofstream f(part, std::ios::trunc);
    f << text;
    if (!f.flush()) {
      if (err) *err = std::strerror(errno);
      return false;
    }
  }
  if (::rename(part.c_str(), to.c_str()) == 0) return true;
  if (err) *err = std::strerror(errno);
  return false;
}

bool here(const std::string &id) {
  for (const Inside &i : kInside)
    if (id == i.id) return true;
  return find(id) && fs::exists(fileOf(id)) && (!hasSolids(id) || fs::exists(solidsOf(id)));
}
bool drawing(const std::string &id, std::vector<uint32_t> &words, std::string *err) {
  std::string bytes;
  for (const Inside &i : kInside)
    if (id == i.id) bytes.assign((const char *)i.bytes, i.n);
  if (bytes.empty() && find(id)) bytes = readAll(fileOf(id));
  if (!isDrawing(bytes)) {
    if (err) *err = id + " is not downloaded";
    return false;
  }
  words.resize(bytes.size() / 4);
  std::memcpy(words.data(), bytes.data(), bytes.size());
  return true;
}

std::string solids(const std::string &id) { return find(id) && hasSolids(id) ? readAll(solidsOf(id)) : std::string(); }

bool canFetch() {
  static const bool there = [] {
    std::stringstream p(env("PATH"));
    for (std::string d; std::getline(p, d, ':');)
      if (!d.empty() && ::access((d + "/curl").c_str(), X_OK) == 0) return true;
    return false;
  }();
  return there;
}
std::string fetching() {
  std::lock_guard<std::mutex> g(g_lock);
  return g_now;
}
std::string failed() {
  std::lock_guard<std::mutex> g(g_lock);
  return g_failed;
}
bool fetch(const std::string &id, std::string *err) {
  const One *o = find(id);
  if (!o || o->elegant || here(id)) return false;
  {
    std::lock_guard<std::mutex> g(g_lock);
    if (!g_now.empty()) {
      if (err) *err = "another one is on its way";
      return false;
    }
    g_now = id, g_failed.clear();
  }
  std::thread([id] {
    std::error_code ec;
    fs::create_directories(folder(), ec);
    const std::string index = folder() + "/.index", part = folder() + "/." + id + ".part";
    std::string why;
    if (!get(base() + "index", index)) why = "there is no connection, or it is not there";
    const std::vector<Entry> list = readIndex(readAll(index));
    std::vector<std::pair<std::string, std::string>> files = {{id, ".spv"}};   /* its name in the list, and its ending */
    if (hasSolids(id)) files.push_back({id + ".mesh", ""});
    for (const auto &[name, ending] : files) {
      Entry e;
      for (const Entry &x : list)
        if (x.name == name) e = x;
      if (why.empty() && e.name.empty()) why = "it is not in the list";
      if (why.empty() && !get(base() + name + ending, part)) why = "it did not come whole";
      if (!why.empty()) break;
      const std::string bytes = readAll(part);
      meshes::File m;
      if (bytes.size() != e.bytes || sha256Hex(bytes) != e.sha || !(ending.empty() ? meshes::read(bytes, m) : isDrawing(bytes))) why = "it is not what the list says";
      else if (::rename(part.c_str(), (folder() + "/" + name + ending).c_str()) != 0) why = std::strerror(errno);
    }
    ::unlink(part.c_str()), ::unlink(index.c_str());
    if (!why.empty()) std::fprintf(stderr, "[screensaver] %s: %s\n", id.c_str(), why.c_str());
    std::lock_guard<std::mutex> g(g_lock);
    g_now.clear(), g_failed = why.empty() ? std::string() : id;
  }).detach();
  return true;
}
bool remove(const std::string &id) {
  const One *o = find(id);
  if (!o || o->elegant) return false;
  if (hasSolids(id)) ::unlink(solidsOf(id).c_str());
  return ::unlink(fileOf(id).c_str()) == 0;
}

}  // namespace screensavers
