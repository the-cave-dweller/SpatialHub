/* hdr_eyes.h — (v1.82) which 3D monitors «HDR sin mezclar los ojos» is for. With the screen in HDR the desktop mixes the three channels after the
   weave and one eye's black turns reddish (native_out.frag); whether converting before it helps depends on what the monitor does with the
   colours it gets. Rodolfo: «la opcion del hdr sin mezclar los ojos solo puede aplicar a monitores 3d que tengan el mismo problema, para que no
   la muestres a los demas», and «hazles una prueba visual ahi mismo para saber si si, como me la hiciste».

   The table says it of those it was seen on; of the others, what whoever looks at it answered in the test (`spatialhub screentest hdr`, from
   Ajustes), kept for each monitor in ~/.config/spatialhub/hdr-ojos: a line with its key (pantallas::keyOf) and si or no. Alone:
   tools/prueba_hdr_eyes.cpp */
#pragma once

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "pantallas.h"
#include "util.h"

namespace hdreyes {

enum class Mixes { Unknown, Yes, No };

constexpr double kSplit = 0.64;   /* the test's two sides: 1 on the left, as the desktop does it; 2 on the right, converted before. Out of the panel's column */

inline std::map<std::string, bool> told() {
  std::map<std::string, bool> out;
  std::ifstream f(rutaConfigOdyssey("hdr-ojos"));
  for (std::string key, said; f >> key >> said;)
    if (said == "si" || said == "no") out[key] = said == "si";
  return out;
}
inline bool tell(const std::string &key, bool mixes) {
  if (key.empty() || key.find_first_of(" \t\n") != std::string::npos) return false;
  std::map<std::string, bool> all = told();
  all[key] = mixes;
  std::error_code ec;
  const std::string path = rutaConfigOdyssey("hdr-ojos");
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
  std::ofstream f(path);
  for (const auto &one : all) f << one.first << (one.second ? " si\n" : " no\n");
  f.flush();
  return (bool)f;
}
/* of a screen without 3D, never; of the table's, what it says; of another 3D one, what was answered on it */
inline Mixes of(const std::string &connector, const std::vector<pantallas::Pantalla> &v) {
  for (const pantallas::Pantalla &p : v) {
    if (p.conector != connector) continue;
    if (p.clase != pantallas::Con3D) return Mixes::No;
    if (p.row && p.row->hdrMixesEyes) return Mixes::Yes;
    const std::map<std::string, bool> said = told();
    const auto it = said.find(pantallas::keyOf(connector, v));
    return it == said.end() ? Mixes::Unknown : it->second ? Mixes::Yes : Mixes::No;
  }
  return Mixes::No;
}
/* the 3D monitor a session goes to: one of those connected has it */
inline bool here(const std::vector<pantallas::Pantalla> &v = pantallas::lista()) {
  for (const pantallas::Pantalla &p : v)
    if (of(p.conector, v) == Mixes::Yes) return true;
  return false;
}

}  // namespace hdreyes
