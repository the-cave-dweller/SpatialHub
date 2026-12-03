/* anticheat.h — (v1.18) knowing whether a game carries anticheat, so as not to put anything of ours inside it.
   Rodolfo: «los juegos con dlss que tienen anticheat deberían usar una alternativa para la profundidad y que no se
   detecte».

   The Vulkan layer (spatialhub_layer.cpp) reads the depth buffer INSIDE the game's process, which is exactly what a
   see-through-walls cheat does: an anticheat does not care what it is used for. So in a game with anticheat the layer does
   not go in: its Steam line comes out without ODYSSEYVK=1 (integraciones.cpp: `efectivo`), and if it is loaded anyway (a
   line written by hand, the variable set for the whole desktop) it stays inert: it hooks nothing, requests no extensions
   and opens no shared memory. The depth of the 3D and of the effects then comes from the network, on the image the viewer
   captures from the screen: all outside the game. Nothing is hidden from anybody here; nothing of ours is left inside the
   game to be found.

   How it is known, without internet:
     - by its files: EasyAntiCheat, BattlEye and the others leave their folder or their launcher in the game's;
     - VAC leaves no files: Steam's cache says it (appcache/appinfo.vdf), which keeps each game's store categories; number 8
       is «Valve Anti-Cheat». MEASURED on 28 Nov in Rodolfo's (11 MB, format 0x07564429): 3820 applications, 112 with
       category 8 (Counter-Strike 2, Team Fortress 2, Dota 2...); of the 12 games installed there, none with anticheat files.
   Only headers and the C++ library: it is used by the layer (inside the game) and the program (src/anticheat.cpp). */
