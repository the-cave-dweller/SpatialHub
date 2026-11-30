/* prueba_ordenes.cpp — (v1.38) every word order the viewer looks for (palabras.find("...") in src/vkview.cpp) has to be in the
   list of src/ajuste.cpp: one that is missing is read as a number and never arrives. Run it from the repository root.

   build and use:
     g++ -O1 -std=c++17 -Isrc tools/prueba_ordenes.cpp src/ajuste.cpp src/util.cpp -o /tmp/ordenes && /tmp/ordenes
*/
#include <cstdio>
#include <fstream>
#include <regex>
#include <sstream>

#include "ajuste.h"

int main() {
  std::ifstream f("src/vkview.cpp");
  std::stringstream s;
  s << f.rdbuf();
  const std::string t = s.str();
  const std::regex re("palabras\\.find\\(\"([a-z0-9_]+)\"\\)");
  int seen = 0, missing = 0;
  for (std::sregex_iterator i(t.begin(), t.end(), re), e; i != e; ++i, ++seen)
    if (!ajuste::esPalabra((*i)[1])) std::printf("missing in esOrdenTexto: %s\n", (*i)[1].str().c_str()), missing++;
  std::printf("%d orders, %d missing\n", seen, missing);
  return seen > 0 && missing == 0 ? 0 : 1;
}
