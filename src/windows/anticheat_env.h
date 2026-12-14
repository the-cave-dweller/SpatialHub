#pragma once
/* anticheat_env.h — what the anticheat check (capa/anticheat.h: hookAllowed) needs from Windows: where Steam is and where the
   Are We Anti-Cheat Yet ids file is kept. Header only, so the launcher, the hook inside the game and the viewer all read them the
   same way. Windows only.

   Steam's folder is in the registry: HKCU\Software\Valve\Steam\SteamPath (the folder of the user that runs Steam, with forward
   slashes), else the machine's HKLM\SOFTWARE\WOW6432Node\Valve\Steam\InstallPath. SPATIALHUB_STEAM names it by hand (a portable
   Steam, a test layout), as ODYSSEYVK_STEAM_RAIZ does on Linux. */
#include <windows.h>
#include <shlobj.h>

#include <filesystem>
#include <string>

#pragma comment(lib, "advapi32.lib")

namespace anticheatwin {

namespace detail {
inline std::wstring registryString(HKEY root, const wchar_t *key, const wchar_t *value) {
  wchar_t buf[1024];
  DWORD bytes = (DWORD)sizeof buf;
  if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, buf, &bytes) != ERROR_SUCCESS || bytes < sizeof(wchar_t)) return {};
  return std::wstring(buf, bytes / sizeof(wchar_t) - 1);
}
inline bool looksLikeSteam(const std::filesystem::path &p) {
  std::error_code ec;
  return !p.empty() && (std::filesystem::is_directory(p / L"steamapps", ec) || std::filesystem::is_directory(p / L"appcache", ec));
}
}  // namespace detail

/* Steam's folder, or empty when Steam is not installed (the check then has no VAC and no library lookup) */
inline std::filesystem::path steamRoot() {
  wchar_t env[1024];
  const DWORD n = GetEnvironmentVariableW(L"SPATIALHUB_STEAM", env, (DWORD)(sizeof env / sizeof env[0]));
  if (n > 0 && n < sizeof env / sizeof env[0]) return std::filesystem::path(std::wstring(env, n));
  const std::wstring candidates[] = {
      detail::registryString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"),
      detail::registryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"),
      detail::registryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath"),
  };
  for (const std::wstring &c : candidates) {
    const std::filesystem::path p = std::filesystem::path(c).lexically_normal();   /* "c:/program files (x86)/steam" -> backslashes */
    if (detail::looksLikeSteam(p)) return p;
  }
  return {};
}

/* %LOCALAPPDATA%\spatialhub\anticheat-catalog.ids: what `integrations anticheat-catalog` writes (the viewer's side) */
inline std::filesystem::path catalogFile() {
  PWSTR local = nullptr;
  if (SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local) != S_OK) return {};
  const std::filesystem::path file = std::filesystem::path(local) / L"spatialhub" / L"anticheat-catalog.ids";
  CoTaskMemFree(local);
  return file;
}

}  // namespace anticheatwin
