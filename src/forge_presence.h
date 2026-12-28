#pragma once

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>

// Optional local integration. Discovery never starts the program, queries a
// release service or infers an installation from a saved preference or model.
namespace forgepresence {
inline std::string env(const char *key, const std::string &fallback = {}) {
  const char *p = std::getenv(key);
  return p && *p ? p : fallback;
}
inline bool file(const std::filesystem::path &p, int mode) {
  std::error_code ec;
  return !p.empty() && std::filesystem::is_regular_file(p, ec) && ::access(p.c_str(), mode) == 0;
}
inline bool layerIn(const std::string &folder) {
  std::error_code ec;
  for (std::filesystem::directory_iterator i(folder + "/vulkan/implicit_layer.d", ec), end;
       !ec && i != end; i.increment(ec)) {
    const auto &p = i->path();
    if (p.extension() != ".json" || !file(p, R_OK)) continue;
    std::ifstream input(p);
    std::string text(65536, '\0');
    input.read(text.data(), text.size());
    text.resize(input.gcount());
    if (text.find("\"NEURAL_FORGE_ENABLE\"") == std::string::npos) continue;
    const auto key = text.find("\"library_path\"");
    if (key == std::string::npos) continue;
    const auto open = text.find('"', text.find(':', key));
    if (open == std::string::npos) continue;
    const auto close = text.find('"', open + 1);
    if (close != std::string::npos && file(p.parent_path() / text.substr(open + 1, close - open - 1), R_OK)) return true;
  }
  return false;
}
inline bool detect() {
  const std::string home = env("HOME"), data = env("XDG_DATA_HOME", home + "/.local/share");
  const auto cli = env("ODYSSEYVK_NEURAL_FORGE_CLI"), layer = env("ODYSSEYVK_NEURAL_FORGE_LAYER");
  if ((!cli.empty() && cli != "-" && file(cli, X_OK)) || (!layer.empty() && layer != "-" && file(layer, R_OK))) return true;
  for (const auto &root : {data, home + "/.local/share", std::string("/var/lib")}) {
    if (file(root + "/flatpak/exports/bin/io.github.labj1987.NeuralForge", X_OK)) return true;
    if (root == "/var/lib") continue;
    const auto dir = root + "/neural-forge/";
    if (file(dir + "bin/neural-forge", X_OK) || (cli.empty() && file(dir + "bin/neural-forge-cli", X_OK)) ||
        (layer.empty() && file(dir + "lib/neural-forge/libneural_forge_layer.so", R_OK))) return true;
  }
  std::istringstream paths(env("PATH", "/usr/bin:/bin"));
  for (std::string d; std::getline(paths, d, ':');) {
    if (d.empty()) continue;
    if (file(d + "/neural-forge", X_OK) || (cli.empty() && file(d + "/neural-forge-cli", X_OK))) return true;
  }
  if (!layer.empty()) return false;
  if (layerIn(data) || layerIn(env("XDG_CONFIG_HOME", home + "/.config")) || layerIn("/etc")) return true;
  std::istringstream dirs(env("XDG_CONFIG_DIRS", "/etc/xdg") + ":" + env("XDG_DATA_DIRS", "/usr/local/share:/usr/share"));
  for (std::string d; std::getline(dirs, d, ':');)
    if (!d.empty() && layerIn(d)) return true;
  return false;
}
inline bool available() {
  using Clock = std::chrono::steady_clock;
  static thread_local Clock::time_point expires{};
  static thread_local bool found = false;
  const auto now = Clock::now();
  if (now >= expires || env("ODYSSEYVK_NEURAL_FORGE_POLL") == "0") {
    found = detect();
    expires = now + std::chrono::seconds(1);
  }
  return found;
}
} // namespace forgepresence
