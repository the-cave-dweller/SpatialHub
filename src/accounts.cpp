/* accounts.cpp — see accounts.h */
#include "accounts.h"
#include "library_schedule.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <functional>
#include <poll.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "json_mini.h"
#include "util.h"

extern char **environ;

namespace accounts {

namespace {

const char *kKey[kCount] = {"epic", "gog", "amazon"};
const char *kName[kCount] = {"Epic Games", "GOG", "Amazon Games"};
const char *kTool[kCount] = {"legendary", "gogdl", "nile"};
/* GOG's client for Galaxy, the one gogdl exchanges the code with (gogdl/auth.py): its login page has to be the same */
const char *kGogLogin =
    "https://auth.gog.com/auth?client_id=46899977096215655&redirect_uri=https%3A%2F%2Fembed.gog.com%2Fon_login_success%3Forigin%3Dclient"
    "&response_type=code&layout=client2";

std::string home() {
  const char *h = std::getenv("HOME");
  return h ? h : "";
}
bool exists(const std::string &p) {
  struct stat sb;
  return !p.empty() && ::stat(p.c_str(), &sb) == 0;
}
long long mtimeOf(const std::string &p) {
  struct stat sb;
  return ::stat(p.c_str(), &sb) == 0 ? (long long)sb.st_mtim.tv_sec * 1000 + sb.st_mtim.tv_nsec / 1000000 : 0;
}
bool readAll(const std::string &p, std::string &out) {
  out.clear();
  FILE *f = std::fopen(p.c_str(), "rbe");
  if (!f) return false;
  char b[65536];
  size_t n;
  while ((n = std::fread(b, 1, sizeof b, f)) > 0 && out.size() < (64u << 20)) out.append(b, n);
  std::fclose(f);
  return true;
}
bool writeAtomic(const std::string &p, const std::string &text, mode_t mode = 0644) {
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(p).parent_path(), ec);
  const std::string tmp = p + ".new";
  const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
  if (fd < 0) return false;
  size_t done = 0;
  while (done < text.size()) {
    const ssize_t n = ::write(fd, text.data() + done, text.size() - done);
    if (n <= 0) break;
    done += (size_t)n;
  }
  ::close(fd);
  if (done != text.size() || ::rename(tmp.c_str(), p.c_str()) != 0) {
    ::unlink(tmp.c_str());
    return false;
  }
  return true;
}

std::string configDir(int a) { return rutaConfigOdyssey("stores") + "/" + kKey[a]; }
/* the sessions' folder, made only for this user: the tools keep their tokens there */
void privateDir(int a) {
  std::error_code ec;
  std::filesystem::create_directories(configDir(a), ec);
  ::chmod(rutaConfigOdyssey("stores").c_str(), 0700);
  ::chmod(configDir(a).c_str(), 0700);
}
std::string cacheBase() {
  const char *x = std::getenv("XDG_CACHE_HOME");
  return (x && *x == '/' ? std::string(x) : home() + "/.cache") + "/spatialhub";
}
std::string cacheFile(int a) { return cacheBase() + "/stores/" + kKey[a] + ".json"; }
std::string markFile(int a) { return cacheBase() + "/stores/" + kKey[a] + ".refreshing"; }
std::string errorFile(int a) { return cacheBase() + "/stores/" + kKey[a] + ".error"; }
std::string codeFile(int a) { return configDir(a) + "/.code"; }
std::string gogAuth() { return configDir(kGog) + "/auth.json"; }
std::string coverPath(int a, const std::string &id) {
  std::string safe;
  for (unsigned char c : id) safe += std::isalnum(c) || c == '-' || c == '_' ? (char)c : '_';
  return cacheBase() + "/covers/" + kKey[a] + "-" + safe;
}
/* what each tool is told about where its things go */
std::vector<std::string> toolEnv(int a) {
  if (a == kEpic) return {"LEGENDARY_CONFIG_PATH=" + configDir(a)};
  if (a == kAmazon) return {"NILE_CONFIG_PATH=" + configDir(a)};
  return {};
}
/* the tool's command (gogdl takes its file as an option, before the action) */
std::vector<std::string> toolArgs(int a, std::initializer_list<std::string> rest) {
  std::vector<std::string> v = {toolPath(a)};
  if (a == kGog) v.insert(v.end(), {"--auth-config-path", gogAuth()});
  v.insert(v.end(), rest.begin(), rest.end());
  return v;
}

/* Runs `argv` (the first one, a full path) with the environment plus `env`, and keeps its standard output and the end of its
   errors. Everything the child needs is made before fork(): the panel has threads. False if it did not end with 0 */
bool run(const std::vector<std::string> &argv, const std::vector<std::string> &env, std::string *out, std::string *err, int seconds,
         const std::function<void(const std::string &)> &onLine = nullptr) {
  if (argv.empty() || argv[0].empty() || argv[0][0] != '/') {
    if (err) *err = argv.empty() ? std::string() : argv[0] + ": not found";
    return false;
  }
  std::vector<std::string> envs;
  for (char **e = environ; e && *e; e++) {
    const std::string s = *e;
    const size_t eq = s.find('=');
    bool over = false;
    for (const std::string &x : env)
      if (eq != std::string::npos && x.compare(0, eq + 1, s, 0, eq + 1) == 0) over = true;
    if (!over) envs.push_back(s);
  }
  envs.insert(envs.end(), env.begin(), env.end());
  std::vector<char *> av, ev;
  for (const std::string &s : argv) av.push_back(const_cast<char *>(s.c_str()));
  for (const std::string &s : envs) ev.push_back(const_cast<char *>(s.c_str()));
  av.push_back(nullptr), ev.push_back(nullptr);
  int po[2], pe[2];
  if (::pipe2(po, O_CLOEXEC) != 0) return false;
  if (::pipe2(pe, O_CLOEXEC) != 0) {
    ::close(po[0]), ::close(po[1]);
    return false;
  }
  const pid_t pid = ::fork();
  if (pid < 0) {
    ::close(po[0]), ::close(po[1]), ::close(pe[0]), ::close(pe[1]);
    return false;
  }
  if (pid == 0) {
    const int devNull = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
    if (devNull >= 0) ::dup2(devNull, 0);
    ::dup2(po[1], 1), ::dup2(pe[1], 2);
    ::execve(av[0], av.data(), ev.data());
    ::_exit(127);
  }
  ::close(po[1]), ::close(pe[1]);
  std::string o, e;
  const time_t until = ::time(nullptr) + seconds;
  bool openO = true, openE = true;
  while (openO || openE) {
    pollfd fds[2] = {{po[0], POLLIN, 0}, {pe[0], POLLIN, 0}};
    const int r = ::poll(fds, 2, 1000);
    if (r < 0 && errno != EINTR) break;
    char b[16384];
    for (int k = 0; k < 2; k++) {
      if (!(fds[k].revents & (POLLIN | POLLHUP))) continue;
      const ssize_t n = ::read(fds[k].fd, b, sizeof b);
      if (n > 0) {
        std::string &to = k == 0 ? o : e;
        const size_t from = to.size();
        to.append(b, (size_t)n);
        /* (phase 2) each line as it comes (the progress of a download), \r ones too */
        if (onLine) {
          size_t start = to.find_last_of("\n\r", from == 0 ? 0 : from - 1);
          start = start == std::string::npos || from == 0 ? 0 : start + 1;
          for (size_t q = to.find_first_of("\n\r", from); q != std::string::npos; q = to.find_first_of("\n\r", start)) {
            onLine(to.substr(start, q - start));
            start = q + 1;
          }
        }
        /* a long download says a lot: only the end is kept */
        if (to.size() > (8u << 20) && k == 1) to.erase(0, to.size() - (1u << 20));
      } else {
        (k == 0 ? openO : openE) = false;
      }
    }
    if (::time(nullptr) > until) {
      ::kill(pid, SIGTERM);
      break;
    }
  }
  ::close(po[0]), ::close(pe[0]);
  int st = 0;
  ::waitpid(pid, &st, 0);
  if (out) *out = o;
  if (err) {
    /* its last line that says something (the tools write their log there) */
    std::string last;
    size_t p = 0;
    while (p < e.size()) {
      size_t q = e.find('\n', p);
      if (q == std::string::npos) q = e.size();
      if (!strTrim(e.substr(p, q - p)).empty()) last = strTrim(e.substr(p, q - p));
      p = q + 1;
    }
    *err = last;
  }
  return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

/* an address with curl (as the rest of the program does), with headers; false if it did not come */
bool fetch(const std::string &url, const std::vector<std::string> &headers, std::string *body, const std::string &toFile = std::string()) {
  const std::string curl = findInPath("curl");
  std::vector<std::string> a = {curl, "-fsSL", "--proto", "=https", "--max-time", "60", "--max-filesize", "20000000"};
  for (const std::string &h : headers) a.insert(a.end(), {"-H", h});
  if (!toFile.empty()) a.insert(a.end(), {"-o", toFile});
  a.insert(a.end(), {"--", url});
  return run(a, {}, body, nullptr, 90);
}

/* the code inside what was pasted: Epic's JSON («"authorizationCode":"…"»), an address («…code=…&…») or the code alone */
std::string codeIn(const std::string &pasted, const char *param) {
  const std::string t = strTrim(pasted);
  json::Value v;
  if (json::parse(t, v) && v.isObject()) {
    for (const char *k : {"authorizationCode", "code", "authorization_code"})
      if (!v.text(k).empty()) return v.text(k);
  }
  const std::string p = std::string(param) + "=";
  for (size_t at = t.find(p); at != std::string::npos; at = t.find(p, at + 1))
    if (at == 0 || t[at - 1] == '?' || t[at - 1] == '&') {
      const size_t b = at + p.size(), e = t.find_first_of("&# \"", b);
      return t.substr(b, e == std::string::npos ? std::string::npos : e - b);
    }
  /* the code by itself: letters, figures and a few signs, without spaces */
  if (!t.empty() && t.size() < 4096 && t.find_first_of(" \t\n\"{}<>") == std::string::npos) return t;
  return "";
}

void setError(int a, const std::string &e) {
  if (e.empty()) ::unlink(errorFile(a).c_str());
  else writeAtomic(errorFile(a), e + "\n");
}

/* ---- the library of each store, brought by its tool or its web API ---- */
struct Item {
  std::string id, title, coverUrl, platform;
  bool installed = false;
};

bool epicLibrary(std::vector<Item> &items, std::string &user, std::string *err) {
  std::string out;
  if (!run(toolArgs(kEpic, {"list", "--json"}), toolEnv(kEpic), &out, err, 900)) return false;
  json::Value v;
  if (!json::parse(out, v) || !v.isArray()) {
    if (err) *err = "legendary list: not JSON";
    return false;
  }
  for (const json::Value &g : v.items) {
    Item it;
    it.id = g.text("app_name"), it.title = g.text("app_title");
    if (const json::Value *m = g.get("metadata"))
      if (const json::Value *imgs = m->get("keyImages"); imgs && imgs->isArray()) {
        /* the vertical box art first, as Heroic and the Epic launcher show it */
        for (const char *type : {"DieselGameBoxTall", "Thumbnail", "DieselGameBox"}) {
          for (const json::Value &k : imgs->items)
            if (k.text("type") == type && !k.text("url").empty()) {
              it.coverUrl = k.text("url");
              break;
            }
          if (!it.coverUrl.empty()) break;
        }
      }
    if (!it.id.empty()) items.push_back(it);
  }
  std::string inst;
  json::Value iv;
  if (!run(toolArgs(kEpic, {"list-installed", "--json"}), toolEnv(kEpic), &inst, err, 300) ||
      !json::parse(inst, iv) || !iv.isArray()) {
    if (err && err->empty()) *err = "legendary: incomplete installed list";
    return false;
  }
  for (const json::Value &g : iv.items)
    for (Item &it : items)
      if (it.id == g.text("app_name")) it.installed = true, it.platform = g.text("platform");
  std::string u;
  json::Value uv;
  if (readAll(configDir(kEpic) + "/user.json", u) && json::parse(u, uv)) user = uv.text("displayName");
  return true;
}

/* GOG: gogdl gives a valid token (it renews it if it expired) and the library comes from GOG's site, page by page */
bool gogLibrary(std::vector<Item> &items, std::string &user, std::string *err) {
  std::string out;
  if (!run(toolArgs(kGog, {"auth"}), {}, &out, err, 120)) return false;
  json::Value cred;
  if (!json::parse(out, cred) || cred.text("access_token").empty()) {
    if (err) *err = "gogdl auth: no token";
    return false;
  }
  const std::vector<std::string> auth = {"Authorization: Bearer " + cred.text("access_token")};
  std::string body;
  json::Value uv;
  if (fetch("https://embed.gog.com/userData.json", auth, &body) && json::parse(body, uv)) user = uv.text("username");
  int pages = 1;
  for (int page = 1; page <= pages && page <= 60; page++) {
    if (!fetch("https://embed.gog.com/account/getFilteredProducts?mediaType=1&sortBy=title&page=" + std::to_string(page), auth, &body)) {
      if (err) *err = "embed.gog.com: getFilteredProducts";
      return false;
    }
    json::Value v;
    if (!json::parse(body, v) || !v.get("products") || !v.get("products")->isArray()) {
      if (err) *err = "GOG: incomplete library page";
      return false;
    }
    if (const json::Value *tp = v.get("totalPages"); tp && tp->kind == json::Value::Number) pages = std::max(1, std::atoi(tp->s.c_str()));
    if (pages > 60) { if (err) *err = "GOG: page limit exceeded"; return false; }
    if (const json::Value *ps = v.get("products"); ps && ps->isArray())
      for (const json::Value &p : ps->items) {
        Item it;
        const json::Value *id = p.get("id");
        it.id = id ? id->s : std::string();   /* a number, kept as GOG wrote it */
        it.title = p.text("title");
        /* the horizontal image for now; the vertical one is asked of GOG's game database when the covers come */
        if (!p.text("image").empty()) it.coverUrl = "https:" + p.text("image") + ".jpg";
        if (!it.id.empty()) items.push_back(it);
      }
  }
  /* (phase 2) what was installed from here */
  std::string t;
  json::Value reg;
  const auto installedPath = configDir(kGog) + "/installed.json";
  const bool hasRegistry = exists(installedPath);
  if (hasRegistry && (!readAll(installedPath, t) || !json::parse(t, reg) || !reg.isArray())) {
    if (err) *err = "Invalid installed.json";
    return false;
  }
  if (hasRegistry)
    for (const json::Value &g : reg.items)
      for (Item &it : items)
        if (it.id == g.text("id")) it.installed = true, it.platform = g.text("platform");
  return true;
}

/* Amazon: nile brings it to its own file (library.json) */
bool amazonLibrary(std::vector<Item> &items, std::string &user, std::string *err) {
  if (!run(toolArgs(kAmazon, {"library", "sync"}), toolEnv(kAmazon), nullptr, err, 600)) return false;
  std::string t;
  json::Value v;
  if (!readAll(configDir(kAmazon) + "/nile/library.json", t) || !json::parse(t, v) || !v.isArray()) {
    if (err) *err = "nile: library.json";
    return false;
  }
  for (const json::Value &e : v.items) {
    const json::Value *p = e.get("product");
    const json::Value &prod = p ? *p : e;
    Item it;
    it.id = prod.text("id"), it.title = prod.text("title");
    if (const json::Value *pd = prod.get("productDetail")) {
      const json::Value *d = pd->get("details");
      for (const char *k : {"pgCrownImageUrl", "logoUrl", "iconUrl"}) {
        if (d && !d->text(k).empty()) it.coverUrl = d->text(k);
        else if (!pd->text(k).empty()) it.coverUrl = pd->text(k);
        if (!it.coverUrl.empty()) break;
      }
    }
    if (!it.id.empty()) items.push_back(it);
  }
  const auto installedPath = configDir(kAmazon) + "/nile/installed.json";
  const bool hasRegistry = exists(installedPath);
  if (hasRegistry && (!readAll(installedPath, t) || !json::parse(t, v) || !v.isArray())) {
    if (err) *err = "Invalid installed.json";
    return false;
  }
  if (hasRegistry)
    for (const json::Value &g : v.items)
      for (Item &it : items)
        if (it.id == g.text("id")) it.installed = true, it.platform = "Windows";
  std::string u;
  json::Value uv;
  if (readAll(configDir(kAmazon) + "/nile/user.json", u) && json::parse(u, uv))
    if (const json::Value *x = uv.get("extensions"))
      if (const json::Value *ci = x->get("customer_info")) user = ci->text("given_name").empty() ? ci->text("name") : ci->text("given_name");
  return true;
}

bool writeCache(int a, const std::vector<Item> &items, const std::string &user) {
  json::Value root = json::Value::object(), games = json::Value::array();
  root.at("updated") = json::Value();
  root.at("updated").kind = json::Value::Number, root.at("updated").s = std::to_string((long long)::time(nullptr));
  root.at("user") = json::Value::str(user);
  for (const Item &it : items) {
    json::Value g = json::Value::object();
    g.at("id") = json::Value::str(it.id), g.at("title") = json::Value::str(it.title), g.at("cover_url") = json::Value::str(it.coverUrl);
    g.at("installed") = json::Value::boolean(it.installed), g.at("platform") = json::Value::str(it.platform);
    games.items.push_back(g);
  }
  root.at("games") = games;
  return writeAtomic(cacheFile(a), json::write(root, 1) + "\n");
}

/* the covers that are not here yet; GOG's vertical one comes from its game database */
int fetchCovers(int a, const std::vector<Item> &items) {
  int got = 0;
  std::error_code ec;
  std::filesystem::create_directories(cacheBase() + "/covers", ec);
  for (const Item &it : items) {
    if (got >= 600) break;
    const std::string dst = coverPath(a, it.id);
    if (exists(dst)) continue;
    std::string url = it.coverUrl;
    if (a == kGog) {
      std::string body;
      json::Value v;
      if (fetch("https://gamesdb.gog.com/platforms/gog/external_releases/" + it.id, {}, &body) && json::parse(body, v))
        if (const json::Value *g = v.get("game"))
          if (const json::Value *vc = g->get("vertical_cover"); vc && !vc->text("url_format").empty()) {
            std::string f = vc->text("url_format");
            for (const char *k : {"{formatter}", "{ext}"}) {
              const size_t at = f.find(k);
              if (at != std::string::npos) f.replace(at, std::strlen(k), std::strcmp(k, "{ext}") == 0 ? "jpg" : "");
            }
            if (const size_t at = f.find("_.jpg"); at != std::string::npos) f.replace(at, 5, ".jpg");
            url = f;
          }
    }
    if (url.empty()) continue;
    const std::string part = dst + ".part";
    if (fetch(url, {}, nullptr, part) || (a == kGog && url != it.coverUrl && !it.coverUrl.empty() && fetch(it.coverUrl, {}, nullptr, part))) {
      if (::rename(part.c_str(), dst.c_str()) == 0) got++;
    } else {
      ::unlink(part.c_str());
    }
  }
  return got;
}

bool signedInFiles(int a) {
  if (a == kEpic) return exists(configDir(a) + "/user.json");
  if (a == kGog) {
    std::string t;
    json::Value v;
    return readAll(gogAuth(), t) && json::parse(t, v) && v.isObject() && !v.fields.empty();
  }
  return exists(configDir(a) + "/nile/user.json");
}

/* the tools' own sign in, with the code the user pasted (the file the panel left, read and removed here) */
bool signInNow(int a, std::string *err) {
  std::string code;
  if (!readAll(codeFile(a), code)) return true;   /* nothing to sign in with */
  ::unlink(codeFile(a).c_str());
  code = strTrim(code);
  if (a == kEpic) return run(toolArgs(kEpic, {"auth", "--code", code}), toolEnv(kEpic), nullptr, err, 120) && signedInFiles(a);
  if (a == kGog) return run(toolArgs(kGog, {"auth", "--code", code}), {}, nullptr, err, 120) && signedInFiles(a);
  std::string t;
  json::Value p;
  if (!readAll(configDir(kAmazon) + "/login.json", t) || !json::parse(t, p)) {
    if (err) *err = "nile: the login was not started here";
    return false;
  }
  const bool ok = run(toolArgs(kAmazon, {"register", "--code", code, "--client-id", p.text("client_id"), "--code-verifier",
                                        p.text("code_verifier"), "--serial", p.text("serial")}),
                      toolEnv(kAmazon), nullptr, err, 120) &&
                  signedInFiles(a);
  if (ok) ::unlink((configDir(kAmazon) + "/login.json").c_str());
  return ok;
}

bool refreshing(int a) {
  std::string t;
  if (!readAll(markFile(a), t)) return false;
  const long pid = std::atol(t.c_str());
  return pid > 0 && (::kill((pid_t)pid, 0) == 0 || errno == EPERM);
}


/* ---- (phase 2) installing ---- */
std::string gamesBase() { return home() + "/Games/SpatialHub"; }
std::string safeName(const std::string &id) {
  std::string safe;
  for (unsigned char c : id) safe += std::isalnum(c) || c == '-' || c == '_' ? (char)c : '_';
  return safe;
}
std::string installFile(int a, const std::string &id) { return cacheBase() + "/stores/install-" + kKey[a] + "-" + safeName(id) + ".json"; }
bool alive(long pid) { return pid > 0 && (::kill((pid_t)pid, 0) == 0 || errno == EPERM); }

/* GOG keeps no list of what it installed: this one is ours ([{"id", "path", "platform"}]) */
std::string gogInstalledFile() { return configDir(kGog) + "/installed.json"; }
json::Value gogInstalled() {
  std::string t;
  json::Value v;
  if (!readAll(gogInstalledFile(), t) || !json::parse(t, v) || !v.isArray()) v = json::Value::array();
  return v;
}
/* where gogdl left it: the folder with its goggame-<id>.info, inside the games' folder */
std::string findGogInstall(const std::string &id) {
  std::error_code ec;
  const std::string info = "goggame-" + id + ".info";
  for (auto it = std::filesystem::recursive_directory_iterator(gamesBase(), ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
    if (it.depth() > 2) {
      it.disable_recursion_pending();
      continue;
    }
    if (it->path().filename() == info) return it->path().parent_path().string();
  }
  return "";
}

/* what is installed now, written into the library's file (the panel takes it from there) */
void updateInstalled(int a) {
  std::string t;
  json::Value v;
  if (!readAll(cacheFile(a), t) || !json::parse(t, v)) return;
  std::vector<std::pair<std::string, std::string>> inst;   /* id, platform */
  if (a == kEpic) {
    std::string out;
    json::Value iv;
    if (run(toolArgs(kEpic, {"list-installed", "--json"}), toolEnv(kEpic), &out, nullptr, 300) && json::parse(out, iv) && iv.isArray())
      for (const json::Value &g : iv.items) inst.emplace_back(g.text("app_name"), g.text("platform"));
  } else if (a == kGog) {
    for (const json::Value &g : gogInstalled().items) inst.emplace_back(g.text("id"), g.text("platform"));
  } else {
    json::Value iv;
    if (readAll(configDir(kAmazon) + "/nile/installed.json", t) && json::parse(t, iv) && iv.isArray())
      for (const json::Value &g : iv.items) inst.emplace_back(g.text("id"), "Windows");
  }
  if (json::Value *gs = v.get("games"); gs && gs->isArray())
    for (json::Value &g : gs->items) {
      bool on = false;
      std::string plat;
      for (const auto &p : inst)
        if (p.first == g.text("id")) on = true, plat = p.second;
      g.at("installed") = json::Value::boolean(on);
      if (on) g.at("platform") = json::Value::str(plat);
    }
  writeAtomic(cacheFile(a), json::write(v, 1) + "\n");
}

/* starts this program again, loose, with those arguments (the refresh, an install) */
void spawnSelf(const std::vector<std::string> &args) {
  char self[4096];
  const ssize_t n = ::readlink("/proc/self/exe", self, sizeof self - 1);
  if (n <= 0) return;
  self[n] = '\0';
  std::vector<std::string> all = {self};
  all.insert(all.end(), args.begin(), args.end());
  std::vector<char *> argv;
  for (const std::string &x : all) argv.push_back(const_cast<char *>(x.c_str()));
  argv.push_back(nullptr);
  const pid_t pid = ::fork();
  if (pid < 0) return;
  if (pid == 0) {
    /* its own session (and process group: cancelling an install stops the tool with it), so that it ends its work if the panel closes */
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    ::setpgid(0, 0);   /* a group of its own, with its pid: cancelling stops it and the tool it runs together */
    const int devNull = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    if (devNull >= 0) ::dup2(devNull, 0), ::dup2(devNull, 1), ::dup2(devNull, 2);
    ::execve(argv[0], argv.data(), environ);
    ::_exit(127);
  }
  int st = 0;
  ::waitpid(pid, &st, 0);
}

}  // namespace

const char *key(int a) { return kKey[a >= 0 && a < kCount ? a : 0]; }
const char *name(int a) { return kName[a >= 0 && a < kCount ? a : 0]; }
const char *tool(int a) { return kTool[a >= 0 && a < kCount ? a : 0]; }

int ofId(const std::string &id) {
  for (int a = 0; a < kCount; a++) {
    const std::string p = std::string(kKey[a]) + ":";
    if (id.size() > p.size() && id.compare(0, p.size(), p) == 0) return a;
  }
  return -1;
}

std::string toolPath(int a) {
  if (a < 0 || a >= kCount) return "";
  if (const std::string p = findInPath(kTool[a]); !p.empty()) return p;
  /* they come inside Heroic's package (and the AppImage's or /opt's layout) */
  for (const char *d : {"/usr/lib/heroic-games-launcher/app.asar.unpacked/build/bin/x64/linux", "/opt/Heroic/resources/app.asar.unpacked/build/bin/x64/linux",
                        "/usr/lib/heroic/resources/app.asar.unpacked/build/bin/x64/linux"}) {
    const std::string f = std::string(d) + "/" + kTool[a];
    if (::access(f.c_str(), X_OK) == 0) return f;
  }
  return "";
}

bool available(int a) { return !toolPath(a).empty(); }

// writeCache puts the timestamp first. Reading just this field keeps the All
// filter independent of library size. Legacy caches fall back to the file date.
static long long lastUpdate(int a) {
  const auto path = cacheFile(a);
  FILE *file = std::fopen(path.c_str(),"rbe");
  if (!file) return 0;
  long long value = 0;
  const bool ok = std::fscanf(file, " { \"updated\" : %16lld", &value)==1;
  std::fclose(file);
  return ok && value>0 ? value : mtimeOf(path)/1000;
}

Status status(int a, bool readCatalogue) {
  Status s;
  if (a < 0 || a >= kCount) return s;
  s.signedIn = signedInFiles(a);
  s.refreshing = refreshing(a);
  std::string t;
  json::Value v;
  if (!readCatalogue && s.signedIn) s.updated = lastUpdate(a);
  if (readCatalogue && readAll(cacheFile(a), t) && json::parse(t, v)) {
    s.user = v.text("user");
    if (const json::Value *u = v.get("updated")) s.updated = std::atoll(u->s.c_str());
  }
  if (readAll(errorFile(a), t)) s.error = strTrim(t);
  return s;
}

std::string loginUrl(int a, std::string *err) {
  if (a == kEpic) return "https://legendary.gl/epiclogin";
  if (a == kGog) return kGogLogin;
  /* Amazon: nile makes the page (with a device of its own) and what it needs to finish is kept for `register` */
  privateDir(a);
  std::string out;
  if (!run(toolArgs(kAmazon, {"auth", "--login", "--non-interactive"}), toolEnv(kAmazon), &out, err, 60)) return "";
  json::Value v;
  if (!json::parse(out, v) || v.text("url").empty()) {
    if (err) *err = "nile auth: no address";
    return "";
  }
  writeAtomic(configDir(kAmazon) + "/login.json", out, 0600);
  return v.text("url");
}

bool signIn(int a, const std::string &pasted, std::string *err) {
  if (a < 0 || a >= kCount) return false;
  const std::string code = codeIn(pasted, a == kAmazon ? "openid.oa2.authorization_code" : "code");
  if (code.empty()) {
    if (err) *err = "no code";
    return false;
  }
  /* the tool exchanges it in the refresh's own process (it goes to the network): here it is only left for it */
  privateDir(a);
  if (!writeAtomic(codeFile(a), code + "\n", 0600)) {
    if (err) *err = codeFile(a);
    return false;
  }
  setError(a, "");
  startRefresh(a);
  return true;
}

bool signOut(int a, std::string *err) {
  bool ok = true;
  if (a == kEpic) ok = run(toolArgs(kEpic, {"auth", "--delete"}), toolEnv(kEpic), nullptr, err, 60);
  else if (a == kGog) ok = ::unlink(gogAuth().c_str()) == 0 || errno == ENOENT;
  else if (a == kAmazon) ok = run(toolArgs(kAmazon, {"auth", "--logout"}), toolEnv(kAmazon), nullptr, err, 60);
  ::unlink(cacheFile(a).c_str());
  setError(a, "");
  return ok;
}

std::vector<Owned> library(int a) {
  std::vector<Owned> out;
  std::string t;
  json::Value v;
  if (a < 0 || a >= kCount || !readAll(cacheFile(a), t) || !json::parse(t, v)) return out;
  if (const json::Value *gs = v.get("games"); gs && gs->isArray())
    for (const json::Value &g : gs->items) {
      Owned o;
      o.id = g.text("id"), o.title = g.text("title"), o.installed = g.flag("installed"), o.platform = g.text("platform");
      if (o.id.empty() || o.id.find_first_of(" \t\n[]=#") != std::string::npos) continue;
      if (o.title.empty()) o.title = o.id;
      if (exists(coverPath(a, o.id))) o.cover = coverPath(a, o.id);
      out.push_back(o);
    }
  return out;
}

void startRefresh(int a) {
  if (a < 0 || a >= kCount || refreshing(a) || !available(a)) return;
  spawnSelf({"--stores-refresh", kKey[a]});
}

// Timestamps survive application restarts. Ignore unrelated account files
// and never consume pending interactive sign-in codes from a scheduled job.
static bool dueAccount(int a) {
  return signedInFiles(a) && !exists(codeFile(a)) &&
         storesync::due(::time(nullptr), lastUpdate(a), mtimeOf(errorFile(a))/1000);
}

void startDueRefresh() {
  for (int a=0; a<kCount; ++a)
    if (dueAccount(a) && available(a) && !refreshing(a)) {
      spawnSelf({"--stores-refresh", "--due"});
      break;
    }
}

int refreshMain(const std::string &which) {
  const bool automatic = which == "--due";
  if (automatic) {
    const auto *offline = std::getenv("SPATIALHUB_OFFLINE");
    if ((offline && std::strcmp(offline,"1")==0) || !busyWith().empty()) return 0;
  }
  int rc = 0;
  for (int a = 0; a < kCount; a++) {
    if (!automatic && !which.empty() && which != kKey[a]) continue;
    if (automatic && !dueAccount(a)) continue;
    if (!available(a) || refreshing(a)) continue;
    // The HUD, the account manager and a second panel may request the same account.
    // Serialize only that store and release the lock even after an early return or crash.
    std::error_code ec;
    std::filesystem::create_directories(cacheBase()+"/stores",ec);
    struct Lock { int fd; ~Lock() { if (fd>=0) ::close(fd); } };
    const Lock lock{::open((markFile(a)+".lock").c_str(),O_CREAT|O_WRONLY|O_CLOEXEC|O_NOFOLLOW,0600)};
    if (lock.fd<0) { rc=1; continue; }
    if (::flock(lock.fd, LOCK_EX|LOCK_NB)!=0) { if (errno!=EWOULDBLOCK) rc=1; continue; }
    // Both the panel and resident service may have noticed the deadline.
    if (automatic && (!dueAccount(a) || !busyWith().empty())) continue;
    if (!writeAtomic(markFile(a), std::to_string((long)::getpid())+"\n")) { rc=1; continue; }
    std::string err;
    if (!automatic && !signInNow(a, &err)) {
      std::fprintf(stderr, "[stores] %s: sign in failed: %s\n", kKey[a], err.c_str());
      setError(a, err.empty() ? std::string("sign in failed") : err);
      ::unlink(markFile(a).c_str());
      rc = 1;
      continue;
    }
    if (!signedInFiles(a)) {
      ::unlink(markFile(a).c_str());
      continue;
    }
    std::vector<Item> items;
    std::string user;
    const bool ok = a == kEpic ? epicLibrary(items, user, &err) : a == kGog ? gogLibrary(items, user, &err) : amazonLibrary(items, user, &err);
    // Logging out while a client is still working must leave its cache empty.
    if (!signedInFiles(a)) {
      ::unlink(markFile(a).c_str());
      continue;
    }
    if (ok && writeCache(a, items, user)) {
      setError(a, "");
      std::printf("[stores] %s: %zu games in the library\n", kKey[a], items.size());
      std::fflush(stdout);
      const int got = fetchCovers(a, items);
      if (got > 0 && signedInFiles(a)) writeCache(a, items, user);   /* touched again: the panel takes the new covers */
      std::printf("[stores] %s: %d covers brought\n", kKey[a], got);
    } else {
      std::fprintf(stderr, "[stores] %s: the library could not be brought: %s\n", kKey[a], err.c_str());
      setError(a, err.empty() ? std::string("library") : err);
      rc = 1;
    }
    ::unlink(markFile(a).c_str());
  }
  std::fflush(stdout);
  return rc;
}

Install installState(const std::string &fullId) {
  Install r;
  const int a = ofId(fullId);
  if (a < 0) return r;
  std::string t;
  json::Value v;
  if (!readAll(installFile(a, fullId.substr(std::strlen(kKey[a]) + 1)), t) || !json::parse(t, v)) return r;
  const json::Value *pid = v.get("pid");
  r.running = v.text("state") != "failed" && pid && alive(std::atol(pid->s.c_str()));
  /* just asked for: its process is on its way (a few seconds at most) */
  const std::string f = installFile(a, fullId.substr(std::strlen(kKey[a]) + 1));
  if (!pid && (v.text("state") == "starting" || v.text("state") == "removing") && (double)::time(nullptr) * 1000.0 - (double)mtimeOf(f) < 15000.0)
    r.running = true;
  r.removing = r.running && v.text("state") == "removing";
  r.failed = v.text("state") == "failed" || (!r.running && v.text("state") != "failed");
  if (const json::Value *pc = v.get("percent")) r.percent = (float)std::atof(pc->s.c_str());
  r.error = v.text("error");
  if (r.failed && r.error.empty()) r.error = "stopped";
  return r;
}

std::string busyWith() {
  std::error_code ec;
  for (const auto &f : std::filesystem::directory_iterator(cacheBase() + "/stores", ec)) {
    const std::string n = f.path().filename().string();
    if (n.rfind("install-", 0) != 0) continue;
    std::string t;
    json::Value v;
    if (readAll(f.path().string(), t) && json::parse(t, v) && v.text("state") != "failed")
      if (const json::Value *pid = v.get("pid"); pid && alive(std::atol(pid->s.c_str()))) return v.text("title").empty() ? n : v.text("title");
  }
  return "";
}

bool startInstall(const std::string &fullId, const std::string &title, bool remove, std::string *err) {
  const int a = ofId(fullId);
  if (a < 0 || !available(a)) return false;
  if (const std::string b = busyWith(); !b.empty()) {
    if (err) *err = b;
    return false;
  }
  const std::string id = fullId.substr(std::strlen(kKey[a]) + 1);
  /* its file at once, so that the panel shows it starting */
  json::Value v = json::Value::object();
  v.at("state") = json::Value::str(remove ? "removing" : "starting"), v.at("title") = json::Value::str(title);
  writeAtomic(installFile(a, id), json::write(v, 0) + "\n");
  spawnSelf({remove ? "--stores-uninstall" : "--stores-install", kKey[a], id, title});
  return true;
}

bool cancelInstall(const std::string &fullId) {
  const int a = ofId(fullId);
  if (a < 0) return false;
  const std::string f = installFile(a, fullId.substr(std::strlen(kKey[a]) + 1));
  std::string t;
  json::Value v;
  if (readAll(f, t) && json::parse(t, v))
    if (const json::Value *pid = v.get("pid"); pid && alive(std::atol(pid->s.c_str()))) {
      const pid_t p = (pid_t)std::atol(pid->s.c_str());
      if (::kill(-p, SIGTERM) != 0) ::kill(p, SIGTERM);
    }
  ::unlink(f.c_str());
  return true;
}

int installMain(const std::string &which, const std::string &id, const std::string &title, bool remove) {
  int a = -1;
  for (int k = 0; k < kCount; k++)
    if (which == kKey[k]) a = k;
  if (a < 0 || id.empty() || !available(a)) return 2;
  const std::string file = installFile(a, id);
  float percent = 0.0f;
  time_t written = 0;
  auto state = [&](const char *st, const std::string &error) {
    json::Value v = json::Value::object();
    v.at("state") = json::Value::str(st), v.at("title") = json::Value::str(title);
    v.at("pid") = json::Value(), v.at("pid").kind = json::Value::Number, v.at("pid").s = std::to_string((long)::getpid());
    v.at("percent") = json::Value(), v.at("percent").kind = json::Value::Number;
    char pc[32];
    std::snprintf(pc, sizeof pc, "%.1f", (double)percent);
    v.at("percent").s = pc;
    if (!error.empty()) v.at("error") = json::Value::str(error);
    writeAtomic(file, json::write(v, 0) + "\n");
    written = ::time(nullptr);
  };
  state(remove ? "removing" : "running", "");
  const std::string base = gamesBase();
  std::error_code ec;
  std::filesystem::create_directories(base, ec);
  std::vector<std::string> argv;
  bool ok = true;
  std::string err;
  if (remove) {
    if (a == kEpic) ok = run(toolArgs(kEpic, {"-y", "uninstall", id, "--skip-uninstaller"}), toolEnv(kEpic), nullptr, &err, 3600);
    else if (a == kAmazon) ok = run(toolArgs(kAmazon, {"uninstall", id}), toolEnv(kAmazon), nullptr, &err, 3600);
    else {
      /* GOG: its folder, only if it is really this game's (its goggame-<id>.info inside), and out of the list */
      json::Value reg = gogInstalled(), keep = json::Value::array();
      for (const json::Value &g : reg.items) {
        if (g.text("id") != id) {
          keep.items.push_back(g);
          continue;
        }
        const std::string path = g.text("path");
        if (!path.empty() && exists(path + "/goggame-" + id + ".info")) std::filesystem::remove_all(path, ec);
        if (ec) ok = false, err = path + ": " + ec.message();
      }
      if (ok) writeAtomic(gogInstalledFile(), json::write(keep, 1) + "\n");
    }
  } else {
    /* the progress the tools write («= Progress: 12.34% (…)»), at most once a second */
    auto onLine = [&](const std::string &line) {
      const size_t at = line.find("Progress: ");
      if (at == std::string::npos) return;
      const float p = (float)std::atof(line.c_str() + at + 10);
      if (p >= 0.0f && p <= 100.0f) percent = p;
      if (::time(nullptr) != written) state("running", "");
    };
    if (a == kEpic)
      ok = run(toolArgs(kEpic, {"-y", "install", id, "--base-path", base, "--platform", "Windows", "--skip-sdl", "--skip-dlcs"}), toolEnv(kEpic),
               nullptr, &err, 48 * 3600, onLine);
    else if (a == kGog)
      ok = run(toolArgs(kGog, {"download", id, "--platform", "windows", "--path", base, "--skip-dlcs"}), {}, nullptr, &err, 48 * 3600, onLine);
    else
      ok = run(toolArgs(kAmazon, {"install", id, "--base-path", base}), toolEnv(kAmazon), nullptr, &err, 48 * 3600, onLine);
    if (ok && a == kGog) {
      const std::string path = findGogInstall(id);
      if (path.empty()) {
        ok = false, err = "gogdl: goggame-" + id + ".info not found under " + base;
      } else {
        json::Value reg = gogInstalled(), keep = json::Value::array();
        for (const json::Value &g : reg.items)
          if (g.text("id") != id) keep.items.push_back(g);
        json::Value e = json::Value::object();
        e.at("id") = json::Value::str(id), e.at("path") = json::Value::str(path), e.at("platform") = json::Value::str("windows");
        keep.items.push_back(e);
        writeAtomic(gogInstalledFile(), json::write(keep, 1) + "\n");
      }
    }
  }
  updateInstalled(a);
  if (ok) {
    ::unlink(file.c_str());
    std::printf("[stores] %s %s: %s\n", kKey[a], id.c_str(), remove ? "uninstalled" : "installed");
  } else {
    state("failed", err.empty() ? std::string(remove ? "uninstall failed" : "install failed") : err);
    std::fprintf(stderr, "[stores] %s %s: %s failed: %s\n", kKey[a], id.c_str(), remove ? "uninstall" : "install", err.c_str());
  }
  std::fflush(stdout);
  return ok ? 0 : 1;
}

std::string progressSignature() {
  std::string s;
  std::error_code ec;
  for (const auto &f : std::filesystem::directory_iterator(cacheBase() + "/stores", ec))
    if (f.path().filename().string().rfind("install-", 0) == 0) s += f.path().filename().string() + std::to_string(mtimeOf(f.path().string())) + "|";
  return s;
}

std::string signature(std::string *activity) {
  std::string data, progress;
  for (int a = 0; a < kCount; a++) {
    data += std::to_string(mtimeOf(cacheFile(a))) + (signedInFiles(a) ? "S|" : "-|");
    progress += (refreshing(a) ? "R" : "-") + std::to_string(mtimeOf(errorFile(a))) + "|";
  }
  if (!activity) return data + progress;
  *activity = std::move(progress);
  return data;
}

namespace {
/* the library's entry of an id, and whether it goes through umu (a Windows game, with umu-run in the PATH) */
bool entryOf(const std::string &fullId, int &a, std::string &id, Owned &game) {
  a = ofId(fullId);
  if (a < 0) return false;
  id = fullId.substr(std::strlen(kKey[a]) + 1);
  for (const Owned &o : library(a))
    if (o.id == id) {
      game = o;
      return true;
    }
  return false;
}
bool viaUmu(const Owned &game) { return (game.platform.empty() || strLower(game.platform) == "windows") && !findInPath("umu-run").empty(); }
}  // namespace

std::string wrapperFor(const std::string &fullId, const std::string &wrapper) {
  int a = -1;
  std::string id;
  Owned game;
  if (!entryOf(fullId, a, id, game)) return strTrim(wrapper);
  /* the variables and commands first, umu-run (Proton) last: it is the one that runs the game */
  const std::string w = strTrim(wrapper);
  return viaUmu(game) ? (w.empty() ? findInPath("umu-run") : w + " " + findInPath("umu-run")) : w;
}

std::vector<std::string> launchCommand(const std::string &fullId, const std::string &wrapper, const std::string &gameArgs) {
  int a = -1;
  std::string id;
  Owned game;
  if (!entryOf(fullId, a, id, game) || !available(a) || !game.installed) return {};
  const bool umu = viaUmu(game);
  std::string gogPath;
  if (a == kGog) {   /* from where it was installed (our list), through gogdl */
    for (const json::Value &g : gogInstalled().items)
      if (g.text("id") == id) gogPath = g.text("path");
    if (gogPath.empty()) return {};
  }
  /* the Windows ones through umu (Proton with Steam's runtime), each in a prefix of its own, as Heroic does */
  std::vector<std::string> v = {"env"};
  for (const std::string &e : toolEnv(a)) v.push_back(e);
  if (umu)
    v.insert(v.end(), {"WINEPREFIX=" + home() + "/Games/SpatialHub/Prefixes/" + kKey[a] + "-" + id, "GAMEID=0",
                       std::string("STORE=") + (a == kEpic ? "egs" : a == kGog ? "gog" : "amazon")});
  if (a == kGog) {
    v.insert(v.end(), {toolPath(a), "--auth-config-path", gogAuth(), "launch", gogPath, id, "--platform", umu ? "windows" : "linux"});
  } else {
    v.insert(v.end(), {toolPath(a), "launch", id});
  }
  /* (1.98) Integraciones goes in the tool's --wrapper: what Steam puts before %command% (Rodolfo: «integraciones debe cambiar por
     cada tienda en caso de que esa tienda ejecute su juego diferente») */
  const std::string w = wrapperFor(fullId, wrapper);
  if (umu) v.push_back("--no-wine");
  if (!w.empty()) v.insert(v.end(), {"--wrapper", w});
  /* the game's options: legendary passes on what it does not know (nile has no place for them) */
  if (a == kEpic && !strTrim(gameArgs).empty()) {
    std::string word;
    for (const char c : strTrim(gameArgs) + " ") {
      if (c == ' ') {
        if (!word.empty()) v.push_back(word), word.clear();
      } else {
        word += c;
      }
    }
  }
  return v;
}

}  // namespace accounts
