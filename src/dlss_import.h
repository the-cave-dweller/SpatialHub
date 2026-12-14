/* dlss_import.h — (2.8.0) the official neural rendering model from the user's own nvngx_dlssnr.dll, left in their Downloads folder.
   Rodolfo: the onboarding and Complementos › Renderizado neuronal invite the user to download that file themselves and leave it in
   Downloads; on the next start of the service, and when the panel opens, it is looked for there and extracted once.

     - only `nvngx_dlssnr.dll`, by its exact name, at the top of the Downloads folder (XDG_DOWNLOAD_DIR in ~/.config/user-dirs.dirs,
       else ~/Downloads): no other file or folder is read;
     - it is checked before anything is done with it (a PE file for x86-64 that exports NVSDK_NGX functions, of a plausible size)
       and a wrong file is reported as such;
     - the user's file is never deleted, moved or copied anywhere, and nothing of it is redistributed;
     - (2.8.2) the extraction is the neural plugin's own: its `extract.so` (include/spatialhub/neural_extract.h, plugin 0.4.3 and later),
       opened with dlopen and never linked, writes it into the plugin's model/full, where the plugin looks first. Only with an older
       plugin, without extract.so, Neural Forge's command line does it (`neural-forge-cli extract-model DLL --network full`) into Neural
       Forge's model folder; without either, the file is found and the user is told what is missing;
     - the SHA-256 of the file extracted is kept in ~/.local/state/spatialhub/plugins/neural/dlss-import: the same file with its
       extraction in place is not extracted again and the notice is not repeated.
   Header-only; the work (reading the file, running the tool) is in `scan` and `extract`, called away from the panel's thread.
   tools/test_dlss_import.cpp */
#pragma once

#ifdef _WIN32
#include "plataforma.h"   /* plat::loadModule */
#else
#include <dlfcn.h>
#endif
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "../include/spatialhub/neural_extract.h"
#include "plugin_catalog.h"
#include "sha256.h"

namespace dlssimport {

constexpr const char *kFile = "nvngx_dlssnr.dll";
constexpr unsigned long long kLeast = 8ull << 20, kMost = 2ull << 30;   /* the weights alone are some 150 MB */

/* the Downloads folder: XDG_DOWNLOAD_DIR from user-dirs.dirs, else ~/Downloads */
inline std::string downloadsDir() {
  const std::string home = plugins::home();
  std::string text;
  if (plugins::readText(plugins::envOr("XDG_CONFIG_HOME", home + "/.config") + "/user-dirs.dirs", &text)) {
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
      line = plugins::trim(line);
      if (line.rfind("XDG_DOWNLOAD_DIR=", 0) != 0) continue;
      std::string v = line.substr(17);
      if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
      if (v.rfind("$HOME", 0) == 0) v = home + v.substr(5);
      if (!v.empty() && v.front() == '/' && v != home && v != home + "/") return v;
    }
  }
  return home + "/Downloads";
}
inline std::string candidate() { return downloadsDir() + "/" + kFile; }

/* ---- the check: a 64-bit PE whose export table names NVSDK_NGX functions ---- */
enum class Verdict { Missing, NotPe, Not64, NoNgxExports, BadSize, Ok };
inline const char *describe(Verdict v) {   /* Spanish, for the panel (traducciones.py) */
  switch (v) {
  case Verdict::Missing: return "No está en Descargas.";
  case Verdict::NotPe: return "El archivo nvngx_dlssnr.dll de Descargas no es una DLL de Windows.";
  case Verdict::Not64: return "El archivo nvngx_dlssnr.dll de Descargas no es de 64 bits.";
  case Verdict::NoNgxExports: return "El archivo nvngx_dlssnr.dll de Descargas no es el de DLSS de NVIDIA.";
  case Verdict::BadSize: return "El archivo nvngx_dlssnr.dll de Descargas tiene un tamaño que no cuadra con el de DLSS.";
  case Verdict::Ok: return "";
  }
  return "";
}
template <class T>
inline bool at(const std::string &b, size_t off, T *out) {
  if (off + sizeof(T) > b.size()) return false;
  std::memcpy(out, b.data() + off, sizeof(T));
  return true;
}
/* the export table's function names; empty if there is none */
inline std::vector<std::string> exportNames(const std::string &b) {
  std::vector<std::string> names;
  uint32_t pe = 0;
  uint16_t sections = 0, optSize = 0, magic = 0;
  if (!at(b, 0x3c, &pe) || !at(b, pe + 6, &sections) || !at(b, pe + 20, &optSize) || !at(b, pe + 24, &magic) || magic != 0x20b) return names;
  uint32_t exportRva = 0;
  if (!at(b, pe + 24 + 112, &exportRva) || exportRva == 0) return names;   /* PE32+: data directory 0 */
  const size_t table = pe + 24 + optSize;
  auto fileOf = [&](uint32_t rva) -> size_t {
    for (uint16_t s = 0; s < sections; s++) {
      uint32_t va = 0, vsize = 0, raw = 0, rawSize = 0;
      const size_t h = table + (size_t)s * 40;
      if (!at(b, h + 8, &vsize) || !at(b, h + 12, &va) || !at(b, h + 16, &rawSize) || !at(b, h + 20, &raw)) return 0;
      if (rva >= va && rva < va + std::max(vsize, rawSize)) return (size_t)raw + (rva - va);
    }
    return 0;
  };
  const size_t dir = fileOf(exportRva);
  uint32_t count = 0, namesRva = 0;
  if (!dir || !at(b, dir + 24, &count) || !at(b, dir + 32, &namesRva)) return names;
  const size_t list = fileOf(namesRva);
  for (uint32_t i = 0; list && i < count && i < 4096; i++) {
    uint32_t rva = 0;
    if (!at(b, list + 4 * (size_t)i, &rva)) break;
    const size_t s = fileOf(rva);
    if (!s || s >= b.size()) continue;
    names.push_back(std::string(b.c_str() + s, strnlen(b.c_str() + s, std::min<size_t>(256, b.size() - s))));
  }
  return names;
}
inline Verdict check(const std::string &bytes) {
  uint32_t pe = 0, sig = 0;
  uint16_t machine = 0;
  if (bytes.size() < 0x40 || bytes[0] != 'M' || bytes[1] != 'Z' || !at(bytes, 0x3c, &pe) || !at(bytes, pe, &sig) || sig != 0x4550) return Verdict::NotPe;
  if (!at(bytes, pe + 4, &machine) || machine != 0x8664) return Verdict::Not64;
  bool ngx = false;
  for (const std::string &n : exportNames(bytes)) ngx = ngx || n.rfind("NVSDK_NGX_", 0) == 0;
  if (!ngx) return Verdict::NoNgxExports;
  if (bytes.size() < kLeast || bytes.size() > kMost) return Verdict::BadSize;
  return Verdict::Ok;
}

