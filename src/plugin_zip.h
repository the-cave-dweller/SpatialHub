/* Local ZIP installs share the updater's lock, folder swaps and rollback. */
#pragma once

#include "plugin_zip_reader.h"
#include "plugin_updates.h"

namespace pluginzip {
namespace detail {

inline void checkTree(const fs::path &dir) {
  checkPath(dir);
  if (!fs::exists(dir)) return;
  require(fs::is_directory(dir), "plugin path is not a directory");
  for (const auto &entry : fs::recursive_directory_iterator(dir)) {
    const auto status = entry.symlink_status();
    require(fs::is_directory(status) || fs::is_regular_file(status),
            "existing plugin contains symbolic links or special files");
  }
}

inline void checkSlot(const fs::path &root, const std::string &id) {
  for (const auto &other : plugins::roots()) {
    if (fs::path(other).lexically_normal() != root.lexically_normal())
      require(!fs::exists(fs::symlink_status(fs::path(other) / id)), "another plugin location owns this ID");
  }
  checkTree(root / id);
  checkTree(pluginupdates::previousDir(id));
  // The updater owns these transient names. Leave any unrecognized data
  // from an interrupted update untouched until the user resolves it.
  for (const auto &path : {root / ("." + id + ".new"), root / (id + ".old")})
    require(!fs::exists(fs::symlink_status(path)), "a plugin staging or backup path is already occupied");
  const fs::path state = pluginupdates::statePath(id);
  checkPath(state);
  require(!fs::exists(state) || fs::is_regular_file(state), "invalid plugin update state");
  require(!fs::exists(fs::symlink_status(state.string() + ".tmp")), "plugin update state is busy");
}

}  // namespace detail

inline bool install(const std::string &file, std::string *id, std::string *err) {
  namespace fs = std::filesystem;
  if (id) id->clear();
  if (err) err->clear();
  try {
    const fs::path root = plugins::userRoot(), lockPath = plugins::stateDir("updates.lock");
    detail::checkPath(root);
    detail::checkPath(lockPath);
    detail::require(!fs::exists(lockPath) || fs::is_regular_file(lockPath), "invalid plugin update lock");
    detail::Fd lock(pluginupdates::lock(false));
    detail::require(lock.fd >= 0, "cannot lock plugin updates, try again later");

    fs::create_directories(root);
    detail::Temp stage(root);
    const std::string package = (stage.path / "package").string();
    if (!prepare(file, package, {}, {}, pluginzip::hostVersion, err)) return false;
    pluginupdates::Package p;
    detail::require(pluginupdates::readPackage(package, &p), "missing staged plugin");
    const auto &name = p.manifest.id;
    detail::checkSlot(root, name);

    const fs::path current = root / name;
    pluginupdates::State state;
    if (fs::exists(current)) {
      const auto old = detail::validate(current, name, {}, pluginzip::hostVersion);
      detail::require(pluginupdates::usersOf(current.string()).empty(), "plugin is in use, close it and try again");
      fs::create_directories(fs::path(pluginupdates::previousDir(name)).parent_path());
      std::string reason;
      if (!pluginupdates::install(name, package, current.string(), &reason)) {
        if (err) *err = reason;
        return false;
      }
      state.appliedFrom = old.version;
    } else {
      // No previous install to exchange. Make the entire plugin visible at
      // once and never manufacture an empty rollback version.
      for (const auto *stamp : {"profiles/profiles.stamp", "nr/kernels.stamp"}) fs::remove(fs::path(p.plugin) / stamp);
      detail::publish(p.plugin, current);
    }
    // A cached release for the old install must no longer be pending.
    state.installed = state.applied = p.manifest.version;
    state.appliedAt = std::time(nullptr);
    state.status = "applied";
    pluginupdates::writeState(name, state);
    if (id) *id = name;
    return true;
  } catch (const std::exception &e) {
    if (err) *err = e.what();
    return false;
  }
}
}  // namespace pluginzip