#pragma once

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace anticheat {

/* the anticheat the name of a game's file or folder gives away, or nullptr. Plain «anticheat» is that of a name that says
   so without being one of the known ones */
inline const char *deNombre(const std::string &nombre) {
  std::string n = nombre;
  for (char &c : n) c = (char)std::tolower((unsigned char)c);
  auto empieza = [&](const char *p) { return n.rfind(p, 0) == 0; };
  auto acaba = [&](const char *p) { return n.size() >= std::strlen(p) && n.compare(n.size() - std::strlen(p), std::string::npos, p) == 0; };
  if (empieza("easyanticheat") || n == "start_protected_game.exe") return "EasyAntiCheat";
  if (n == "battleye" || empieza("beservice") || empieza("beclient") || empieza("bedaisy")) return "BattlEye";
  if (empieza("eaanticheat")) return "EA AntiCheat";
  if (empieza("gameguard") || n == "nprotect" || empieza("npggnt")) return "nProtect GameGuard";
  if (empieza("xigncode") || empieza("xhunter") || acaba(".xem")) return "XIGNCODE3";
  if (empieza("pnkbstr") || n == "punkbuster") return "PunkBuster";
  if (empieza("anticheatexpert") || empieza("ace-base")) return "Anti-Cheat Expert";
  if (empieza("denuvo-anti-cheat") || empieza("denuvo anti-cheat")) return "Denuvo Anti-Cheat";
  if (empieza("mhyprot") || empieza("hoyokprotect")) return "mhyprot";
  if (empieza("blackcipher")) return "Nexon Game Security";
  if (n == "equ8") return "EQU8";
  if (n.find("anticheat") != std::string::npos || n.find("anti-cheat") != std::string::npos || n.find("anti_cheat") != std::string::npos)
    return "anticheat";
  return nullptr;
}

/* looks at a game's folder (up to `niveles` folders deep and `tope` names: anticheats are at the top, next to the
   executable): the name of the first known one; if there is only a name that says so, «anticheat»; empty if nothing. It
   follows no links and opens no files: it only reads names */
inline std::string enCarpeta(const std::string &dir, int niveles = 4, long tope = 30000) {
  std::error_code ec;
  if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return {};
  std::string generico;
  long vistos = 0;
  for (std::filesystem::recursive_directory_iterator it(dir, std::filesystem::directory_options::skip_permission_denied, ec), fin;
       !ec && it != fin; it.increment(ec)) {
    if (++vistos > tope) break;
    if (it.depth() + 1 >= niveles && it->is_directory(ec)) it.disable_recursion_pending();
    const char *a = deNombre(it->path().filename().string());
    if (!a) continue;
    if (std::strcmp(a, "anticheat") != 0) return a;
    generico = a;
  }
  return generico;
}

/* ---- VAC: the store's category 8, in Steam's cache (appinfo.vdf, binary) ----
   The header: a number that says the format (0x07564427, 28 or 29) and the universe; since 29, where the string table starts
   (the keys go as their index in it; before, as text). Then, one entry per application: appid, size and, after 40 bytes of
   its dates and hashes (60 since 28), its tree of keys and values:
     0 = an object (up to an 8) · 1 = text · 2 = 32-bit integer · 3 = real · 4 and 6 = 4 bytes · 5 = wide text · 7 and 10 =
     64-bit integer · 8 or 11 = end of the object
   What is looked for is a «category_8» key inside a «category» object (appinfo → common → category). */
namespace interno {
struct Lector {
  const std::vector<unsigned char> &b;
  size_t i, fin;
  const std::vector<std::string> *tabla;   /* nullptr: the keys go as text */
  bool mal = false;
  uint32_t u32() {
    if (i + 4 > fin) { mal = true; return 0; }
    uint32_t v;
    std::memcpy(&v, b.data() + i, 4);
    i += 4;
    return v;
  }
  std::string texto() {
    size_t f = i;
    while (f < fin && b[f]) f++;
    if (f >= fin) { mal = true; return {}; }
    std::string s((const char *)b.data() + i, f - i);
    i = f + 1;
    return s;
  }
  std::string clave() {
    if (!tabla) return texto();
    const uint32_t k = u32();
    if (k >= tabla->size()) { mal = true; return {}; }
    return (*tabla)[k];
  }
  /* a whole object; true if inside (at any depth) there is category → category_8 */
  bool objeto(const std::string &padre, int hondura) {
    bool hay = false;
    while (!mal && i < fin) {
      const unsigned char t = b[i++];
      if (t == 8 || t == 11) return hay;
      const std::string k = clave();
      if (mal) break;
      if (padre == "category" && k == "category_8") hay = true;
      switch (t) {
        case 0:
          if (hondura > 32) { mal = true; break; }
          if (objeto(k, hondura + 1)) hay = true;
          break;
        case 1: texto(); break;
        case 5:   /* wide text: two by two up to two zeros */
          while (i + 2 <= fin && (b[i] || b[i + 1])) i += 2;
          if (i + 2 > fin) mal = true;
          else i += 2;
          break;
        case 2: case 3: case 4: case 6: u32(); break;
        case 7: case 10: u32(), u32(); break;
        default: mal = true;
      }
    }
    mal = true;   /* it ran out without its end */
    return hay;
  }
};
}  // namespace interno

/* the appids that carry VAC according to that appinfo.vdf; with *leida, whether it could be read (another format, cut:
   false and empty) */
inline std::set<uint32_t> vacDeAppinfo(const std::string &ruta, bool *leida = nullptr) {
  std::set<uint32_t> con;
  if (leida) *leida = false;
  std::ifstream f(ruta, std::ios::binary);
  if (!f) return con;
  const std::vector<unsigned char> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (b.size() < 16) return con;
  uint32_t formato;
  std::memcpy(&formato, b.data(), 4);
  if (formato != 0x07564427u && formato != 0x07564428u && formato != 0x07564429u) return con;
  size_t pos = 8, finEntradas = b.size();
  std::vector<std::string> tabla;
  if (formato == 0x07564429u) {
    uint64_t donde;
    std::memcpy(&donde, b.data() + 8, 8);
    if (donde < 16 || donde + 4 > b.size()) return con;
    pos = 16, finEntradas = (size_t)donde;
    uint32_t n;
    std::memcpy(&n, b.data() + donde, 4);
    size_t p = (size_t)donde + 4;
    if (n > 4u * 1000 * 1000) return con;
    tabla.reserve(n);
    for (uint32_t k = 0; k < n; k++) {
      size_t q = p;
      while (q < b.size() && b[q]) q++;
      if (q >= b.size()) return con;
      tabla.emplace_back((const char *)b.data() + p, q - p);
      p = q + 1;
    }
  }
  const size_t cabecera = formato == 0x07564427u ? 40 : 60;
  while (pos + 8 <= finEntradas) {
    uint32_t appid, tam;
    std::memcpy(&appid, b.data() + pos, 4);
    if (appid == 0) break;
    std::memcpy(&tam, b.data() + pos + 4, 4);
    pos += 8;
    if (tam < cabecera || pos + tam > finEntradas) return {};
    interno::Lector l{b, pos + cabecera, pos + tam, formato == 0x07564429u ? &tabla : nullptr};
    /* the root is an object without its header: keys and values up to its end */
    const bool hay = l.objeto(std::string(), 0);
    if (l.mal) return {};
    if (hay) con.insert(appid);
    pos += tam;
  }
  if (leida) *leida = true;
  return con;
}

}  // namespace anticheat
