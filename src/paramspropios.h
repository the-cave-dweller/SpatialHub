/* paramspropios.h — (v1.18) the parameters the user adds to Integrations.
   Rodolfo: «añade tambien un boton de deteccion de integraciones que note si algun programa extra añade parametros y deja
   que el usuario lo añada de un listado, y si no les agrada que los quiten de esa lista, que solo puedan quitar los que
   ellos añadan, tambien que deje añadir personalizados».
   Each one is a `VARIABLE=value` piece. The list (those added, detected or typed by hand) lives in
   ~/.config/odysseyvk/integraciones-propias, one per line. When on, the piece goes in «Otros parametros» (`otros`) of the
   settings for all or for one game, which the Steam line already knows how to write and read: there are no new keys in
   integraciones.conf, nor anything the line could not carry. Here, only what touches neither Steam nor the panel, to test
   it alone: tools/prueba_params.cpp */
#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace paramspropios {

/* the pieces of an «otros», split by spaces (what is inside double quotes is not split) */
inline std::vector<std::string> piezas(const std::string &otros) {
  std::vector<std::string> v;
  std::string p;
  bool comillas = false;
  for (char c : otros) {
    if (c == '"') comillas = !comillas;
    if (!comillas && std::isspace((unsigned char)c)) {
      if (!p.empty()) v.push_back(p), p.clear();
    } else {
      p.push_back(c);
    }
  }
  if (!p.empty()) v.push_back(p);
  return v;
}

/* a piece's variable: what comes before the = */
inline std::string variableDe(const std::string &pieza) { return pieza.substr(0, pieza.find('=')); }

/* a piece that can be carried: VARIABLE=value, the variable with letters, digits and _ (not starting with a digit) and the
   value without spaces or anything the Steam line cannot read (; | & < > $ ` quotes, parentheses). What does not pass is
   not added */
inline bool valida(const std::string &pieza) {
  const size_t ig = pieza.find('=');
  if (ig == std::string::npos || ig == 0 || ig + 1 >= pieza.size() || pieza.size() > 200) return false;
  if (std::isdigit((unsigned char)pieza[0])) return false;
  for (size_t i = 0; i < ig; i++)
    if (!(std::isalnum((unsigned char)pieza[i]) || pieza[i] == '_')) return false;
  for (size_t i = ig + 1; i < pieza.size(); i++) {
    const unsigned char c = (unsigned char)pieza[i];
    if (!(std::isalnum(c) || std::string("_.,:/@%+=-").find((char)c) != std::string::npos)) return false;
  }
  return true;
}

/* it is set in that «otros» (the whole piece, not just its variable) */
inline bool puesta(const std::string &otros, const std::string &pieza) {
  const std::vector<std::string> v = piezas(otros);
  return std::find(v.begin(), v.end(), pieza) != v.end();
}

/* the «otros» with the piece set or removed. Setting it first removes any other of the same variable (FOO=1 and FOO=2 do
   not go together); the rest keeps its order */
inline std::string con(const std::string &otros, const std::string &pieza, bool si) {
  std::string r;
  const std::string var = variableDe(pieza);
  for (const std::string &p : piezas(otros)) {
    if (p == pieza || (si && variableDe(p) == var)) continue;
    r += (r.empty() ? "" : " ") + p;
  }
  if (si) r += (r.empty() ? "" : " ") + pieza;
  return r;
}

/* the user's list, from its text (one line per piece; what is invalid or repeated is dropped) and to its text */
inline std::vector<std::string> deTexto(const std::string &t) {
  std::vector<std::string> v;
  size_t i = 0;
  while (i <= t.size()) {
    const size_t f = std::min(t.find('\n', i), t.size());
    std::string l = t.substr(i, f - i);
    while (!l.empty() && std::isspace((unsigned char)l.back())) l.pop_back();
    while (!l.empty() && std::isspace((unsigned char)l.front())) l.erase(l.begin());
    if (!l.empty() && l[0] != '#' && valida(l) && std::find(v.begin(), v.end(), l) == v.end()) v.push_back(l);
    i = f + 1;
  }
  return v;
}
inline std::string aTexto(const std::vector<std::string> &v) {
  std::string t = "# OdysseyVK: los parametros que añadiste en Integraciones (una pieza VARIABLE=valor por renglon)\n";
  for (const std::string &p : v) t += p + "\n";
  return t;
}

}  // namespace paramspropios
