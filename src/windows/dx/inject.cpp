/* inject.cpp — starting a game with the DirectX hook in it (inject.h). Windows only. */
#include "inject.h"

#include "common.h"

#include "../../../capa/anticheat.h"
#include "../anticheat_env.h"

#include <psapi.h>
#include <shlobj.h>

#include <filesystem>

namespace dxinject {
namespace {

using dxhook::log;
using dxhook::narrow;
using dxhook::wide;

std::wstring ownFolder() {
  wchar_t path[MAX_PATH * 2];
  const DWORD n = GetModuleFileNameW(nullptr, path, (DWORD)(sizeof path / sizeof path[0]));
  return std::filesystem::path(std::wstring(path, n)).parent_path().wstring();
}

std::string roamingConfig() {
  PWSTR roaming = nullptr;
  if (SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming) != S_OK) return {};
  const std::wstring dir = std::wstring(roaming) + L"\\spatialhub";
  CoTaskMemFree(roaming);
  return narrow(dir);
}

/* a module's base address in another process, by its path */
uintptr_t remoteModule(HANDLE process, const std::wstring &path) {
  HMODULE mods[1024];
  DWORD bytes = 0;
  if (!EnumProcessModulesEx(process, mods, sizeof mods, &bytes, LIST_MODULES_64BIT)) return 0;
  const std::filesystem::path want = std::filesystem::path(path);
  for (DWORD i = 0; i < bytes / sizeof(HMODULE); i++) {
    wchar_t name[MAX_PATH * 2];
    if (!GetModuleFileNameExW(process, mods[i], name, (DWORD)(sizeof name / sizeof name[0]))) continue;
    std::error_code ec;
    if (std::filesystem::equivalent(want, std::filesystem::path(name), ec)) return (uintptr_t)mods[i];
  }
  return 0;
}

/* a function at `address` in the other process, run in a thread there with `arg`; its exit code, or ~0 */
DWORD runRemote(HANDLE process, uintptr_t address, void *arg, DWORD timeoutMs) {
  HANDLE t = CreateRemoteThread(process, nullptr, 0, (LPTHREAD_START_ROUTINE)address, arg, 0, nullptr);
  if (!t) return ~0u;
  DWORD code = ~0u;
  if (WaitForSingleObject(t, timeoutMs) == WAIT_OBJECT_0) GetExitCodeThread(t, &code);
  CloseHandle(t);
  return code;
}

bool inject(HANDLE process, const std::wstring &dll, std::string &reason) {
  /* the DLL's path in the game's memory, and LoadLibraryW on it (kernel32 is at the same address in every process) */
  const size_t bytes = (dll.size() + 1) * sizeof(wchar_t);
  void *remotePath = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  if (!remotePath || !WriteProcessMemory(process, remotePath, dll.c_str(), bytes, nullptr)) {
    reason = "could not write into the game's memory";
    return false;
  }
  const uintptr_t loadLibrary = (uintptr_t)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
  const DWORD loaded = runRemote(process, loadLibrary, remotePath, 15000);
  VirtualFreeEx(process, remotePath, 0, MEM_RELEASE);
  if (loaded == 0 || loaded == ~0u) {
    reason = "LoadLibraryW of the hook failed in the game";
    return false;
  }
  /* SpatialHubDxInstall: the same offset from the DLL's base as in a copy mapped here without running it */
  HMODULE local = LoadLibraryExW(dll.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
  const uintptr_t localInstall = local ? (uintptr_t)(void *)GetProcAddress(local, "SpatialHubDxInstall") : 0;
  const uintptr_t remoteBase = remoteModule(process, dll);
  if (!localInstall || !remoteBase) {
    if (local) FreeLibrary(local);
    reason = "could not find the hook's install function in the game";
    return false;
  }
  const uintptr_t remoteInstall = remoteBase + (localInstall - (uintptr_t)local);
  FreeLibrary(local);
  const DWORD installed = runRemote(process, remoteInstall, nullptr, 15000);
  if (installed != 1) {
    reason = "the hook did not install (see %LOCALAPPDATA%\\spatialhub\\logs\\dx-hook-<pid>.log)";
    return false;
  }
  return true;
}

}  // namespace

std::wstring commandLine(const std::vector<std::wstring> &args) {
  std::wstring line;
  for (const std::wstring &a : args) {
    if (!line.empty()) line += L' ';
    if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
      line += a;
      continue;
    }
    line += L'"';
    for (size_t i = 0;; i++) {
      size_t slashes = 0;
      while (i < a.size() && a[i] == L'\\') i++, slashes++;
      if (i == a.size()) {
        line.append(slashes * 2, L'\\');
        break;
      }
      if (a[i] == L'"') line.append(slashes * 2 + 1, L'\\'), line += L'"';
      else line.append(slashes, L'\\'), line += a[i];
    }
    line += L'"';
  }
  return line;
}

