/* common.cpp — the DirectX hook's log, vtable swap and settings (common.h). Windows only. */
#include "common.h"

#include "../../../capa/anticheat.h"
#include "../anticheat_env.h"

#include <shlobj.h>

#include <cstring>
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

bool claimProcess() {
  static const bool claimed = [] {
    const Settings &s = settings();
    if (s.disabled) {
      log("SPATIALHUB_DX=0: not installing");
      return false;
    }
    if (!s.anticheat.empty()) {
      log("the game's folder carries %s: the hook stays out of it", s.anticheat.c_str());
      return false;
    }
    const std::wstring marker = L"Local\\spatialhub-dx-hook-" + std::to_wstring(GetCurrentProcessId());
    HANDLE mark = CreateMutexW(nullptr, FALSE, marker.c_str());   /* kept open for the life of the process */
    if (mark && GetLastError() == ERROR_ALREADY_EXISTS) {
      CloseHandle(mark);
      log("another copy of the hook is already in this game: this one stays out");
      return false;
    }
    return true;
  }();
  return claimed;
}

bool imports(HMODULE module, const char *dll) {
  auto *base = (const uint8_t *)(module ? module : GetModuleHandleW(nullptr));
  if (!base) return false;
  const auto *dos = (const IMAGE_DOS_HEADER *)base;
  if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
  const auto *nt = (const IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
  const IMAGE_DATA_DIRECTORY *dirs = nt->OptionalHeader.DataDirectory;
  const IMAGE_DATA_DIRECTORY &imp = dirs[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if (imp.VirtualAddress && imp.Size)
    for (auto *d = (const IMAGE_IMPORT_DESCRIPTOR *)(base + imp.VirtualAddress); d->Name; d++)
      if (_stricmp((const char *)(base + d->Name), dll) == 0) return true;
  const IMAGE_DATA_DIRECTORY &delay = dirs[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT];
  if (delay.VirtualAddress && delay.Size)
    for (auto *d = (const IMAGE_DELAYLOAD_DESCRIPTOR *)(base + delay.VirtualAddress); d->DllNameRVA; d++)
      if (_stricmp((const char *)(base + d->DllNameRVA), dll) == 0) return true;
  return false;
}

void *hookImport(HMODULE module, const char *dll, const char *function, void *replacement) {
  auto *base = (uint8_t *)(module ? module : GetModuleHandleW(nullptr));
  if (!base) return nullptr;
  const auto *dos = (const IMAGE_DOS_HEADER *)base;
  const auto *nt = (const IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE || nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
  const IMAGE_DATA_DIRECTORY &imp = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if (!imp.VirtualAddress || !imp.Size) return nullptr;
  HMODULE target = GetModuleHandleA(dll);
  void *exported = target ? (void *)GetProcAddress(target, function) : nullptr;
  for (auto *d = (const IMAGE_IMPORT_DESCRIPTOR *)(base + imp.VirtualAddress); d->Name; d++) {
    if (_stricmp((const char *)(base + d->Name), dll) != 0) continue;
    auto *iat = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
    const auto *names = d->OriginalFirstThunk ? (const IMAGE_THUNK_DATA *)(base + d->OriginalFirstThunk) : nullptr;
    for (size_t i = 0; iat[i].u1.Function; i++) {
      bool match = false;
      if (names && !IMAGE_SNAP_BY_ORDINAL(names[i].u1.Ordinal))
        match = std::strcmp((const char *)((const IMAGE_IMPORT_BY_NAME *)(base + names[i].u1.AddressOfData))->Name, function) == 0;
      else if (exported)
        match = (void *)iat[i].u1.Function == exported;
      if (!match) continue;
      void **slot = (void **)&iat[i].u1.Function;
      DWORD old = 0;
      if (!VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old)) return nullptr;
      void *original = InterlockedExchangePointer(slot, replacement);
      VirtualProtect(slot, sizeof(void *), old, &old);
      return original == replacement ? nullptr : original;
    }
  }
  return nullptr;
}

std::string moduleOf(const void *address) {
  HMODULE m = nullptr;
  wchar_t path[MAX_PATH];
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)address, &m) ||
      !GetModuleFileNameW(m, path, MAX_PATH))
    return "?";
  return narrow(std::filesystem::path(path).filename().wstring());
}

}  // namespace dxhook
