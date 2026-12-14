/* plataforma.cpp (Windows) — see plataforma.h. Brought from the out-of-tree windows-port/src (v1.63, MSVC 14.44) for M0 of
   docs/PORT-WINDOWS.md. Its contract is tools/prueba_plataforma.cpp; tools/windows/core_check.cpp runs the same checks on
   Windows in CI. */
#include "plataforma.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <cstdlib>
#include <cstring>

namespace plat {

static std::wstring widen(const std::string &s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

static std::string utf8(const std::wstring &w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

static std::wstring imagePath(HANDLE process) {
  std::wstring b(32768, L'\0');
  DWORD n = (DWORD)b.size();
  if (!QueryFullProcessImageNameW(process, 0, b.data(), &n)) return {};
  b.resize(n);
  return b;
}

std::string rutaEjecutable() { return utf8(imagePath(GetCurrentProcess())); }

/* One argument quoted the way CommandLineToArgvW undoes it: backslashes only count in front of a quote */
static std::wstring quoteArg(const std::wstring &a) {
  if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos) return a;
  std::wstring r = L"\"";
  size_t slashes = 0;
  for (wchar_t c : a) {
    if (c == L'\\') {
      slashes++;
      continue;
    }
    r.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
    slashes = 0;
    r.push_back(c);
  }
  r.append(slashes * 2, L'\\');
  r.push_back(L'"');
  return r;
}

/* No fork or setsid needed: a process started with CreateProcess outlives its parent. bInheritHandles = FALSE is what
   keeps it from inheriting input and output. Breaking away from the job matters if the caller is in one that kills its
   children on closing; a job that does not allow it refuses, and then it is started without that. */
bool lanzarSuelto(const std::vector<std::string> &argv) {
  if (argv.empty()) return false;
  std::wstring line;
  for (const std::string &a : argv) {
    if (!line.empty()) line.push_back(L' ');
    line += quoteArg(widen(a));
  }
  STARTUPINFOW si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  const DWORD base = DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP;
  for (DWORD extra : {(DWORD)CREATE_BREAKAWAY_FROM_JOB, (DWORD)0}) {
    std::wstring copy = line;   /* CreateProcessW writes on it */
    if (CreateProcessW(nullptr, copy.data(), nullptr, nullptr, FALSE, base | extra, nullptr, nullptr, &si, &pi)) {
      CloseHandle(pi.hThread);
      CloseHandle(pi.hProcess);
      return true;
    }
    if (GetLastError() != ERROR_ACCESS_DENIED) break;
  }
  /* the POSIX one says true when the intermediary started, whether or not the program exists; here there is no
     intermediary: a program that does not exist is a failure */
  return false;
}

bool abrirDireccion(const std::string &url) {
  return (INT_PTR)ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
}

bool procesoVivo(long pid, const std::string &prefijo) {
  if (pid <= 4) return false;   /* 0 idle, 4 System */
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, (DWORD)pid);
  if (!h) return false;
  bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
  if (alive && !prefijo.empty()) {
    const std::string path = utf8(imagePath(h));
    const size_t b = path.find_last_of("\\/");
    const std::string name = b == std::string::npos ? path : path.substr(b + 1);
    alive = name.size() >= prefijo.size() && _strnicmp(name.c_str(), prefijo.c_str(), prefijo.size()) == 0;
  }
  CloseHandle(h);
  return alive;
}

void *loadModule(const std::string &file) {
  const std::wstring w = widen(file);
  const bool path = file.find_first_of("\\/") != std::string::npos;
  HMODULE m = LoadLibraryExW(w.c_str(), nullptr, path ? LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS
                                                     : LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
  return (void *)m;
}

void *moduleSymbol(void *module, const char *name) {
  return module ? (void *)GetProcAddress((HMODULE)module, name) : nullptr;
}

bool freeModule(void *module) { return module && FreeLibrary((HMODULE)module); }

void *holdFlag(const std::string &name) {
  const std::wstring w = L"Local\\" + widen(name);
  return (void *)CreateEventW(nullptr, TRUE, TRUE, w.c_str());
}

void releaseFlag(void *flag) {
  if (flag) CloseHandle((HANDLE)flag);
}

bool flagHeld(const std::string &name) {
  const std::wstring w = L"Local\\" + widen(name);
  HANDLE h = OpenEventW(SYNCHRONIZE, FALSE, w.c_str());
  if (!h) return false;
  CloseHandle(h);
  return true;
}

void *listenSignal(const std::string &name) {
  const std::wstring w = L"Local\\" + widen(name);
  return (void *)CreateEventW(nullptr, FALSE, FALSE, w.c_str());
}

bool sendSignal(const std::string &name) {
  const std::wstring w = L"Local\\" + widen(name);
  HANDLE h = OpenEventW(EVENT_MODIFY_STATE, FALSE, w.c_str());
  if (!h) return false;
  const bool ok = SetEvent(h) != 0;
  CloseHandle(h);
  return ok;
}

int waitSignal(void *const *events, int count, int ms) {
  if (count <= 0 || count > MAXIMUM_WAIT_OBJECTS) return -1;
  const DWORD r = WaitForMultipleObjects((DWORD)count, (const HANDLE *)events, FALSE, ms < 0 ? INFINITE : (DWORD)ms);
  return r >= WAIT_OBJECT_0 && r < WAIT_OBJECT_0 + (DWORD)count ? (int)(r - WAIT_OBJECT_0) : -1;
}

void logWhenDetached(const std::string &file) {
  const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (out && out != INVALID_HANDLE_VALUE && GetFileType(out) != FILE_TYPE_UNKNOWN) return;
  const std::wstring w = widen(file);
  FILE *f = nullptr;
  if (_wfreopen_s(&f, w.c_str(), L"a", stdout) == 0 && f) setvbuf(stdout, nullptr, _IOLBF, 4096);
  FILE *g = nullptr;
  _wfreopen_s(&g, w.c_str(), L"a", stderr);
}

bool copyToClipboard(const std::string &text) {
  const std::wstring w = widen(text);
  if (!OpenClipboard(nullptr)) return false;
  bool ok = false;
  EmptyClipboard();
  if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t))) {
    if (void *p = GlobalLock(mem)) {
      std::memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
      GlobalUnlock(mem);
      ok = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
    }
    if (!ok) GlobalFree(mem);   /* the clipboard owns it once set */
  }
  CloseClipboard();
  return ok;
}

