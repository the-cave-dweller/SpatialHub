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
