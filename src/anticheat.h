/* anticheat.h — (v1.18) the anticheat of each Steam game (see capa/anticheat.h, which is what recognises it).
   Rodolfo: «los juegos con dlss que tienen anticheat deberían usar una alternativa para la profundidad y que no se
   detecte». OdysseyVK's layer does not enter those games (integ::efectivo takes ODYSSEYVK=1 away) and the depth comes from
   the network, from the outside. Here, from an appid to its folder and to Steam's cache. To test it alone:
   tools/prueba_anticheat.cpp */
#pragma once

#include "../capa/anticheat.h"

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
/* (Windows port, M-A) the one question the viewer asks about a Steam game: may its frames come from inside the game (the DirectX
   hook, the Vulkan layer)? No when it carries an anticheat (its folder, VAC, the catalog) or SPATIALHUB_DX=0 asks for
   capture. It is the core's hookAllowed (capa/anticheat.h), the one the launcher and the hook ask on Windows, fed with this
   platform's Steam folder and catalog file; with an `exe` (UTF-8) it also looks at the executable's own layout */
Verdict hookAllowed(const std::string &appid, const std::string &exe = std::string());

}  // namespace anticheat
