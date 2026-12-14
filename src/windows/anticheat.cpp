/* anticheat.cpp — the Windows side of src/anticheat.h: the viewer's questions about a Steam game's anticheat. The deciding is
   the core's (capa/anticheat.h), the same one the launcher and the hook ask; this file gives it Steam's folder from the registry
   (anticheat_env.h) and the catalog's file, and keeps what the viewer asks for often. Windows only. */
#include "../anticheat.h"

#include "../anticheat_catalog.h"
#include "anticheat_env.h"

#include <fstream>
#include <map>
#include <mutex>

namespace anticheat {
namespace {

std::string narrow(const std::wstring &w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

/* a file's date and size, to see whether it changed ("-" if it is not there) */
std::string stamp(const std::filesystem::path &file) {
  std::error_code ec;
  const auto when = std::filesystem::last_write_time(file, ec);
  if (ec) return "-";
  const auto size = std::filesystem::file_size(file, ec);
  return std::to_string((long long)when.time_since_epoch().count()) + ":" + std::to_string(ec ? 0ull : (unsigned long long)size);
}

std::mutex g_lock;
struct Seen {
  std::string stamp, which;
};
std::map<std::string, Seen> g_seen;   /* appid -> what deJuego said, until its manifest or Steam's cache changes */

}  // namespace

std::string carpetaDeJuego(const std::string &appid) { return narrow(steamGameFolder(anticheatwin::steamRoot(), appid).wstring()); }

std::string deJuego(const std::string &appid) {
  if (!isAppid(appid)) return {};
  /* to test the panel without setting up a fake Steam, as on Linux: «730=VAC,1234=EasyAntiCheat» */
  wchar_t test[512];
  const DWORD n = GetEnvironmentVariableW(L"ODYSSEYVK_ANTICHEAT_PRUEBA", test, (DWORD)(sizeof test / sizeof test[0]));
  if (n > 0 && n < sizeof test / sizeof test[0]) {
    const std::string t = "," + narrow(std::wstring(test, n)) + ",";
    const size_t a = t.find("," + appid + "=");
    if (a == std::string::npos) return {};
    const size_t b = a + appid.size() + 2;
    return t.substr(b, t.find(',', b) - b);
  }
  const std::filesystem::path steam = anticheatwin::steamRoot();
  std::filesystem::path manifest, steamapps;
  if (!steamManifest(steam, appid, manifest, steamapps)) return {};
  const std::string s = stamp(manifest) + "|" + stamp(steam / "appcache" / "appinfo.vdf");
  std::lock_guard<std::mutex> g(g_lock);
  if (const auto it = g_seen.find(appid); it != g_seen.end() && it->second.stamp == s) return it->second.which;
  Query q;
  q.appid = appid, q.steamRoot = steam;   /* no catalog: that is listedByCatalog's, as on Linux */
  const Verdict v = anticheat::hookAllowed(q);
  const std::string which = v.source == "files" || v.source == "vac" ? v.anticheat : std::string();
  g_seen[appid] = {s, which};
  return which;
}

Verdict hookAllowed(const std::string &appid, const std::string &exe) {
  Query q;
  if (!exe.empty()) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, exe.data(), (int)exe.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, exe.data(), (int)exe.size(), w.data(), n);
    q.exe = std::filesystem::path(w);
  }
  q.appid = appid, q.steamRoot = anticheatwin::steamRoot(), q.catalogFile = anticheatwin::catalogFile();
  wchar_t force[8];
  const DWORD n = GetEnvironmentVariableW(L"SPATIALHUB_DX", force, (DWORD)(sizeof force / sizeof force[0]));
  q.forceCapture = n == 1 && force[0] == L'0';
  return anticheat::hookAllowed(q);
}

bool listedByCatalog(const std::string &appid) { return catalogListed(anticheatwin::catalogFile(), appid); }

namespace {

/* what curl.exe (in System32 since Windows 10 1803) writes to its standard output */
bool fetch(const std::wstring &args, std::string &out) {
  wchar_t system[MAX_PATH];
  const UINT len = GetSystemDirectoryW(system, MAX_PATH);
  if (len == 0 || len >= MAX_PATH) return false;
  const std::wstring curl = std::wstring(system, len) + L"\\curl.exe";
  SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
  HANDLE readEnd = nullptr, writeEnd = nullptr;
  if (!CreatePipe(&readEnd, &writeEnd, &sa, 0)) return false;
  SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW si{};
  si.cb = sizeof si;
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = writeEnd;
  si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
  si.hStdInput = nullptr;
  PROCESS_INFORMATION pi{};
  std::wstring line = L"\"" + curl + L"\" " + args;
  const BOOL ok = CreateProcessW(curl.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  CloseHandle(writeEnd);
  if (!ok) {
    CloseHandle(readEnd);
    return false;
  }
  char buf[8192];
  DWORD got = 0;
  while (ReadFile(readEnd, buf, sizeof buf, &got, nullptr) && got > 0) {
    out.append(buf, got);
    if (out.size() > (size_t)4 << 20) break;   /* the catalog is ~200 KB; this is not it */
  }
  CloseHandle(readEnd);
  DWORD code = 1;
  if (WaitForSingleObject(pi.hProcess, 30000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
  else TerminateProcess(pi.hProcess, 1);
  CloseHandle(pi.hProcess);
  CloseHandle(pi.hThread);
  return code == 0;
}

}  // namespace

bool refreshCatalog(std::string *err) {
  std::string response;
  std::set<std::string> ids;
  if (!fetch(L"-q -fsSL --proto =https --proto-redir =https --max-time 20 --max-filesize 2097152 "
             L"https://raw.githubusercontent.com/AreWeAntiCheatYet/AreWeAntiCheatYet/master/games.json",
             response) ||
      !catalogIds(response, ids)) {
    if (err) *err = "Could not read the Are We Anti-Cheat Yet catalog.";
    return false;
  }
  if (ids.empty()) {
    if (err) *err = "The anticheat catalog contained no Steam games.";
    return false;
  }
  const std::filesystem::path file = anticheatwin::catalogFile();
  std::error_code ec;
  if (file.empty()) {
    if (err) *err = "Could not find the folder for the anticheat catalog.";
    return false;
  }
  std::filesystem::create_directories(file.parent_path(), ec);
  const std::filesystem::path temporary = file.wstring() + L".tmp";
  bool saved = false;
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    for (const std::string &id : ids) out << id << '\n';
    saved = out.good();
  }
  if (saved) std::filesystem::rename(temporary, file, ec);   /* replaces the old one */
  if (saved && !ec) return true;
  std::filesystem::remove(temporary, ec);
  if (err) *err = "Could not save the anticheat catalog.";
  return false;
}

}  // namespace anticheat
