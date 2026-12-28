/* neural_viewer_host.h — (2.7.5) SpatialHub's side of the neural plugin's VIEWER module (neural_viewer.h is the interface).

   Rodolfo: «correrlo donde sea con el visor, aprovechando inyectarlo, en juegos o escritorio». The plugin's layer module
   runs NVIDIA's network inside a game, at DLSS's evaluate (capa/neural_plugin.h). Its viewer module runs the same network
   on the FINISHED frame, here in the viewer: the desktop (Full 3D), a video, and any game the viewer shows, with or
   without DLSS. It goes first, on the captured 2D frame: before the shader effects, before frame generation and before
   the weave, so both eyes are made from the same edited picture.

   What is here, with no Vulkan in it (the panel and the tests use it too):
     - where the module is: the plugin's manifest names it (`viewer = viewer.so`), in the folders neural_plugin_ctl.h knows;
     - THE SETTINGS, in the plugin's own file (~/.config/spatialhub/plugins/neural.conf) and in sections of their own:
           [desktop]             the desktop
           [video]               a video
           [viewer]              a game through the viewer, every game; [viewer:<Steam id>] a game's own, over it
       Rodolfo's rule: the desktop and videos have their OWN settings and profiles, never a game's. Nothing is taken from
       [default] or from a game's in-game section. A section that was never written is off;
     - (2.7.5) PER SCREEN. Those sections are the 3D monitor's. Any other screen the viewer drives (the CRT on the RTX 5080, a
       second monitor) has its own, the same names with `@<its key>` (pantallas::keyOf: maker, product and EDID serial), as
       [video@DEL-a0f1-12345678] or [viewer:730390@…]. Until one is written it takes the 3D monitor's look, never its switch.
       And ONE SCREEN AT A TIME (Rodolfo): each pass costs ~4–28 ms per 4K frame. (2.7.7) Decided while the viewers run, not
       by switching the others off in the file: every viewer says what it shows and whether its user turned the pass on there
       (a claim, below), and only one of those runs, the others standing aside. A game or a video keeps it while it lasts,
       wherever it is and wherever the focus goes; the desktop gets it back by itself when that ends. Nothing is ever switched
       ON that the user did not switch on: the rules only say WHERE a pass the user turned on runs;
     - what the module says of itself: its status file, next to the layer module's (neural_switch.h);
     - THE OTHER RULE: never two neural passes on one picture. inGame() says whether a renderer inside the game acts on the
       frames the viewer shows (ours: the layer module's status says `holding`; Neural Forge: neural_where.h's thread),
       and the viewer then hands its module `aside = <who>` after the settings: it records nothing until that goes.

   The module itself is opened and called by neural_stage.h, which is the part with Vulkan. */
#pragma once

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "neural_fovea_mode.h"
#include "neural_plugin_ctl.h"
#include "neural_switch.h"
#include "neural_where.h"

