/* anticheat.h — (v1.18) the anticheat of each Steam game (see capa/anticheat.h, which is what recognises it).
   Rodolfo: «los juegos con dlss que tienen anticheat deberían usar una alternativa para la profundidad y que no se
   detecte». OdysseyVK's layer does not enter those games (integ::efectivo takes ODYSSEYVK=1 away) and the depth comes from
   the network, from the outside. Here, from an appid to its folder and to Steam's cache. To test it alone:
   tools/prueba_anticheat.cpp */
#pragma once

#include <string>

namespace anticheat {

/* that Steam game's anticheat: «EasyAntiCheat», «BattlEye», «VAC»... or empty if none is seen (or it is not an installed
   game). It is cached until its appmanifest (Steam rewrites it when updating the game) or Steam's cache changes */
std::string deJuego(const std::string &appid);
// Optional Are We Anti-Cheat Yet index, used for the effects shield's automatic setting.
bool listedByCatalog(const std::string &appid);
bool refreshCatalog(std::string *err);
/* an installed game's folder (steamapps/common/<installdir> of its library), or empty */
std::string carpetaDeJuego(const std::string &appid);

}  // namespace anticheat
