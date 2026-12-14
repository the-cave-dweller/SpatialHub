/* posix_compat.cpp — (Windows) the parts of posix_compat.h that need windows.h, kept out of the header that every file of
   the viewer includes */
#include "posix_compat.h"

#include <windows.h>

#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <string>
#include <filesystem>
#include <map>
#include <mutex>
#include <system_error>

int kill(pid_t pid, int signal) {
  if (pid <= 0) return errno = EINVAL, -1;
  const DWORD access = signal == 0 ? (PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE) : PROCESS_TERMINATE;
  HANDLE h = OpenProcess(access, FALSE, (DWORD)pid);
  if (!h) return errno = GetLastError() == ERROR_ACCESS_DENIED ? EPERM : ESRCH, -1;
  int result = 0;
  if (signal == 0) {
    if (WaitForSingleObject(h, 0) != WAIT_TIMEOUT) errno = ESRCH, result = -1;
  } else if (signal == SIGTERM || signal == SIGINT || signal == SIGKILL) {
    if (!TerminateProcess(h, 1)) errno = EPERM, result = -1;
  } else {
    errno = EINVAL, result = -1;
  }
  CloseHandle(h);
  return result;
}

struct DIR {
  std::filesystem::directory_iterator it;
  dirent entry{};
};

DIR *opendir(const char *path) {
  std::error_code ec;
  std::filesystem::directory_iterator it(std::filesystem::u8path(path ? path : ""), ec);
  if (ec) return errno = ENOENT, nullptr;
  DIR *d = new DIR;
  d->it = std::move(it);
  return d;
}

dirent *readdir(DIR *d) {
  if (!d || d->it == std::filesystem::directory_iterator()) return nullptr;
  const std::filesystem::directory_entry &e = *d->it;
  std::error_code ec;
  const std::string name = e.path().filename().u8string();
  std::snprintf(d->entry.d_name, sizeof d->entry.d_name, "%s", name.c_str());
  d->entry.d_type = e.is_symlink(ec) ? DT_LNK : e.is_directory(ec) ? DT_DIR : e.is_regular_file(ec) ? DT_REG : DT_UNKNOWN;
  d->it.increment(ec);
  if (ec) d->it = std::filesystem::directory_iterator();
  return &d->entry;
}

int closedir(DIR *d) {
  delete d;
  return 0;
}

void *spatialhub_lock_folder(const char *folder, bool wait) {
  /* the folder's path, folded to one case and one separator, hashed into the mutex's name (names cannot hold '\\') */
  std::string key = folder ? folder : "";
  while (!key.empty() && (key.back() == '/' || key.back() == '\\')) key.pop_back();
  uint64_t h = 1469598103934665603ull;
  for (char c : key) {
    c = c == '\\' ? '/' : (char)tolower((unsigned char)c);
    h = (h ^ (unsigned char)c) * 1099511628211ull;
  }
  char name[64];
  std::snprintf(name, sizeof name, "Local\\spatialhub-folder-%016llx", (unsigned long long)h);
  HANDLE m = CreateMutexA(nullptr, FALSE, name);
  if (!m) return nullptr;
  const DWORD r = WaitForSingleObject(m, wait ? INFINITE : 0);
  if (r != WAIT_OBJECT_0 && r != WAIT_ABANDONED) {
    CloseHandle(m);
    return nullptr;
  }
  return m;
}

void spatialhub_unlock_folder(void *lock) {
  if (!lock) return;
  ReleaseMutex((HANDLE)lock);
  CloseHandle((HANDLE)lock);
}

/* ---- (M8) posix_spawn, posix_spawnp and waitpid ---- */
namespace {

std::wstring wideOf(const char *s) {
  if (!s || !*s) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
  std::wstring w((size_t)(n > 0 ? n - 1 : 0), L'\0');
  if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), n);
  return w;
}

/* one argument as CommandLineToArgvW and the C runtime read it back */
void appendQuoted(std::wstring &line, const std::wstring &arg) {
  if (!line.empty()) line += L' ';
  if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
    line += arg;
    return;
  }
  line += L'"';
  for (size_t i = 0;; i++) {
    size_t slashes = 0;
    while (i < arg.size() && arg[i] == L'\\') i++, slashes++;
    if (i == arg.size()) {
      line.append(slashes * 2, L'\\');
      break;
    }
    if (arg[i] == L'"') line.append(slashes * 2 + 1, L'\\'), line += L'"';
    else line.append(slashes, L'\\'), line += arg[i];
  }
  line += L'"';
}

std::mutex g_childrenMutex;
std::map<pid_t, HANDLE> g_children;   /* the processes spawned here, kept open so their number is not reused until waited for */