namespace neuralviewer {

enum Content { Desktop = 0, Video = 1, Game = 2 };
inline constexpr const char *kSections[3] = {"desktop", "video", "viewer"};
inline constexpr const char *kReuseEditsKey = "viewer_reuse_edits";
inline constexpr const char *kContrastKey = "foveated_contrast";
/* a page's section: the content's own, or a game's own over [viewer]; on a screen other than the 3D monitor, `screen` is its key */
inline std::string sectionOf(int content, const std::string &app = std::string(), const std::string &screen = std::string()) {
  const int c = std::max(0, std::min(2, content));
  return (c == Game && !app.empty() ? std::string("viewer:") + app : std::string(kSections[c])) + (screen.empty() ? std::string() : "@" + screen);
}
/* (2.7.5) a section's screen (empty: the 3D monitor's) and its name without it */
inline std::string screenOf(const std::string &section) {
  const size_t at = section.find('@');
  return at == std::string::npos ? std::string() : section.substr(at + 1);
}
inline std::string baseOf(const std::string &section) { return section.substr(0, section.find('@')); }
/* whether a section of neural.conf is one of the viewer's (the others are the in-game ones: [default], [<appid>]) */
inline bool viewerSection(const std::string &section) {
  const std::string b = baseOf(section);
  return b == kSections[Desktop] || b == kSections[Video] || b == kSections[Game] || b.rfind("viewer:", 0) == 0;
}

/* a section's settings. What a line does not say is what the module does without it (its own defaults) */
struct Settings {
  bool enabled = false;
  int preset = 2;                 /* an index into neuralown::kPresets */
  float intensity = 1.0f;         /* 0..2 */
  int style = 0;                  /* an index into neuralown::kStyles */
  float tone = 1.0f, structure = 1.0f;   /* (2.7.5) local tone and local structure, 0..2: Reference's, as `preset` */
  float skin = -1.0f;             /* (2.7.5) the skin's structure, 0..2; -1 follows the local structure */
  bool autoMask = true;           /* (2.7.5) */
  float exposure = 1.0f;          /* (2.7.5) 0.05..20 */
  float colorStrength = 1.0f;     /* (2.7.5) 0..1 */
  float gradeShadows = 0.0f, gradeContrast = 0.0f, gradeSaturation = 0.0f, gradeWarmth = 0.0f;   /* (2.7.5) -1..1 each, 0 is no grade */
  float modelResolution = 0.5f;   /* the part of the picture the network works on (2.7.5: half by default, a 4K frame at full size costs ~28 ms) */
  int history = 1;                /* 0 off · 1 along the viewer's flow · 2 that, or in place where there is no flow */
  float farMask = 0.0f;           /* 0 off; else what the depth map says is farther than this stays as it came */
  std::string model = neuralown::kDefaultModel;   /* (3.1.2) automatic, as in the game section */
  bool reuseEdits = false;        /* Run the network every other frame and carry the edit along the flow. */
  bool contrast = false;          /* Improve background detail in the depth-selective mode. */
  /* (2.7.7) the network again over what it left (plugin 0.3.1's viewer module; modulePasses): how many times, and the second and the
     third pass's size (0 = as the first), strength (a multiplier, 1 by default) and look (-1 = as the first, else a kPresets index) */
  float passFeedback = 1.0f;
  int passes = 1;
  float passScale[3] = {0.0f, 0.0f, 0.0f}, passIntensity[3] = {1.0f, 1.0f, 1.0f};
  int passPreset[3] = {-1, -1, -1};
  /* (3.1) the rest of a later pass's own look (neuralown::Later): its style, local tone and local structure; -1 = not said */
  int passStyle[3] = {-1, -1, -1};
  float passTone[3] = {-1.0f, -1.0f, -1.0f}, passStructure[3] = {-1.0f, -1.0f, -1.0f};
  /* (2.7.11) the preview line's other side (neural_compare.h; plugin 0.4.2): another model, and the two sides swapped. Empty: the
     picture as it came. (3.0.32) No look of its own: both sides wear the page's */
  std::string compareModel;
  bool compareSwap = false;
  bool own = false;               /* the section exists beyond individual quality overrides */
};
inline constexpr const char *kHistory[3] = {"0", "1", "still"};

/* what the panel writes the first time a page is switched on: the network on half the picture (a 4K frame at full size
   costs several frames of the screen), and for the desktop a history that stays in place, where almost nothing moves */
inline Settings starting(int content, bool reuseEdits) {
  Settings s;
  s.modelResolution = 0.5f;
  s.reuseEdits = reuseEdits;
  if (content == Desktop) {
    const neuralown::Preset &p = neuralown::kPresets[1];   /* Moderate: the four values together, as a `preset` line sets them */
    s.history = 2, s.preset = 1, s.intensity = p.intensity, s.tone = p.tone, s.structure = p.structure, s.skin = p.skin;
  }
  return s;
}

inline Settings starting(int content) { return starting(content, content == Video); }

/* (2.7.5) the first settings on a screen other than the 3D monitor (the CRT, a second monitor) of w x h: the largest of the
   network's sizes whose picture stays near 1.2 Mpx, about 7 ms on the RTX 5080, so that the pass fits a 75 Hz refresh (13.3 ms)
   with room for the rest of the frame. A 3.7 Mpx pass took 13.5 ms on the RTX 4090. */
inline Settings startingOn(int content, int w, int h, bool reuseEdits) {
  Settings s = starting(content, reuseEdits);
  if (w <= 0 || h <= 0) return s;
  for (float r : neuralown::kResolutions)
    if ((double)w * r * (double)h * r <= 1.2e6) {
      s.modelResolution = r;
      break;
    }
  if ((double)w * s.modelResolution * (double)h * s.modelResolution > 1.2e6) s.modelResolution = neuralown::kResolutions[4];
  return s;
}

inline Settings startingOn(int content, int w, int h) { return startingOn(content, w, h, content == Video); }

inline void take(Settings &s, const neuralown::Lines &lines) {
  for (const auto &[k, v] : lines) {
    const auto yes = [&] { return !(v == "0" || v == "no" || v == "off" || v.empty()); };
    if (k == "enabled") s.enabled = yes();
    else if (k == "preset" && neuralown::presetNamed(v) >= 0) {   /* (2.7.5) the four values together, as the plugin takes it */
      s.preset = neuralown::presetNamed(v);
      const neuralown::Preset &p = neuralown::kPresets[s.preset];
      s.intensity = p.intensity, s.tone = p.tone, s.structure = p.structure, s.skin = p.skin;
    } else if (k == "intensity") s.intensity = std::max(0.0f, std::min(2.0f, (float)std::atof(v.c_str())));
    else if (k == "local_tone") s.tone = std::max(0.0f, std::min(2.0f, (float)std::atof(v.c_str())));
    else if (k == "local_structure") s.structure = std::max(0.0f, std::min(2.0f, (float)std::atof(v.c_str())));
    else if (k == "skin_structure") s.skin = std::atof(v.c_str()) < 0.0 ? -1.0f : std::max(0.0f, std::min(2.0f, (float)std::atof(v.c_str())));
    else if (k == "auto_mask") s.autoMask = yes();
    else if (k == "exposure") s.exposure = std::max(0.05f, std::min(20.0f, (float)std::atof(v.c_str())));
    else if (k == "color_strength") s.colorStrength = std::max(0.0f, std::min(1.0f, (float)std::atof(v.c_str())));
    else if (k == "grade_shadows") s.gradeShadows = std::max(-1.0f, std::min(1.0f, (float)std::atof(v.c_str())));
    else if (k == "grade_contrast") s.gradeContrast = std::max(-1.0f, std::min(1.0f, (float)std::atof(v.c_str())));
    else if (k == "grade_saturation") s.gradeSaturation = std::max(-1.0f, std::min(1.0f, (float)std::atof(v.c_str())));
    else if (k == "grade_warmth") s.gradeWarmth = std::max(-1.0f, std::min(1.0f, (float)std::atof(v.c_str())));
    else if (k == "style") s.style = v == "natural" ? 1 : v == "cinematic" ? 2 : 0;
    else if (k == "model_resolution") s.modelResolution = std::max(0.25f, std::min(1.0f, (float)std::atof(v.c_str())));
    else if (k == "history") s.history = v == "still" ? 2 : yes() ? 1 : 0;
    else if (k == "far_mask") s.farMask = std::max(0.0f, std::min(1.0f, (float)std::atof(v.c_str())));
    else if (k == "model" && !v.empty()) s.model = v;
    else if (k == kReuseEditsKey) s.reuseEdits = v == "1";
    else if (k == kContrastKey) s.contrast = v == "1";
    else if (k == "pass_feedback") s.passFeedback = std::clamp(float(std::atof(v.c_str())), 0.0f, 1.0f);
    else if (k == "passes") s.passes = std::max(1, std::min(3, std::atoi(v.c_str())));
    else if ((k == "pass2_scale" || k == "pass3_scale") && !v.empty()) s.passScale[k[4] - '1'] = std::max(0.0f, std::min(1.0f, (float)std::atof(v.c_str())));
    else if ((k == "pass2_intensity" || k == "pass3_intensity") && !v.empty()) s.passIntensity[k[4] - '1'] = std::max(0.0f, std::min(2.0f, (float)std::atof(v.c_str())));
    else if (k == "pass2_preset" || k == "pass3_preset") s.passPreset[k[4] - '1'] = neuralown::presetNamed(v);   /* «first»: -1 */
    else if (k == "pass2_style" || k == "pass3_style") s.passStyle[k[4] - '1'] = neuralown::styleNamed(v);   /* (3.1) «first»: -1 */
    else if ((k == "pass2_local_tone" || k == "pass3_local_tone") && !v.empty()) s.passTone[k[4] - '1'] = std::max(0.0f, std::min(2.0f, (float)std::atof(v.c_str())));
    else if ((k == "pass2_local_structure" || k == "pass3_local_structure") && !v.empty())
      s.passStructure[k[4] - '1'] = std::max(0.0f, std::min(2.0f, (float)std::atof(v.c_str())));
    else if (k == "compare_model") s.compareModel = v;   /* (2.7.11) */
    else if (k == "compare_swap") s.compareSwap = yes();
  }
}
/* the lines that hold for a section: [viewer] first under a game's own */
inline neuralown::Lines linesOf(const std::string &text, const std::string &section, bool *own = nullptr) {
  neuralown::Lines out;
  int follow = -1;
  const std::vector<neuralown::Section> all = neuralown::sections(text);
  const std::string screen = screenOf(section), base = baseOf(section);
  // Apply the same default to the panel, first toggle and the module. A saved
  // video or monitor choice overrides it, even before the page is enabled.
  if (base == kSections[Video]) out.emplace_back(kReuseEditsKey, "1");
  const bool game = base.rfind("viewer:", 0) == 0;
  if (own) *own = false;
  /* (2.7.5) another screen: first the 3D monitor's look, without its switch */
  const auto add = [&](const std::string &name, bool switchToo, bool mine) {
    for (const neuralown::Section &sec : all)
      if (sec.name == name) {
        follow = neuralfovea::sectionFollow(sec.lines, follow);
        for (const auto &kv : sec.lines) {
          if (kv.first == "foveated_follow" || kv.first == "foveated_near") continue;
          if (switchToo || kv.first != "enabled") out.push_back(kv);
        }
        /* Quality overrides alone keep the rest of the look inherited and preserve first-use defaults. */
        if (mine && own)
          *own = sec.lines.empty() ||
                 std::any_of(sec.lines.begin(), sec.lines.end(), [](const auto &kv) { return kv.first != kReuseEditsKey && kv.first != kContrastKey; });
      }
  };
  const bool here = screen.empty();
  if (game) add(kSections[Game], here, false);
  add(base, here, here);
  if (!here) {
    if (game) add(std::string(kSections[Game]) + "@" + screen, true, false);
    add(section, true, true);
  }
  if (follow >= 0) {
    out.push_back({"foveated_follow", neuralfovea::followWord(follow)});
    out.push_back({"foveated_near", follow == neuralfovea::Depth ? "1" : "0"});
  }
  return out;
}
inline Settings parse(const std::string &text, const std::string &section) {
  Settings s;
  take(s, linesOf(text, section, &s.own));
  return s;
}
inline bool moduleIntervalKey(const std::string &key) { return key == "model_interval" || key == "edit_cache"; }
inline const char *moduleIntervalLine(bool reuseEdits) { return reuseEdits ? "model_interval = 2\n" : "model_interval = 1\n"; }

/* Resolve the exact stream sent to the module, including a game's look handed to the viewer.
   The plugin decides whether the current frame can use the depth-selective pass. */
inline bool usesDepthFoveation(const neuralown::Lines &lines) {
  bool foveated = false;
  int follow = neuralfovea::Depth;   /* the viewer module's default */
  for (const auto &[k, v] : lines) {
    if (k == "foveated") foveated = !(v == "0" || v == "no" || v == "off" || v.empty());
    else if (k == "foveated_follow") follow = neuralfovea::parseFollow(v);
    else if (k == "foveated_near" && v == "1") follow = neuralfovea::Depth;
  }
  return foveated && follow == neuralfovea::Depth;
}

// Whole-frame passes already render every face at their configured resolution.
inline bool needsFaceDetection(const neuralown::Lines &lines) {
  bool on = false, area[3] = {true, true, true};
  int passes = 1;
  for (const auto &[k, v] : lines) {
    if (k == "foveated") on = !(v == "0" || v == "no" || v == "off" || v.empty());
    else if (k == "passes") passes = std::clamp(std::atoi(v.c_str()), 1, 3);
    else if (k == "pass1_coverage" || k == "pass2_coverage" || k == "pass3_coverage") area[k[4] - '1'] = v != "whole";
  }
  return on && (area[0] || (usesDepthFoveation(lines) && std::any_of(area, area + passes, [](bool useArea) { return useArea; })));
}

/* The viewer owns the cache and contrast preferences. */
// Keep one network shape through multiplier changes. The 4K/165 Hz
// viewer measured 13 ms for a 2561x1441 pass, vs 6.06 ms per refresh.
// Limit only the model's working image. Never resize the capture, depth,
// stereo output or saved settings. Quantize down for stable allocations.
inline float videoModelLimit(int w, int h, double hz) {
  if (w < 1 || h < 1 || !(hz >= 140.0) || double(w) * h < 6.0e6) return 1.0f;
  // At 165 Hz the 720p network took ~5.4 ms of a 6.06 ms refresh
  // on capture turns, before interpolation and presentation. Keep the
  // model shape stable through selector changes (960x540 for UHD/165).
  const double pixels = std::min(1.0e6, 1.5e8 / hz);
  return std::clamp(float(std::floor(12.0 * std::sqrt(pixels / (double(w) * h))) / 12.0), 0.25f, 1.0f);
}

inline std::string moduleLines(const std::string &text, const std::string &section, const std::string &aside = std::string(),
                               bool contrastSupported = false, bool *depthFoveation = nullptr, int wideFollow = -1,
                               float videoLimit = 1.0f) {
  auto lines = neuralfovea::screenDefaults(wideFollow < 0 ? -1 : int(neuralfovea::Depth));
  const auto saved = linesOf(text, section);
  lines.insert(lines.end(), saved.begin(), saved.end());
  std::string out;
  const bool limit = videoLimit < 1.0f && parse(text, section).modelResolution > videoLimit;
  bool reuseEdits = false, contrast = false;
  for (const auto &[k, v] : lines) {
    if (limit && k == "model_resolution") continue;
    if (k == kReuseEditsKey) reuseEdits = v == "1";
    else if (k == kContrastKey) contrast = v == "1";
    else if (!moduleIntervalKey(k) && k != "aside" && !neuralcompare::oldLookKey(k)) out += k + " = " + v + "\n";
  }
  if (limit) out += "model_resolution = " + std::to_string(videoLimit) + "\n";
  out += "foveated_faces = 1\n";
  out += moduleIntervalLine(reuseEdits);
  const bool needsDepth = usesDepthFoveation(lines);
  if (depthFoveation) *depthFoveation = needsDepth;
  if (needsDepth && contrastSupported && contrast && viewerSection(section)) out += "foveated_contrast = 1\n";
  if (!aside.empty()) out += "aside = " + aside + "\n";
  return out;
}

/* A game hands the viewer its effective look and gets flow history. Quality preferences still come from the viewer page. */
inline std::string handoffModuleLines(const std::string &text, const std::string &app, const std::string &monitor,
                                      const Settings &viewer, const std::string &aside, bool contrastSupported, bool *depthFoveation = nullptr, int wideFollow = -1) {
  const auto all = neuralown::sections(text);
  auto look = neuralfovea::screenDefaults(wideFollow < 0 ? -1 : int(neuralfovea::Depth));
  std::string out = "enabled = 1\nhistory = flow\n";
  for (const auto &[k,v] : look) out += k + " = " + v + "\n";
  int follow = -1;
  for (const std::string &name : {std::string("default"), "default@" + monitor, app, app + "@" + monitor})
    for (const auto &sec : all)
      if (sec.name == name) {
        follow = neuralfovea::sectionFollow(sec.lines, follow);
        for (const auto &[k, v] : sec.lines)
          if (k != "foveated_follow" && k != "foveated_near" && k != "enabled" && k != "placement" && k != "history" && !moduleIntervalKey(k) && k != kReuseEditsKey && k != kContrastKey &&
              k.rfind("offload", 0) != 0 && k.rfind("motion_", 0) != 0) {
            look.push_back({k, v});
            out += k + " = " + v + "\n";
          }
      }
  if (follow >= 0) {
    look.push_back({"foveated_follow", neuralfovea::followWord(follow)});
    out += "foveated_follow = " + std::string(neuralfovea::followWord(follow)) + "\n";
  }
  out += "foveated_faces = 1\n";
  out += moduleIntervalLine(viewer.reuseEdits);
  const bool needsDepth = usesDepthFoveation(look);
  if (depthFoveation) *depthFoveation = needsDepth;
  if (needsDepth && contrastSupported && viewer.contrast) out += "foveated_contrast = 1\n";
  if (!aside.empty()) out += "aside = " + aside + "\n";
  return out;
}
/* a page's look as a named profile carries it: everything but whether it is on (neural_profiles.h) */
/* (3.1) a page's first pass and its later ones as neuralown::Later sees them */
inline neuralown::First firstOf(const Settings &s) {
  neuralown::First f;
  f.preset = s.preset, f.intensity = s.intensity, f.tone = s.tone, f.structure = s.structure, f.style = s.style, f.scale = s.modelResolution;
  return f;
}
inline neuralown::Later laterOf(const Settings &s, int k) {
  neuralown::Later l;
  if (k < 1 || k > 2) return l;
  l.scale = s.passScale[k], l.intensity = s.passIntensity[k], l.preset = s.passPreset[k];
  l.style = s.passStyle[k], l.tone = s.passTone[k], l.structure = s.passStructure[k];
  return l;
}
inline void setLater(Settings &s, int k, const neuralown::Later &l) {
  if (k < 1 || k > 2) return;
  s.passScale[k] = l.scale, s.passIntensity[k] = l.intensity, s.passPreset[k] = l.preset;
  s.passStyle[k] = l.style, s.passTone[k] = l.tone, s.passStructure[k] = l.structure;
}
inline neuralown::Lines look(const Settings &s) {
  neuralown::Lines out = {{"preset", neuralown::kPresets[std::max(0, std::min(4, s.preset))].name},
          {"intensity", neuralown::twoDecimals(s.intensity)},
          {"local_tone", neuralown::twoDecimals(s.tone)},
          {"local_structure", neuralown::twoDecimals(s.structure)},
          {"skin_structure", neuralown::skinWord(s.skin)},
          {"style", neuralown::kStyles[std::max(0, std::min(2, s.style))]},
          {"auto_mask", s.autoMask ? "1" : "0"},
          {"exposure", neuralown::twoDecimals(s.exposure)},
          {"color_strength", neuralown::twoDecimals(s.colorStrength)},
          {"grade_shadows", neuralown::twoDecimals(s.gradeShadows)},
          {"grade_contrast", neuralown::twoDecimals(s.gradeContrast)},
          {"grade_saturation", neuralown::twoDecimals(s.gradeSaturation)},
          {"grade_warmth", neuralown::twoDecimals(s.gradeWarmth)},
          {"model_resolution", neuralown::shortNumber(s.modelResolution)},
          {"history", kHistory[std::max(1, std::min(2, s.history))]},   /* (3.2) always on: with the flow, or in place too */
          {"far_mask", neuralown::twoDecimals(s.farMask)},
          {"model", s.model},
          {"model_interval", "1"},   /* The legacy key stays at the default on disk. */
          {kReuseEditsKey, s.reuseEdits ? "1" : "0"},
          {"pass_feedback", neuralown::twoDecimals(s.passFeedback)},
          {"passes", std::to_string(std::max(1, std::min(3, s.passes)))}};
  /* (3.1) the later passes, each in the module's order (neuralown::laterLines): a name the module does not know leaves the
     pass's look as the first's */
  for (int k = 1; k <= 2; k++)
    for (auto &line : neuralown::laterLines(k + 1, laterOf(s, k), firstOf(s))) out.push_back(std::move(line));
  return out;
}
/* (2.7.5) the preset whose four values a page has, or -1 when one of them was moved on its own (as neuralown::presetOf) */
inline int presetOf(const Settings &s) {
  const auto near = [](float a, float b) { return std::fabs(a - b) < 0.006f; };
  for (int i = 0; i < 5; i++) {
    const neuralown::Preset &p = neuralown::kPresets[i];
    if (near(s.intensity, p.intensity) && near(s.tone, p.tone) && near(s.structure, p.structure) && near(s.skin, p.skin)) return i;
  }
  return -1;
}
/* A profile put over the page, over the DEFAULT look: a key the profile does not say takes its default, so a profile saved before
   the grade existed does not keep the grade of the one worn before it. Whether the page is on and whether it has a section stay.
   `lookOnly` (the plugin's shipped looks): the page's own cost and source settings stay as well: the resolution, the history, the
   far mask and the model */
inline void wear(Settings &s, const neuralown::Lines &profile, bool lookOnly = false) {
  Settings worn;
  worn.enabled = s.enabled, worn.own = s.own;
  worn.compareModel = s.compareModel, worn.compareSwap = s.compareSwap;   /* (2.7.11) the page's */
  take(worn, profile);
  worn.contrast = s.contrast;   /* The page keeps this preference when changing looks. */
  if (lookOnly) {
    worn.modelResolution = s.modelResolution, worn.history = s.history, worn.farMask = s.farMask, worn.model = s.model;
    worn.reuseEdits = s.reuseEdits;
    worn.passFeedback = s.passFeedback;
    worn.passes = s.passes;   /* (2.7.7) the passes are cost too */
    for (int k = 0; k < 3; k++) {
      worn.passScale[k] = s.passScale[k], worn.passIntensity[k] = s.passIntensity[k], worn.passPreset[k] = s.passPreset[k];
      worn.passStyle[k] = s.passStyle[k], worn.passTone[k] = s.passTone[k], worn.passStructure[k] = s.passStructure[k];   /* (3.1) */
    }
  }
  s = worn;
}
inline std::string renderSections(const std::vector<neuralown::Section> &all) {
  std::string out = "# SpatialHub · plugin «neural»: own neural rendering (Efectos › Renderizado neuronal).\n"
                    "# [default] and [appid]: inside a game, read by the layer once a second. [desktop], [video], [viewer] and\n"
                    "# [viewer:appid]: in the viewer, on the finished frame, read by the viewer once a second.\n";
  for (const neuralown::Section &sec : all) {
    out += "\n[" + sec.name + "]\n";
    for (const auto &[k, v] : sec.lines) out += k + " = " + v + "\n";
  }
  return out;
}
/* the file with `s` as that section. The other sections stay as they are (the games' in-game ones among them), and so do the
   lines of this one that this program does not know */
inline std::string withSection(const std::string &text, const std::string &section, const Settings &s) {
  std::vector<neuralown::Section> all = neuralown::sections(text);
  neuralown::Section *mine = nullptr;
  for (neuralown::Section &sec : all)
    if (sec.name == section) mine = &sec;
  if (!mine) {
    all.push_back({section, {}});
    mine = &all.back();
  }
  const auto put = [&](const std::string &k, const std::string &v) {
    for (auto &kv : mine->lines)
      if (kv.first == k) {
        kv.second = v;
        return;
      }
    mine->lines.push_back({k, v});
  };
  put("enabled", s.enabled ? "1" : "0");
  /* (3.1) a later pass's lines after its preset: the ones that change what the preset set go, and come again after it */
  mine->lines.erase(std::remove_if(mine->lines.begin(), mine->lines.end(), [](const auto &kv) {
    return kv.first == kReuseEditsKey || kv.first == "model_interval" || neuralown::laterExtraKey(kv.first);
  }), mine->lines.end());
  for (const auto &[k, v] : look(s)) put(k, v);   /* `preset` before `intensity`: a preset sets it, and the line after may change it */
  {
    /* (2.7.11) the line's other side, only where it was ever chosen. (3.0.32) The look 2.7.11 could put there (`compare_look`, `vs.`
       lines) is dropped: both sides wear the page's (neural_compare.h) */
    bool had[2] = {false, false};
    for (const auto &kv : mine->lines) had[0] = had[0] || kv.first == "compare_model", had[1] = had[1] || kv.first == "compare_swap";
    neuralown::Lines &l = mine->lines;
    l.erase(std::remove_if(l.begin(), l.end(), [](const auto &kv) { return neuralcompare::oldLookKey(kv.first); }), l.end());
    if (!s.compareModel.empty() || had[0]) put("compare_model", s.compareModel);
    if (s.compareSwap || had[1]) put("compare_swap", s.compareSwap ? "1" : "0");
  }
  return renderSections(all);
}
inline Settings read(const std::string &section) {
  std::string t;
  return neuralown::readFile(neuralown::configPath(), &t) ? parse(t, section) : Settings{};
}
/* the section written. (2.7.7) The other screens' sections stay as the user left them: one screen at a time is decided while
   the viewers run (holderOf, below), so a desktop that lent its pass to a video gets it back when the video ends */
inline bool write(const std::string &section, const Settings &s, std::string *err = nullptr) {
  std::string before;
  neuralown::readFile(neuralown::configPath(), &before);
  return neuralown::writeWhole(withSection(before, section, s), err);
}

/* Editing a single preference leaves the look and its inheritance intact. */
inline bool togglePreference(const std::string &section, const char *key, std::string *err = nullptr) {
  if (!viewerSection(section)) return false;
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  bool enabled = false;
  for (const auto &[k, v] : linesOf(text, section))
    if (k == key) enabled = v == "1";
  const char *value = enabled ? "0" : "1";
  std::vector<neuralown::Section> all = neuralown::sections(text);
  auto mine = std::find_if(all.begin(), all.end(), [&](const auto &entry) { return entry.name == section; });
  if (mine == all.end()) {
    all.push_back({section, {{key, value}}});
  } else {
    auto &lines = mine->lines;
    lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const auto &kv) { return kv.first == key; }), lines.end());
    lines.push_back({key, value});
  }
  return neuralown::writeWhole(renderSections(all), err);
}

