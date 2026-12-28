#pragma once
/* layer_bridge.h — (4.0) which of SpatialHub's layers a game would load, and whether it has the frames-only mode
   (capa/direct_share.h, SH_DIRECT_BRIDGE_ENV), for direct_arm.h.

   The launcher loads the layer for the frames alone into a game whose own switch has it off (ODYSSEYVK=1 with that variable). A
   layer built before the mode existed would take ODYSSEYVK=1 as always and come in whole, against the game's switch, so the
   launcher looks first: the manifests in the loader's implicit layer folders that turn on with ODYSSEYVK, the library each one
   names, how many bits it is, and whether it carries the variable's name. A launcher and a layer of different builds do meet:
   MEASURED on 23 Dec 2026, a Steam line resolved to the system's launcher of the day before while the service ran a newer build.

   Every library the game would load has to know the mode, and which one that is follows the loader: two manifests may carry the
   same layer name (a user's own folder and the system's), and the loader keeps the first it finds and never loads the other.
   MEASURED on 23 Dec 2026: an installation of 22 Dec under the user's folder beside a package of 7 Dec under /usr/share, both
   named VK_LAYER_odysseyvk_profundidad; Steam's container carried both into the game, numbered in that same order (00 and 12
   of its overrides), and the game loaded the first. So a manifest in a later folder with the name of an earlier one does not
   count. A manifest whose library is no longer on the disk does not count either, and hides nothing: the loader would stop at
   it, and Steam's container leaves it out and goes on to the next. With VK_IMPLICIT_LAYER_PATH or VK_ADD_IMPLICIT_LAYER_PATH
   set the folders are not the ones read here, so then every library counts.

   Reads files; no Vulkan. tools/test_direct_frames.cpp walks it with folders of its own. */
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "direct_arm.h"

namespace layerbridge {

struct Library {
  std::string manifest, name, path;   /* name: the layer's, as the loader tells two manifests apart */
  int bits = 0;               /* 32 or 64; 0 = not a library that could be read */
  bool knowsBridge = false;   /* carries SH_DIRECT_BRIDGE_ENV */
  bool shadowed = false;      /* an earlier folder has a layer of this name: the loader keeps that one, and this never loads */
};

inline bool readFile(const std::string &path, std::string *out, size_t cap = 64u << 20) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  out->clear();
  char buf[65536];
  while (f.read(buf, sizeof buf) || f.gcount() > 0) {
    out->append(buf, (size_t)f.gcount());
    if (out->size() > cap) return false;
  }
  return true;
}

/* the text value of the first `key` in a layer manifest; empty if it has none */
inline std::string valueOf(const std::string &manifest, const char *key) {
  const std::string kKey = std::string("\"") + key + "\"";
  size_t at = manifest.find(kKey);
  if (at == std::string::npos) return {};
  at = manifest.find(':', at + kKey.size());
  if (at == std::string::npos) return {};
  at = manifest.find('"', at);
  if (at == std::string::npos) return {};
  std::string value;
  for (size_t i = at + 1; i < manifest.size() && manifest[i] != '"'; i++) {
    if (manifest[i] == '\\' && i + 1 < manifest.size()) i++;   /* \/ and \\ as JSON writes them */
    value += manifest[i];
  }
  return value;
}
inline std::string libraryPathOf(const std::string &manifest) { return valueOf(manifest, "library_path"); }
/* the layer's name: the first "name" of the manifest, which is the layer's own before any extension's */
inline std::string layerNameOf(const std::string &manifest) { return valueOf(manifest, "name"); }

/* 32 or 64 from an ELF file's header; 0 = not one */
inline int elfBits(const std::string &file) {
  if (file.size() < 5 || file.compare(0, 4, "\x7f" "ELF") != 0) return 0;
  return file[4] == 1 ? 32 : file[4] == 2 ? 64 : 0;
}

/* the libraries of the implicit layers that turn on with `variable`, in `folders` (plugins::layerFolders(): the loader's own, in
   the loader's order). `loaderOrder` off: no manifest hides another (the folders are not known to be the loader's) */
inline std::vector<Library> libraries(const std::vector<std::string> &folders, const std::string &variable = "ODYSSEYVK",
                                      bool loaderOrder = true) {
  std::vector<Library> out;
  std::vector<size_t> folderOf;   /* of each entry of `out` */
  for (size_t at = 0; at < folders.size(); at++) {
    std::error_code ec;
    for (const auto &entry : std::filesystem::directory_iterator(folders[at], ec)) {
      if (entry.path().extension() != ".json") continue;
      std::string text;
      if (!readFile(entry.path().string(), &text, 1u << 20) || text.find("\"" + variable + "\"") == std::string::npos) continue;
      Library l;
      l.manifest = entry.path().string();
      l.name = layerNameOf(text);
      const std::string named = libraryPathOf(text);
      if (named.empty()) continue;
      /* as the loader reads it: an absolute path, or one relative to the manifest's folder. A bare name goes through the
         system's search, which is not followed here: such a library stays unread, and nothing is loaded on its word */
      if (named.front() == '/') l.path = named;
      else if (named.find('/') != std::string::npos) l.path = (entry.path().parent_path() / named).lexically_normal().string();
      if (!l.path.empty() && !std::filesystem::exists(l.path, ec)) continue;   /* gone from the disk: it cannot load */
      std::string file;
      if (!l.path.empty() && readFile(l.path, &file)) {
        l.bits = elfBits(file);
        l.knowsBridge = l.bits != 0 && file.find(SH_DIRECT_BRIDGE_ENV) != std::string::npos;
      }
      /* two of one name in the same folder: which the loader reads first is its own business, so both count */
      for (size_t i = 0; loaderOrder && !l.name.empty() && i < out.size(); i++)
        if (folderOf[i] < at && out[i].name == l.name) l.shadowed = true;
      out.push_back(l);
      folderOf.push_back(at);
    }
  }
  return out;
}

/* the same, for the game about to start: the loader's folders, unless its line moves them */
inline std::vector<Library> librariesFor(const std::vector<std::string> &loaderFolders, bool foldersMoved) {
  return libraries(loaderFolders, "ODYSSEYVK", !foldersMoved);
}

/* For a game whose own switch has the layer off: can it go in for the frames alone? `gameBits`: 32, 64, or 0 when not known
   (then every installed library counts) */
inline directarm::Layer offState(const std::vector<Library> &found, int gameBits) {
  bool any = false, all = true;
  for (const Library &l : found) {
    if (l.shadowed) continue;
    /* a library that could not be read (named without a path, or closed to this user): it may load, and nothing says it has
       the mode */
    if (l.bits == 0) return directarm::Layer::Outdated;
    if (gameBits != 0 && l.bits != gameBits) continue;
    any = true;
    all = all && l.knowsBridge;
  }
  if (!any) return directarm::Layer::Missing;
  return all ? directarm::Layer::Bridge : directarm::Layer::Outdated;
}

}  // namespace layerbridge
