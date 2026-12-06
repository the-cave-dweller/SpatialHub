/* neural_compare.h — (2.7.11) two models, or two looks, side by side on the preview's line. Rodolfo: «no puedo poner el modelo
   oficial a la izquierda y el descargado a la derecha, ponme una forma de hacerlo».

   With the panel over a game (or over the viewer's desktop, a video or a game through the viewer) the line the triggers move
   divides the picture: as it came on its left, with the model and the effects on its right. «Comparar con» puts something
   else on its left instead: another installed model, or a look (a profile of the page's own, or one the plugin comes with),
   and «Cambiar de lado» swaps the two models' places. The plugin (0.4.2, src/compare.h there) runs each one only on its
   side of the line, each with its own history: two models cost about 1.25 of one, not 2.

   It is the page's own choice, in its section of the plugin's file (neural_plugin_ctl.h for a game, neural_viewer_host.h for
   the viewer's pages, each per screen there): `compare_model`, or `compare_look` with the look's values as `vs.` lines after
   it, and `compare_swap`. What is here has no files and no interface: the panel and the tests use it. */
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace neuralcompare {

using Lines = std::vector<std::pair<std::string, std::string>>;

/* the keys of a look the other side takes as its own (the plugin's compare.h, cmp::take): what conditions the network and
   what is done to its answer. Not the page's cost (resolution, passes, history) nor where it runs */
inline bool lookKey(const std::string &k) {
  static const char *const kKeys[] = {"preset",        "intensity",      "local_tone",     "local_structure",  "skin_structure", "style",       "grade_shadows",
                                      "grade_contrast", "grade_saturation", "grade_warmth", "color_strength", "exposure",       "auto_mask"};
  for (const char *key : kKeys)
    if (k == key) return true;
  return false;
}
/* a profile's values as the other side's `vs.` lines (without the prefix), in their order; `model` gets the model it names */
inline Lines vsLinesOf(const Lines &profile, std::string *model) {
  Lines out;
  if (model) model->clear();
  for (const auto &[k, v] : profile) {
    if (lookKey(k)) out.push_back({k, v});
    else if (k == "model" && model) *model = v;
  }
  return out;
}

/* the two sides' names, left and right, as the line's signs say them; both empty when nothing is compared (the signs then say
   what they always said). `mine`: the page's model; `other`: what «Comparar con» chose, already named («Original» for none).
   The page's edit is right of the line unless the sides are swapped */
inline void sides(const std::string &mine, const std::string &other, bool chosen, bool swap, std::string *left, std::string *right) {
  left->clear(), right->clear();
  if (!chosen && !swap) return;
  *left = swap ? mine : other;
  *right = swap ? other : mine;
}

}  // namespace neuralcompare
