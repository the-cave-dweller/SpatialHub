/* neural_model.h — (2.6.19, groundwork) where a neural rendering model that THE USER extracted lives, and whether it is whole.

   SpatialHub ships no NVIDIA network and reads no NVIDIA library. (2.8.2) The one model it offers to download, the Neural Re-Detailer, is a
   modified network that its author publishes: it is fetched from the author's page after the user accepts its notice (neural_models.h,
   plugin_catalog.h), and it is not NVIDIA's own model. A neural pass of our own would run
   an open implementation of the network (OpenDLSS-NR, MIT) on weights the user took out of their own `nvngx_dlssnr.dll`,
   which is what Neural Forge does: its «Extract from DLL» (or `neural-forge-cli extract-model DIR`) writes, per network,
       <dir>/manifest.json          what it came from (`source`), the totals, the stages and the tensors
       <dir>/model/<stage>.e4m3     eleven files of packed FP8, 148 MB for the full network
   That folder is looked for, in this order, and used where it is, read-only:
     1. $SPATIALHUB_NEURAL_MODEL                                     a folder named by hand (and by the tests)
     2. ~/.local/share/odysseyvk/models/neural-rendering/<network>   ours: a copy or an extraction put there by the user
     3. ~/.local/share/neural-forge/model/<network>                  Neural Forge's own extraction
   ($XDG_DATA_HOME in place of ~/.local/share when it is set.) <network> is `full` or `small`.
   Running those weights outside NVIDIA's runtime is not covered by any licence NVIDIA gives (the NVIDIA RTX SDKs
   licence grants no such use, §1 and §4): the user decides, and what is missing is said, never fetched.

   Only the finding and the checking are here; nothing runs the network yet. `spatialhub neural status` prints it. */
#pragma once

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "json_mini.h"
#include "sha256.h"

