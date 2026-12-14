/* posix_compat.h — (Windows, M1 of docs/PORT-WINDOWS.md) the POSIX names the common code uses that have a plain Windows
   equivalent, for the viewer's files. cmake/platform-windows.cmake force-includes it (/FI) in every file of the viewer and
   of the core, so the common files keep their calls and only put `#ifndef _WIN32` around the POSIX headers they include.

   What is here does the same thing on both systems, or the nearest that is harmless: names (ssize_t, pid_t, strcasecmp,
   localtime_r, O_CLOEXEC, getuid, fsync, timegm, popen), the access() modes, mkstemp, mkdir with a mode, readdir, kill, stat
   with st_mtim, a monotonic clock_gettime on QueryPerformanceCounter, setenv and unsetenv, usleep.
   One thing is a fix and not a name: glibc's "e" in an fopen mode (close-on-exec, "we", "re") is not a mode the Microsoft C
   runtime knows, and an unknown mode stops the process (its invalid-parameter handler); fopen here drops the "e" (Windows
   handles are not inherited unless asked for), and opens in binary as POSIX does (no "\r\n" for "\n"). And rename():
   POSIX's replaces the file it renames onto, the Microsoft C runtime's fails when that file is there, and the common code
   writes its settings aside and renames them over the old ones; rename here replaces, for rename() and std::rename
   (std::filesystem::rename already does). What has no equivalent (fork and exec, signals, shared memory, sockets, flock,
   /proc) is not here: each caller has its own `_WIN32` branch. Nothing of this file is read on Linux. This is the
   temporary POSIX shim docs/PORT-WINDOWS.md plans for the common files that cannot go behind an interface yet: it shrinks
   as they do. */
#pragma once
#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <direct.h>
#include <io.h>
#include <process.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "../../capa/msvc_atomics.h"   /* the GCC atomic builtins the shared protocols use, for MSVC (clang-cl has them) */

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <system_error>
#include <thread>

#ifndef _SSIZE_T_DEFINED
#define _SSIZE_T_DEFINED
#ifdef _WIN64
typedef __int64 ssize_t;
#else
typedef int ssize_t;
#endif
#endif
typedef int pid_t;
typedef unsigned uid_t;
typedef int mode_t;

/* access(): existence, reading and writing. Windows has no execute bit: X_OK asks only for the file (the Microsoft C
   runtime stops the process on mode 1) */
#ifndef F_OK
#define F_OK 0
#define X_OK 0
#define W_OK 2
#define R_OK 4
#endif

#ifndef S_ISREG
#define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#endif

/* Windows has no user number: the shared names are per session already ("Local\\", capa/shared_region.h) and the files
   per user (%APPDATA%), so names written with getuid() get 0, and a file's st_uid (0 on Windows) is always the user's */
inline uid_t getuid() { return 0; }
inline uid_t geteuid() { return 0; }
inline int mkdir(const char *path, int /*mode*/) { return _mkdir(path); }

/* kill(): 0 asks whether the process lives (ESRCH when not); SIGTERM, SIGINT and SIGKILL end it (TerminateProcess: a
   Windows process has no signal to answer). posix_compat.cpp */
#include <csignal>
#ifndef SIGKILL
#define SIGKILL 9
#endif
/* SIGHUP, SIGUSR1, SIGPIPE and SIGCHLD are left undefined on purpose: signal() with one of them stops the process under the
   Microsoft C runtime (an invalid parameter), so code that asks for them does not compile until it has its _WIN32 branch */
int kill(pid_t pid, int signal);

/* a folder's names, as readdir gives them (without "." and ".."); d_type DT_DIR, DT_REG or DT_UNKNOWN. posix_compat.cpp */
#ifndef DT_UNKNOWN
#define DT_UNKNOWN 0
#define DT_DIR 4
#define DT_REG 8
#define DT_LNK 10
#endif
struct dirent {
  unsigned char d_type;
  char d_name[1024];
};
struct DIR;
DIR *opendir(const char *path);
dirent *readdir(DIR *dir);
int closedir(DIR *dir);

/* fsync is _commit; timegm is _mkgmtime; fchmod does nothing (a Windows file's access is its folder's ACL, and the user's
   own folders are private already) */
inline int fsync(int fd) { return _commit(fd); }
inline time_t timegm(struct tm *t) { return _mkgmtime(t); }
inline int fchmod(int, mode_t) { return 0; }

/* what flock() on a folder does for the common code (one writer of the files inside at a time): a named mutex of the
   session for that folder. Null if it could not be taken (`wait` false: someone holds it). posix_compat.cpp */
