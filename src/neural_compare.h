/* neural_compare.h — (2.7.11) two models side by side on the preview's line. Rodolfo: «no puedo poner el modelo oficial a la
   izquierda y el descargado a la derecha, ponme una forma de hacerlo».

   With the panel over a game (or over the viewer's desktop, a video or a game through the viewer) the line the triggers move
   divides the picture: as it came on its left, with the model and the effects on its right. «Comparar con» puts another
   installed model on its left instead, and «Cambiar de lado» swaps the two models' places. The plugin (0.4.2, src/compare.h
   there) runs each one only on its side of the line, each with its own history: two models cost about 1.25 of one, not 2.

   (3.0.32) Models only. Rodolfo: «el comparador de modelo no debe decir "sin efectos", solo el nombre del modelo, y ambos deben
   tener los mismos efectos; también debe solo ofrecer modelos en el selector, eso de "Intenso" y otras cosas no». 2.7.11 also
   offered looks (`compare_look` with its values as `vs.` lines) and kept the effects right of the line; now both sides carry
   the page's look, passes and effects, so that only the model differs, and each sign is the model's name. The old keys are
   dropped from the file when a page is written again; plugin 0.5.9 ignores them.

   It is the page's own choice, in its section of the plugin's file (neural_plugin_ctl.h for a game, neural_viewer_host.h for
   the viewer's pages, each per screen there): `compare_model` and `compare_swap`. What is here has no files and no interface:
   the panel and the tests use it. */
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace neuralcompare {

/* the keys 2.7.11 wrote for a look on the other side; dropped wherever a page is written again */
inline bool oldLookKey(const std::string &k) { return k == "compare_look" || k.rfind("vs.", 0) == 0; }

/* whether the line compares two models: another one is chosen than the page's own (the Re-Detailer, 3.1.2's default, when empty) */
inline bool comparing(const std::string &model, const std::string &compareModel) {
  const std::string mine = model.empty() ? std::string("neural-re-detailer") : model;
  return !compareModel.empty() && compareModel != mine;
}

/* the curated models' names SpatialHub knows before the plugin's index is read (plugin_catalog.h, essentials) */
inline const std::vector<std::pair<std::string, std::string>> kKnownTitles = {{"neural-re-detailer", "Neural Re-Detailer"}};

/* a model's name as people read it: `official` is `officialName` (the panel's «Oficial (DLSS)»), a downloaded one the name its
   entry in the curated list gives (`known`: id and name), and one of the user's own its folder's name */
inline std::string title(const std::string &model, const std::string &officialName, const std::vector<std::pair<std::string, std::string>> &known) {
  if (model == "official") return officialName;
  if (model.empty()) return title("neural-re-detailer", officialName, known);
  for (const auto &[id, name] : known)
    if (id == model && !name.empty()) return name;
  return model;
}

/* the two sides' names, left and right, as the line's signs say them; both empty when nothing is compared (the signs then say
   what they always said). `mine`: the page's model; `other`: what «Comparar con» chose, already named («Original» for none).
   The page's model is right of the line unless the sides are swapped */
inline void sides(const std::string &mine, const std::string &other, bool chosen, bool swap, std::string *left, std::string *right) {
  left->clear(), right->clear();
  if (!chosen && !swap) return;
  *left = swap ? mine : other;
  *right = swap ? other : mine;
}

}  // namespace neuralcompare