/* ---- the module ---- */
/* the viewer module a manifest names, if the manifest is this plugin's; empty when it names none (a plugin of before 0.3) */
inline std::string moduleOf(const std::string &manifest) {
  std::string id, module;
  for (const neuralown::Section &sec : neuralown::sections(manifest)) {
    if (sec.name != "default") continue;
    for (const auto &[k, v] : sec.lines) {
      if (k == "id") id = v;
      else if (k == "viewer") module = v;
    }
  }
  return id == neuralown::kId && !module.empty() && module.find('/') == std::string::npos ? module : std::string();
}
/* (2.7.7) whether a plugin version («0.3.1») is at least major.minor.patch */
inline bool versionAtLeast(const std::string &v, int major, int minor, int patch) {
  int a = 0, b = 0, c = 0;
  if (std::sscanf(v.c_str(), "%d.%d.%d", &a, &b, &c) < 2) return false;
  return a != major ? a > major : b != minor ? b > minor : c >= patch;
}
// The viewer identifies the physical output. A wide movie on a standard monitor
// must not enable extra tracking. The in-game layer negotiates its own settings.
inline bool configureWideFocus(std::string &lines, const std::string &version, int wideFollow, bool depth, bool area) {
  int revision = 0;
  if (!versionAtLeast(version, 0, 5, 30) &&
      !(std::sscanf(version.c_str(), "0.5.29.%d", &revision) == 1 && revision >= 3)) return false;
  const bool wide = depth && area && wideFollow >= 0;
  const bool track = wide && wideFollow == neuralfovea::Head;
  lines += track ? "foveated_wide_focus = head\n" : wide ? "foveated_wide_focus = center\n" : "foveated_wide_focus = off\n";
  return track;
}

