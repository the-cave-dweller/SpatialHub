/* kde_config.h — KDE's settings files read and written with KDE's own tools (kreadconfig6, kwriteconfig6), started without a shell.
   `file` is a name that KDE resolves through XDG_CONFIG_HOME («kwinrc») or an absolute path, which skips the cascade with the
   system's defaults. `groups` are nested, outermost first. Used by full3d_kde.cpp, kde_corners.cpp and lockscreen.cpp. */
#pragma once

#include <cerrno>
#include <fcntl.h>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <vector>

#include "../util.h"

#ifndef _WIN32
extern char **environ;
#endif

namespace kdeconfig {

/* Runs `args` (looked for in PATH) and waits for it. With `output`, its standard output is kept, without the last line break.
   `quiet` sends its standard output and errors to /dev/null when they are not kept. True if it ended with 0. */
inline bool run(std::vector<std::string> args, std::string *output = nullptr, bool quiet = false) {
#ifdef _WIN32
  /* (M8) no KDE on Windows: nothing to read or write */
  (void)args, (void)quiet;
  if (output) output->clear();
  return false;
#else
  std::vector<char *> argv;
  for (auto &arg : args) argv.push_back(arg.data());
  argv.push_back(nullptr);
  int pipe[2] = {-1, -1};
  posix_spawn_file_actions_t actions;
  const bool redirect = output || quiet;
  if (redirect) {
    if (output && ::pipe2(pipe, O_CLOEXEC) != 0) return false;
    const int initialized = ::posix_spawn_file_actions_init(&actions);
    bool ready = initialized == 0;
    if (ready && output) ready = ::posix_spawn_file_actions_adddup2(&actions, pipe[1], STDOUT_FILENO) == 0;
    if (ready && !output) ready = ::posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0) == 0;
    if (ready && quiet) ready = ::posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0) == 0;
    if (!ready) {
      if (initialized == 0) ::posix_spawn_file_actions_destroy(&actions);
      if (output) ::close(pipe[0]), ::close(pipe[1]);
      return false;
    }
  }

  pid_t child;
  const int launched = ::posix_spawnp(&child, argv[0], redirect ? &actions : nullptr, nullptr, argv.data(), environ);
  if (redirect) ::posix_spawn_file_actions_destroy(&actions);
  if (output) {
    ::close(pipe[1]);
    output->clear();
    if (launched == 0) {
      char buffer[4096];
      for (;;) {
        const ssize_t size = ::read(pipe[0], buffer, sizeof buffer);
        if (size < 0 && errno == EINTR) continue;
        if (size <= 0) break;
        output->append(buffer, static_cast<size_t>(size));
      }
      if (!output->empty() && output->back() == '\n') output->pop_back();
    }
    ::close(pipe[0]);
  }
  if (launched != 0) return false;
  int status;
  pid_t waited;
  do { waited = ::waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
  return waited == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

inline std::vector<std::string> args(const char *program, const std::string &file, const std::vector<std::string> &groups,
                                     const std::string &key, bool notify = false) {
  std::vector<std::string> a{program};
  if (notify) a.push_back("--notify");
  a.insert(a.end(), {"--file", file});
  for (const std::string &g : groups) a.insert(a.end(), {"--group", g});
  a.insert(a.end(), {"--key", key});
  return a;
}

/* kreadconfig6 and kwriteconfig6 are both in PATH (looked for once) */
inline bool toolsThere() {
  static const bool found = !findInPath("kreadconfig6").empty() && !findInPath("kwriteconfig6").empty();
  return found;
}

/* The key's value; `fallback`, if given, when the key is not set. False if kreadconfig6 failed */
inline bool read(const std::string &file, const std::vector<std::string> &groups, const std::string &key, std::string &value,
                 const char *fallback = nullptr, bool quiet = true) {
  auto a = args("kreadconfig6", file, groups, key);
  if (fallback) a.insert(a.end(), {"--default", fallback});
  return run(std::move(a), &value, quiet);
}

/* `notify` tells running programs that it changed (kwriteconfig6 --notify) */
inline bool write(const std::string &file, const std::vector<std::string> &groups, const std::string &key, const std::string &value,
                  bool notify = false, bool quiet = true) {
  auto a = args("kwriteconfig6", file, groups, key, notify);
  a.insert(a.end(), {"--", value});
  return run(std::move(a), nullptr, quiet);
}

inline bool remove(const std::string &file, const std::vector<std::string> &groups, const std::string &key, bool notify = false,
                   bool quiet = true) {
  auto a = args("kwriteconfig6", file, groups, key, notify);
  a.push_back("--delete");
  return run(std::move(a), nullptr, quiet);
}

}  // namespace kdeconfig