void *spatialhub_lock_folder(const char *folder, bool wait);
void spatialhub_unlock_folder(void *lock);

/* (M8) posix_spawn and posix_spawnp for the helper programs the common code starts and waits for (curl, its own tools):
   CreateProcessW with the arguments quoted as the C runtime splits them, no console window and no inherited handles; the
   program is looked up in PATH with .exe added (posix_spawn takes it as given). File actions and attributes are not supported:
   the callers pass none. waitpid() waits for, or with WNOHANG looks at, a child started that way (or any process of the session
   by its number) and reports its exit code; a Windows process always ends with one, so WIFEXITED is true. posix_compat.cpp */
typedef struct { int unused; } posix_spawn_file_actions_t;
typedef struct { int unused; } posix_spawnattr_t;
int posix_spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *actions, const posix_spawnattr_t *attr,
                char *const argv[], char *const envp[]);
int posix_spawnp(pid_t *pid, const char *file, const posix_spawn_file_actions_t *actions, const posix_spawnattr_t *attr,
                 char *const argv[], char *const envp[]);
#ifndef WNOHANG
#define WNOHANG 1
#endif
pid_t waitpid(pid_t pid, int *status, int options);
#define WIFEXITED(s) ((void)(s), 1)
#define WEXITSTATUS(s) ((int)(s))
#define WIFSIGNALED(s) ((void)(s), 0)
#define WTERMSIG(s) ((void)(s), 0)

/* (M8) the C runtime's narrow environment under its POSIX name, as a variable: <stdlib.h> makes `environ` a macro, which also
   took the common code's own variables and parameters called so */
#ifdef environ
#undef environ
#endif
inline char **&environ = *__p__environ();

/* (M8) what the bug report and the crash monitor ask for: the computer's name (GetComputerNameExA), the system's version as
   uname() gives it (RtlGetVersion), the clock tick and the processors (sysconf), pread and pwrite at an offset. readlink has
   nothing to read on Windows (it is asked for /proc's links): it answers EINVAL, as for a file that is not a link.
   posix_compat.cpp */
int gethostname(char *name, size_t size);
struct utsname {
  char sysname[65], nodename[65], release[65], version[65], machine[65];
};
int uname(struct utsname *u);
inline ssize_t readlink(const char *, char *, size_t) { return errno = EINVAL, -1; }
#ifndef _SC_CLK_TCK
#define _SC_CLK_TCK 2
#define _SC_PAGESIZE 30
#define _SC_NPROCESSORS_ONLN 84
#endif
inline long sysconf(int name) {
  if (name == _SC_CLK_TCK) return 100;
  if (name == _SC_PAGESIZE) return 4096;
  if (name == _SC_NPROCESSORS_ONLN) return (long)std::thread::hardware_concurrency();
  return errno = EINVAL, -1;
}
ssize_t pread(int fd, void *buf, size_t n, long long offset);
ssize_t pwrite(int fd, const void *buf, size_t n, long long offset);

/* popen and pclose through cmd.exe; the exit status comes back as the program's code (Wine's headers, which
   tools/windows/syntax_check.sh parses with, have them already) */
#ifndef __WINE_STDIO_H
inline FILE *popen(const char *command, const char *mode) { return _popen(command, mode); }
inline int pclose(FILE *f) { return _pclose(f); }
#endif

inline int strcasecmp(const char *a, const char *b) { return _stricmp(a, b); }
inline int strncasecmp(const char *a, const char *b, size_t n) { return _strnicmp(a, b, n); }
inline struct tm *localtime_r(const time_t *t, struct tm *out) { return localtime_s(out, t) == 0 ? out : nullptr; }
inline struct tm *gmtime_r(const time_t *t, struct tm *out) { return gmtime_s(out, t) == 0 ? out : nullptr; }

inline int setenv(const char *name, const char *value, int overwrite) {
  if (!overwrite && std::getenv(name)) return 0;
  return _putenv_s(name, value) == 0 ? 0 : -1;
}
inline int unsetenv(const char *name) { return _putenv_s(name, "") == 0 ? 0 : -1; }
inline int usleep(unsigned long us) {
  std::this_thread::sleep_for(std::chrono::microseconds(us));
  return 0;
}

/* struct stat with POSIX's nanosecond times (st_mtim, st_ctim, st_atim: whole seconds on Windows), for stat, fstat and
   lstat: the common code compares them to see a file changed. Declared before the names are taken, like the rest */
