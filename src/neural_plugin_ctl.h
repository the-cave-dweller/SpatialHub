/* neural_plugin_ctl.h — (2.6.31) SpatialHub's own neural rendering inside the game: whether its plugin is installed, and each
   game's settings for it.

   The plugin is a separate, optional project. SpatialHub's layer loads it inside the game and calls it at DLSS's evaluate
   (capa/neural_plugin.h); nothing of it is in this program. What is here is what the menu and the launcher need, in
   SpatialHub's layout for every plugin (this one's id is «neural»):

       ~/.local/share/spatialhub/plugins/neural/      the plugin's folder (the user's own; or /usr/lib/…, /usr/local/lib/…)
           plugin.conf                                its manifest: id = neural, abi = 1, version, layer = <the module>
           layer.so                                   the module the layer opens
           profiles/<name>.conf                       (2.7.5) the looks it comes with (profilesDir; neural_profiles.h, builtins)
       ~/.config/spatialhub/plugins/neural.conf       its settings, which the layer reads once a second while a game runs

   The settings are lines of `key = value` under `[default]` and under `[<appid>]` for a game's own, which rule over the
   default ones. The layer reads `enabled` and `placement`; the plugin, the rest, line by line from the top: a `preset` sets the
   four values of the network's strength, and a line after it changes one of them (2.7.5: withSection writes them after it):
       enabled = 0 | 1
       placement = auto | before | after | both
                                              auto: before DLSS where the game allows it, after it by itself where it does not
                                              (for example with Ray Reconstruction); before DLSS (on its colour input), after it
                                              (on its output), or both. A section the panel writes new says `auto`
       preset = light | moderate | reference | overdrive | remix
                                              the model's strength: intensity, local tone, local structure and skin
                                              structure together, with Neural Forge's names and numbers so that the two
                                              can be compared side by side (kPresets below; «overkill» reads as overdrive)
       intensity = 0..2                       how much of the model's change reaches the picture; over the preset's own
       local_tone = 0..2                      (2.7.5) how much the model changes the light and contrast of each zone; over the preset's
       local_structure = 0..2                 (2.7.5) how much detail and relief the model adds; over the preset's
       skin_structure = -1 | 0..2             (2.7.5) the structure on skin; -1 follows local_structure
       style = default | natural | cinematic  the model's style, as NVIDIA's network takes it
       auto_mask = 1 | 0                      (2.7.5) the model decides where to act less, as NVIDIA's program does
       exposure = 0.05..20                    (2.7.5) the exposure handed to the network, 1 by default
       color_strength = 0..1                  (2.7.5) how much of the model's change of colour is kept, 1 by default
       grade_shadows, grade_contrast, grade_saturation, grade_warmth = -1..1
                                              (2.7.5) a grade over the picture the model leaves; 0 is none
       compare = off | split                  split: the edit only on one side of the line
       compare_split = 0..1
       compare_side = left | right            (2.7.0) the side of the line the edit is on; left when the line is missing
       debug = tint | insets | identity       the plugin's test pass, which only shows when `network = off` (not exposed)
       model_resolution = 1 | 0.667 | 0.58 | 0.5 | 0.333   (2.7.3) the part of the picture the network works on, Neural Forge's options
       passes = 1..3                          how many times the network runs on each frame
       pass2_scale, pass3_scale = 0..1        the resolution of the second and the third pass; 0 is «as the first»
       pass2_intensity, pass3_intensity = 0..2   the strength of the second and the third pass, 1 by default
       pass2_preset, pass3_preset = first|light|…   (2.7.23) the second and the third pass's own look; `first`: the first's
       history = 1 | 0                        keeps what the network adds steady while the picture moves
       model = official | <name>              (2.7.5) the network's model: the official extraction, or a folder of the user's own under
                                              models/ (neural_models.h); live, a name that cannot run leaves the frames untouched
       compare_model = <name>                 (2.7.5) while the line is in sight, that model's edit on its other side instead of the
                                              untouched picture; empty is off
       compare_look = <name>                  (2.7.11) a look (a profile) on the line's other side instead, written with its values
       vs.<key> = <value>                     as `vs.` lines after it (neural_compare.h); plugin 0.4.2 runs each side on its half
       compare_swap = 1                       (2.7.11) the two sides change places
       model_interval = 1..4                  (2.7.5) the edit cache: the network on one frame of that many, the edit carried along
                                              the motion vectors in between; 1 is every frame
       neural_forge = 1 | 0                   (2.7.2) Neural Forge acts in this game instead (neural_switch.h); not read by the plugin

   Changes reach a running game within a second, except choosing it at all («Dónde corre»), which is part of the game's
   launch (launch_decision.h, ownNeural). No process is started and nothing is downloaded.

   (2.7.0) THE PANEL'S LINE. Rodolfo: «el modo de pantalla dividida con los gatillos sirve bien para los efectos del
   programa, pero para Neural Forge o nuestro modelo no funciona». One line divides everything: with the panel over the game,
   the viewer shows the picture without effects left of its preview line, and the plugin leaves the model out there too.
   While the line is in sight the panel writes where it is to linePath(), when it moves and once a second; the layer in the
   game looks every tenth of a second and hands the plugin `compare = split`, `compare_split` and `compare_side = right` over
   the game's own lines. Not written again for kLineLasts seconds (the panel closed, or died) it stops counting and the game's
   own settings rule again. The settings file is never written for it.

   (2.7.1) THE PREVIEW'S LINE IS THE ONLY COMPARE. Rodolfo, after installing 2.7.0: «no debe haber un slider aparte … para
   neural forge o para nuestro plugin»: the «Comparar» row and its divider are gone from the menu, and with them any way to
   place a permanent split. A `compare = split` that 2.7.0 left in a section would split the picture of that game for good with
   nothing in the menu to turn it off, so the panel reads `compare` as off (it never sets it) and rewrites every such line as
   `compare = off` (settlePermanentCompare, when its page is opened; and a section it writes says `off`). The layer's own
   reading of these keys is not touched: it still hands the plugin `compare = split` from the line, while the panel is open.

   (2.7.5) EVERY VALUE OF THE LOOK. The panel keeps all the keys of the look the plugin reads, so that its page shows them and a profile
   (look) carries them. A profile is worn over the defaults (wear): what it does not say is the default, not what the profile loaded
   before it left. The plugin comes with looks of its own in `profiles/` beside its module (profilesDir), listed after the user's general
   profiles (neural_profiles.h). */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