int spawnWith(pid_t *pid, const char *program, bool search, char *const argv[]) {
  std::wstring line;
  std::wstring app = wideOf(program);
  if (search && !app.empty() && app.find_first_of(L"\\/") == std::wstring::npos) {
    wchar_t found[MAX_PATH];
    const std::wstring ext = std::filesystem::path(app).has_extension() ? L"" : L".exe";
    if (SearchPathW(nullptr, app.c_str(), ext.empty() ? nullptr : ext.c_str(), MAX_PATH, found, nullptr) == 0) return ENOENT;
    app = found;
  }
  for (char *const *a = argv; a && *a; a++) appendQuoted(line, wideOf(*a));
  if (line.empty()) appendQuoted(line, app);
  STARTUPINFOW si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(app.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, nullptr,
                      nullptr, &si, &pi))
    return GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND ? ENOENT : EACCES;
  CloseHandle(pi.hThread);
  {
    std::lock_guard<std::mutex> lock(g_childrenMutex);
    g_children[(pid_t)pi.dwProcessId] = pi.hProcess;
  }
  if (pid) *pid = (pid_t)pi.dwProcessId;
  return 0;
}

}  // namespace

int posix_spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const argv[],
                char *const[]) {
  return spawnWith(pid, path, false, argv);
}

int posix_spawnp(pid_t *pid, const char *file, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const argv[],
                 char *const[]) {
  return spawnWith(pid, file, true, argv);
}

pid_t waitpid(pid_t pid, int *status, int options) {
  if (pid <= 0) return errno = ECHILD, -1;
  HANDLE h = nullptr;
  bool mine = false;
  {
    std::lock_guard<std::mutex> lock(g_childrenMutex);
    if (const auto it = g_children.find(pid); it != g_children.end()) h = it->second, mine = true;
  }
  if (!h) h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, (DWORD)pid);
  if (!h) return errno = ECHILD, -1;
  const DWORD w = WaitForSingleObject(h, (options & WNOHANG) ? 0 : INFINITE);
  if (w == WAIT_TIMEOUT) {
    if (!mine) CloseHandle(h);
    return 0;
  }
  DWORD code = 0;
  GetExitCodeProcess(h, &code);
  if (status) *status = (int)code;
  if (mine) {
    std::lock_guard<std::mutex> lock(g_childrenMutex);
    g_children.erase(pid);
  }
  CloseHandle(h);
  return pid;
}

/* ---- (M8) gethostname, uname, pread, pwrite ---- */
int gethostname(char *name, size_t size) {
  if (!name || size == 0) return errno = EINVAL, -1;
  DWORD n = (DWORD)size;
  if (!GetComputerNameExA(ComputerNameDnsHostname, name, &n)) return errno = ENAMETOOLONG, -1;
  return 0;
}

int uname(struct utsname *u) {
  if (!u) return errno = EFAULT, -1;
  *u = utsname{};
  std::snprintf(u->sysname, sizeof u->sysname, "Windows");
  DWORD n = (DWORD)sizeof u->nodename;
  GetComputerNameExA(ComputerNameDnsHostname, u->nodename, &n);
  using RtlGetVersionFn = LONG(WINAPI *)(OSVERSIONINFOW *);
  OSVERSIONINFOW v{};
  v.dwOSVersionInfoSize = sizeof v;
  if (HMODULE nt = GetModuleHandleW(L"ntdll.dll"))
    if (auto get = reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void *>(GetProcAddress(nt, "RtlGetVersion")))) get(&v);
  std::snprintf(u->release, sizeof u->release, "%lu.%lu.%lu", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
  std::snprintf(u->version, sizeof u->version, "build %lu", v.dwBuildNumber);
  SYSTEM_INFO si{};
  GetNativeSystemInfo(&si);
  std::snprintf(u->machine, sizeof u->machine, "%s", si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64 ? "aarch64" : "x86_64");
  return 0;
}

ssize_t pread(int fd, void *buf, size_t n, long long offset) {
  const long long was = _lseeki64(fd, 0, SEEK_CUR);
  if (was < 0 || _lseeki64(fd, offset, SEEK_SET) < 0) return -1;
  const int r = _read(fd, buf, (unsigned)n);
  _lseeki64(fd, was, SEEK_SET);
  return r;
}

ssize_t pwrite(int fd, const void *buf, size_t n, long long offset) {
  const long long was = _lseeki64(fd, 0, SEEK_CUR);
  if (was < 0 || _lseeki64(fd, offset, SEEK_SET) < 0) return -1;
  const int r = _write(fd, buf, (unsigned)n);
  _lseeki64(fd, was, SEEK_SET);
  return r;
}