/* the installed module, or empty: SPATIALHUB_NEURAL_VIEWER names one outright (the tests) */
inline std::string installedModule() {
  if (const char *e = std::getenv("SPATIALHUB_NEURAL_VIEWER"); e && e[0]) return ::access(e, R_OK) == 0 ? std::string(e) : std::string();
  for (const std::string &root : neuralown::pluginRoots()) {
    std::string manifest;
    if (!neuralown::readFile(root + "/plugin.conf", &manifest)) continue;
    const std::string module = moduleOf(manifest);
    if (!module.empty() && ::access((root + "/" + module).c_str(), R_OK) == 0) return root + "/" + module;
  }
  return {};
}
/* Read the manifest beside the selected module so another installation cannot advertise its features. */
inline std::string installedModuleVersion() {
  const std::string module = installedModule();
  const size_t slash = module.rfind('/');
  if (slash == std::string::npos) return {};
  std::string manifest;
  if (!neuralown::readFile(module.substr(0, slash) + "/plugin.conf", &manifest) || moduleOf(manifest) != module.substr(slash + 1)) return {};
  for (const neuralown::Section &sec : neuralown::sections(manifest))
    if (sec.name == "default")
      for (const auto &[k, v] : sec.lines)
        if (k == "version") return v;
  return {};
}

