#pragma once

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "util.h"

namespace game_command {

// Generated launch options name the public command. Lines written by earlier versions may still carry the legacy
// executable or the Spanish action: they are read as the same wrapper and rewritten (modernizeWrappers).
inline constexpr char kSavedInvocation[] = "spatialhub game";

inline bool isWrapper(std::string_view executable, std::string_view action) {
  return hubidentity::isMain(hubidentity::basename(executable)) && (action == "game" || action == "juego");
}

inline bool isCurrentWrapper(std::string_view executable, std::string_view action) {
  return hubidentity::basename(executable) == hubidentity::kAppId && action == "game";
}

struct Word {
  std::string value;
  size_t begin, end;  // Source offsets include quotes and escapes.
  bool literal = true;  // A shell expansion cannot identify an executable.
};

// The launch-line lexer. On shell syntax it stops with just the complete words of the first command.
inline bool split(const std::string &line, std::vector<Word> &words) {
  words.clear();
  size_t i = 0;
  while (i < line.size()) {
    if (line[i] == '\n') return false;
    if (std::isspace((unsigned char)line[i])) {
      ++i;
      continue;
    }
    if (line[i] == '#' || std::strchr(";&|<>()", line[i])) return false;
    Word word{{}, i, i};
    while (i < line.size() && !std::isspace((unsigned char)line[i])) {
      const char c = line[i];
      if (std::strchr(";&|<>()", c)) break;
      if (c == '\'') {
        const size_t end = line.find('\'', i + 1);
        if (end == std::string::npos) return false;
        word.value.append(line, i + 1, end - i - 1);
        i = end + 1;
      } else if (c == '"') {
        for (++i; i < line.size() && line[i] != '"'; ++i) {
          if (line[i] == '`' || (line[i] == '$' && i + 1 < line.size() && line[i + 1] == '(')) return false;
          if (line[i] == '$') word.literal = false;
          if (line[i] == '\\' && i + 1 < line.size() && std::strchr("\"\\$`", line[i + 1])) ++i;
          word.value += line[i];
        }
        if (i == line.size()) return false;
        ++i;
      } else {
        if (c == '`' || (c == '$' && i + 1 < line.size() && line[i + 1] == '(')) return false;
        if (std::strchr("$*?[{", c) || (c == '~' && i == word.begin)) word.literal = false;
        if (c == '\\' && (++i == line.size() || line[i] == '\n')) return false;
        word.value += line[i++];
      }
    }
    word.end = i;
    words.push_back(std::move(word));
  }
  return true;
}

inline bool isAssignment(std::string_view word) {
  const size_t eq = word.find('=');
  if (eq == word.npos || eq == 0 || !(std::isalpha((unsigned char)word[0]) || word[0] == '_')) return false;
  for (size_t i = 1; i < eq; ++i)
    if (!(std::isalnum((unsigned char)word[i]) || word[i] == '_')) return false;
  return true;
}

// These launchers take their child directly. Stop at an unknown launcher or an option with unknown arity.
inline bool forwardsCommand(std::string_view name) {
  return name == "gamemoderun" || name == "game-performance" || name == "mangohud" || name == "prime-run" ||
         name == "obs-gamecapture" || name == "obs-vkcapture" || name == "obs-glcapture" ||
         name == "zink-run" || name == "nvidia-offload";
}

struct WordRange { size_t first, end; };
struct Prefix {
  std::vector<WordRange> wrappers;
  std::vector<size_t> assignments;
};

inline std::string_view valueOf(const Word &word) { return word.value; }
inline std::string_view valueOf(const std::string &arg) { return arg; }

inline std::string_view programName(const std::string &arg) {
  if (arg.empty() || arg.front() == '-' || isAssignment(arg)) return {};
  return hubidentity::basename(arg);
}
inline std::string_view programName(const Word &word) {
  return word.literal ? programName(word.value) : std::string_view{};
}

inline bool shellAssignment(const std::string &line, const Word &word) {
  return isAssignment(std::string_view(line).substr(word.begin, word.end - word.begin));
}

// env receives argv, so quotes around the name or '=' are valid there.
template <class T>
inline WordRange envAssignments(const std::vector<T> &words, size_t env, size_t end) {
  size_t first = env + 1;
  if (first < end && valueOf(words[first]) == "--") ++first;
  size_t i = first;
  while (i < end && isAssignment(valueOf(words[i]))) ++i;
  return {first, i};
}

struct ShellStart {
  size_t executable;  // After real shell assignments.
  size_t child;       // After an optional env and its assignments.
};
inline ShellStart shellStart(const std::string &line, const std::vector<Word> &words, size_t end) {
  size_t i = 0;
  while (i < end && shellAssignment(line, words[i])) ++i;
  return {i, i < end && programName(words[i]) == "env" ? envAssignments(words, i, end).end : i};
}

// Only consume nice options whose argument and arity are known.
template <class T>
inline size_t niceChild(const std::vector<T> &words, size_t i, size_t end) {
  while (i < end) {
    auto arg = valueOf(words[i]);
    if (arg == "--") return i + 1;
    if (arg.empty() || arg.front() != '-') return i;
    if (arg == "-n" || arg == "--adjustment") {
      if (++i == end) return end;
      arg = valueOf(words[i]);
    } else if (arg.rfind("--adjustment=", 0) == 0) arg.remove_prefix(sizeof("--adjustment=") - 1);
    else if (arg.rfind("-n", 0) == 0) arg.remove_prefix(2);
    else arg.remove_prefix(1);  // Historical -NUMBER spelling.
    if (!arg.empty() && (arg.front() == '+' || arg.front() == '-')) arg.remove_prefix(1);
    if (arg.empty() || arg.find_first_not_of("0123456789") != arg.npos) return end;
    ++i;
  }
  return end;
}

// A taskset CPU mask (`ff`, `0xff`) or list (`0-7,16-23`, `0-15:2`).
inline bool cpuMaskWord(std::string_view arg) {
  if (arg.rfind("0x", 0) == 0 || arg.rfind("0X", 0) == 0) arg.remove_prefix(2);
  return !arg.empty() && arg.find_first_not_of("0123456789abcdefABCDEF,-:") == arg.npos;
}

// taskset's options (-a, -c, bundled or long), then its mask or list, then the child. `-p` works on a running pid and has no
// child, as has an unknown option: the whole rest is then unknown.
template <class T>
inline size_t tasksetChild(const std::vector<T> &words, size_t i, size_t end) {
  while (i < end) {
    const auto arg = valueOf(words[i]);
    if (arg == "--") {
      ++i;
      break;
    }
    if (arg.size() < 2 || arg.front() != '-') break;
    if (arg == "--cpu-list" || arg == "--all-tasks") ++i;
    else if (arg[1] != '-' && arg.find_first_not_of("ac", 1) == arg.npos) ++i;
    else return end;
  }
  if (i >= end || !cpuMaskWord(valueOf(words[i]))) return end;
  return i + 1;
}

// numactl's options up to the child: `--name=value`, `--name value`, `-C LIST`, `-CLIST` and the flags without a value. One that
// only shows something (--show, --hardware) or is unknown has no child.
template <class T>
inline size_t numactlChild(const std::vector<T> &words, size_t i, size_t end) {
  static constexpr std::string_view valued[] = {"--physcpubind", "--cpunodebind", "--cpubind", "--membind", "--interleave",
                                                "--preferred", "--preferred-many", "--weighted-interleave"};
  static constexpr std::string_view flags[] = {"--localalloc", "--all", "--balancing"};
  while (i < end) {
    const auto arg = valueOf(words[i]);
    if (arg == "--") return i + 1;
    if (arg.size() < 2 || arg.front() != '-') return i;
    if (arg[1] == '-') {
      const auto name = arg.substr(0, arg.find('='));
      const bool takes = std::find(std::begin(valued), std::end(valued), name) != std::end(valued);
      if (takes && name.size() < arg.size()) ++i;
      else if (takes) i += 2;
      else if (name.size() == arg.size() && std::find(std::begin(flags), std::end(flags), name) != std::end(flags)) ++i;
      else return end;
    } else if (std::string_view("CNcmipPw").find(arg[1]) != std::string_view::npos) {
      i += arg.size() > 2 ? 1 : 2;
    } else if (arg.size() == 2 && std::string_view("lab").find(arg[1]) != std::string_view::npos) {
      ++i;
    } else {
      return end;
    }
  }
  return end;
}

// Shared by Steam's quoted words and Gamescope's already-decoded argv. Never search a child's arguments.
template <class T>
inline Prefix readPrefix(const std::vector<T> &words, size_t i, size_t end) {
  Prefix prefix;
  while (i < end) {
    const auto name = programName(words[i]);
    const auto action = i + 1 < end ? valueOf(words[i + 1]) : std::string_view{};
    if (isWrapper(name, action)) {
      const size_t first = i;
      i += 2;
      if (i < end && valueOf(words[i]) == "--") ++i;
      prefix.wrappers.push_back({first, i});
    } else if (name == "env") {
      const auto vars = envAssignments(words, i, end);
      for (i = vars.first; i < vars.end; ++i) prefix.assignments.push_back(i);
    } else if (name == "nice") {
      i = niceChild(words, i + 1, end);
    } else if (name == "taskset") {
      i = tasksetChild(words, i + 1, end);   // a hand-written `taskset -c LIST spatialhub game` is wrapped already
    } else if (name == "numactl") {
      i = numactlChild(words, i + 1, end);
    } else if (name == "vkdaedalus-run" || forwardsCommand(name)) {
      ++i;
      if (name == "mangohud" && i < end && valueOf(words[i]) == "--dlsym") ++i;
    } else break;
  }
  return prefix;
}

// Apply removals right to left so offsets in the original line stay valid.
inline void eraseWords(std::string &line, const std::vector<Word> &words, WordRange range, size_t offset = 0) {
  const size_t begin = words[range.first].begin;
  const size_t end = range.end < words.size() ? words[range.end].begin : words[range.end - 1].end;
  line.erase(begin - offset, end - begin);
}

// Replaces each legacy wrapper (`odysseyvk juego`, `odysseyvk game`, `spatialhub juego`) before the game's own
// `%command%` with the current invocation and keeps everything else as written. True when the line changed.
inline bool modernizeWrappers(std::string &line) {
  std::vector<Word> words;
  split(line, words);  // On shell syntax only the first command's words come back, which is where a wrapper can be.
  std::vector<std::pair<size_t, size_t>> spans;
  for (size_t i = 0; i + 1 < words.size(); ++i) {
    if (words[i].value == "%command%") break;
    const auto name = programName(words[i]);
    if (!isWrapper(name, words[i + 1].value) || isCurrentWrapper(name, words[i + 1].value)) continue;
    spans.push_back({words[i].begin, words[i + 1].end});
    ++i;
  }
  for (auto it = spans.rbegin(); it != spans.rend(); ++it) line.replace(it->first, it->second - it->first, kSavedInvocation);
  return !spans.empty();
}

}  // namespace game_command