/* ---- what was done before ---- */
inline std::string statePath() { return plugins::stateDir("neural") + "/dlss-import"; }
inline std::string extractedHash() {
  std::string t;
  plugins::readText(statePath(), &t);
  const size_t p = t.find("sha256 = ");
  return p == std::string::npos ? std::string() : plugins::trim(t.substr(p + 9, 64));
}
inline std::string dataHome() { return plugins::envOr("XDG_DATA_HOME", plugins::home() + "/.local/share"); }
/* (2.8.2) where the plugin's extract.so writes it (NULL out_dir), and where Neural Forge's command line does */
inline std::string extractionDir() { return dataHome() + "/spatialhub/plugins/neural/model/full"; }
inline std::string forgeExtractionDir() { return dataHome() + "/neural-forge/model/full"; }
inline bool extractionThere() {
  return ::access((extractionDir() + "/manifest.json").c_str(), R_OK) == 0 || ::access((forgeExtractionDir() + "/manifest.json").c_str(), R_OK) == 0;
}
/* the installed neural plugin's extract.so, or "" (SPATIALHUB_NEURAL_EXTRACT names another one: the tests) */
inline std::string extractLibrary() {
  if (const std::string e = plugins::envOr("SPATIALHUB_NEURAL_EXTRACT", ""); !e.empty()) return ::access(e.c_str(), R_OK) == 0 ? e : std::string();
  const std::vector<plugins::Installed> all = plugins::installed();
  const plugins::Installed *n = plugins::find(all, "neural");
  if (!n) return {};
  const std::string lib = n->dir + "/extract.so";
  return ::access(lib.c_str(), R_OK) == 0 ? lib : std::string();
}
/* Neural Forge's command line, the way an older plugin extracted it */
inline std::string extractor() {
  const std::string own = plugins::envOr("NEURAL_FORGE_CLI", plugins::envOr("XDG_DATA_HOME", plugins::home() + "/.local/share") + "/neural-forge/bin/neural-forge-cli");
  if (::access(own.c_str(), X_OK) == 0) return own;
  const std::string p = plugins::envOr("PATH", "/usr/bin:/bin");
  for (size_t i = 0; i <= p.size();) {
    const size_t j = std::min(p.find(':', i), p.size());
    const std::string c = p.substr(i, j - i) + "/neural-forge-cli";
    if (j > i && ::access(c.c_str(), X_OK) == 0) return c;
    i = j + 1;
  }
  return {};
}

