#pragma once

#include <cctype>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "util.h"

namespace game_command {

// Older launchers require "juego" and identify native Gamescope sessions by the executable name.
inline constexpr char kSavedInvocation[] = "odysseyvk juego";

inline bool isWrapper(std::string_view executable, std::string_view action) {
  return hubidentity::isMain(hubidentity::basename(executable)) && (action == "game" || action == "juego");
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

// Shared by Steam's quoted words and Gamescope's already-decoded argv. Never search a child's arguments.
template <class T>
inline Prefix readPrefix(const std::vector<T> &words, size_t i, size_t end, bool shellAssignments = false) {
  Prefix prefix;
  auto assignments = [&] {
    while (i < end && isAssignment(valueOf(words[i]))) prefix.assignments.push_back(i++);
  };
  if (shellAssignments) assignments();
  while (i < end) {
    const auto name = programName(words[i]);
    const auto action = i + 1 < end ? valueOf(words[i + 1]) : std::string_view{};
    if (isWrapper(name, action)) {
      const size_t first = i;
      i += 2;
      if (i < end && valueOf(words[i]) == "--") ++i;
      prefix.wrappers.push_back({first, i});
    } else if (name == "env") {
      ++i;
      if (i < end && valueOf(words[i]) == "--") ++i;
      assignments();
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

}  // namespace game_command
