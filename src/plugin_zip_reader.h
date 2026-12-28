/* Validate and stage a ZIP without running an installer or loading plugin code.
   Both local installs and verified release downloads use the same reader. */
#pragma once

#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdint>
#include <set>
#include <stdexcept>

#include "plugin_catalog.h"
#include "version_compare.h"

struct archive;
struct archive_entry;

namespace pluginzip {
// The SpatialHub a plugin's `min_spatialhub` is compared with: this build.
#ifdef ODYSSEYVK_VERSION
inline constexpr const char *hostVersion = ODYSSEYVK_VERSION;
#else
inline constexpr const char *hostVersion = "4.0";
#endif

namespace detail {
namespace fs = std::filesystem;

inline constexpr std::uint64_t maxTotal = 1ull << 30, maxFile = 512ull << 20, maxManifest = 64ull << 10;
inline constexpr size_t maxEntries = 4096;

inline void require(bool ok, const char *reason) {
  if (!ok) throw std::runtime_error(reason);
}

struct Fd {
  int fd;
  explicit Fd(int value) : fd(value) {}
  Fd(const Fd &) = delete;
  ~Fd() { if (fd >= 0) ::close(fd); }
};

// Never follow a link through a caller-supplied staging or installation path.
inline void checkPath(const fs::path &path) {
  require(!path.empty() && path.native().find('\0') == std::string::npos, "invalid path");
  fs::path part;
  for (const auto &name : path) {
    part /= name;
    require(!fs::is_symlink(fs::symlink_status(part)), "symbolic links are not allowed in plugin paths");
  }
}

struct Temp {
  fs::path path;
  explicit Temp(const fs::path &parent) {
    std::string pattern = (parent / ".plugin-XXXXXX").string();
    require(::mkdtemp(pattern.data()) != nullptr, "cannot create a private staging directory");
    path = pattern;
  }
  Temp(const Temp &) = delete;
  ~Temp() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

inline void publish(const fs::path &src, const fs::path &dst) {
  require(::renameat2(AT_FDCWD, src.c_str(), AT_FDCWD, dst.c_str(), RENAME_NOREPLACE) == 0,
          "cannot publish plugin directory without overwriting existing files");
}

inline bool relativeName(const std::string &s) {
  if (s.empty() || s.size() > 512 || s.find_first_of(":\\") != std::string::npos) return false;
  for (unsigned char c : s) if (c < 32 || c == 127) return false;
  size_t depth = 0;
  for (size_t i = 0;;) {
    const size_t j = s.find('/', i);
    const auto part = s.substr(i, j - i);
    if (part.empty() || part.size() > 255 || part == "." || part == ".." || ++depth > 32) return false;
    if (j == std::string::npos) return true;
    i = j + 1;
  }
}

// Load the Linux libarchive ABI only when a ZIP is requested. Enable just its
// seekable ZIP reader, so Unix file types in the central directory are honored.
struct Archive {
  void *lib = ::dlopen("libarchive.so.13", RTLD_NOW | RTLD_LOCAL);
  archive *reader = nullptr;
  template <typename Fn> Fn symbol(const char *name) const {
    return lib ? reinterpret_cast<Fn>(::dlsym(lib, name)) : nullptr;
  }
  archive *(*create)() = symbol<decltype(create)>("archive_read_new");
  int (*support)(archive *) = symbol<decltype(support)>("archive_read_support_format_zip_seekable");
  int (*open)(archive *, int, size_t) = symbol<decltype(open)>("archive_read_open_fd");
  int (*next)(archive *, archive_entry **) = symbol<decltype(next)>("archive_read_next_header");
  const char *(*name)(archive_entry *) = symbol<decltype(name)>("archive_entry_pathname");
  mode_t (*mode)(archive_entry *) = symbol<decltype(mode)>("archive_entry_mode");
  int (*encrypted)(archive_entry *) = symbol<decltype(encrypted)>("archive_entry_is_encrypted");
  std::int64_t (*size)(archive_entry *) = symbol<decltype(size)>("archive_entry_size");
  const char *(*link)(archive_entry *) = symbol<decltype(link)>("archive_entry_symlink");
  const char *(*hardlink)(archive_entry *) = symbol<decltype(hardlink)>("archive_entry_hardlink");
  ssize_t (*read)(archive *, void *, size_t) = symbol<decltype(read)>("archive_read_data");
  int (*destroy)(archive *) = symbol<decltype(destroy)>("archive_read_free");