/* ---- the scan ---- */
enum class Outcome { Nothing, AlreadyDone, WrongFile, NeedsExtractor, Extracted, Failed };
struct Result {
  Outcome outcome = Outcome::Nothing;
  Verdict verdict = Verdict::Missing;
  std::string path, sha256, detail;
  std::string folder;   /* (2.8.2) where it was extracted */
};
/* what is in Downloads and what would be done; reads the file only when it is there */
inline Result scan() {
  Result r;
  r.path = candidate();
  struct stat st {};
  if (::stat(r.path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return r;
  std::string bytes;
  if (!plugins::readText(r.path, &bytes)) return r;
  r.verdict = check(bytes);
  if (r.verdict != Verdict::Ok) {
    r.outcome = Outcome::WrongFile;
    return r;
  }
  r.sha256 = sha256Hex(bytes);
  if (r.sha256 == extractedHash() && extractionThere()) r.outcome = Outcome::AlreadyDone;
  else r.outcome = extractLibrary().empty() && extractor().empty() ? Outcome::NeedsExtractor : Outcome::Nothing;
  return r;
}
/* the `key = value` lines of extract.so's message */
inline std::string messageValue(const std::string &text, const std::string &key) {
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    const size_t eq = line.find('=');
    if (eq != std::string::npos && plugins::trim(line.substr(0, eq)) == key) return plugins::trim(line.substr(eq + 1));
  }
  return {};
}
/* notes that the file with this hash was extracted into `into` */
inline void noteExtracted(const Result &r, const std::string &into) {
  std::error_code ec;
  std::filesystem::create_directories(plugins::stateDir("neural"), ec);
  std::ofstream(statePath(), std::ios::trunc) << "# the user's nvngx_dlssnr.dll from Downloads, extracted once (dlss_import.h)\nsha256 = " << r.sha256
                                              << "\nfile = " << r.path << "\ninto = " << into << "\n";
}
/* (2.8.2) through the plugin's extract.so: dlopen, its ABI, then shn_extract_dlssnr into the plugin's own place. Blocking */
inline Result extractWithLibrary(Result r, const std::string &lib) {
#ifdef _WIN32
  void *h = plat::loadModule(lib);
  if (!h) {
    r.outcome = Outcome::Failed, r.detail = "could not load " + lib;
    return r;
  }
  auto symbol = [&](const char *name) { return plat::moduleSymbol(h, name); };
  auto release = [&] { plat::freeModule(h); };
#else
  void *h = ::dlopen(lib.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!h) {
    r.outcome = Outcome::Failed, r.detail = ::dlerror();
    return r;
  }
  auto symbol = [&](const char *name) { return ::dlsym(h, name); };
  auto release = [&] { ::dlclose(h); };
#endif
  auto abi = reinterpret_cast<int (*)()>(symbol("shn_extract_abi"));
  auto run = reinterpret_cast<int (*)(const char *, const char *, int, char *, size_t)>(symbol("shn_extract_dlssnr"));
  if (!abi || !run || abi() != SHN_EXTRACT_ABI) {
    release();
    r.outcome = Outcome::Failed, r.detail = lib + " speaks another extraction ABI";
    return r;
  }
  char message[4096] = {};
  const int rc = run(r.path.c_str(), nullptr, 0, message, sizeof message);
  release();
  const std::string text(message);
  if (rc != 0) {
    r.outcome = Outcome::Failed, r.detail = messageValue(text, "error");
    if (r.detail.empty()) r.detail = "the extraction failed";
    return r;
  }
  r.folder = messageValue(text, "folder");
  if (r.folder.empty()) r.folder = extractionDir();
  r.detail = messageValue(text, "state");   /* extracted | unchanged */
  noteExtracted(r, r.folder);
  r.outcome = Outcome::Extracted;
  return r;
}
/* runs the extraction for a scan that found a good file not extracted yet; notes its hash when it worked. The plugin's extract.so when it
   has one; else Neural Forge's command line. Blocking */
inline Result extract(Result r) {
  if (r.verdict != Verdict::Ok || r.outcome == Outcome::AlreadyDone || r.outcome == Outcome::WrongFile) return r;
  if (const std::string lib = extractLibrary(); !lib.empty()) return extractWithLibrary(r, lib);
  const std::string cli = extractor();
  if (cli.empty()) {
    r.outcome = Outcome::NeedsExtractor;
    return r;
  }
#ifdef _WIN32
  pid_t pid = -1;   /* (M8) through the POSIX shim's posix_spawn (no console, nothing inherited) */
  {
    const char *argv[] = {cli.c_str(), "extract-model", r.path.c_str(), "--network", "full", nullptr};
    if (posix_spawn(&pid, cli.c_str(), nullptr, nullptr, (char *const *)argv, nullptr) != 0) pid = -1;
  }
#else
  const pid_t pid = ::fork();
  if (pid == 0) {
    const int null = ::open("/dev/null", O_RDWR);
    if (null >= 0) ::dup2(null, 0), ::dup2(null, 1), ::dup2(null, 2);
    ::execl(cli.c_str(), cli.c_str(), "extract-model", r.path.c_str(), "--network", "full", (char *)nullptr);
    ::_exit(127);
  }
#endif
  int status = 0;
  if (pid < 0 || ::waitpid(pid, &status, 0) != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0 ||
      ::access((forgeExtractionDir() + "/manifest.json").c_str(), R_OK) != 0) {
    r.outcome = Outcome::Failed, r.detail = cli;
    return r;
  }
  r.folder = forgeExtractionDir();
  noteExtracted(r, r.folder);
  r.outcome = Outcome::Extracted;
  return r;
}

}  // namespace dlssimport