/* (2.7.7) whether the installed module runs several passes (plugin 0.3.1 and later).
   SPATIALHUB_NEURAL_VIEWER_PASSES=0|1 says it outright (the tests) */
inline bool modulePasses() {
  if (const char *e = std::getenv("SPATIALHUB_NEURAL_VIEWER_PASSES"); e && e[0]) return e[0] == '1';
  return versionAtLeast(installedModuleVersion(), 0, 3, 1);
}
/* (2.7.23) whether the installed plugin says where each pass runs while the area is on (`passN_coverage`, plugin 0.4.7).
   SPATIALHUB_NEURAL_PASS_AREAS=0|1 says it outright (the tests) */
inline bool modulePassAreas() {
  if (const char *e = std::getenv("SPATIALHUB_NEURAL_PASS_AREAS"); e && e[0]) return e[0] == '1';
  return versionAtLeast(installedModuleVersion(), 0, 4, 7);
}
inline bool supportsContrast(const std::string &version) { return versionAtLeast(version, 0, 5, 21); }

/* ---- what a running viewer's module says of itself: <state>/neural-viewer-status-<pid> ---- */
/* Gamescope can deliver the game through a window after its plugin hands the neural pass to the viewer. */
inline bool budgetGameOriginals(int capturedContent, bool direct, bool handed) {
  return direct || (capturedContent == Game && handed);
}
/* A GPU sample belongs to the settings and source size of the submitted pass.
   The weave has first claim on a budgeted refresh. Only a new look or size needs a probe. */