namespace neuralown {

constexpr const char *kId = "neural";
constexpr const char *kAbi = "1";   /* capa/neural_plugin.h, SHN_ABI_VERSION */

/* the strength presets, in Neural Forge's order and with its numbers (its user guide's table; Reference is NVIDIA's own
   defaults for the network, with the skin following the local structure) */
struct Preset {
  const char *name;
  float intensity, tone, structure, skin;
};
inline constexpr Preset kPresets[5] = {{"light", 0.45f, 0.55f, 0.25f, 0.15f},
                                       {"moderate", 0.70f, 0.80f, 0.55f, 0.40f},
                                       {"reference", 1.00f, 1.00f, 1.00f, -1.0f},
                                       {"overdrive", 1.30f, 1.25f, 1.45f, 1.20f},
                                       {"remix", 1.00f, 0.30f, 0.70f, 0.50f}};
inline constexpr const char *kStyles[3] = {"default", "natural", "cinematic"};
inline int presetNamed(const std::string &v) {
  if (v == "overkill") return 3;   /* said for Overdrive */
  for (int i = 0; i < 5; i++)
    if (v == kPresets[i].name) return i;
  return -1;
}

struct Settings {
  bool enabled = false;
  int placement = 3;          /* 0 before DLSS · 1 after · 2 both · 3 auto (2.7.3: what a section that never was written has) */
  int preset = 2;             /* an index into kPresets */
  float intensity = 1.0f;     /* 0..2 */
  float tone = 1.0f, structure = 1.0f;   /* (2.7.5) local tone and local structure, 0..2: Reference's, as `preset` */
  float skin = -1.0f;         /* (2.7.5) the skin's structure, 0..2; -1 follows the local structure */
  int style = 0;              /* an index into kStyles */
  bool autoMask = true;       /* (2.7.5) */
  float exposure = 1.0f;      /* (2.7.5) 0.05..20 */
  float colorStrength = 1.0f; /* (2.7.5) 0..1 */
  float gradeShadows = 0.0f, gradeContrast = 0.0f, gradeSaturation = 0.0f, gradeWarmth = 0.0f;   /* (2.7.5) -1..1 each, 0 is no grade */
  bool compare = false;       /* what the file says; the panel reads it as off and never sets it (2.7.1, see the header) */
  float split = 0.5f;
  bool editRight = false;     /* (2.7.0) the edit right of the line, the picture as it was on the left */
  std::string debug = "tint";
  /* (2.7.3) the network's own settings, now that it is real (the plugin reads them as they are, within a second) */
  float modelResolution = 1.0f;                 /* the part of the picture the network works on: 1, 0.667, 0.58, 0.5 or 0.333 */
  int passes = 1;                               /* 1..3 */
  float pass2Scale = 0.0f, pass3Scale = 0.0f;   /* 0 = as the first pass; else 0..1 */
  float pass2Intensity = 1.0f, pass3Intensity = 1.0f;   /* 0..2 */
  int pass2Preset = -1, pass3Preset = -1;       /* (2.7.23) a later pass's own look, one of kPresets; -1 = as the first */
  bool history = true;
  std::string model = "official";   /* (2.7.5) `official`, or the folder name of one of the user's own models */
  std::string compareModel;         /* (2.7.5) the model whose edit is on the line's other side; empty: the untouched picture */
  /* (2.7.11) or a look of the page's profiles there (its name and its values as `vs.` lines), and the two sides swapped */
  std::string compareLook;
  std::vector<std::pair<std::string, std::string>> vsLines;
  bool compareSwap = false;
  int modelInterval = 1;            /* (2.7.5) 1..4: the network runs on one frame of this many */
  bool own = false;           /* the game has a section of its own */
  /* (2.7.2) Neural Forge is the one that acts in this game, chosen where both renderers go in (neural_switch.h): the next
     launch puts both in again and Neural Forge starts. `neural_forge = 1`; the layer and the plugin do not read it */
  bool forge = false;
};

inline std::string trimmed(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
inline const char *placementWord(int p) { return p == 1 ? "after" : p == 2 ? "both" : p == 3 ? "auto" : "before"; }
/* the model's resolutions, Neural Forge's own (nfctl::kScales) so that the two tabs offer the same ones */
inline constexpr float kResolutions[5] = {1.0f, 0.667f, 0.58f, 0.5f, 0.333f};
/* the option nearest to a value; what the plugin takes in between is still shown as the nearest */
inline int resolutionOf(float r) {
  int best = 0;
  for (int i = 1; i < 5; i++)
    if (std::fabs(kResolutions[i] - r) < std::fabs(kResolutions[best] - r)) best = i;
  return best;
}

/* ---- the file as text (no file is touched here) ---- */
using Lines = std::vector<std::pair<std::string, std::string>>;
struct Section {
  std::string name;   /* «default», or a game's id */
  Lines lines;
};
/* every section in the file's order; what comes before any `[section]` is «default» */
inline std::vector<Section> sections(const std::string &text) {
  std::vector<Section> out;
  const auto in = [&](const std::string &name) -> Section & {
    for (Section &s : out)
      if (s.name == name) return s;
    out.push_back({name, {}});
    return out.back();
  };
  std::string now = "default";
  std::istringstream f(text);
  std::string line;
  while (std::getline(f, line)) {
    line = trimmed(line);
    if (line.empty() || line[0] == '#') continue;
    if (line[0] == '[' && line.back() == ']') {
      now = trimmed(line.substr(1, line.size() - 2));
      in(now);
      continue;
    }
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    /* (3.0) a comment after the value, as plugin 0.2.0's README wrote them («placement = both   # before | after | both») */
    std::string value = line.substr(eq + 1);
    for (size_t h = value.find('#'); h != std::string::npos; h = value.find('#', h + 1))
      if (h == 0 || value[h - 1] == ' ' || value[h - 1] == '\t') {
        value.erase(h);
        break;
      }
    in(now).lines.push_back({trimmed(line.substr(0, eq)), trimmed(value)});
  }
  return out;
}
inline void take(Settings &s, const Lines &lines) {
  for (const auto &[k, v] : lines) {
    const auto within = [&](float low, float high) { return std::max(low, std::min(high, (float)std::atof(v.c_str()))); };
    const auto unit = [&] { return within(0.0f, 1.0f); };
    const bool yes = !(v == "0" || v == "no" || v == "off" || v.empty());
    if (k == "enabled") s.enabled = yes;
    else if (k == "placement") s.placement = v == "after" ? 1 : v == "both" ? 2 : v == "auto" ? 3 : 0;
    else if (k == "preset" && presetNamed(v) >= 0) {   /* (2.7.5) the four values together, as the plugin takes it */
      s.preset = presetNamed(v);
      const Preset &p = kPresets[s.preset];
      s.intensity = p.intensity, s.tone = p.tone, s.structure = p.structure, s.skin = p.skin;
    } else if (k == "intensity") s.intensity = within(0.0f, 2.0f);
    else if (k == "local_tone") s.tone = within(0.0f, 2.0f);
    else if (k == "local_structure") s.structure = within(0.0f, 2.0f);
    else if (k == "skin_structure") s.skin = std::atof(v.c_str()) < 0.0 ? -1.0f : within(0.0f, 2.0f);
    else if (k == "style") s.style = v == "natural" ? 1 : v == "cinematic" ? 2 : 0;
    else if (k == "auto_mask") s.autoMask = yes;
    else if (k == "exposure") s.exposure = within(0.05f, 20.0f);
    else if (k == "color_strength") s.colorStrength = unit();
    else if (k == "grade_shadows") s.gradeShadows = within(-1.0f, 1.0f);
    else if (k == "grade_contrast") s.gradeContrast = within(-1.0f, 1.0f);
    else if (k == "grade_saturation") s.gradeSaturation = within(-1.0f, 1.0f);
    else if (k == "grade_warmth") s.gradeWarmth = within(-1.0f, 1.0f);
    else if (k == "compare") s.compare = v == "split";
    else if (k == "compare_split") s.split = unit();
    else if (k == "compare_side") s.editRight = v == "right";
    else if (k == "neural_forge") s.forge = v == "1";
    else if (k == "model_resolution") s.modelResolution = std::max(0.25f, std::min(1.0f, (float)std::atof(v.c_str())));
    else if (k == "passes") s.passes = std::max(1, std::min(3, std::atoi(v.c_str())));
    else if (k == "pass2_scale") s.pass2Scale = unit();
    else if (k == "pass3_scale") s.pass3Scale = unit();
    else if (k == "pass2_intensity") s.pass2Intensity = std::max(0.0f, std::min(2.0f, (float)std::atof(v.c_str())));
    else if (k == "pass3_intensity") s.pass3Intensity = std::max(0.0f, std::min(2.0f, (float)std::atof(v.c_str())));
    else if (k == "pass2_preset") s.pass2Preset = presetNamed(v);   /* «first»: -1 */
    else if (k == "pass3_preset") s.pass3Preset = presetNamed(v);
    else if (k == "history") s.history = yes;
    else if (k == "model" && !v.empty()) s.model = v;
    else if (k == "compare_model") s.compareModel = v;
    else if (k == "compare_look") s.compareLook = v, s.vsLines.clear();   /* (2.7.11) its `vs.` lines come after it */
    else if (k.size() > 3 && k.compare(0, 3, "vs.") == 0) s.vsLines.push_back({k.substr(3), v});
    else if (k == "compare_swap") s.compareSwap = yes;
    else if (k == "model_interval") s.modelInterval = std::max(1, std::min(4, std::atoi(v.c_str())));
    else if (k == "debug" && (v == "tint" || v == "insets" || v == "identity")) s.debug = v;
  }
}
/* (2.7.3) a resolution or a scale as the file keeps it: three decimals without the zeros that add nothing («1», «0.667», «0.58») */
inline std::string shortNumber(float v) {
  char b[32];
  std::snprintf(b, sizeof b, "%.3f", (double)v);
  std::string t = b;
  while (!t.empty() && t.back() == '0') t.pop_back();
  if (!t.empty() && t.back() == '.') t.pop_back();
  return t.empty() ? "0" : t;
}
inline std::string twoDecimals(float v) {
  char b[32];
  std::snprintf(b, sizeof b, "%.2f", std::fabs(v) < 0.005f ? 0.0 : (double)v);   /* (2.7.5) a grade just under 0 is «0.00», not «-0.00» */
  return b;
}
/* (2.7.5) the skin's structure: -1 (it follows the local structure) as the plugin's own word for it */
inline std::string skinWord(float skin) { return skin < 0.0f ? std::string("-1") : twoDecimals(skin); }
/* (2.7.5) the preset whose four values a page has, or -1 when one of them was moved on its own (as nfctl::strengthOf) */
inline int presetOf(const Settings &s) {
  const auto near = [](float a, float b) { return std::fabs(a - b) < 0.006f; };
  for (int i = 0; i < 5; i++)
    if (near(s.intensity, kPresets[i].intensity) && near(s.tone, kPresets[i].tone) && near(s.structure, kPresets[i].structure) && near(s.skin, kPresets[i].skin))
      return i;
  return -1;
}
/* a page's look as a named profile carries it (neural_profiles.h): everything but whether it is on. (2.7.3) With the network's
   own settings: the resolution, the passes and their scales and strengths, and the history. (2.7.5) And every value of the look:
   the network's four after the preset, the mask, the exposure, the colour and the grade */
inline Lines look(const Settings &s) {
  Lines out = {{"placement", placementWord(s.placement)},
          {"preset", kPresets[std::max(0, std::min(4, s.preset))].name},
          {"intensity", twoDecimals(s.intensity)},
          {"local_tone", twoDecimals(s.tone)},
          {"local_structure", twoDecimals(s.structure)},
          {"skin_structure", skinWord(s.skin)},
          {"style", kStyles[std::max(0, std::min(2, s.style))]},
          {"auto_mask", s.autoMask ? "1" : "0"},
          {"exposure", twoDecimals(s.exposure)},
          {"color_strength", twoDecimals(s.colorStrength)},
          {"grade_shadows", twoDecimals(s.gradeShadows)},
          {"grade_contrast", twoDecimals(s.gradeContrast)},
          {"grade_saturation", twoDecimals(s.gradeSaturation)},
          {"grade_warmth", twoDecimals(s.gradeWarmth)},
          {"compare", s.compare ? "split" : "off"},
          {"compare_split", twoDecimals(s.split)},
          {"debug", s.debug},
          {"model_resolution", shortNumber(s.modelResolution)},
          {"passes", std::to_string(std::max(1, std::min(3, s.passes)))},
          {"pass2_scale", shortNumber(s.pass2Scale)},
          {"pass3_scale", shortNumber(s.pass3Scale)},
          {"pass2_intensity", twoDecimals(s.pass2Intensity)},
          {"pass3_intensity", twoDecimals(s.pass3Intensity)},
          {"pass2_preset", s.pass2Preset >= 0 && s.pass2Preset < 5 ? kPresets[s.pass2Preset].name : "first"},
          {"pass3_preset", s.pass3Preset >= 0 && s.pass3Preset < 5 ? kPresets[s.pass3Preset].name : "first"},
          {"history", s.history ? "1" : "0"},
          {"model", s.model},
          {"model_interval", std::to_string(std::max(1, std::min(4, s.modelInterval)))}};
  if (!s.compareModel.empty()) out.push_back({"compare_model", s.compareModel});   /* (2.7.5) only when there is one: an empty value is no line */
  return out;
}
/* and put back over what a page has: a profile never switches it on or off. (2.7.5) Over the defaults, not over the page: a key the
   profile does not say takes its default. Without this a profile saved before the grade existed, such as Rodolfo's «SpatialHub», would
   keep the grade of the profile loaded before it. Only what is not the look comes from the page: the switches, where it acts, and the
   compare */
inline void wear(Settings &s, const Lines &profile) {
  Settings worn;
  worn.enabled = s.enabled, worn.own = s.own, worn.forge = s.forge, worn.placement = s.placement;
  worn.compare = s.compare, worn.split = s.split, worn.editRight = s.editRight, worn.debug = s.debug;
  worn.compareModel = s.compareModel;   /* (2.7.5) the line's other side is the page's, unless the profile names one */
  worn.compareLook = s.compareLook, worn.vsLines = s.vsLines, worn.compareSwap = s.compareSwap;   /* (2.7.11) */
  take(worn, profile);
  worn.enabled = s.enabled;
  s = worn;
}

/* a game's settings: the default lines and then its own. `app` empty: the default ones */
inline Settings parse(const std::string &text, const std::string &app) {
  Settings s;
  const std::vector<Section> all = sections(text);
  for (const Section &sec : all)
    if (sec.name == "default") take(s, sec.lines);
  for (const Section &sec : all)
    if (!app.empty() && sec.name == app) take(s, sec.lines), s.own = true;
  return s;
}
/* the file with `s` as the section of `app` (empty: the default one). The other sections stay, and so do the lines of that
   section this program does not know */
inline std::string withSection(const std::string &text, const std::string &app, const Settings &s) {
  std::vector<Section> all = sections(text);
  const std::string name = app.empty() ? "default" : app;
  Section *mine = nullptr;
  for (Section &sec : all)
    if (sec.name == name) mine = &sec;
  if (!mine) {
    all.push_back({name, {}});
    mine = &all.back();
  }
  /* (2.7.5) the plugin reads the section from the top, and its `preset` sets the network's four values: one of them above it (a file
     edited by hand, or a section without a `preset` yet, which `put` adds at its end) would be undone by it. Those lines go, and are
     written again below it */
  {
    Lines &l = mine->lines;
    const auto preset = std::find_if(l.begin(), l.end(), [](const auto &kv) { return kv.first == "preset"; });
    const auto network = [](const auto &kv) {
      return kv.first == "intensity" || kv.first == "local_tone" || kv.first == "local_structure" || kv.first == "skin_structure";
    };
    l.erase(std::remove_if(l.begin(), preset, network), preset);
  }
  char num[32];
  const auto put = [&](const char *k, const std::string &v) {
    for (auto &kv : mine->lines)
      if (kv.first == k) {
        kv.second = v;
        return;
      }
    mine->lines.push_back({k, v});
  };
  put("enabled", s.enabled ? "1" : "0");
  put("placement", placementWord(s.placement));
  put("preset", kPresets[std::max(0, std::min(4, s.preset))].name);   /* before `intensity`: a preset sets it, and the line after may change it */
  std::snprintf(num, sizeof num, "%.2f", (double)s.intensity);
  put("intensity", num);
  put("local_tone", twoDecimals(s.tone));   /* (2.7.5) the rest of the look, as `look` carries it */
  put("local_structure", twoDecimals(s.structure));
  put("skin_structure", skinWord(s.skin));
  put("style", kStyles[std::max(0, std::min(2, s.style))]);
  put("auto_mask", s.autoMask ? "1" : "0");
  put("exposure", twoDecimals(s.exposure));
  put("color_strength", twoDecimals(s.colorStrength));
  put("grade_shadows", twoDecimals(s.gradeShadows));
  put("grade_contrast", twoDecimals(s.gradeContrast));
  put("grade_saturation", twoDecimals(s.gradeSaturation));
  put("grade_warmth", twoDecimals(s.gradeWarmth));
  put("compare", s.compare ? "split" : "off");
  std::snprintf(num, sizeof num, "%.2f", (double)s.split);
  put("compare_split", num);
  if (s.editRight) put("compare_side", "right");
  else
    for (auto &kv : mine->lines)
      if (kv.first == "compare_side") kv.second = "left";
  put("debug", s.debug);
  /* (2.7.3) the network's own settings */
  put("model_resolution", shortNumber(s.modelResolution));
  put("passes", std::to_string(std::max(1, std::min(3, s.passes))));
  put("pass2_scale", shortNumber(s.pass2Scale));
  put("pass3_scale", shortNumber(s.pass3Scale));
  put("pass2_intensity", twoDecimals(s.pass2Intensity));
  put("pass3_intensity", twoDecimals(s.pass3Intensity));
  put("pass2_preset", s.pass2Preset >= 0 && s.pass2Preset < 5 ? kPresets[s.pass2Preset].name : "first");   /* (2.7.23) */
  put("pass3_preset", s.pass3Preset >= 0 && s.pass3Preset < 5 ? kPresets[s.pass3Preset].name : "first");
  put("history", s.history ? "1" : "0");
  /* (2.7.5) the model, and the edit cache; the compare model only where it was ever chosen */
  put("model", s.model.empty() ? "official" : s.model);
  put("model_interval", std::to_string(std::max(1, std::min(4, s.modelInterval))));
  {
    bool hadCompare = false;
    for (const auto &kv : mine->lines) hadCompare = hadCompare || kv.first == "compare_model";
    if (!s.compareModel.empty() || hadCompare) put("compare_model", s.compareModel);
    /* (2.7.11) a look on the other side: its name, then its values as `vs.` lines (written again whole); and the swap */
    bool hadLook = false, hadSwap = false;
    for (const auto &kv : mine->lines) hadLook = hadLook || kv.first == "compare_look", hadSwap = hadSwap || kv.first == "compare_swap";
    Lines &l = mine->lines;
    l.erase(std::remove_if(l.begin(), l.end(), [](const auto &kv) { return kv.first.rfind("vs.", 0) == 0; }), l.end());
    if (!s.compareLook.empty() || hadLook) put("compare_look", s.compareLook);
    if (!s.compareLook.empty())
      for (const auto &[k, v] : s.vsLines) l.push_back({"vs." + k, v});
    if (s.compareSwap || hadSwap) put("compare_swap", s.compareSwap ? "1" : "0");
  }
  /* written only where it was ever chosen, so that a game that never switched keeps its section as it was */
  bool hadForge = false;
  for (const auto &kv : mine->lines) hadForge = hadForge || kv.first == "neural_forge";
  if (s.forge || hadForge) put("neural_forge", s.forge ? "1" : "0");
  std::string out = "# SpatialHub · plugin «neural»: own neural rendering inside the game (Efectos › Renderizado neuronal).\n"
                    "# [default] holds for every game; [appid] is a game's own. Read by the layer once a second.\n";
  for (const Section &sec : all) {
    out += "\n[" + sec.name + "]\n";
    for (const auto &[k, v] : sec.lines) out += k + " = " + v + "\n";
  }
  return out;
}

/* ---- where things are ---- */
inline std::string homeDir(const char *xdg, const char *under) {
  const char *x = std::getenv(xdg);
  if (x && x[0] == '/') return x;
  const char *h = std::getenv("HOME");
  return std::string(h ? h : "") + under;
}
inline std::string configPath() { return homeDir("XDG_CONFIG_HOME", "/.config") + "/spatialhub/plugins/" + kId + ".conf"; }
/* the plugin's folders, outside Steam's container, in the order the layer looks */
inline std::vector<std::string> pluginRoots() {
  return {homeDir("XDG_DATA_HOME", "/.local/share") + "/spatialhub/plugins/" + kId, std::string("/usr/lib/spatialhub/plugins/") + kId,
          std::string("/usr/local/lib/spatialhub/plugins/") + kId};
}
inline bool readFile(const std::string &path, std::string *out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}
/* the module a manifest names, if the manifest is this plugin's and of this interface's version; else empty */
inline std::string moduleOf(const std::string &manifest) {
  std::string id, abi, module = "layer.so";
  for (const Section &sec : sections(manifest)) {
    if (sec.name != "default") continue;
    for (const auto &[k, v] : sec.lines) {
      if (k == "id") id = v;
      else if (k == "abi") abi = v;
      else if (k == "layer") module = v;
    }
  }
  return id == kId && abi == kAbi && !module.empty() && module.find('/') == std::string::npos ? module : std::string();
}
/* the installed plugin's module, or empty: SPATIALHUB_NEURAL_PLUGIN names one outright, as for the layer */
inline std::string installedLibrary() {
  if (const char *e = std::getenv("SPATIALHUB_NEURAL_PLUGIN"); e && e[0] && ::access(e, R_OK) == 0) return e;
  for (const std::string &root : pluginRoots()) {
    std::string manifest;
    if (!readFile(root + "/plugin.conf", &manifest)) continue;
    const std::string module = moduleOf(manifest);
    if (!module.empty() && ::access((root + "/" + module).c_str(), R_OK) == 0) return root + "/" + module;
  }
  return {};
}
/* (2.7.5) the folder of the looks the plugin comes with, `profiles` beside its module; empty when no plugin is installed */
inline std::string profilesDir() {
  const std::string module = installedLibrary();
  if (module.empty()) return {};
  const size_t slash = module.rfind('/');
  return (slash == std::string::npos ? std::string(".") : module.substr(0, slash)) + "/profiles";
}

/* (2.7.0) how to get the plugin, for the menu's row while it is not installed. (2.7.5) its public repository's one-line installer:
   the prebuilt release, checked against its SHA-256, into the user's plugin folder, and the model looked for. For one user; no
   root, nothing of the system is touched */
inline constexpr const char *kInstallCommand =
    "curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh | sh";

/* ---- (2.7.0) the panel's preview line over the running game (the header says how it goes) ---- */
inline constexpr double kLineLasts = 2.5;   /* seconds a written line counts for; the panel writes it again every second */
/* in the layer's own folder under /tmp, which Steam's container shares with the desktop (its runtime folder is not shared) */
inline std::string linePath() {
  if (const char *e = std::getenv("SPATIALHUB_NEURAL_LINE"); e && e[0]) return e;   /* another file, for the tests: no running game reads it */
  return "/tmp/odysseyvk-capa-" + std::to_string((long)::getuid()) + "/neural-line";
}
/* what the file says: where the line is, in parts of the picture's width */
inline std::string lineText(float split) {
  char b[32];
  std::snprintf(b, sizeof b, "%.4f\n", (double)std::max(0.0f, std::min(1.0f, split)));
  return b;
}
inline bool parseLine(const std::string &text, float *split) {
  char *end = nullptr;
  const float v = std::strtof(text.c_str(), &end);
  if (end == text.c_str() || !(v >= 0.0f && v <= 1.0f)) return false;
  *split = v;
  return true;
}
/* written whole and renamed into place: the layer never reads half of it */
inline bool writeLine(float split) {
  const std::string path = linePath(), dir = path.substr(0, path.rfind('/')), tmp = path + ".tmp";
  ::mkdir(dir.c_str(), 0700);
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << lineText(split);
    if (!f) return false;
  }
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}
inline void dropLine() { ::unlink(linePath().c_str()); }

/* a game's settings (`app` empty: the default ones); off without a file */
inline Settings read(const std::string &app) {
  std::string t;
  return readFile(configPath(), &t) ? parse(t, app) : Settings{};
}
/* the file as `text`, written whole and renamed into place: the layer never reads half a file */
inline bool writeWhole(const std::string &text, std::string *err = nullptr) {
  const std::string path = configPath(), tmp = path + ".tmp", dir = path.substr(0, path.rfind('/'));
  for (size_t i = 1; i <= dir.size(); i++)
    if (i == dir.size() || dir[i] == '/') ::mkdir(dir.substr(0, i).c_str(), 0755);
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << text;
    if (!f) {
      if (err) *err = "could not write " + tmp;
      return false;
    }
  }
  if (std::rename(tmp.c_str(), path.c_str()) != 0) {
    if (err) *err = "could not replace " + path;
    return false;
  }
  return true;
}
inline bool write(const std::string &app, const Settings &s, std::string *err = nullptr) {
  std::string before;
  readFile(configPath(), &before);
  return writeWhole(withSection(before, app, s), err);
}