  Archive() = default;
  Archive(const Archive &) = delete;
  ~Archive() {
    if (reader) destroy(reader);
    if (lib) ::dlclose(lib);
  }
  void start(int fd) {
    require(create && support && open && next && name && mode && encrypted && size && link && hardlink && read && destroy,
            "ZIP support requires libarchive.so.13");
    reader = create();
    require(reader && support(reader) == 0 && open(reader, fd, 65536) == 0, "cannot open a valid ZIP archive");
  }
};

// Check original names before libarchive can normalize separators, hide a
// NUL or choose a Unicode alias. Only accept a bounded classic ZIP index
// whose central and local headers describe the same files.
inline std::set<std::string> directory(int fd, off_t length) {
  std::vector<unsigned char> buf(std::min<off_t>(length, 65535 + 22));
  auto u16 = [&](size_t i) { return unsigned(buf[i]) | unsigned(buf[i + 1]) << 8; };
  auto u32 = [&](size_t i) { return u16(i) | u16(i + 2) << 16; };
  require(buf.size() >= 22 && ::pread(fd, buf.data(), buf.size(), length - buf.size()) == ssize_t(buf.size()),
          "cannot read ZIP directory");
  size_t end = buf.size() - 22;
  while (u32(end) != 0x06054b50 || end + 22 + u16(end + 20) != buf.size()) {
    require(end > 0, "invalid ZIP directory");
    --end;
  }
  const size_t count = u16(end + 10), bytes = u32(end + 12), offset = u32(end + 16);
  require(!u32(end + 4) && u16(end + 8) == count && count && count <= maxEntries && bytes <= (8u << 20) &&
          offset + bytes == length - buf.size() + end, "empty, oversized or unsupported ZIP directory");
  buf.resize(bytes);
  require(::pread(fd, buf.data(), bytes, offset) == ssize_t(bytes), "truncated ZIP directory");
  std::set<std::string> names;
  std::uint64_t remaining = maxTotal;
  size_t pos = 0;
  for (size_t i = 0; i < count; ++i) {
    require(pos + 46 <= bytes && u32(pos) == 0x02014b50 && !u16(pos + 34) && !(u16(pos + 8) & 1),
            "invalid or encrypted ZIP entry");
    const auto type = u16(pos + 40) & S_IFMT;
    require(!type || type == S_IFREG || type == S_IFDIR, "links and special files are not allowed in ZIPs");
    const size_t n = u16(pos + 28), next = pos + 46 + n + u16(pos + 30) + u16(pos + 32);
    const size_t local = u32(pos + 42), expanded = u32(pos + 24);
    require(next <= bytes && n && n <= 513 && local + 30 + n <= offset, "invalid ZIP header");
    require(expanded <= maxFile && expanded <= remaining, "ZIP exceeds the unpacked size limit");
    remaining -= expanded;
    std::string name(reinterpret_cast<const char *>(buf.data() + pos + 46), n);
    unsigned char header[30 + 513];
    require(::pread(fd, header, 30 + n, local) == ssize_t(30 + n) && !std::memcmp(header, "PK\x03\x04", 4) &&
            !(header[6] & 1) && (header[26] | size_t(header[27]) << 8) == n &&
            !std::memcmp(header + 30, name.data(), n), "inconsistent ZIP local header");
    if (name.back() == '/') name.pop_back();
    require(relativeName(name) && names.insert(name).second, "unsafe or duplicate ZIP path");
    pos = next;
  }
  require(pos == bytes, "inconsistent ZIP directory size");
  return names;
}

inline fs::path extract(const std::string &file, const fs::path &raw) {
  checkPath(file);
  Fd in(::open(file.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  struct stat st {};
  require(in.fd >= 0 && ::fstat(in.fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 &&
          std::uint64_t(st.st_size) <= maxTotal, "ZIP must be a regular file of at most 1 GiB");
  auto entries = directory(in.fd, st.st_size);
  Archive a;
  a.start(in.fd);
  fs::path manifest;
  std::uint64_t remaining = maxTotal;
  for (;;) {
    archive_entry *e = nullptr;
    const int status = a.next(a.reader, &e);
    if (status == 1) break;  // ARCHIVE_EOF
    require(!status && e && a.name(e) && !entries.empty(), "invalid ZIP entry");
    const mode_t mode = a.mode(e);
    const bool dir = S_ISDIR(mode);
    require((dir || S_ISREG(mode)) && !a.link(e) && !a.hardlink(e) && !a.encrypted(e),
            "ZIP may only contain unencrypted regular files and directories");
    std::string name = a.name(e);
    if (dir && !name.empty() && name.back() == '/') name.pop_back();
    require(entries.erase(name) == 1, "unsafe or duplicate ZIP path");
    const auto size = std::uint64_t(a.size(e));
    require(size <= maxFile && size <= remaining && (!dir || size == 0), "ZIP exceeds the unpacked size limit");
    remaining -= size;
    const fs::path path = raw / name;
    if (path.filename() == SHP_MANIFEST_NAME) {
      require(!dir && manifest.empty() && size <= maxManifest, "invalid, oversized or duplicate plugin.conf");
      manifest = path;
    }
    if (dir) {
      fs::create_directories(path);
      continue;
    }
    fs::create_directories(path.parent_path());
    Fd out(::open(path.c_str(), O_WRONLY | O_CLOEXEC | O_CREAT | O_EXCL | O_NOFOLLOW, mode & 0111 ? 0700 : 0600));
    require(out.fd >= 0, "cannot create a file in the plugin staging directory");
    std::uint64_t left = size;
    for (;;) {
      char buffer[65536];
      const ssize_t n = a.read(a.reader, buffer, sizeof buffer);
      if (!n) break;
      require(n > 0 && std::uint64_t(n) <= left, "invalid ZIP data or checksum");
      for (ssize_t written = 0; written < n;) {
        const ssize_t count = ::write(out.fd, buffer + written, n - written);
        if (count < 0 && errno == EINTR) continue;
        require(count > 0, "cannot write the unpacked plugin");
        written += count;
      }
      left -= n;
    }
    require(!left, "truncated ZIP entry");
  }
  require(entries.empty() && !manifest.empty(), "missing plugin.conf or inconsistent ZIP directory");
  return manifest.parent_path();
}

inline bool validId(const std::string &id) {
  constexpr const char *alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-";
  return !id.empty() && id.size() <= 64 && id.find_first_of("_.-") != 0 && id.find("..") == std::string::npos &&
         id.find_first_not_of(alphabet) == std::string::npos;
}

inline void checkMinimum(const std::string &min, const std::string &host, const char *product) {
  require(!versioncmp::fromTag(min, "").empty(), "invalid minimum host version in plugin package");
  if (versioncmp::newer(min, host)) throw std::runtime_error(std::string("plugin requires ") + product + " " + min);
}

inline plugins::Manifest validate(const fs::path &dir, const std::string &expectedId, const std::string &expectedVersion,
                                  const std::string &host) {
  const fs::path conf = dir / SHP_MANIFEST_NAME;
  std::string text;
  require(fs::is_regular_file(conf) && fs::file_size(conf) <= maxManifest && plugins::readText(conf.string(), &text) &&
          text.find('\0') == std::string::npos, "invalid plugin.conf");
  const auto m = plugins::parseManifest(text);
  // The general parser accepts numeric prefixes and repeated fields. An
  // installer must not interpret an ambiguous identity or ABI.
  std::istringstream lines(text);
  std::set<std::string> unique;
  bool top = true;
  for (std::string line; std::getline(lines, line);) {
    line = plugins::trim(line.substr(0, line.find('#')));
    if (line.empty()) continue;
    if (line.front() == '[') { top = line == "[default]"; continue; }
    const auto eq = line.find('=');
    if (!top || eq == std::string::npos) continue;
    const auto key = plugins::trim(line.substr(0, eq));
    if (key == "id" || key == "version" || key == "abi" || key == "min_spatialhub" || key == "min_neo" || key == "license_file" ||
        key == "desktop_adapter" || key == "depth_observer" || key == "desktop_target")
      require(unique.insert(key).second, "duplicate field in plugin.conf");
    if (key == "abi") require(plugins::trim(line.substr(eq + 1)) == std::to_string(SHP_ABI_VERSION), "incompatible plugin ABI");
  }
  require(validId(m.id) && (expectedId.empty() || m.id == expectedId), "invalid or unexpected plugin ID");
  require(m.id != "updates" && m.id != "updates.lock" && m.id != "updates.log", "reserved plugin ID");
  for (const auto &entry : plugins::builtinEntries())
    require(m.id != entry.id || (entry.install == plugins::Install::Package && !entry.systemPackage),
            "cannot replace a built-in or system-managed component");
  require(m.abi == SHP_ABI_VERSION, "missing or incompatible plugin ABI");
  require(!versioncmp::fromTag(m.version, "").empty() && (expectedVersion.empty() || m.version == expectedVersion),
          "invalid or unexpected plugin version");
  if (const auto it = m.other.find("min_spatialhub"); it != m.other.end()) checkMinimum(it->second, host, "SpatialHub");
  else if (fs::is_regular_file(dir / "install.sh")) {
    // Read the legacy declaration as text. Do not source or execute this file.
    require(fs::file_size(dir / "install.sh") <= (1u << 20), "oversized installation script");
    std::ifstream script(dir / "install.sh");
    for (std::string line; std::getline(script, line);) {
      line = plugins::trim(line.substr(0, line.find('#')));
      if (line.rfind("min_host=", 0)) continue;
      std::string min = plugins::trim(line.substr(9));
      if (min.size() >= 2 && (min.front() == '\'' || min.front() == '"') && min.front() == min.back())
        min = min.substr(1, min.size() - 2);
      checkMinimum(min, host, "SpatialHub");
    }
  }
  // `min_neo` is the name `min_spatialhub` had in preview builds.
  if (const auto it = m.other.find("min_neo"); it != m.other.end()) checkMinimum(it->second, hostVersion, "SpatialHub");
  if (const auto it = m.other.find("keep"); it != m.other.end())
    for (const auto &name : plugins::words(it->second))
      require(relativeName(name) && name.find('/') == std::string::npos && plugins::insideFolder(name) &&
              name != SHP_MANIFEST_NAME, "unsafe keep path in plugin.conf");
  for (const auto *path : {&m.panel, &m.viewer, &m.layer, &m.service, &m.cli, &m.lang})
    if (!path->empty()) require(relativeName(*path) && plugins::insideFolder(*path) && fs::is_regular_file(dir / *path),
                                "missing or unsafe module path in plugin.conf");
  for (const char *key : {"desktop_adapter", "depth_observer"}) {
    const auto it = m.other.find(key);
    if (it != m.other.end())
      require(relativeName(it->second) && plugins::insideFolder(it->second) && fs::is_regular_file(dir / it->second),
              "missing or unsafe desktop adapter or depth observer");
  }
  if (m.other.count("desktop_adapter"))
    require(m.other.count("desktop_target") && validId(m.other.at("desktop_target")), "declare a single desktop_target");
  if (const auto it = m.other.find("license_file"); it != m.other.end())
    require(relativeName(it->second) && fs::is_regular_file(dir / it->second), "missing or unsafe license_file in plugin.conf");
  return m;
}

inline void normalize(const fs::path &raw, const fs::path &payload, const fs::path &ready) {
  fs::path wrapper = payload;
  if (payload != raw && payload.filename() == "plugin") {
    wrapper = payload.parent_path();
    for (const char *name : {"install.sh", "tools"}) {
      const auto extra = wrapper / name;
      if (!fs::exists(extra)) continue;
      require(!fs::exists(payload / name) && (extra.filename() == "tools" ? fs::is_directory(extra) : fs::is_regular_file(extra)),
              "ambiguous or invalid plugin package");
      fs::rename(extra, payload / name);
    }
  }
  if (wrapper != raw) {
    require(wrapper.parent_path() == raw, "unsupported ZIP layout");
    for (const auto &entry : fs::directory_iterator(raw))
      require(entry.path() == wrapper, "ZIP must contain a single plugin folder");
  }
  fs::create_directory(ready);
  fs::rename(payload, ready / "plugin");
}
}  // namespace detail

// On success root/plugin is the complete payload. The caller owns root.
// On failure no partial package is published or existing destination replaced.
inline bool prepare(const std::string &file, const std::string &root, const std::string &expectedId,
                    const std::string &expectedVersion, const std::string &host, std::string *err) {
  if (err) err->clear();
  try {
    namespace fs = std::filesystem;
    detail::checkPath(root);
    const auto parent = fs::absolute(root).parent_path();
    detail::require(!fs::exists(root), "plugin staging target already exists");
    fs::create_directories(parent);
    detail::Temp temp(parent);
    const auto raw = temp.path / "raw", ready = temp.path / "ready";
    fs::create_directory(raw);
    const auto payload = detail::extract(file, raw);
    detail::normalize(raw, payload, ready);
    detail::validate(ready / "plugin", expectedId, expectedVersion, host);
    detail::publish(ready, root);
    return true;
  } catch (const std::exception &e) {
    if (err) *err = e.what();
    return false;
  }
}
}  // namespace pluginzip