struct DirectPassKey {
  uint64_t settings = 0;
  int width = 0, height = 0;
  bool comparing = false;
  int format = 0;
  bool operator==(const DirectPassKey &other) const {
    return settings == other.settings && width == other.width && height == other.height && comparing == other.comparing && format == other.format;
  }
};

/* The game reports its own present rate. A slow display queue must never buy itself
   a larger budget by slowing down the rate at which the viewer takes originals.
   The weave keeps its usual reservation. Explicit placement can spend up to one
   additional game period, capped at two output refreshes and 1/60 s. */
struct OriginalBudget {
  double sourceMs = 0.0, maxPassMs = 0.0, maxAgeMs = 0.0, maxHoldMs = 0.0;
};
inline OriginalBudget originalBudget(double sourceFps, double hz, double weaveMs) {
  if (!(sourceFps > 0.0 && hz > 0.0 && weaveMs > 0.0) || !std::isfinite(sourceFps) || !std::isfinite(hz) || !std::isfinite(weaveMs)) return {};
  const double source = 1000.0 / sourceFps, refresh = 1000.0 / hz;
  const double spare = std::max(0.0, 0.90 * std::min(refresh, source) - weaveMs);
  const double limit = spare + std::min({source, 2.0 * refresh, 1000.0 / 60.0});
  return {source, limit, std::min(50.0, source + refresh), std::min(64.0, std::max(2.0 * source, weaveMs + limit + 2.0 * refresh))};
}

enum class PassAction { Cold, Warm, Edit, Retry, Budget, Stale, Timing, Busy, Loading, Off };
inline const char *word(PassAction a) {
  constexpr const char *names[] = {"cold-probe", "warm-probe", "edit", "retry-probe", "over-budget", "stale-source", "no-timing", "busy", "module-not-ready", "off"};
  return names[static_cast<unsigned>(a)];
}
inline bool submits(PassAction a) {
  return a == PassAction::Cold || a == PassAction::Warm || a == PassAction::Edit || a == PassAction::Retry;
}
/* A visible run of edits ends as a whole. Short stalls leave the transport's
   newest capture available for the next turn; there is no queue of originals. */
struct OriginalTimeline {
  double editedAt = -1.0, retryAt = 0.0;
  bool needsProbe = false;
  bool active() const { return editedAt >= 0.0; }
  void fallback(double now) {
    if (active()) editedAt = -1.0, retryAt = now + 5.0, needsProbe = true;
  }
  bool hold(double now, double maxHoldMs) const {
    return active() && now >= editedAt && (now - editedAt) * 1000.0 < maxHoldMs;
  }
  PassAction admit(PassAction action, double now) const {
    if (!submits(action)) return action;
    if (now < retryAt) return PassAction::Budget;
    return needsProbe && action == PassAction::Edit ? PassAction::Retry : action;
  }
};
struct DirectPassCost {
  DirectPassKey key;
  double ms = 0.0;
  unsigned samples = 0;
  double previousWarmMs = 0.0;
  double sampledAt = 0.0;   /* monotonic seconds */

  void measured(const DirectPassKey &submitted, double elapsedMs, double now) {
    previousWarmMs = key == submitted && samples >= 2 ? ms : 0.0;
    samples = key == submitted ? std::min(samples + 1, 3u) : 1;
    key = submitted, ms = elapsedMs, sampledAt = now;
  }

  PassAction forOriginal(const DirectPassKey &current, const OriginalBudget &budget, double ageMs, double now, bool editing) const {
    if (!(budget.maxPassMs > 0.0)) return PassAction::Timing;
    if (!(ageMs >= 0.0 && ageMs <= budget.maxAgeMs)) return PassAction::Stale;
    if (!(key == current) || !samples) return samples && now - sampledAt < 0.25 ? PassAction::Budget : PassAction::Cold;
    if (!(ms > 0.0 && std::isfinite(ms))) return PassAction::Timing;
    if (ms <= budget.maxPassMs) {
      // Two full warm passes must fit before switching the appearance of the stream.
      return editing || (previousWarmMs > 0.0 && previousWarmMs <= budget.maxPassMs) ? PassAction::Edit : PassAction::Warm;
    }
    // The first successful record also uploads the weights. Probe the next fresh
    // original in isolation; after a warm miss, only one recheck per five seconds.
    const double cooldown = samples == 1 ? 0.25 : 5.0;
    if (now - sampledAt < cooldown) return PassAction::Budget;
    return samples == 1 ? PassAction::Warm : PassAction::Retry;
  }

  bool fits(const DirectPassKey &current, double hz, double weaveMs) const {
    if (!(hz > 0.0 && weaveMs > 0.0)) return false;
    const double spare = 0.90 * (1000.0 / hz) - weaveMs;   /* keep 10% of a refresh for variation */
    return spare > 0.0 && (!(key == current) || (ms > 0.0 && ms < spare));
  }
};

