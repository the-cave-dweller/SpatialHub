// Offline game pack. Only the private subdirectory is managed by SpatialHub.
// An absent file after installation is intentional, including individual trash.
#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <cstring>
#include <cstdlib>
#include <unistd.h>

namespace gamefx {
namespace fs = std::filesystem;
inline constexpr const char *files[] = {"Clarity.fx", "RGB Sharpening.fx", "ReShade.fxh", "ReShadeUI.fxh"};
inline fs::path source() {
  if (const char *v = std::getenv("SPATIALHUB_GAME_EFFECTS"); v && *v) return v;
  std::error_code ec;
  const auto exe = fs::read_symlink("/proc/self/exe", ec);
  return ec ? fs::path{} : exe.parent_path().parent_path() / "share/odysseyvk/game-effects";
}
inline bool complete(const fs::path &dir) {
  std::error_code ec;
  if (dir.empty() || fs::is_symlink(dir, ec)) return false;
  for (auto name : files)
    if (!fs::is_regular_file(fs::symlink_status(dir/name, ec))) return false;
  return true;
}
inline fs::path destination(const fs::path &root) { return root/"Shaders"/"SpatialHub-Games"; }
inline fs::path disabled(const fs::path &root) { return root/"Quitadas"/"SpatialHub-Games"; }
inline bool owned(const fs::path &dir) {
  std::error_code ec;
  return !fs::is_symlink(dir,ec) && fs::is_regular_file(fs::symlink_status(dir/".spatialhub-v1",ec));
}
inline bool change(const fs::path &root, bool install, std::string *why) {
  std::error_code ec;
  auto fail = [&](const char *reason) {
    if (why) *why = ec ? ec.message() : std::string(reason);
    return false;
  };
  if (root.empty()) return fail("Missing effects folder");
  const auto active = destination(root), off = disabled(root);
  const auto target = install ? active : off;
  const auto from = install ? off : active;
  if (fs::is_symlink(root, ec) || fs::is_symlink(target.parent_path(), ec) || fs::is_symlink(from.parent_path(), ec) ||
      fs::is_symlink(target, ec) || fs::is_symlink(from, ec)) return fail("The effects folder is a symbolic link");
  fs::create_directories(target.parent_path(),ec);
  if (ec) return fail("Cannot create the effects folder");
  if (fs::exists(from, ec)) {
    if (!owned(from) || fs::exists(target,ec)) return fail("Another effects folder is already present");
    fs::rename(from,target,ec);
    return !ec || fail("Cannot move the effects folder");
  }
  if (!install) return fail("The game pack is not active");
  if (fs::exists(active,ec)) return owned(active) || fail("Another effects folder is already present");
  const fs::path src=source();
  if (!complete(src)) return fail("Game effects are missing from this installation");
  std::string pattern = (root/".game-effects-XXXXXX").string();
  if (!::mkdtemp(pattern.data())) return fail("Cannot stage game effects");
  const fs::path staged(pattern);
  for (auto name : files)
    if (!fs::copy_file(src/name,staged/name,ec)) break;
  if (!ec) {
    std::ofstream marker(staged/".spatialhub-v1");
    marker << "Clarity + RGB Sharpening\n";
    marker.close();
    if (!marker) ec = std::make_error_code(std::errc::io_error);
  }
  if (!ec) fs::rename(staged,active,ec);
  if (!ec) return true;
  std::error_code ignored;
  fs::remove_all(staged,ignored);
  return owned(active) || fail("Could not install game effects");
}
inline void seed(const fs::path &root) {
  std::error_code ec;
  if (root.empty() || fs::exists(destination(root),ec) || fs::exists(disabled(root),ec) ||
      fs::exists(root.parent_path()/"effects"/"all.conf",ec) || !complete(source())) return;
  change(root,true,nullptr);
}
} // namespace gamefx
