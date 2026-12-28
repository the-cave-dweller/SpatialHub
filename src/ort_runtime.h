/* ort_runtime.h — (3.6.28) ONNX Runtime opened at run time, not linked.

   Linked the usual way, the program carried the version node of the library it was built against
   (OrtGetApiBase@VERS_1.29.0). ONNX Runtime renames that node in every release, so the first distribution update of the
   library left `spatialhub` unable to start at all, with the dynamic loader's message and nothing else (21 Dec 2026,
   onnxruntime-cuda 1.29 -> 1.32 on Arch: the service restarted every four seconds for hours). Now only the headers are
   needed to build. The library is found by name when the 2D-to-3D converter first needs it, its one entry point is looked
   up with dlsym (which takes whatever version node the library defines) and the C++ wrapper is fed from the API table it
   returns (ORT_API_MANUAL_INIT and Ort::InitApi, in depth.cpp). Without the library, or with one older than the headers,
   only the converter is unavailable, and it says why.

   This header knows nothing of ONNX Runtime's types: depth.cpp asks the entry point for the API. */
#pragma once

#include <dlfcn.h>
#include <glob.h>

#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

namespace ortrt {

inline constexpr const char *kEntry = "OrtGetApiBase";
inline constexpr const char *kBase = "libonnxruntime.so";

/* the numbers after ".so" in a file name: "/usr/lib/libonnxruntime.so.1.32.0" -> {1, 32, 0}. Not that library, or anything
   but numbers and dots there: empty */
inline std::vector<int> versionOf(const std::string &file) {
  const size_t slash = file.rfind('/');
  const std::string name = slash == std::string::npos ? file : file.substr(slash + 1);
  const std::string base = kBase;
  std::vector<int> v;
  if (name.compare(0, base.size(), base) != 0) return v;
  size_t i = base.size();
  while (i < name.size()) {
    if (name[i] != '.' || i + 1 >= name.size() || !std::isdigit((unsigned char)name[i + 1])) return {};
    int n = 0;
    for (i++; i < name.size() && std::isdigit((unsigned char)name[i]); i++) n = n * 10 + (name[i] - '0');
    v.push_back(n);
  }
  return v;
}

/* the newest of some file names by those numbers ("" when none carries any) */
inline std::string newestOf(const std::vector<std::string> &files) {
  std::string best;
  std::vector<int> bestV;
  for (const std::string &f : files) {
    const std::vector<int> v = versionOf(f);
    if (v.empty()) continue;
    if (best.empty() || v > bestV) best = f, bestV = v;
  }
  return best;
}

/* the newest libonnxruntime.so.N… of a folder */
inline std::string newestIn(const std::string &dir) {
  if (dir.empty()) return std::string();
  std::vector<std::string> files;
  glob_t g{};
  if (::glob((dir + "/" + kBase + ".*").c_str(), GLOB_NOSORT, nullptr, &g) == 0)
    for (size_t i = 0; i < g.gl_pathc; i++) files.push_back(g.gl_pathv[i]);
  ::globfree(&g);
  return newestOf(files);
}

/* What to open, in order. `forced` (SPATIALHUB_ORT_LIBRARY): that file and nothing else. Otherwise the two names the loader
   finds by itself (its cache, LD_LIBRARY_PATH, the program's run path), then the newest file of the folder the build found
   the library in and of the usual ones: for a library outside the loader's path (Microsoft's tarball in a folder of its
   own) and for the distributions whose library name carries the minor version (Debian's libonnxruntime.so.1.21), where
   neither of the two names exists without the development package. `found`: newestIn, or a stand-in for the tests */
template <typename Found>
inline std::vector<std::string> candidates(const char *forced, const char *buildDir, Found found) {
  std::vector<std::string> names;
  if (forced && forced[0]) {
    names.push_back(forced);
    return names;
  }
  names.push_back(std::string(kBase) + ".1");
  names.push_back(kBase);
  std::vector<std::string> dirs;
  if (buildDir && buildDir[0]) dirs.push_back(buildDir);
  for (const char *d : {"/usr/lib", "/usr/lib64", "/usr/local/lib", "/usr/local/lib64"}) dirs.push_back(d);
  for (const std::string &d : dirs) {
    const std::string f = found(d);
    bool seen = f.empty();
    for (const std::string &n : names) seen = seen || n == f;
    if (!seen) names.push_back(f);
  }
  return names;
}
inline std::vector<std::string> candidates(const char *forced, const char *buildDir) {
  return candidates(forced, buildDir, newestIn);
}

struct Library {
  void *handle = nullptr;
  void *entry = nullptr;   /* OrtGetApiBase */
  std::string name;        /* what it opened with */
  std::string error;       /* why none opened: the loader's words about the first name, the one a system should have */
};

/* Opens the first of `names` that is there and has the entry point. In the global scope, as the linked library was: its
   own plugins (CUDA, MIGraphX) are opened by it later */
inline Library open(const std::vector<std::string> &names) {
  Library lib;
  for (const std::string &n : names) {
    void *h = ::dlopen(n.c_str(), RTLD_NOW | RTLD_GLOBAL);
    if (!h) {
      const char *e = ::dlerror();
      if (lib.error.empty()) lib.error = e ? e : "dlopen failed";
      continue;
    }
    if (void *entry = ::dlsym(h, kEntry)) {
      lib.handle = h, lib.entry = entry, lib.name = n;
      lib.error.clear();
      return lib;
    }
    if (lib.error.empty()) lib.error = n + " has no " + kEntry;
    ::dlclose(h);
  }
  if (lib.error.empty()) lib.error = "no library name to try";
  return lib;
}

/* What is told when the converter cannot have its library. `libraryVersion`: the opened library's own ("1.29.0"), empty
   when none opened; `builtFor`: the API version of the headers this program was built with (32 = ONNX Runtime 1.32) */
inline std::string unavailableText(const std::string &libraryVersion, unsigned builtFor, const std::string &loaderError) {
  if (libraryVersion.empty())
    return "ONNX Runtime could not be opened (" + loaderError +
           "): the 2D-to-3D converter is off and everything else works; install onnxruntime (onnxruntime-cuda with NVIDIA, "
           "onnxruntime-rocm with AMD) and start SpatialHub again";
  return "ONNX Runtime " + libraryVersion + " is older than the 1." + std::to_string(builtFor) +
         " this program was built with: the 2D-to-3D converter is off and everything else works; update onnxruntime, or "
         "install the SpatialHub package built for this system";
}

}  // namespace ortrt