Result launch(const std::vector<std::wstring> &command, const Options &o) {
  Result r;
  if (command.empty()) {
    r.reason = "no command";
    return r;
  }
  const std::filesystem::path exe(command[0]);
  /* the anticheat check (capa/anticheat.h: hookAllowed), the same one the hook and the viewer ask. SPATIALHUB_DX=0 is its
     force-capture lever: nothing is injected whatever the game */
  std::string skip;
  {
    std::error_code abs;
    anticheat::Query q;
    q.exe = std::filesystem::absolute(exe, abs);
    q.appid = !o.appid.empty() ? o.appid : dxhook::envVar("SteamAppId");
    q.steamRoot = anticheatwin::steamRoot();
    q.catalogFile = anticheatwin::catalogFile();
    q.forceCapture = dxhook::envVar("SPATIALHUB_DX") == "0";
    const anticheat::Verdict v = anticheat::hookAllowed(q);
    if (!v.allowed) skip = v.source == "forced" ? "SPATIALHUB_DX=0" : v.reason + ": nothing is injected (the viewer uses Windows Graphics Capture)";
  }
  std::wstring dll = o.hookDll.empty() ? ownFolder() + L"\\spatialhub-dx.dll" : o.hookDll;
  std::error_code ec;
  if (skip.empty() && !std::filesystem::is_regular_file(dll, ec)) skip = "spatialhub-dx.dll not found at " + narrow(dll);
  /* the hook's settings, inherited by the game */
  const std::string appid = !o.appid.empty() ? o.appid : dxhook::envVar("SteamAppId");
  const std::string config = !o.configDir.empty() ? o.configDir : roamingConfig();
  const std::string effects = !o.effectsFolder.empty() ? o.effectsFolder : config + "\\reshade";
  SetEnvironmentVariableW(L"SPATIALHUB_APPID", wide(appid).c_str());
  SetEnvironmentVariableW(L"SPATIALHUB_CONFIG", wide(config).c_str());
  SetEnvironmentVariableW(L"SPATIALHUB_EFFECTS_FOLDER", wide(effects).c_str());
  SetEnvironmentVariableW(L"SPATIALHUB_DX_EFFECTS", o.effectsInGame ? L"game" : L"viewer");
  SetEnvironmentVariableW(L"SPATIALHUB_DX_COPY", o.copies ? L"1" : L"0");

  std::wstring line = commandLine(command);
  STARTUPINFOW si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  const DWORD flags = skip.empty() ? CREATE_SUSPENDED : 0;
  if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, flags, nullptr, nullptr, &si, &pi)) {
    r.reason = "could not start the game (error " + std::to_string(GetLastError()) + ")";
    return r;
  }
  r.started = true, r.pid = pi.dwProcessId, r.process = pi.hProcess;
  if (skip.empty()) {
    USHORT machine = 0, native = 0;
    if (IsWow64Process2(pi.hProcess, &machine, &native) && machine != IMAGE_FILE_MACHINE_UNKNOWN) {
      skip = "a 32-bit game: the hook is 64-bit only for now";
    } else if (!inject(pi.hProcess, dll, skip)) {
      /* `skip` says why */
    } else {
      r.injected = true;
    }
    ResumeThread(pi.hThread);
  }
  CloseHandle(pi.hThread);
  r.reason = skip;
  log("game %lu started%s%s", (unsigned long)pi.dwProcessId, r.injected ? " with the hook" : " without the hook: ", r.injected ? "" : skip.c_str());
  return r;
}

}  // namespace dxinject