typedef struct _stat64 spatialhub_stat_base;   /* the struct: the name alone is its function, which hides it */
struct spatialhub_stat : public spatialhub_stat_base {
  struct timespec st_atim, st_mtim, st_ctim;
};
inline int spatialhub_fill_stat(int result, spatialhub_stat *st) {
  if (result == 0) {
    st->st_atim = {(time_t)st->st_atime, 0};
    st->st_mtim = {(time_t)st->st_mtime, 0};
    st->st_ctim = {(time_t)st->st_ctime, 0};
  }
  return result;
}
inline int spatialhub_stat_path(const char *path, spatialhub_stat *st) { return spatialhub_fill_stat(::_stat64(path, st), st); }
inline int spatialhub_fstat(int fd, spatialhub_stat *st) { return spatialhub_fill_stat(::_fstat64(fd, st), st); }
#define stat spatialhub_stat
#define fstat spatialhub_fstat
#define lstat spatialhub_stat
/* `stat(path, &st)` names the function: spatialhub_stat(...) of a path is that one */
inline int spatialhub_stat(const char *path, spatialhub_stat *st) { return spatialhub_stat_path(path, st); }

/* close-on-exec is "not inherited" on Windows; mkstemp and mkostemp make the file exclusively, in binary */
#include <fcntl.h>
#ifndef O_CLOEXEC
#define O_CLOEXEC _O_NOINHERIT
#endif
inline int mkostemp(char *pattern, int flags) {
  if (_mktemp_s(pattern, std::strlen(pattern) + 1) != 0) return -1;
  int fd = -1;
  return _sopen_s(&fd, pattern, _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY | (flags & _O_NOINHERIT), _SH_DENYNO,
                  _S_IREAD | _S_IWRITE) == 0 ? fd : -1;
}
inline int mkstemp(char *pattern) { return mkostemp(pattern, 0); }

/* CLOCK_MONOTONIC: QueryPerformanceCounter, which steady_clock reads with MSVC and capa/shared_region.h's monotonicNs too;
   CLOCK_REALTIME: the wall clock */
#ifndef CLOCK_MONOTONIC
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
typedef int clockid_t;
inline int clock_gettime(clockid_t which, struct timespec *t) {
  const auto since = which == CLOCK_REALTIME ? std::chrono::system_clock::now().time_since_epoch()
                                              : std::chrono::steady_clock::now().time_since_epoch();
  const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(since).count();
  t->tv_sec = (time_t)(ns / 1000000000);
  t->tv_nsec = (long)(ns % 1000000000);
  return 0;
}
#endif

/* fopen without glibc's "e" (see above), and in binary unless the caller says text: POSIX has no text mode, and the common
   code compares what it reads back with what it wrote ("si\n", not "si\r\n") */
inline FILE *spatialhub_fopen(const char *path, const char *mode) {
  char m[16];
  size_t k = 0;
  bool kind = false;
  for (const char *c = mode; c && *c && k + 2 < sizeof m; c++) {
    if (*c == 'e') continue;
    kind = kind || *c == 'b' || *c == 't';
    m[k++] = *c;
  }
  if (!kind) m[k++] = 'b';
  m[k] = '\0';
  return ::fopen(path, m);
}
namespace std {
using ::spatialhub_fopen;
}
#define fopen(path, mode) spatialhub_fopen(path, mode)

/* rename that replaces (see above). The macro takes every `rename(`, std::filesystem's too, so those are forwarded as they
   were; they are declared before it, as is everything of <cstdio> and <filesystem> */
inline int spatialhub_rename_path(const std::filesystem::path &from, const std::filesystem::path &to) {
  std::error_code ec;
  std::filesystem::rename(from, to, ec);
  if (ec) errno = ec.value();
  return ec ? -1 : 0;
}
/* narrow names are UTF-8 (the program's code page, spatialhub.manifest); a std::filesystem::path's c_str() is wide */
inline int spatialhub_rename(const char *from, const char *to) {
  return spatialhub_rename_path(std::filesystem::u8path(from), std::filesystem::u8path(to));
}
inline int spatialhub_rename(const char *from, const wchar_t *to) { return spatialhub_rename_path(std::filesystem::u8path(from), to); }
inline int spatialhub_rename(const wchar_t *from, const char *to) { return spatialhub_rename_path(from, std::filesystem::u8path(to)); }
inline int spatialhub_rename(const wchar_t *from, const wchar_t *to) { return spatialhub_rename_path(from, to); }
namespace std {
using ::spatialhub_rename;
namespace filesystem {
inline void spatialhub_rename(const path &from, const path &to) { rename(from, to); }
inline void spatialhub_rename(const path &from, const path &to, std::error_code &ec) noexcept { rename(from, to, ec); }
}  // namespace filesystem
}  // namespace std
#define rename(...) spatialhub_rename(__VA_ARGS__)

#endif  // _WIN32