namespace neuralmodel {

struct Stage {
  std::string id, file, sha256;
  uint64_t bytes = 0;
};

struct Model {
  bool found = false;   /* a manifest was read there */
  bool whole = false;   /* and every stage file is there with the size the manifest gives */
  std::string dir, origin;   /* origin: «environment», «spatialhub» or «neural-forge» */
  std::string network, sourceFile, build, problem;
  uint64_t bytes = 0;
  int tensors = 0;
  std::vector<Stage> stages;
};

/* the folders a network is looked for in, in order, each with its origin. `named` = $SPATIALHUB_NEURAL_MODEL */
inline std::vector<std::pair<std::string, std::string>> candidates(const std::string &network, const std::string &home,
                                                                   const std::string &xdgData, const std::string &named) {
  std::vector<std::pair<std::string, std::string>> out;
  if (!named.empty()) out.push_back({named, "environment"});
  const std::string data = !xdgData.empty() ? xdgData : home.empty() ? std::string() : home + "/.local/share";
  if (!data.empty()) {
    out.push_back({data + "/spatialhub/plugins/neural/model/" + network, "spatialhub"});
    out.push_back({data + "/odysseyvk/models/neural-rendering/" + network, "spatialhub"});
    out.push_back({data + "/neural-forge/model/" + network, "neural-forge"});
  }
  return out;
}

inline uint64_t wholeNumber(const json::Value *v) {
  if (!v || v->kind != json::Value::Number) return 0;
  char *end = nullptr;
  const unsigned long long n = std::strtoull(v->s.c_str(), &end, 10);
  return end && *end == '\0' ? (uint64_t)n : 0;
}

/* what the manifest of `dir` says, and whether its stage files are there with their sizes */
inline Model read(const std::string &dir) {
  namespace fs = std::filesystem;
  Model m;
  m.dir = dir;
  std::ifstream f(dir + "/manifest.json", std::ios::binary);
  if (!f) {
    m.problem = "no manifest.json";
    return m;
  }
  std::stringstream text;
  text << f.rdbuf();
  json::Value doc;
  std::string err;
  if (!json::parse(text.str(), doc, &err) || !doc.isObject()) {
    m.problem = "manifest.json is not a JSON object" + (err.empty() ? std::string() : " (" + err + ")");
    return m;
  }
  m.found = true;
  m.network = doc.text("network");
  if (const json::Value *source = doc.get("source"); source && source->isObject())
    m.sourceFile = source->text("file"), m.build = source->text("build");
  if (const json::Value *totals = doc.get("totals"); totals && totals->isObject())
    m.bytes = wholeNumber(totals->get("byteLength")), m.tensors = (int)wholeNumber(totals->get("tensorCount"));
  const json::Value *stages = doc.get("stages"), *tensors = doc.get("tensors");
  if (!stages || !stages->isArray() || stages->items.empty()) {
    m.problem = "the manifest lists no stages";
    return m;
  }
  if (!tensors || !tensors->isArray() || (m.tensors > 0 && (int)tensors->items.size() != m.tensors)) {
    m.problem = "the manifest's tensors do not match its totals";
    return m;
  }
  if (m.tensors == 0) m.tensors = (int)tensors->items.size();
  for (const json::Value &item : stages->items) {
    Stage s;
    s.id = item.text("id"), s.file = item.text("file"), s.sha256 = item.text("sha256");
    s.bytes = wholeNumber(item.get("packedByteLength"));
    /* a file name and nothing else: the manifest is the user's, but it does not get to point outside its folder */
    if (s.file.empty() || s.file.find('/') != std::string::npos || s.file.find('\\') != std::string::npos || s.file == ".." ||
        s.bytes == 0) {
      m.problem = "a stage of the manifest has no plain file name or no size";
      return m;
    }
    m.stages.push_back(s);
  }
  for (const Stage &s : m.stages) {
    std::error_code ec;
    const uint64_t size = fs::file_size(fs::path(dir) / "model" / s.file, ec);
    if (ec) {
      m.problem = "model/" + s.file + " is missing";
      return m;
    }
    if (size != s.bytes) {
      m.problem = "model/" + s.file + " has " + std::to_string(size) + " bytes, its manifest says " + std::to_string(s.bytes);
      return m;
    }
  }
  m.whole = true;
  return m;
}

/* the first whole model among the candidates; without one, the first folder with a manifest (and its problem); without
   that, nothing found. `looked` gets every folder tried */
inline Model find(const std::vector<std::pair<std::string, std::string>> &where, std::vector<std::string> *looked = nullptr) {
  Model partial;
  for (const auto &[dir, origin] : where) {
    if (looked) looked->push_back(dir);
    Model m = read(dir);
    m.origin = origin;
    if (m.whole) return m;
    if (m.found && !partial.found) partial = m;
  }
  if (!partial.found) partial.problem = "no extracted model in any of the folders";
  return partial;
}

// Check manifests and stage lengths, never load weights to display the tabs.
struct Installed {
  bool detailer = false;
  bool official = false;
  std::string preferred() const { return detailer || !official ? "neural-re-detailer" : "official"; }
};
inline Installed installed() {
  using Clock = std::chrono::steady_clock;
  static thread_local Clock::time_point next;
  static thread_local Installed state;
  const auto now = Clock::now();
  if (now >= next) {
    const auto env = [](const char *key) { const char *v = std::getenv(key); return std::string(v ? v : ""); };
    const auto home = env("HOME"), data = env("XDG_DATA_HOME");
    const auto paths = candidates("full", home, data, env("SPATIALHUB_NEURAL_MODEL"));
    state.official = find(paths).whole;
    const auto folder = (data.empty() ? home + "/.local/share" : data) + "/spatialhub/plugins/neural/models/neural-re-detailer";
    std::error_code ec;
    state.detailer = std::filesystem::is_regular_file(folder + "/model.conf", ec) && read(folder).whole;
    next = now + std::chrono::seconds(2);
  }
  return state;
}
inline std::string automaticName() { return installed().preferred(); }
inline std::string effectiveName(const std::string &model) {
  return model.empty() || model == "auto" ? automaticName() : model;
}

/* the long check: each stage file against the SHA-256 its manifest gives (reads all of it). False and `problem` on the
   first that differs; a stage without a hash in the manifest is not checked */
inline bool verify(Model &m) {
  if (!m.whole) return false;
  for (const Stage &s : m.stages) {
    if (s.sha256.empty()) continue;
    std::ifstream f(m.dir + "/model/" + s.file, std::ios::binary);
    std::stringstream bytes;
    bytes << f.rdbuf();
    std::string want = s.sha256, have = sha256Hex(bytes.str());
    for (char &c : want) c = (char)std::tolower((unsigned char)c);
    for (char &c : have) c = (char)std::tolower((unsigned char)c);
    if (!f || have != want) {
      m.whole = false;
      m.problem = "model/" + s.file + " does not match the SHA-256 of its manifest";
      return false;
    }
  }
  return true;
}

} // namespace neuralmodel
