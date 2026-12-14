/* neural_models.h — (2.7.5) the panel's side of the neural plugin's own models: the list of what is installed, the curated list of
   what may be had, what in the downloads folder can be imported, and the plugin's `neural-models` program that does the work.

   The plugin ships `neural-models` next to its module (neuralown::installedLibrary()), and the commands this file runs are its own
   (list | index | import PATH | remove NAME [--yes] | download ID [--accept]), every answer being `key = value` lines, the models of a list
   separated by a blank line, exit status 0 when it went well and, when not, one line `error = <English sentence>`. Nothing of the
   network is read here and no Vulkan: the panel and the tests share this file.

   NOTHING COSTS ANYTHING WHEN UNUSED. A process is started only for what the user asked (an import, a removal, a download) and for
   reading the list, and that only while the panel's «MODELOS» section is unfolded: when it is opened, after a job ends, and then
   every kRefresh seconds while it stays open (`tick`, which the panel calls once per loop and which does nothing at all when the
   section is folded and no process is running). One job at a time. Each runs in a process of its own, stdout in a temporary file,
   stdin and stderr in /dev/null, as the network's download is (preferencias.cpp, descargar).

   SPATIALHUB_NEURAL_MODELS_BIN names another program, for the tests. */
#pragma once

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "neural_plugin_ctl.h"

