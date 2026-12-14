/* inject.cpp — starting a game with the DirectX hook in it (inject.h). Windows only. */
#include "inject.h"

#include "common.h"

#include "../../../capa/anticheat.h"
#include "../anticheat_env.h"

#include <psapi.h>
#include <shlobj.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace dxinject {
namespace {

using dxhook::log;
using dxhook::narrow;
using dxhook::wide;

std::string roamingConfig() {
  PWSTR roaming = nullptr;
  if (SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming) != S_OK) return {};
  const std::wstring dir = std::wstring(roaming) + L"\\spatialhub";
  CoTaskMemFree(roaming);
  return narrow(dir);
}

/* a module's base address in another process of our own architecture, by its path */
uintptr_t remoteModule(HANDLE process, const std::wstring &path) {
  HMODULE mods[1024];
  DWORD bytes = 0;
  if (!EnumProcessModulesEx(process, mods, sizeof mods, &bytes, sizeof(void *) == 8 ? LIST_MODULES_64BIT : LIST_MODULES_32BIT)) return 0;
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

/* a 32-bit game: spatialhub-dx-inject32.exe does the injection as a 32-bit process (inject.h) */
bool injectThroughHelper(DWORD pid, const std::wstring &helper, const std::wstring &dll, std::string &reason) {
  SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
  HANDLE readEnd = nullptr, writeEnd = nullptr;
  if (!CreatePipe(&readEnd, &writeEnd, &sa, 0)) {
    reason = "could not make a pipe for the 32-bit helper";
    return false;
  }
  SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW si{};
  si.cb = sizeof si;
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = writeEnd, si.hStdError = writeEnd;
  PROCESS_INFORMATION pi{};
  std::wstring line = commandLine({helper, std::to_wstring(pid), dll});
  const BOOL started = CreateProcessW(helper.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  CloseHandle(writeEnd);
  if (!started) {
    CloseHandle(readEnd);
    reason = "could not start spatialhub-dx-inject32.exe (error " + std::to_string(GetLastError()) + ")";
    return false;
  }
  std::string said;
  char buf[512];
  DWORD got = 0;
  while (ReadFile(readEnd, buf, sizeof buf, &got, nullptr) && got) said.append(buf, got);
  CloseHandle(readEnd);
  DWORD code = ~0u;
  if (WaitForSingleObject(pi.hProcess, 30000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
  while (!said.empty() && (said.back() == '\n' || said.back() == '\r')) said.pop_back();
  if (code == 0) return true;
  reason = said.empty() ? "the 32-bit helper failed (exit code " + std::to_string(code) + ")" : said;
  return false;
}

}  // namespace

std::wstring besideSelf(const wchar_t *name) {
  wchar_t path[MAX_PATH * 2];
  const DWORD n = GetModuleFileNameW(nullptr, path, (DWORD)(sizeof path / sizeof path[0]));
  return (std::filesystem::path(std::wstring(path, n)).parent_path() / name).wstring();
}

uint32_t exportRva(const std::wstring &dll, const char *name) {
  std::ifstream f(std::filesystem::path(dll), std::ios::binary);
  const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  auto at = [&](uint64_t off, uint64_t n) -> const uint8_t * { return off + n <= b.size() ? b.data() + off : nullptr; };
  const auto *dos = (const IMAGE_DOS_HEADER *)at(0, sizeof(IMAGE_DOS_HEADER));
  if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
  const uint64_t nt = (uint64_t)(uint32_t)dos->e_lfanew;
  const uint32_t *sig = (const uint32_t *)at(nt, 4);
  const auto *fh = (const IMAGE_FILE_HEADER *)at(nt + 4, sizeof(IMAGE_FILE_HEADER));
  if (!sig || *sig != IMAGE_NT_SIGNATURE || !fh) return 0;
  const uint64_t opt = nt + 4 + sizeof(IMAGE_FILE_HEADER);
  const uint16_t *magic = (const uint16_t *)at(opt, 2);
  IMAGE_DATA_DIRECTORY dir{};
  if (magic && *magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC && at(opt, sizeof(IMAGE_OPTIONAL_HEADER32)))
    dir = ((const IMAGE_OPTIONAL_HEADER32 *)at(opt, sizeof(IMAGE_OPTIONAL_HEADER32)))->DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
  else if (magic && *magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC && at(opt, sizeof(IMAGE_OPTIONAL_HEADER64)))
    dir = ((const IMAGE_OPTIONAL_HEADER64 *)at(opt, sizeof(IMAGE_OPTIONAL_HEADER64)))->DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
  if (!dir.VirtualAddress) return 0;
  const auto *sections = (const IMAGE_SECTION_HEADER *)at(opt + fh->SizeOfOptionalHeader, (uint64_t)fh->NumberOfSections * sizeof(IMAGE_SECTION_HEADER));
  if (!sections) return 0;
  auto fileOf = [&](uint32_t rva) -> uint64_t {
    for (WORD i = 0; i < fh->NumberOfSections; i++) {
      const IMAGE_SECTION_HEADER &sh = sections[i];
      const uint32_t size = std::max<uint32_t>(sh.Misc.VirtualSize, sh.SizeOfRawData);
      if (rva >= sh.VirtualAddress && rva < sh.VirtualAddress + size) return (uint64_t)rva - sh.VirtualAddress + sh.PointerToRawData;
    }
    return ~0ull;
  };
  const auto *ed = (const IMAGE_EXPORT_DIRECTORY *)at(fileOf(dir.VirtualAddress), sizeof(IMAGE_EXPORT_DIRECTORY));
  if (!ed) return 0;
  const auto *names = (const uint32_t *)at(fileOf(ed->AddressOfNames), (uint64_t)ed->NumberOfNames * 4);
  const auto *ordinals = (const uint16_t *)at(fileOf(ed->AddressOfNameOrdinals), (uint64_t)ed->NumberOfNames * 2);
  const auto *functions = (const uint32_t *)at(fileOf(ed->AddressOfFunctions), (uint64_t)ed->NumberOfFunctions * 4);
  if (!names || !ordinals || !functions) return 0;
  const size_t len = std::strlen(name);
  for (DWORD i = 0; i < ed->NumberOfNames; i++) {
    const char *n = (const char *)at(fileOf(names[i]), len + 1);
    if (n && std::memcmp(n, name, len + 1) == 0 && ordinals[i] < ed->NumberOfFunctions) return functions[ordinals[i]];
  }
  return 0;
}

bool injectInto(HANDLE process, const std::wstring &dll, std::string &reason) {
  /* the DLL's path in the game's memory, and LoadLibraryW on it (kernel32 is at the same address in every process of our
     architecture: the game's, mapped when its first thread starts, lands where ours is) */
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
  /* SpatialHubDxInstall: its RVA from the DLL's export table, from the base the DLL got in the game (in a 32-bit game the
     remote LoadLibraryW's exit code is the whole base) */
  const uint32_t rva = exportRva(dll, "SpatialHubDxInstall");
  uintptr_t remoteBase = remoteModule(process, dll);
  if (!remoteBase && sizeof(void *) == 4) remoteBase = (uintptr_t)loaded;
  if (!rva || !remoteBase) {
    reason = "could not find the hook's install function in the game";
    return false;
  }
  const DWORD installed = runRemote(process, remoteBase + rva, nullptr, 15000);
  if (installed != 1) {
    reason = "the hook did not install (see %LOCALAPPDATA%\\spatialhub\\logs\\dx-hook-<pid>.log)";
    return false;
  }
  return true;
}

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
  /* the game's architecture from its executable: a 32-bit one takes spatialhub-dx32.dll, through the 32-bit helper */
  DWORD binary = SCS_64BIT_BINARY;
  const bool game32 = GetBinaryTypeW(exe.wstring().c_str(), &binary) && binary == SCS_32BIT_BINARY;
  const std::wstring dll = game32 ? (o.hookDll32.empty() ? besideSelf(L"spatialhub-dx32.dll") : o.hookDll32)
                                  : (o.hookDll.empty() ? besideSelf(L"spatialhub-dx.dll") : o.hookDll);
  const std::wstring helper = o.helper32.empty() ? besideSelf(L"spatialhub-dx-inject32.exe") : o.helper32;
  std::error_code ec;
  if (skip.empty() && !std::filesystem::is_regular_file(dll, ec)) skip = narrow(std::filesystem::path(dll).filename().wstring()) + " not found at " + narrow(dll);
  if (skip.empty() && game32 && sizeof(void *) == 8 && !std::filesystem::is_regular_file(helper, ec))
    skip = "a 32-bit game, and spatialhub-dx-inject32.exe is not found at " + narrow(helper);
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
    const bool wow64 = IsWow64Process2(pi.hProcess, &machine, &native) && machine != IMAGE_FILE_MACHINE_UNKNOWN;
    if (wow64 != game32) {
      skip = "the game's executable and its process disagree on 32 or 64 bits";
    } else if (wow64 && sizeof(void *) == 8) {
      r.injected = injectThroughHelper(pi.dwProcessId, helper, dll, skip);   /* `skip` says why not */
    } else {
      r.injected = injectInto(pi.hProcess, dll, skip);
    }
    ResumeThread(pi.hThread);
  }
  CloseHandle(pi.hThread);
  r.reason = skip;
  log("game %lu (%s-bit) started%s%s", (unsigned long)pi.dwProcessId, game32 ? "32" : "64", r.injected ? " with the hook" : " without the hook: ",
      r.injected ? "" : skip.c_str());
  return r;
}

}  // namespace dxinject