/* (2.7.1) does any section of the file ask for a permanent compare (`compare = split`)? See the header */
inline bool holdsPermanentCompare(const std::string &text) {
  for (const Section &sec : sections(text))
    for (const auto &[k, v] : sec.lines)
      if (k == "compare" && v == "split") return true;
  return false;
}
/* the file with every `compare = split` line as `compare = off`; everything else, comments and spacing included, as it was */
inline std::string withoutPermanentCompare(const std::string &text) {
  std::string out;
  std::istringstream f(text);
  std::string line;
  while (std::getline(f, line)) {
    const std::string t = trimmed(line);
    const size_t eq = t.find('=');
    const bool permanent = !t.empty() && t[0] != '#' && eq != std::string::npos && trimmed(t.substr(0, eq)) == "compare" && trimmed(t.substr(eq + 1)) == "split";
    out += permanent ? std::string("compare = off") : line;
    out += '\n';
  }
  return out;
}
/* The panel takes the permanent compare off the settings file, whatever section holds it: true when the file was rewritten.
   Not a write at all when there is nothing to take off */
inline bool settlePermanentCompare(std::string *err = nullptr) {
  std::string text;
  if (!readFile(configPath(), &text) || !holdsPermanentCompare(text)) return false;
  return writeWhole(withoutPermanentCompare(text), err);
}

}  // namespace neuralown