namespace neuralmodels {

constexpr double kRefresh = 5.0;   /* seconds between two readings of the list while the section is open */

/* ---- what the program says ---- */
struct Model {
  std::string name;       /* `official`, or the folder's name */
  bool installed = true;
  std::string folder, source, author, licence, format, training, nvidiaWeights;
  unsigned long long bytes = 0;
  bool usable = true;     /* what the plugin says it can run */
  std::string refusal;    /* why not, when it cannot */
  bool removable = false; /* the official one only when it is the plugin's own copy */
};
struct Entry {
  std::string id, name, author, page, licence, kind, nvidiaWeights, download, note, url;
  unsigned long long bytes = 0;
  bool fetchable = false;
  bool notice = false;   /* a third party's model derived from NVIDIA's weights: fetched only after its notice (`download ID --accept`) */
  std::string needsOfficial;   /* (2.8.2, plugin 0.4.3) `no`: it runs without the official extraction; empty: an older plugin, which needs it */
};
struct Candidate {
  enum Kind { File, Folder, Dll } kind = File;
  std::string path, name;
  unsigned long long bytes = 0;
};
using Block = std::map<std::string, std::string>;
/* the `key = value` lines of an answer as blocks: a blank line ends one. A key said twice keeps its last value */
inline std::vector<Block> blocks(const std::string &text) {
  std::vector<Block> out;
  Block now;
  size_t at = 0;
  while (at <= text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    const std::string line = neuralown::trimmed(text.substr(at, end - at));
    at = end + 1;
    if (line.empty()) {
      if (!now.empty()) out.push_back(std::move(now)), now.clear();
      continue;
    }
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    now[neuralown::trimmed(line.substr(0, eq))] = neuralown::trimmed(line.substr(eq + 1));
  }
  if (!now.empty()) out.push_back(std::move(now));
  return out;
}
inline std::string get(const Block &b, const char *k) {
  const auto it = b.find(k);
  return it == b.end() ? std::string() : it->second;
}
inline std::vector<Model> parseList(const std::string &text) {
  std::vector<Model> out;
  for (const Block &b : blocks(text)) {
    if (b.find("model") == b.end()) continue;
    Model m;
    m.name = get(b, "model");
    m.installed = get(b, "installed") != "0";
    m.folder = get(b, "folder"), m.source = get(b, "source"), m.author = get(b, "author"), m.licence = get(b, "licence");
    m.format = get(b, "format"), m.training = get(b, "training"), m.nvidiaWeights = get(b, "nvidia_weights");
    m.bytes = std::strtoull(get(b, "bytes").c_str(), nullptr, 10);
    m.usable = b.find("usable") == b.end() ? m.installed : get(b, "usable") == "1";
    m.refusal = get(b, "refusal");
    m.removable = get(b, "removable") == "1";
    out.push_back(std::move(m));
  }
  return out;
}
inline std::vector<Entry> parseIndex(const std::string &text) {
  std::vector<Entry> out;
  for (const Block &b : blocks(text)) {
    if (b.find("entry") == b.end()) continue;
    Entry e;
    e.id = get(b, "entry"), e.name = get(b, "name"), e.author = get(b, "author"), e.page = get(b, "page"), e.licence = get(b, "licence");
    e.kind = get(b, "kind"), e.nvidiaWeights = get(b, "nvidia_weights"), e.download = get(b, "download"), e.note = get(b, "note");
    e.fetchable = get(b, "fetchable") == "1", e.notice = e.fetchable && get(b, "notice") == "1";
    e.url = get(b, "url"), e.bytes = std::strtoull(get(b, "bytes").c_str(), nullptr, 10);
    e.needsOfficial = get(b, "needs_official");
    if (e.name.empty()) e.name = e.id;
    out.push_back(std::move(e));
  }
  return out;
}
/* the result of a job: ok only with exit status 0 and no `error =` line; else that line's sentence (the last one) */
struct Result {
  std::string what, subject;   /* import | remove | download, and the path, the name or the entry it was asked for */
  bool ok = false;
  std::string error, imported, removed;
};
inline Result parseResult(const std::string &text, int status) {
  Result r;
  for (const Block &b : blocks(text)) {
    if (b.count("error")) r.error = b.at("error");
    if (b.count("imported")) r.imported = b.at("imported");
    if (b.count("removed")) r.removed = b.at("removed");
  }
  r.ok = status == 0 && r.error.empty();
  if (!r.ok && r.error.empty()) r.error = status == 127 ? "the models program could not be started" : "the models program stopped without saying why";
  return r;
}

/* ---- where things are ---- */
inline std::string program() {
  if (const char *e = std::getenv("SPATIALHUB_NEURAL_MODELS_BIN"); e && e[0]) return ::access(e, X_OK) == 0 ? e : std::string();
  const std::string module = neuralown::installedLibrary();
  const size_t slash = module.rfind('/');
  if (module.empty() || slash == std::string::npos) return {};
  const std::string p = module.substr(0, slash) + "/neural-models";
  return ::access(p.c_str(), X_OK) == 0 ? p : std::string();
}
/* the user's models folder, where the program keeps them: the names in it are the ones `model =` takes */
inline std::string modelsDir() { return neuralown::pluginRoots()[0] + "/models"; }
inline std::vector<std::string> folderNames() {
  std::vector<std::string> out;
  if (DIR *d = ::opendir(modelsDir().c_str())) {
    while (const dirent *e = ::readdir(d)) {
      const std::string n = e->d_name;
      struct stat st {};
      if (n[0] != '.' && ::stat((modelsDir() + "/" + n).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) out.push_back(n);
    }
    ::closedir(d);
  }
  std::sort(out.begin(), out.end());
  return out;
}
/* the downloads folder: the desktop's own (user-dirs.dirs), else ~/Descargas, else ~/Downloads */
inline std::string downloadsDir() {
  const char *home = std::getenv("HOME");
  const std::string h = home ? home : "";
  std::string text;
  if (neuralown::readFile(neuralown::homeDir("XDG_CONFIG_HOME", "/.config") + "/user-dirs.dirs", &text)) {
    size_t at = 0;
    while ((at = text.find("XDG_DOWNLOAD_DIR=", at)) != std::string::npos) {
      const size_t line = text.rfind('\n', at);
      if (line != std::string::npos && at > line + 1 && text[line + 1] == '#') { at += 5; continue; }
      size_t a = at + 17, b = text.find('\n', a);
      std::string v = neuralown::trimmed(text.substr(a, b == std::string::npos ? std::string::npos : b - a));
      if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
      if (v.rfind("$HOME", 0) == 0) v = h + v.substr(5);
      struct stat st {};
      if (!v.empty() && v[0] == '/' && ::stat(v.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) return v;
      break;
    }
  }
  for (const char *n : {"/Descargas", "/Downloads"}) {
    struct stat st {};
    if (::stat((h + n).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) return h + n;
  }
  return {};
}
inline bool endsWith(const std::string &s, const char *tail) {
  const size_t n = std::char_traits<char>::length(tail);
  if (s.size() < n) return false;
  for (size_t i = 0; i < n; i++)
    if (std::tolower((unsigned char)s[s.size() - n + i]) != tail[i]) return false;
  return true;
}
/* what the downloads folder holds that could be imported: `*.safetensors` files, folders with a manifest.json, a model.safetensors
   or an adapter.safetensors, and `*.dll` files (listed to say they cannot be read). One level only, in name order */
inline std::vector<Candidate> candidates(const std::string &dir) {
  std::vector<Candidate> out;
  if (dir.empty()) return out;
  DIR *d = ::opendir(dir.c_str());
  if (!d) return out;
  while (const dirent *e = ::readdir(d)) {
    const std::string n = e->d_name;
    if (n[0] == '.') continue;
    const std::string path = dir + "/" + n;
    struct stat st {};
    if (::stat(path.c_str(), &st) != 0) continue;
    Candidate c;
    c.path = path, c.name = n;
    if (S_ISREG(st.st_mode)) {
      c.bytes = (unsigned long long)st.st_size;
      if (endsWith(n, ".safetensors")) c.kind = Candidate::File;
      else if (endsWith(n, ".dll")) c.kind = Candidate::Dll;
      else continue;
      out.push_back(std::move(c));
    } else if (S_ISDIR(st.st_mode)) {
      bool holds = false;
      for (const char *f : {"/manifest.json", "/model.safetensors", "/adapter.safetensors"}) holds = holds || ::access((path + f).c_str(), R_OK) == 0;
      if (!holds) continue;
      c.kind = Candidate::Folder;
      out.push_back(std::move(c));
    }
  }
  ::closedir(d);
  std::sort(out.begin(), out.end(), [](const Candidate &a, const Candidate &b) { return a.name < b.name; });
  return out;
}

/* ---- running the program ---- */
struct Runner {
  pid_t pid = 0;
  std::string out;                 /* the temporary file the answer goes to */
  std::vector<std::string> args;
  std::string what, subject;
};
inline bool spawn(Runner &r, const std::vector<std::string> &args, std::string *err = nullptr) {
  const std::string bin = program();
  if (bin.empty()) {
    if (err) *err = "no models program";
    return false;
  }
  const char *dir = std::getenv("XDG_RUNTIME_DIR");
  std::string tmp = std::string(dir && dir[0] == '/' ? dir : "/tmp") + "/spatialhub-models-XXXXXX";
  const int fd = ::mkstemp(&tmp[0]);
  if (fd < 0) {
    if (err) *err = "no temporary file";
    return false;
  }
  std::vector<char *> argv;
  argv.push_back(const_cast<char *>(bin.c_str()));
  for (const std::string &a : args) argv.push_back(const_cast<char *>(a.c_str()));
  argv.push_back(nullptr);
#ifdef _WIN32
  const pid_t pid = -1;   /* (M8) the plugin's models program is not on Windows yet (M4) */
#else
  const pid_t pid = ::fork();
#endif
  if (pid < 0) {
    ::close(fd);
    ::unlink(tmp.c_str());
    if (err) *err = "could not start a process";
    return false;
  }
#ifndef _WIN32
  if (pid == 0) {
    const int none = ::open("/dev/null", O_RDWR);
    if (none >= 0) ::dup2(none, 0), ::dup2(none, 2);
    ::dup2(fd, 1);
    ::execv(bin.c_str(), argv.data());
    ::_exit(127);
  }
#endif
  ::close(fd);
  r.pid = pid, r.out = tmp, r.args = args;
  return true;
}
/* the process ended? Then its exit status and what it printed (the file is gone) */
inline bool poll(Runner &r, int *status, std::string *text) {
  if (r.pid <= 0) return false;
  int st = 0;
  if (::waitpid(r.pid, &st, WNOHANG) == 0) return false;
  r.pid = 0;
  *status = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
  text->clear();
  neuralown::readFile(r.out, text);
  ::unlink(r.out.c_str());
  return true;
}

/* ---- the state the panel keeps ---- */
struct State {
  Runner job, listing;
  std::vector<Model> models;
  std::vector<Entry> index;
  std::vector<Candidate> found;
  bool loaded = false, indexLoaded = false, dirty = true;
  double listedAt = -1e9;
  std::vector<Result> done;   /* finished jobs, not yet taken */
};
inline State &state() {
  static State s;
  return s;
}
inline double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
inline bool busy() { return state().job.pid > 0; }

/* one job for what the user asked: false when another runs or it could not start */
inline bool startJob(const std::string &what, const std::string &subject, const std::vector<std::string> &args, std::string *err = nullptr) {
  State &s = state();
  if (s.job.pid > 0) {
    if (err) *err = "busy";
    return false;
  }
  if (!spawn(s.job, args, err)) return false;
  s.job.what = what, s.job.subject = subject;
  return true;
}
/* the section was just opened: read everything again at the next tick */
inline void opened() { state().dirty = true; }

/* The panel calls this once per loop. `wanted`: the section is unfolded, on the page that is in sight. Folded, it only looks at the
   processes that are already running. True when something the rows show changed (a job ended, the list was read) */
inline bool tick(bool wanted, double now = seconds()) {
  State &s = state();
  bool changed = false;
  int status = 0;
  std::string text;
  if (poll(s.job, &status, &text)) {
    Result r = parseResult(text, status);
    r.what = s.job.what, r.subject = s.job.subject;
    s.done.push_back(std::move(r));
    s.dirty = true;
    changed = true;
  }
  if (poll(s.listing, &status, &text)) {
    if (status == 0 && !s.listing.args.empty() && s.listing.args[0] == "list") s.models = parseList(text), s.loaded = true, s.listedAt = now;
    else if (status == 0 && !s.listing.args.empty() && s.listing.args[0] == "index") s.index = parseIndex(text), s.indexLoaded = true;
    else if (!s.loaded) s.loaded = true, s.listedAt = now;   /* a program that fails leaves the rows as they are: no endless asking */
    changed = true;
  }
  if (wanted && s.listing.pid <= 0 && s.job.pid <= 0 && !program().empty()) {
    if (s.dirty || now - s.listedAt >= kRefresh) {
      s.found = candidates(downloadsDir());
      s.dirty = false;
      s.listedAt = now;
      spawn(s.listing, {"list"});
      changed = true;
    } else if (!s.indexLoaded && s.loaded) {
      spawn(s.listing, {"index"});   /* the curated list does not change while the panel is open: once */
    }
  }
  return changed;
}
/* (2.8.2) the curated list read once, also with «MODELOS» folded («Lo esencial» and the first-run picker ask what a model needs) */
inline void wantIndex() {
  State &s = state();
  if (s.indexLoaded || s.listing.pid > 0 || program().empty()) return;
  spawn(s.listing, {"index"});
}
/* whether the installed plugin runs `id` without the official extraction: 1 it needs it, 0 it does not, -1 not known (yet) */
inline int needsOfficial(const std::string &id) {
  const State &s = state();
  if (!s.indexLoaded) return -1;
  for (const Entry &e : s.index)
    if (e.id == id) return e.needsOfficial == "no" ? 0 : 1;
  return -1;
}
/* the oldest finished job, taken; false when there is none */
inline bool takeDone(Result *r) {
  State &s = state();
  if (s.done.empty()) return false;
  *r = s.done.front();
  s.done.erase(s.done.begin());
  return true;
}

}  // namespace neuralmodels