long findProcess(const std::string &exeName) {
  const std::wstring want = widen(exeName);
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return 0;
  DWORD session = 0;
  ProcessIdToSessionId(GetCurrentProcessId(), &session);
  PROCESSENTRY32W e{};
  e.dwSize = sizeof e;
  long found = 0;
  for (BOOL ok = Process32FirstW(snap, &e); ok && !found; ok = Process32NextW(snap, &e)) {
    DWORD theirs = 0;
    if (_wcsicmp(e.szExeFile, want.c_str()) == 0 && ProcessIdToSessionId(e.th32ProcessID, &theirs) && theirs == session)
      found = (long)e.th32ProcessID;
  }
  CloseHandle(snap);
  return found;
}

void prepareEnvironment() {
  const auto folder = [](const wchar_t *variable) {
    wchar_t w[32768];
    const DWORD n = GetEnvironmentVariableW(variable, w, 32768);
    return n > 0 && n < 32768 ? std::wstring(w, n) : std::wstring();
  };
  const auto setIfMissing = [&](const wchar_t *variable, const std::wstring &value) {
    if (!value.empty() && folder(variable).empty()) SetEnvironmentVariableW(variable, value.c_str());
  };
  const std::wstring roaming = folder(L"APPDATA"), local = folder(L"LOCALAPPDATA");
  setIfMissing(L"XDG_CONFIG_HOME", roaming);
  if (!local.empty()) {
    setIfMissing(L"XDG_STATE_HOME", local + L"\\spatialhub");
    setIfMissing(L"XDG_DATA_HOME", local + L"\\spatialhub");
  }
  setIfMissing(L"HOME", folder(L"USERPROFILE"));
  /* the C runtime keeps its own copy of the environment, which getenv reads: it is told too */
  for (const wchar_t *v : {L"XDG_CONFIG_HOME", L"XDG_STATE_HOME", L"XDG_DATA_HOME", L"HOME"}) {
    const std::wstring value = folder(v);
    if (!value.empty() && !_wgetenv(v)) _wputenv_s(v, value.c_str());
  }
}

}  // namespace plat