struct Status {
  bool found = false;
  long pid = 0;
  bool capable = true, enabled = false, on[3] = {false, false, false};
  std::string device, content, aside, network, reason, model, training, sourceSize, networkSize, history;
  double networkMs = 0.0, passMs = 0.0, modelResolution = 1.0, lastRan = -1.0, age = 0.0;
  long ran = 0;
  /* (2.7.5) the edit cache: the interval in use, the holds carried, what that cost and the part of the picture it dropped (0..1) */
  int modelInterval = 1;
  long cached = 0;
  double cacheMs = 0.0, cacheDropped = 0.0;
  /* (2.7.7) plugin 0.3.1: how many passes ran and what each took (`pass_ms` is then all of them) */
  int passes = 0;
  double passEachMs[3] = {0.0, 0.0, 0.0};
  /* (2.7.9) plugin 0.4.0's foveation: on, off, standing-down or waiting; the part of the uniform pass's pixels it runs on; where
     its area is (0..1) and what steers it (head direction or position, motion, middle) */
  std::string foveated = "off", foveatedFollow, foveatedHead;
  double foveatedShare = -1.0, foveatedCenter[2] = {0.5, 0.5};
  /* (2.7.9) plugin 0.4.1: the zones now, centre and half size in parts of the picture (the full area, where the fade ends),
     the point the area follows, and each face's box with how much it shows; `zones` false when the module did not say them */
  bool zones = false;
  double foveatedFull[4] = {0, 0, 0, 0}, foveatedOuter[4] = {0, 0, 0, 0}, foveatedPoint[2] = {0.5, 0.5};
  int faceBoxes = 0;
  double faceBox[3][5] = {};
};
inline Status parseStatus(const std::string &text) {
  Status s;
  for (const neuralown::Section &sec : neuralown::sections(text))
    for (const auto &[k, v] : sec.lines) {
      if (k == "pid") s.pid = std::atol(v.c_str()), s.found = s.pid > 0;
      else if (k == "closing" && v == "1") s.found = false;
      else if (k == "capable") s.capable = v == "1";
      else if (k == "enabled") s.enabled = v == "1";
      else if (k == "enabled_desktop") s.on[Desktop] = v == "1";
      else if (k == "enabled_video") s.on[Video] = v == "1";
      else if (k == "enabled_game") s.on[Game] = v == "1";
      else if (k == "device") s.device = v;
      else if (k == "content") s.content = v;
      else if (k == "aside") s.aside = v;
      else if (k == "network") s.network = v;
      else if (k == "reason") s.reason = v;
      else if (k == "model") s.model = v;
      else if (k == "training") s.training = v;
      else if (k == "source_size") s.sourceSize = v;
      else if (k == "network_size") s.networkSize = v;
      else if (k == "history") s.history = v;
      else if (k == "network_ms") s.networkMs = std::atof(v.c_str());
      else if (k == "pass_ms") s.passMs = std::atof(v.c_str());
      else if (k == "model_resolution") s.modelResolution = std::atof(v.c_str());
      else if (k == "last_ran") s.lastRan = std::atof(v.c_str());
      else if (k == "ran") s.ran = std::atol(v.c_str());
      else if (k == "model_interval") s.modelInterval = std::max(1, std::min(4, std::atoi(v.c_str())));
      else if (k == "cached") s.cached = std::atol(v.c_str());
      else if (k == "cache_ms") s.cacheMs = std::atof(v.c_str());
      else if (k == "cache_dropped") s.cacheDropped = std::atof(v.c_str());
      else if (k == "passes") s.passes = std::max(0, std::min(3, std::atoi(v.c_str())));
      else if (k == "pass_each_ms") std::sscanf(v.c_str(), "%lf,%lf,%lf", &s.passEachMs[0], &s.passEachMs[1], &s.passEachMs[2]);
      else if (k == "foveated") s.foveated = v;
      else if (k == "foveated_follow") s.foveatedFollow = v;
      else if (k == "foveated_share") s.foveatedShare = std::atof(v.c_str());
      else if (k == "foveated_head") s.foveatedHead = v;
      else if (k == "foveated_center") std::sscanf(v.c_str(), "%lf %lf", &s.foveatedCenter[0], &s.foveatedCenter[1]);
      else if (k == "foveated_full")
        s.zones = std::sscanf(v.c_str(), "%lf %lf %lf %lf", &s.foveatedFull[0], &s.foveatedFull[1], &s.foveatedFull[2], &s.foveatedFull[3]) == 4;
      else if (k == "foveated_outer") std::sscanf(v.c_str(), "%lf %lf %lf %lf", &s.foveatedOuter[0], &s.foveatedOuter[1], &s.foveatedOuter[2], &s.foveatedOuter[3]);
      else if (k == "foveated_point") std::sscanf(v.c_str(), "%lf %lf", &s.foveatedPoint[0], &s.foveatedPoint[1]);
      else if (k.rfind("face_box", 0) == 0 && s.faceBoxes < 3) {
        double *b = s.faceBox[s.faceBoxes];
        if (std::sscanf(v.c_str(), "%lf %lf %lf %lf %lf", &b[0], &b[1], &b[2], &b[3], &b[4]) == 5) s.faceBoxes++;
      }
    }
  return s;
}
/* the module of the viewer that runs now: the status file written last, if it is fresh (a viewer that closed leaves its file
   behind, with `closing = 1` or simply old). The module writes it at least once a second */
inline Status statusNow(double fresh = 3.0, long onlyPid = 0) {
  Status best;
  const std::string dir = neuralswitch::stateDir();
  DIR *d = ::opendir(dir.c_str());
  if (!d) return best;
  const double now = (double)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() / 1000.0;
  while (const dirent *e = ::readdir(d)) {
    const std::string name = e->d_name;
    if (name.rfind("neural-viewer-status-", 0) != 0 || name.find(".tmp") != std::string::npos) continue;
    if (onlyPid > 0 && name != "neural-viewer-status-" + std::to_string(onlyPid)) continue;
    struct stat st {};
    const std::string path = dir + "/" + name;
    if (::stat(path.c_str(), &st) != 0) continue;
    const double age = now - ((double)st.st_mtim.tv_sec + (double)st.st_mtim.tv_nsec * 1e-9);
    if (age > fresh) continue;
    std::string text;
    if (!neuralown::readFile(path, &text)) continue;
    Status s = parseStatus(text);
    s.age = age;
    if (s.found && (!best.found || s.age < best.age)) best = s;
  }
  ::closedir(d);
  return best;
}

/* ---- never two neural passes on one picture ---- */
/* PURE: who acts inside the game, in the words the module is handed and the menu shows. `plugin`: the layer module's status
   (any game's: on the desktop the game is one more window of the picture); `forge`: what neural_where.h's thread saw of
   Neural Forge (neuralwhere::Who). Empty: nobody, the viewer's pass may act */
inline std::string asideFor(const neuralswitch::Plugin &plugin, int forge) {
  if (plugin.found && plugin.holding) return "ours:" + (plugin.app.empty() ? std::to_string(plugin.pid) : plugin.app);
  if (forge == 2) return "neural-forge";
  return {};
}
/* who acts inside a game now, asked by the viewer for each source frame it is about to edit. Ours is read here, at most ten
   times a second (a folder and a small file); Neural Forge's status is a run of its command line, which a thread of its own
   looks at once a second and only for a game that has its layer in it (neural_where.h). `gamePid`: the game under the
   viewer, or the one that writes its depth; 0 when there is none */
inline std::string inGame(const std::string &gameKey, long gamePid) {
  static std::string kept;
  static double at = -1e9;
  static std::string lastKey;
  static long lastPid = -1;
  const double now = neuralwhere::detail::seconds();
  const bool identityChanged = lastKey != gameKey || lastPid != gamePid;
  if (identityChanged) lastKey = gameKey, lastPid = gamePid;
  if (!identityChanged && now - at < 0.1 && now >= at) return kept;
  at = now;
  if (const char *forced = std::getenv("SPATIALHUB_NEURAL_VIEWER_ASIDE")) return kept = forced;   /* the tests say who */
  const int forge = gamePid > 0 ? (int)neuralwhere::insideNow(gameKey, gamePid) : 0;
  return kept = asideFor(neuralswitch::pluginOf(gameKey, 3.0), forge);
}

