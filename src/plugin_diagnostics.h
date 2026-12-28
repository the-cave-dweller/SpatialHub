#pragma once
#include "plugin_updates.h"
#include "plugin_desktop.h"
#include <cerrno>
#include <unistd.h>

namespace plugindiag {

inline int desktop() {
  desktopplugin::Adapter a;
  std::string reason;
  const auto id = plugins::desktopId();
  std::printf("Desktop: %s\n", id.empty() ? "unknown" : id.c_str());
  if (id == "kde") {
    std::puts("KWin uses the native path. Run spatialhub environment to check compositor protocols.");
    return 0;
  }
  if (!a.open(&reason)) { std::puts(reason.c_str()); return 1; }
  std::printf("Enabled adapter: %s\nWindows: %zu\nOutputs: %zu\n", a.id().c_str(), a.data.windows.size(), a.data.outputs.size());
  const std::pair<unsigned, const char *> capabilities[] = {
    {SHD_WINDOWS, "windows"}, {SHD_OUTPUTS, "outputs"}, {SHD_STACK, "stack"},
    {SHD_SET_STATE, "state"}, {SHD_CLOSE, "close"}, {SHD_PLACE, "place"},
    {SHD_MOVE_OUTPUT, "move-output"}, {SHD_SHOW_DESKTOP, "show-desktop"},
    {SHD_CAPTURE_WINDOW, "capture-window"}, {SHD_CAPTURE_OUTPUT, "capture-output"}
  };
  for (const auto &[key, label] : capabilities)
    std::printf("%s: %s\n", label, a.has(key) ? "declared" : "unavailable");
  std::puts("Stream access still requires authorization. These capabilities do not enable Full 3D desktop capture.");
  return 0;
}

inline int doctor(const plugins::Item &it, const plugins::Facts &facts) {
  const auto &m = it.installed->manifest;
  std::printf("%s %s | ABI %u | %s | desktop %s\n", m.id.c_str(), m.version.c_str(), m.abi,
              it.enabled ? "enabled" : "disabled", facts.desktop.c_str());
  bool ok = it.installed->abiOk && it.applies();
  if (!it.applies()) std::printf("Unavailable: %s\n", it.unmet.c_str());
  for (const auto *key : {"license", "desktop_target", "desktop_adapter", "depth_observer"})
    if (m.other.count(key)) std::printf("%s: %s\n", key, m.other.at(key).c_str());
  const auto check = [&](const std::string &token, bool mandatory) {
    const bool known = token.rfind("tool:", 0) == 0 || token.rfind("desktop:", 0) == 0 ||
      token == "session:wayland" || token == "layer" || token == "viewer" || token == "gpu:nvidia" || token == "gpu:rtx40";
    plugins::Manifest single;
    single.requires_ = {token};
    const bool present = known && plugins::unmet(single, facts).empty();
    std::printf("%s %s: %s\n", mandatory ? "required" : "optional", token.c_str(),
                !known ? "unverified" : present ? "found" : "missing");
    if (mandatory && !present) ok = false;
  };
  for (const auto &r : m.requires_) check(r, true);
  if (m.other.count("optional")) for (const auto &r : plugins::words(m.other.at("optional"))) check(r, false);
  for (const auto *key : {"min_neo", "min_spatialhub"}) {
    if (!m.other.count(key)) continue;
    const auto &minimum = m.other.at(key);
    const std::string host = pluginzip::hostVersion;
    if (versioncmp::fromTag(minimum, "").empty() || versioncmp::newer(minimum, host)) ok = false;
    std::printf("%s %s (host %s)\n", key, minimum.c_str(), host.c_str());
  }
  auto file = [&](const std::string &path, bool executable) {
    if (path.empty()) return;
    const auto full = it.installed->module(path);
    std::error_code ec;
    const bool valid = !full.empty() && std::filesystem::is_regular_file(full, ec) &&
                       ::access(full.c_str(), executable ? R_OK | X_OK : R_OK) == 0;
    if (!valid) { ok = false; std::printf("Missing or inaccessible: %s\n", path.c_str()); }
  };
  for (const auto *rel : {&m.panel, &m.viewer, &m.layer, &m.lang}) file(*rel, false);
  for (const auto *rel : {&m.service, &m.cli}) file(*rel, true);
  for (const auto *key : {"depth_observer", "desktop_adapter", "license_file"})
    if (m.other.count(key)) file(m.other.at(key), false);
  std::puts("Static checks only. Run spatialhub environment for session support.");
  return ok ? 0 : 1;
}

inline int run(const plugins::Item &it, int argc, char **argv) {
  const auto &m = it.installed->manifest;
  const auto exe = it.installed->module(m.cli);
  if (!it.installed->abiOk || !it.enabled || !it.applies() || exe.empty() || ::access(exe.c_str(), X_OK) ||
      plugins::envOr("SPATIALHUB_PLUGINS", "1") == "0") {
    std::fputs("Plugin disabled, unavailable, or missing an executable command. Run spatialhub plugin doctor ID.\n", stderr);
    return 1;
  }
  if (::setenv("SPATIALHUB_PLUGIN_ID", m.id.c_str(), 1) ||
      ::setenv("SPATIALHUB_PLUGIN_DIR", it.installed->dir.c_str(), 1) ||
      ::setenv("SPATIALHUB_CONFIG", plugins::settingsPath(m.id).c_str(), 1) ||
      ::setenv("SPATIALHUB_STATE", plugins::stateDir(m.id).c_str(), 1)) return 1;
  std::vector<char *> args{const_cast<char *>(exe.c_str())};
  for (int i = 0; i < argc; ++i) args.push_back(argv[i]);
  args.push_back(nullptr);
  ::execv(exe.c_str(), args.data());
  std::perror("Cannot run plugin command");
  return 1;
}
} // namespace plugindiag
