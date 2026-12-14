/* common.cpp — the DirectX hook's log, vtable swap and settings (common.h). Windows only. */
#include "common.h"

#include "../../../capa/anticheat.h"
#include "../anticheat_env.h"

#include <shlobj.h>

#include <filesystem>
#include <vector>

namespace dxhook {

std::wstring wide(const std::string &s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

std::string narrow(const std::wstring &w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

std::string envVar(const char *name) {
  wchar_t buf[2048];
  const DWORD n = GetEnvironmentVariableW(wide(name).c_str(), buf, (DWORD)(sizeof buf / sizeof buf[0]));
  return n == 0 || n >= sizeof buf / sizeof buf[0] ? std::string() : narrow(std::wstring(buf, n));
}

namespace {

std::mutex g_logLock;
FILE *g_logFile = nullptr;

FILE *logFile() {
  if (g_logFile) return g_logFile;
  PWSTR local = nullptr;
  if (SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local) != S_OK) return nullptr;
  std::filesystem::path dir = std::filesystem::path(local) / L"spatialhub" / L"logs";
  CoTaskMemFree(local);
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const std::filesystem::path file = dir / (L"dx-hook-" + std::to_wstring(GetCurrentProcessId()) + L".log");
  g_logFile = _wfopen(file.wstring().c_str(), L"w");
  return g_logFile;
}

}  // namespace

void log(const char *fmt, ...) {
  char line[1024];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(line, sizeof line, fmt, ap);
  va_end(ap);
  std::lock_guard<std::mutex> lock(g_logLock);
  OutputDebugStringA("[dx-hook] ");
  OutputDebugStringA(line);
  OutputDebugStringA("\n");
  if (FILE *f = logFile()) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(f, "%02u:%02u:%02u.%03u [dx-hook] %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, line);
    std::fflush(f);
  }
}

void *swapMethod(void *object, int index, void *replacement) {
  if (!object || !replacement) return nullptr;
  void **vtable = *(void ***)object;
  void **slot = vtable + index;
  if (*slot == replacement) return nullptr;   /* already ours: the caller keeps the original it saved */
  DWORD old = 0;
  if (!VirtualProtect(slot, sizeof(void *), PAGE_EXECUTE_READWRITE, &old)) return nullptr;
  void *original = InterlockedExchangePointer(slot, replacement);
  DWORD unused = 0;
  VirtualProtect(slot, sizeof(void *), old, &unused);
  FlushInstructionCache(GetCurrentProcess(), slot, sizeof(void *));
  return original;
}

const Settings &settings() {
  static const Settings s = [] {
    Settings v;
    v.disabled = envVar("SPATIALHUB_DX") == "0";
    v.copies = envVar("SPATIALHUB_DX_COPY") != "0";
    v.effects = envVar("SPATIALHUB_DX_EFFECTS") == "game";
    v.appid = envVar("SPATIALHUB_APPID");
    v.configDir = envVar("SPATIALHUB_CONFIG");
    v.effectsFolder = envVar("SPATIALHUB_EFFECTS_FOLDER");
    /* the anticheat check (capa/anticheat.h: hookAllowed), the launcher's own: the game's folder and the ones above its
       executable (Unreal keeps EasyAntiCheat\ at the root), VAC from Steam's cache and the catalog. The launcher does not
       inject there, and a hook that got in anyway (the proxy dxgi.dll copied by hand) stays inert. SPATIALHUB_DX=0 is
       `disabled` above, not an anticheat */
    wchar_t exe[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(nullptr, exe, (DWORD)(sizeof exe / sizeof exe[0]));
    if (n > 0 && n < sizeof exe / sizeof exe[0]) {
      anticheat::Query q;
      q.exe = std::filesystem::path(std::wstring(exe, n));
      q.appid = !v.appid.empty() ? v.appid : envVar("SteamAppId");
      q.steamRoot = anticheatwin::steamRoot();
      q.catalogFile = anticheatwin::catalogFile();
      v.anticheat = anticheat::hookAllowed(q).anticheat;
    }
    return v;
  }();
  return s;
}

}  // namespace dxhook