/* ---- (2.7.7) one screen at a time, while the viewers run ----
   Rodolfo: «el que tenga el juego se lo queda, sea el que sea; igual el vídeo», «cuando termine, regresa solo», and never on
   by itself for someone who did not turn it on. Each viewer that has the module writes, once a second, a CLAIM: what it shows
   now, on which screen, and whether its user turned the pass on for that (`wants`). Every viewer reads them all and runs the
   pass only if it is the holder; the others are handed `aside = elsewhere:<screen>`. The holder is chosen the same way by
   all of them from the same files, so no one has to tell the others:
     - only claims that want it (a pass the user switched off stays off, and a screen never switched on never gets one);
     - a game or a video before the desktop, wherever it is and wherever the focus is;
     - between two games or videos, the one that has been showing longer: it keeps it until it ends;
     - a viewer that closes takes its claim with it (or leaves it to go stale in three seconds): the next one in this order
       gets the pass back by itself, which is the desktop when the video or the game ends.
   The service reads the same claims to say «Renderizado neuronal: ahora en <pantalla>» when the pass moves (main.cpp). */
struct Claim {
  long pid = 0;
  std::string screen;    /* the screen's key (empty: the 3D monitor) */
  std::string output;    /* its connector, as KWin names it */
  std::string name;      /* what the panel calls it */
  std::string app;       /* the game shown (its Steam id or key), for a game */
  int content = -1;      /* Content, or -1 not known yet */
  bool wants = false;    /* the user's switch for what it shows, on that screen */
  double since = 0.0;    /* when it began showing that content, in seconds of the wall clock */
  std::string viewerPci;  /* actual viewer device, which can differ from the output */
};
// A viewer can be open but idle, playing a movie, or serving a different game.
// Only label the card as active when both the claim and a recent pass agree.
inline bool activeGamePass(const Status &s, const Claim &claim, const std::string &app, const std::string &output) {
  return !app.empty() && claim.app == app && claim.output == output && claim.content == Game && claim.wants &&
         !claim.viewerPci.empty() && claim.pid == s.pid && s.found && s.capable && s.enabled && s.aside.empty() &&
         (s.content == "game" || s.content == kSections[Game]) && s.network == "ready" && s.ran > 0 &&
         s.age >= 0.0 && s.lastRan >= 0.0 && s.age + s.lastRan <= 3.0;
}
inline double wallSeconds() {
  return (double)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() / 1000.0;
}
inline std::string claimPath(long pid) { return neuralswitch::stateDir() + "/neural-viewer-claim-" + std::to_string(pid); }
inline std::string claimText(const Claim &c) {
  char since[32];
  std::snprintf(since, sizeof since, "%.3f", c.since);
  return "pid = " + std::to_string(c.pid) + "\nscreen = " + c.screen + "\noutput = " + c.output + "\nname = " + c.name + "\napp = " + c.app +
         "\ncontent = " + (c.content >= 0 && c.content < 3 ? kSections[c.content] : "none") + "\nwants = " + (c.wants ? "1" : "0") +
         "\nsince = " + since + "\nviewer_pci = " + c.viewerPci + "\n";
}
inline Claim parseClaim(const std::string &text) {
  Claim c;
  for (const neuralown::Section &sec : neuralown::sections(text))
    for (const auto &[k, v] : sec.lines) {
      if (k == "pid") c.pid = std::atol(v.c_str());
      else if (k == "screen") c.screen = v;
      else if (k == "output") c.output = v;
      else if (k == "name") c.name = v;
      else if (k == "app") c.app = v;
      else if (k == "content") c.content = v == kSections[Desktop] ? Desktop : v == kSections[Video] ? Video : v == kSections[Game] ? Game : -1;
      else if (k == "wants") c.wants = v == "1";
      else if (k == "since") c.since = std::atof(v.c_str());
      else if (k == "viewer_pci") c.viewerPci = v;
    }
  return c;
}
/* written whole under another name, then renamed: a reader never sees half of it */
inline bool writeClaim(const Claim &c) {
  const std::string path = claimPath(c.pid), tmp = path + ".tmp";
  FILE *f = std::fopen(tmp.c_str(), "w");
  if (!f) return false;
  const std::string text = claimText(c);
  const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
  if (std::fclose(f) != 0 || !ok) return ::unlink(tmp.c_str()), false;
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}
inline void dropClaim(long pid) { ::unlink(claimPath(pid).c_str()); }
/* the claims of the viewers running now: fresh (written in the last `fresh` seconds) and of a process that is still there */
inline std::vector<Claim> claimsNow(double fresh = 3.0) {
  std::vector<Claim> out;
  const std::string dir = neuralswitch::stateDir();
  DIR *d = ::opendir(dir.c_str());
  if (!d) return out;
  const double now = wallSeconds();
  while (const dirent *e = ::readdir(d)) {
    const std::string name = e->d_name;
    if (name.rfind("neural-viewer-claim-", 0) != 0 || name.find(".tmp") != std::string::npos) continue;
    struct stat st {};
    const std::string path = dir + "/" + name;
    if (::stat(path.c_str(), &st) != 0) continue;
    if (now - ((double)st.st_mtim.tv_sec + (double)st.st_mtim.tv_nsec * 1e-9) > fresh) continue;
    std::string text;
    if (!neuralown::readFile(path, &text)) continue;
    const Claim c = parseClaim(text);
    if (c.pid > 0 && (::kill((pid_t)c.pid, 0) == 0 || errno == EPERM)) out.push_back(c);
  }
  ::closedir(d);
  return out;
}
/* PURE: which viewer runs the pass (its pid), or 0 when no claim wants it. The order is the one above */
inline long holderOf(const std::vector<Claim> &claims) {
  const Claim *best = nullptr;
  const auto rank = [](const Claim &c) { return c.content == Desktop ? 1 : 0; };
  for (const Claim &c : claims) {
    if (!c.wants || c.content < 0 || c.content > 2) continue;
    if (!best || rank(c) < rank(*best) || (rank(c) == rank(*best) && (c.since < best->since || (c.since == best->since && c.pid < best->pid))))
      best = &c;
  }
  return best ? best->pid : 0;
}
inline const Claim *claimOf(const std::vector<Claim> &claims, long pid) {
  for (const Claim &c : claims)
    if (c.pid == pid) return &c;
  return nullptr;
}
/* the claim of the viewer showing on `output` (a connector), if one is */
inline const Claim *claimOn(const std::vector<Claim> &claims, const std::string &output) {
  for (const Claim &c : claims)
    if (!output.empty() && c.output == output) return &c;
  return nullptr;
}
/* the word a viewer that is not the holder hands its module, and what the panel shows of it */
inline constexpr const char *kElsewhere = "elsewhere:";
inline std::string elsewhereFor(const Claim &holder) { return kElsewhere + (holder.name.empty() ? holder.output : holder.name); }

}  // namespace neuralviewer
