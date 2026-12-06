/* lens_tuning.h — (v1.63) the settings that made up, at one place of the screen and one distance, for the lens field's error
   (vkweave.cpp, fillUbo): the two ramps, the phase and the even crosstalk. With the field right they make the image worse, and
   serve.conf keeps them for ever. They are taken out of it ONCE: each line becomes a comment with its value, and the file as it was
   stays in serve.conf.antes-1.63. What is set afterwards is the user's and is not touched again */
#pragma once

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "util.h"

namespace lenstuning {

inline bool isOld(const std::string &key) { return key == "rampa_x" || key == "rampa_y" || key == "fase" || key == "crosstalk_base"; }

/* the text with those lines turned into comments; `out` says which («rampa_x = -0,00124, fase = 0,059») */
inline std::string retire(const std::string &text, std::string *out) {
  std::string result;
  size_t a = 0;
  while (a < text.size()) {
    size_t b = text.find('\n', a);
    const bool last = b == std::string::npos;
    if (last) b = text.size();
    const std::string line = text.substr(a, b - a), clean = strTrim(line);
    const size_t eq = clean.find('=');
    if (!clean.empty() && clean[0] != '#' && eq != std::string::npos && isOld(strLower(strTrim(clean.substr(0, eq))))) {
      result += "# (1.63: it made up for the lens field's error) " + clean;
      if (out) {
        std::string kv = clean.substr(0, clean.find('#'));
        *out += (out->empty() ? "" : ", ") + strTrim(kv);
      }
    } else {
      result += line;
    }
    if (!last) result += "\n";
    a = b + 1;
  }
  return result;
}

/* the mark that it was done. It goes beside serve.conf: without it, what the user set afterwards would be taken out too, and the
   uninstaller deletes the state, where it was before. That one is copied and not moved, because the versions from 1.63 on look
   for it there and would do it again on going back to one (`spatialhub rollback`). If it cannot be copied, it still counts */
inline const char *const kMark = "campo-lente-1.63";
inline std::string markPath() {
  namespace fs = std::filesystem;
  const std::string now = rutaConfigOdyssey(kMark), before = rutaEstadoOdyssey(kMark);
  std::error_code ec;
  if (fs::exists(now, ec) || !fs::exists(before, ec)) return now;
  fs::create_directories(fs::path(now).parent_path(), ec);
  std::string text;
  readSmallFile(before, text);   /* what it says is for whoever reads it: what counts is that it is there */
  std::ofstream f(now, std::ios::trunc);
  f << text;
  f.close();
  return fs::exists(now, ec) ? now : before;
}

/* what was taken out, empty = nothing (or it was already done). Without being able to keep the earlier file nothing is written */
inline std::string retireOnce(const std::string &conf, const std::string &mark, std::string *err) {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (fs::exists(mark, ec)) return {};
  std::string text, done;
  if (readSmallFile(conf, text)) {
    const std::string changed = retire(text, &done);
    if (!done.empty()) {
      fs::copy_file(conf, conf + ".antes-1.63", fs::copy_options::skip_existing, ec);
      if (ec) {
        if (err) *err = conf + ".antes-1.63: " + ec.message();
        return {};
      }
      const std::string tmp = conf + ".tmp";
      {
        std::ofstream f(tmp, std::ios::trunc | std::ios::binary);
        f << changed;
        f.close();
        if (!f.good()) {
          if (err) *err = tmp;
          return {};
        }
      }
      fs::rename(tmp, conf, ec);
      if (ec) {
        if (err) *err = conf + ": " + ec.message();
        return {};
      }
    }
  }
  fs::create_directories(fs::path(mark).parent_path(), ec);
  std::ofstream m(mark, std::ios::trunc);
  m << "# the lens settings from before 1.63 were looked at (lens_tuning.h)" << (done.empty() ? "" : ": ") << done << "\n";
  return done;
}

}  // namespace lenstuning
