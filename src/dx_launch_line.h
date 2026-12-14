/* dx_launch_line.h — the DirectX hook's launcher in a Windows Steam line (M8 of docs/PORT-WINDOWS.md).

   Windows' Steam takes «"wrapper.exe" %command% options», but no NAME=value words: where a Linux line carries `spatialhub game`
   (game_command.h's saved invocation), a Windows one carries the hook's launcher, «"C:\...\spatialhub-dx-launch.exe" [--effects]».
   Integraciones writes it with `launcherWord` and reads a line back through `toSavedInvocation`, which puts the saved invocation in
   the launcher's place (with its own switches: --effects, --no-copies, --appid N), so the rest of the reading is Linux's.

   Pure: tools/test_dx_launch_line.cpp tests it on Linux and in the Windows CI. */
#pragma once

#include <cctype>
#include <cstring>
#include <string>

namespace dxlaunchline {

inline constexpr char kLauncher[] = "spatialhub-dx-launch.exe";

/* the launcher beside the program in `programDir` (with or without its last separator), quoted, and --effects when the effects
   routed to the game run in it */
inline std::string launcherWord(std::string programDir, bool effects) {
  if (!programDir.empty() && programDir.back() != '\\' && programDir.back() != '/') programDir += '\\';
  return "\"" + programDir + kLauncher + "\"" + (effects ? " --effects" : "");
}

/* the line with the launcher and its switches replaced by `saved`; as it was when it has none */
inline std::string toSavedInvocation(const std::string &line, const char *saved) {
  std::string low = line;
  for (char &c : low) c = (char)std::tolower((unsigned char)c);
  const size_t at = low.find(kLauncher);
  if (at == std::string::npos) return line;
  size_t end = at + std::strlen(kLauncher);
  size_t begin;
  const size_t quote = line.rfind('"', at);
  if (quote != std::string::npos && line.find('"', quote + 1) >= at && end < line.size() && line[end] == '"') {
    begin = quote, end++;   /* "C:\Program Files\...\spatialhub-dx-launch.exe" */
  } else {
    const size_t space = line.rfind(' ', at);
    begin = space == std::string::npos ? 0 : space + 1;
  }
  for (;;) {
    size_t w = end;
    while (w < line.size() && line[w] == ' ') w++;
    auto is = [&](const char *s) {
      const size_t n = std::strlen(s);
      return line.compare(w, n, s) == 0 && (w + n == line.size() || line[w + n] == ' ');
    };
    if (is("--effects")) end = w + 9;
    else if (is("--no-copies")) end = w + 11;
    else if (is("--appid")) {
      size_t n = w + 7;
      while (n < line.size() && line[n] == ' ') n++;
      while (n < line.size() && line[n] != ' ') n++;
      end = n;
    } else {
      break;
    }
  }
  return line.substr(0, begin) + saved + line.substr(end);
}

}  // namespace dxlaunchline
