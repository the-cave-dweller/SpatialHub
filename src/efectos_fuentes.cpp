/* efectos_fuentes.cpp — (v1.18) the public sources of effects: check and download only the difference. See efectos.h.
   Only in `spatialhub` (the SHA-1 is libcrypto's): the panel starts `spatialhub effects sources|download` apart.

   GitHub's part: GET https://api.github.com/repos/OWNER/REPO/git/trees/HEAD?recursive=1 gives each file of the repository
   with its `sha`, the git SHA-1 of its content (sha1("blob <size>\0" + content)), and its `size`. The same SHA-1 of each
   file in the ReShade folder says, without downloading anything, what is already there and what is not. What is missing is
   downloaded from https://raw.githubusercontent.com/OWNER/REPO/HEAD/<path> and checked with that SHA-1 before being put in
   place. For the tests: ODYSSEYVK_EFECTOS_API=base (the tree is base + OWNER_REPO + ".json") and ODYSSEYVK_EFECTOS_RAW=base
   (each file, base + OWNER_REPO + "/" + path), for instance file:// to a tests folder. */
#include "efectos.h"
#include "game_effects.h"

#include "util.h"

#include <openssl/evp.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace efectos {
namespace {

/* ---- each file's part ---- */
std::string hex(const unsigned char *d, unsigned n) {
  static const char *k = "0123456789abcdef";
  std::string s;
  for (unsigned i = 0; i < n; i++) s += k[d[i] >> 4], s += k[d[i] & 15];
  return s;
}
/* the git SHA-1 of a content: sha1("blob <size>\0" + content) */
std::string blobDe(const std::string &contenido) {
  const std::string cab = "blob " + std::to_string(contenido.size());
  unsigned char d[EVP_MAX_MD_SIZE];
  unsigned n = 0;
  EVP_MD_CTX *c = EVP_MD_CTX_new();
  bool ok = c && EVP_DigestInit_ex(c, EVP_sha1(), nullptr) == 1 && EVP_DigestUpdate(c, cab.data(), cab.size() + 1) == 1 &&
            EVP_DigestUpdate(c, contenido.data(), contenido.size()) == 1 && EVP_DigestFinal_ex(c, d, &n) == 1;
  if (c) EVP_MD_CTX_free(c);
  return ok ? hex(d, n) : std::string();
}
bool leer(const std::string &ruta, std::string &out) {
  std::ifstream f(ruta, std::ios::binary);
  if (!f) return false;
  out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  return true;
}
std::string nombreBase(const std::string &r) {
  const size_t b = r.rfind('/');
  return b == std::string::npos ? r : r.substr(b + 1);
}

/* ---- separate programs (curl) ---- */
/* runs `args` and returns its exit code; its standard output, in *salida */
int correr(const std::vector<std::string> &args, std::string *salida) {
  int tubo[2];
  if (::pipe(tubo) != 0) return -1;
  const pid_t p = ::fork();
  if (p < 0) return -1;
  if (p == 0) {
    ::dup2(tubo[1], 1);
    const int nulo = ::open("/dev/null", O_RDWR);
    if (nulo >= 0) ::dup2(nulo, 0), ::dup2(nulo, 2);
    ::close(tubo[0]);
    std::vector<char *> av;
    for (const std::string &a : args) av.push_back((char *)a.c_str());
    av.push_back(nullptr);
    ::execvp(av[0], av.data());
    ::_exit(127);
  }
  ::close(tubo[1]);
  std::string s;
  char b[4096];
  ssize_t n;
  while ((n = ::read(tubo[0], b, sizeof b)) > 0) s.append(b, (size_t)n);
  ::close(tubo[0]);
  int st = 0;
  while (::waitpid(p, &st, 0) < 0 && errno == EINTR) {
  }
  if (salida) *salida = s;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
/* downloads a URL to a file: "" if fine, otherwise the reason («no-encontrada», «limite» or the code) */
std::string bajarUrl(const std::string &url, const std::string &destino) {
  std::string cod;
  /* without anybody's data: curl's usual agent, and the GitHub part its API asks for */
  const int r = correr({"curl", "-sS", "-L", "--max-time", "60", "-H", "Accept: application/vnd.github+json", "-o", destino, "-w",
                        "%{http_code}", url},
                       &cod);
  cod = strTrim(cod);
  if (r == 0 && (cod == "200" || cod == "000")) return {};   /* 000: file:// (the tests) */
  if (cod == "404" || r == 37) return "no-encontrada";        /* 37: the file:// file is not there */
  if (cod == "403" || cod == "429") return "limite";
  return "curl " + std::to_string(r) + (cod.empty() ? std::string() : " · HTTP " + cod);
}
std::string slug(const std::string &repo) {
  std::string s = repo;
  std::replace(s.begin(), s.end(), '/', '_');
  return s;
}
/* each piece of the path, with what cannot go as it is in a URL (spaces...) in %XX */
std::string rutaUrl(const std::string &ruta) {
  std::string o;
  for (unsigned char c : ruta) {
    if (std::isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
    else {
      char b[4];
      std::snprintf(b, sizeof b, "%%%02X", c);
      o += b;
    }
  }
  return o;
}
std::string urlArbol(const Fuente &f) {
  if (const char *b = std::getenv("ODYSSEYVK_EFECTOS_API")) return std::string(b) + slug(f.repo) + ".json";
  return std::string("https://api.github.com/repos/") + f.repo + "/git/trees/HEAD?recursive=1";
}
std::string urlArchivo(const Fuente &f, const std::string &ruta) {
  if (const char *b = std::getenv("ODYSSEYVK_EFECTOS_RAW")) return std::string(b) + slug(f.repo) + "/" + rutaUrl(ruta);
  return std::string("https://raw.githubusercontent.com/") + f.repo + "/HEAD/" + rutaUrl(ruta);
}

/* ---- GitHub's tree: just enough JSON (strings with their escapes and numbers) ---- */
struct Remoto {
  std::string ruta, sha;
  long long tam = 0;
};
bool cadenaJson(const std::string &s, size_t &i, std::string &out) {
  if (i >= s.size() || s[i] != '"') return false;
  out.clear();
  for (i++; i < s.size(); i++) {
    const char c = s[i];
    if (c == '"') {
      i++;
      return true;
    }
    if (c != '\\') {
      out += c;
      continue;
    }
    if (++i >= s.size()) return false;
    switch (s[i]) {
      case 'n': out += '\n'; break;
      case 't': out += '\t'; break;
      case 'r': out += '\r'; break;
      case 'b': out += '\b'; break;
      case 'f': out += '\f'; break;
      case 'u': {
        if (i + 4 >= s.size()) return false;
        unsigned cp = (unsigned)std::strtoul(s.substr(i + 1, 4).c_str(), nullptr, 16);
        i += 4;
        /* without surrogate pairs (shader paths: not needed) */
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) out += (char)(0xC0 | (cp >> 6)), out += (char)(0x80 | (cp & 0x3F));
        else out += (char)(0xE0 | (cp >> 12)), out += (char)(0x80 | ((cp >> 6) & 0x3F)), out += (char)(0x80 | (cp & 0x3F));
        break;
      }
      default: out += s[i];
    }
  }
  return false;
}
/* the "tree" objects: their "path", "type", "sha" and "size" (there are no objects inside them) */
bool leerArbol(const std::string &json, std::vector<Remoto> &out, std::string *err) {
  size_t i = json.find("\"tree\"");
  if (i == std::string::npos) {
    if (err) *err = "sin arbol";
    return false;
  }
  i = json.find('[', i);
  if (i == std::string::npos) return false;
  i++;
  while (i < json.size()) {
    while (i < json.size() && json[i] != '{' && json[i] != ']') i++;
    if (i >= json.size() || json[i] == ']') break;
    i++;
    std::map<std::string, std::string> campos;
    while (i < json.size() && json[i] != '}') {
      while (i < json.size() && json[i] != '"' && json[i] != '}') i++;
      if (i >= json.size() || json[i] == '}') break;
      std::string clave, valor;
      if (!cadenaJson(json, i, clave)) return false;
      while (i < json.size() && (json[i] == ':' || std::isspace((unsigned char)json[i]))) i++;
      if (i < json.size() && json[i] == '"') {
        if (!cadenaJson(json, i, valor)) return false;
      } else {
        const size_t a = i;
        while (i < json.size() && json[i] != ',' && json[i] != '}') i++;
        valor = strTrim(json.substr(a, i - a));
      }
      campos[clave] = valor;
      if (i < json.size() && json[i] == ',') i++;
    }
    if (i < json.size()) i++;   /* the } */
    if (campos["type"] == "blob" && !campos["path"].empty() && campos["sha"].size() == 40)
      out.push_back({campos["path"], campos["sha"], std::atoll(campos["size"].c_str())});
  }
  return true;
}

/* ---- what is already in the ReShade folder ---- */
struct Local {
  std::map<std::string, std::string> shaDe;                  /* «Shaders/SweetFX/CRT.fx» → its git SHA-1 */
  std::set<std::string> shas;                                /* all of them */
  std::map<std::string, std::vector<std::string>> porNombre;  /* «shaders/crt.fx» (the top part and the name) → its paths */
  std::map<std::string, std::vector<std::string>> porSha;     /* a content → where it is */
};
Local indexar(const std::string &carpeta) {
  Local l;
  /* (v1.18) what the user deleted (efectos::aLaPapelera) counts as content already there: it is not downloaded again. Only
     its content: it does not go in the duplicates nor in the names, which are for what is in use */
  {
    std::error_code ec;
    const fs::path pap = fs::path(carpeta) / "Papelera";
    if (fs::is_directory(pap, ec))
      for (fs::recursive_directory_iterator it(pap, fs::directory_options::skip_permission_denied, ec), fin; it != fin; it.increment(ec)) {
        if (ec) break;
        std::string contenido;
        if (it->is_regular_file(ec) && leer(it->path().string(), contenido)) l.shas.insert(blobDe(contenido));
      }
  }
  const bool bundled = gamefx::owned(gamefx::destination(carpeta));
  for (const char *arriba : {"Shaders", "Textures"}) {
    std::error_code ec;
    const fs::path base = fs::path(carpeta) / arriba;
    if (!fs::is_directory(base, ec)) continue;
    for (fs::recursive_directory_iterator it(base, fs::directory_options::skip_permission_denied, ec), fin; it != fin; it.increment(ec)) {
      if (ec) break;
      if (!it->is_regular_file(ec)) continue;
      std::string contenido;
      if (!leer(it->path().string(), contenido)) continue;
      const std::string rel = std::string(arriba) + "/" + fs::relative(it->path(), base, ec).generic_string();
      const std::string sha = blobDe(contenido);
      // Bundled effects count as present, never as downloads belonging to a
      // different source. Its private headers can disappear with the pack,
      // so other sources still have to supply their own shared headers.
      if (bundled && rel.rfind("Shaders/SpatialHub-Games/", 0) == 0) {
        if (it->path().extension() == ".fx") l.shas.insert(sha);
        continue;
      }
      l.shaDe[rel] = sha;
      l.shas.insert(sha);
      l.porNombre[strLower(std::string(arriba) + "/" + it->path().filename().string())].push_back(rel);
      l.porSha[sha].push_back(rel);
    }
  }
  return l;
}

/* ---- (v1.18) MAKO's effects ---- Rodolfo: «anade tambien un descargador e instalador para los efectos de mako» and «que
   los efectos de mako sean opcionales, boton de descarga bajo un listado dropdown para no ser intrusivo». They are the .fx
   MAKO gives its vkBasalt: five of its own (Bleach Bypass, Noir, Clarity, Levels Plus, Crop Stretch; GPL-3.0) and fourteen
   from SweetFX and crosire with the annotations changed (MIT and BSD), plus crosire's ReShade.fxh (CC0). They are in its
   repository (eugeniosegala/MAKO, in kMakoBase) and, with MAKO installed, also in /usr/share/mako-render/vkbasalt-shaders.
   MEASURED on 28 Nov with mako-render 5.0.0: the package's 23 files are identical, by their git SHA-1, to the repository's.
   That is why, with MAKO installed, each file is copied from the package if it is the same one GitHub says (it is not
   downloaded), and if GitHub does not answer the package's are installed as they are. Here they run in the viewer, on what
   is captured, like the others: neither MAKO nor its vkBasalt are needed to use them. ODYSSEYVK_MAKO_EFECTOS: another
   folder instead of the package's (the tests; empty, none) */
const char *const kMakoBase = "plugin/py_modules/mako_plugin/vkbasalt_shaders/";
bool esMako(const Fuente &f) { return std::strcmp(f.id, "mako") == 0; }
std::string carpetaMakoLocal() {
  const char *e = std::getenv("ODYSSEYVK_MAKO_EFECTOS");
  const std::string c = e ? e : "/usr/share/mako-render/vkbasalt-shaders";
  std::error_code ec;
  return !c.empty() && fs::is_directory(c, ec) ? c : std::string();
}

/* a repository file's path in the folder: what comes after its first «Shaders» or «Textures» (ignoring case), inside the
   folder's own; empty if it does not go in (README, licences, other programs' things) */
std::string rutaLocal(const Fuente &f, const std::string &ruta) {
  if (esMako(f)) {
    /* (v1.18) MAKO's: only those of its effects folder, without subfolders, to Shaders/MAKO. Its .fx, with «MAKO_» in
       front: Clarity, Curves, Vibrance and the others are named like ReShade's and SweetFX's without being the same (MAKO
       says its Clarity and its Levels Plus are different ones), and with the usual name they would not go in where those
       already are (one that is there is never stepped on) nor would one know which is which in the list. Its ReShade.fxh
       goes next to them, unchanged, and only if the folder does not have one already (the names rule below); its licences
       and its SOURCE.md, too */
    const std::string base = kMakoBase;
    if (ruta.rfind(base, 0) != 0) return {};
    std::string n = ruta.substr(base.size());
    if (n.empty() || n.find('/') != std::string::npos) return {};
    if (n.size() > 3 && strLower(n.substr(n.size() - 3)) == ".fx") n = "MAKO_" + n;
    return "Shaders/MAKO/" + n;
  }
  std::vector<std::string> trozos;
  std::stringstream ss(ruta);
  std::string t;
  while (std::getline(ss, t, '/')) {
    if (t == "." || t == ".." || t.find_first_of("\\:") != std::string::npos) return {};
    if (!t.empty()) trozos.push_back(t);
  }
  for (size_t k = 0; k + 1 < trozos.size(); k++) {
    const std::string m = strLower(trozos[k]);
    if (m != "shaders" && m != "textures") continue;
    std::string rel = m == "shaders" ? "Shaders" : "Textures";
    for (size_t j = k + 1; j < trozos.size(); j++) rel += "/" + trozos[j];
    if (rel.rfind("Shaders/SpatialHub-Games/", 0) == 0) return {};
    /* ReShade's headers, only from crosire's (the others carry copies of their own, sometimes old) */
    const std::string nb = nombreBase(rel);
    // LumeniteFX ships private headers relative to its shader files.
    // Keep the directory intact and never fetch native add-ons as shaders.
    if (std::strcmp(f.id, "lumenite") == 0) {
      const auto extension = fs::path(nb).extension();
      if (nb.rfind("lumenite_", 0) != 0 ||
          (m == "shaders" ? extension != ".fx" && extension != ".fxh" : extension != ".png")) return {};
      return rel.substr(0, rel.find('/') + 1) + "LumeniteFX/" + rel.substr(rel.find('/') + 1);
    }
    if ((nb == "ReShade.fxh" || nb == "ReShadeUI.fxh") && std::string(f.id) != "reshade-shaders") return {};
    return rel;
  }
  return {};
}

/* the top part (Shaders or Textures) and the name, in lower case: two files with the same key would be a duplicate */
std::string claveNombre(const std::string &rel) {
  const size_t barra = rel.find('/');
  return strLower(rel.substr(0, barra + 1) + nombreBase(rel));
}

struct Plan {
  struct Pieza {
    Remoto r;
    std::string rel;
  };
  std::vector<Pieza> bajar;
  int nuevos = 0, cambian = 0, conflictos = 0, total = 0;
  long long bytes = 0;
  std::string error;
  bool delPaquete = false;   /* (v1.18) GitHub did not answer and the list comes from the installed MAKO package */
};
Plan planear(const Fuente &f, const Local &l, const std::string &tmp) {
  Plan p;
  const std::string arbol = tmp + "/arbol-" + f.id + ".json";
  p.error = bajarUrl(urlArbol(f), arbol);
  std::string json;
  std::vector<Remoto> rs;
  std::string e;
  if (p.error.empty() && (!leer(arbol, json) || !leerArbol(json, rs, &e))) p.error = e.empty() ? "arbol ilegible" : e;
  if (!p.error.empty()) {
    /* (v1.18) MAKO's, without GitHub: what its installed package brings, with its git SHA-1 computed here */
    const std::string local = esMako(f) ? carpetaMakoLocal() : std::string();
    if (local.empty()) return p;
    rs.clear();
    std::error_code ec;
    for (const auto &en : fs::directory_iterator(local, ec)) {
      std::string contenido;
      if (!en.is_regular_file(ec) || !leer(en.path().string(), contenido)) continue;
      rs.push_back({std::string(kMakoBase) + en.path().filename().string(), blobDe(contenido), (long long)contenido.size()});
    }
    if (rs.empty()) return p;
    std::sort(rs.begin(), rs.end(), [](const Remoto &a, const Remoto &b) { return a.ruta < b.ruta; });
    p.error.clear(), p.delPaquete = true;
  }
  std::set<std::string> vistas, shasPlan, nombresPlan;
  for (const Remoto &r : rs) {
    const std::string rel = rutaLocal(f, r.ruta);
    if (rel.empty() || !vistas.insert(rel).second) continue;
    p.total++;
    /* that content is already there (here or elsewhere, or already goes in this same download): nothing */
    if (l.shas.count(r.sha) || shasPlan.count(r.sha)) continue;
    /* (v1.18) Rodolfo: «dont replace old ones, delete duplicated downloaded files». If there already is one with that name
       (in the same place, different, or elsewhere), the one there stays and this one is not downloaded; nor two with the
       same name in one download */
    const std::string clave = claveNombre(rel);
    if (l.shaDe.count(rel) || l.porNombre.count(clave) || nombresPlan.count(clave)) {
      p.conflictos++;
      continue;
    }
    shasPlan.insert(r.sha), nombresPlan.insert(clave);
    p.bajar.push_back({r, rel}), p.nuevos++, p.bytes += r.tam;
  }
  return p;
}

std::string carpetaTmp() {
  const std::string d = rutaEstadoOdyssey("efectos-tmp");
  std::error_code ec;
  fs::create_directories(d, ec);
  return d;
}
void escribirEstado(const std::string &nombre, const std::string &txt) {
  const std::string r = rutaEstadoOdyssey(nombre.c_str());
  {
    std::ofstream f(r + ".nuevo", std::ios::trunc);
    f << txt;
  }
  std::rename((r + ".nuevo").c_str(), r.c_str());
}
/* a source's line in efectos-fuentes, changing only its own */
void anotarFuente(const std::string &id, const Plan &p) {
  std::map<std::string, std::string> lineas;
  {
    std::ifstream f(rutaEstadoOdyssey("efectos-fuentes"));
    std::string l;
    while (std::getline(f, l))
      if (!l.empty() && l[0] != '#') lineas[l.substr(0, l.find('\t'))] = l;
  }
  std::ostringstream o;
  o << id << '\t' << p.nuevos << '\t' << p.cambian << '\t' << p.conflictos << '\t' << p.total << '\t' << p.bytes << '\t'
    << (long)std::time(nullptr) << '\t' << p.error;
  lineas[id] = o.str();
  std::string txt = "# OdysseyVK: what is missing from each public source of effects (id, new, changed, conflicts, total, bytes, time, error)\n";
  for (const auto &kv : lineas) txt += kv.second + "\n";
  escribirEstado("efectos-fuentes", txt);
}
const Fuente *buscarFuente(const std::string &id) {
  for (const Fuente &f : fuentesPublicas())
    if (id == f.id) return &f;
  return nullptr;
}
}  // namespace

int comprobarFuentes(const std::vector<std::string> &ids, bool decir) {
  const std::string carpeta = efectos::carpeta();
  if (carpeta.empty()) {
    std::fprintf(stderr, "no hay carpeta de ReShade\n");
    return 1;
  }
  escribirEstado("efectos-comprobando", "estado = comprobando\npid = " + std::to_string((long)::getpid()) + "\nhora = " +
                                            std::to_string(horaComprobacion()) + "\n");
  limpiarDuplicados(decir);   /* downloaded ones left duplicated, out before looking */
  const Local l = indexar(carpeta);
  const std::string tmp = carpetaTmp();
  int fallos = 0;
  for (const Fuente &f : fuentesPublicas()) {
    if (!ids.empty() && std::find(ids.begin(), ids.end(), f.id) == ids.end()) continue;
    const Plan p = planear(f, l, tmp);
    anotarFuente(f.id, p);
    if (!p.error.empty()) fallos++;
    if (decir)
      std::printf("  %-16s %-34s %s\n", f.id, f.repo,
                  !p.error.empty() ? ("error: " + p.error).c_str()
                                   : (std::to_string(p.total) + " archivos · " + std::to_string(p.nuevos) + " nuevos · " +
                                      std::to_string(p.conflictos) + " con un nombre que ya tienes · " +
                                      std::to_string(p.bytes / 1024) + " KiB que bajar")
                                         .c_str());
    std::error_code ec;
    fs::remove(tmp + "/arbol-" + f.id + ".json", ec);
  }
  escribirEstado("efectos-comprobando", "estado = hecho\nhora = " + std::to_string((long)std::time(nullptr)) + "\n");
  if (decir) std::printf("carpeta: %s · %zu archivos tuyos mirados\n", carpeta.c_str(), l.shaDe.size());
  return fallos ? 1 : 0;
}

bool quitarFuente(const std::string &id, int *cuantos, std::string *err) {
  if (cuantos) *cuantos = 0;
  const Fuente *f = buscarFuente(id);
  const std::string carpeta = efectos::carpeta();
  auto falla = [&](const std::string &e) {
    if (err) *err = e;
    return false;
  };
  if (!f) return falla("no hay fuente " + id);
  if (carpeta.empty()) return falla("no hay carpeta de ReShade");
  if (const Bajada b = leerBajada(); b.enMarcha) return falla("hay una bajada en marcha (" + b.id + ")");
  /* meanwhile the panel says it is being looked at (and does not let anything else be clicked) */
  escribirEstado("efectos-comprobando", "estado = comprobando\npid = " + std::to_string((long)::getpid()) + "\nhora = " +
                                            std::to_string(horaComprobacion()) + "\n");
  auto hecho = [&] { escribirEstado("efectos-comprobando", "estado = hecho\nhora = " + std::to_string(horaComprobacion()) + "\n"); };
  /* what its repository has */
  const std::string tmp = carpetaTmp();
  const std::string arbol = tmp + "/arbol-" + f->id + ".json";
  std::string e = bajarUrl(urlArbol(*f), arbol), json;
  std::vector<Remoto> rs;
  if (e.empty() && (!leer(arbol, json) || !leerArbol(json, rs, &e)) && e.empty()) e = "arbol ilegible";
  std::error_code ec;
  fs::remove(arbol, ec);
  if (!e.empty() && esMako(*f) && !carpetaMakoLocal().empty()) {   /* MAKO's, without GitHub: its package's */
    rs.clear();
    for (const auto &en : fs::directory_iterator(carpetaMakoLocal(), ec)) {
      std::string contenido;
      if (!en.is_regular_file(ec) || !leer(en.path().string(), contenido)) continue;
      rs.push_back({std::string(kMakoBase) + en.path().filename().string(), blobDe(contenido), (long long)contenido.size()});
    }
    if (!rs.empty()) e.clear();
  }
  if (!e.empty()) {
    hecho();
    return falla(e);
  }
  /* what is here with that same content */
  const Local l = indexar(carpeta);
  std::set<std::string> rutas;
  for (const Remoto &r : rs) {
    if (rutaLocal(*f, r.ruta).empty()) continue;   /* what that source does not put here does not count */
    const auto it = l.porSha.find(r.sha);
    if (it == l.porSha.end()) continue;
    for (const std::string &rel : it->second) {
      const std::string nb = strLower(nombreBase(rel));
      if (nb == "reshade.fxh" || nb == "reshadeui.fxh") continue;   /* everybody's headers stay */
      rutas.insert(rel);
    }
  }
  int n = 0;
  const fs::path destino = fs::path(carpeta) / "Quitadas" / f->id;
  for (const std::string &rel : rutas) {
    const fs::path de = fs::path(carpeta) / rel, a = destino / rel;
    fs::create_directories(a.parent_path(), ec);
    fs::remove(a, ec);
    fs::rename(de, a, ec);
    if (ec) {   /* another partition: copy and delete */
      ec.clear();
      fs::copy_file(de, a, fs::copy_options::overwrite_existing, ec);
      if (!ec) fs::remove(de, ec);
    }
    if (!ec) n++;
    /* the subfolder left empty, out (without touching Shaders or Textures) */
    for (fs::path p = de.parent_path(); p.filename() != "Shaders" && p.filename() != "Textures" && p != fs::path(carpeta); p = p.parent_path()) {
      std::error_code e2;
      if (!fs::is_empty(p, e2) || e2) break;
      fs::remove(p, e2);
    }
  }
  if (cuantos) *cuantos = n;
  /* and its state, again: now it is missing them */
  {
    const Local l2 = indexar(carpeta);
    const Plan p = planear(*f, l2, tmp);
    anotarFuente(f->id, p);
    fs::remove(tmp + "/arbol-" + f->id + ".json", ec);
  }
  hecho();
  return true;
}

bool bajarFuente(const std::string &id, std::string *err) {
  const Fuente *f = buscarFuente(id);
  const std::string carpeta = efectos::carpeta();
  auto anotar = [&](const char *estado, long hecho, long total, const std::string &e) {
    escribirEstado("efectos-bajada", std::string("id = ") + id + "\nestado = " + estado + "\npid = " + std::to_string((long)::getpid()) +
                                         "\nhecho = " + std::to_string(hecho) + "\ntotal = " + std::to_string(total) +
                                         "\nerror = " + e + "\nhora = " + std::to_string((long)std::time(nullptr)) + "\n");
  };
  auto falla = [&](const std::string &e) {
    anotar("fallo", 0, 0, e);
    if (err) *err = e;
    return false;
  };
  if (!f) return falla("no hay fuente " + id);
  if (carpeta.empty()) return falla("no hay carpeta de ReShade");
  /* one at a time */
  if (const Bajada b = leerBajada(); b.enMarcha) return falla("ya hay una bajada en marcha (" + b.id + ")");
  anotar("bajando", 0, 0, "");
  const std::string tmp = carpetaTmp();
  const Local l = indexar(carpeta);
  Plan p = planear(*f, l, tmp);
  if (!p.error.empty()) return falla(p.error);
  /* everything to a separate folder and checked; if something does not add up, nothing is put in place */
  const std::string lote = tmp + "/" + id;
  std::error_code ec;
  fs::remove_all(lote, ec);
  long hecho = 0;
  int delPaqueteN = 0;
  for (const Plan::Pieza &pz : p.bajar) {
    const std::string destino = lote + "/" + pz.rel;
    fs::create_directories(fs::path(destino).parent_path(), ec);
    /* (v1.18) MAKO's: if its installed package brings that same file (by its SHA-1), it is copied from there and not
       downloaded */
    std::string contenido;
    bool copiado = false;
    if (const std::string local = esMako(*f) ? carpetaMakoLocal() : std::string(); !local.empty()) {
      const std::string origen = local + "/" + nombreBase(pz.r.ruta);
      if (leer(origen, contenido) && blobDe(contenido) == pz.r.sha) {
        std::ofstream sale(destino, std::ios::binary);
        sale.write(contenido.data(), (std::streamsize)contenido.size());
        copiado = sale.good();
        if (copiado) delPaqueteN++;
      }
    }
    if (!copiado) {
      if (p.delPaquete) return falla(pz.r.ruta + ": no se pudo copiar del paquete de MAKO");
      const std::string e = bajarUrl(urlArchivo(*f, pz.r.ruta), destino);
      if (!e.empty()) return falla(pz.r.ruta + ": " + e);
    }
    if (!leer(destino, contenido) || blobDe(contenido) != pz.r.sha) return falla(pz.r.ruta + ": no es el que dice GitHub");
    anotar("bajando", ++hecho, (long)p.bajar.size(), "");
  }
  /* and into place: only what is not there; one that is there is never stepped on (if it appeared meanwhile, the one there
     stays). Each one is noted in efectos-bajados: it is the only thing limpiarDuplicados may delete */
  int puestos = 0;
  std::ofstream bajados(rutaEstadoOdyssey("efectos-bajados"), std::ios::app);
  for (const Plan::Pieza &pz : p.bajar) {
    const fs::path destino = fs::path(carpeta) / pz.rel;
    if (fs::exists(destino, ec)) continue;
    fs::create_directories(destino.parent_path(), ec);
    const fs::path nuevo = destino.string() + ".odysseyvk-nuevo";
    fs::copy_file(fs::path(lote) / pz.rel, nuevo, fs::copy_options::overwrite_existing, ec);
    if (ec) return falla(pz.rel + ": " + ec.message());
    fs::rename(nuevo, destino, ec);
    if (ec) return falla(pz.rel + ": " + ec.message());
    bajados << id << '\t' << pz.rel << '\t' << pz.r.sha << '\n';
    puestos++;
  }
  bajados.close();
  fs::remove_all(lote, ec);
  std::printf("[efectos] %s: %d nuevos puestos en %s (%d con un nombre que ya tenias, sin bajar)\n", id.c_str(), puestos, carpeta.c_str(),
              p.conflictos);
  if (delPaqueteN > 0)
    std::printf("[efectos] %s: %d copiados del paquete de MAKO instalado%s\n", id.c_str(), delPaqueteN,
                p.delPaquete ? " (GitHub no respondio: lo que trae el paquete)" : " (los mismos que en GitHub, sin bajarlos)");
  limpiarDuplicados(true);
  /* and what is left (nothing, if all went well) */
  Plan despues = planear(*f, indexar(carpeta), tmp);
  fs::remove(tmp + "/arbol-" + id + ".json", ec);
  anotarFuente(id, despues);
  anotar("lista", hecho, (long)p.bajar.size(), "");
  return true;
}

int limpiarDuplicados(bool decir) {
  /* (v1.18) Rodolfo: «delete duplicated downloaded files». Of what OdysseyVK downloaded (efectos-bajados), what has another
   equal one (same content) or one with its name (in Shaders/ or in Textures/) is deleted: the newest first, so between two
   downloaded ones the earlier one stays. The user's own is never touched */
  const std::string carpeta = efectos::carpeta();
  if (carpeta.empty()) return 0;
  std::vector<std::string> lineas;
  {
    std::ifstream f(rutaEstadoOdyssey("efectos-bajados"));
    std::string ln;
    while (std::getline(f, ln))
      if (!ln.empty()) lineas.push_back(ln);
  }
  if (lineas.empty()) return 0;
  Local l = indexar(carpeta);
  std::vector<bool> quedan(lineas.size(), true);
  int borrados = 0;
  for (size_t k = lineas.size(); k-- > 0;) {
    std::vector<std::string> c;
    std::stringstream ss(lineas[k]);
    std::string x;
    while (std::getline(ss, x, '\t')) c.push_back(x);
    if (c.size() < 2) {
      quedan[k] = false;
      continue;
    }
    const std::string &rel = c[1];
    const auto it = l.shaDe.find(rel);
    if (it == l.shaDe.end()) {   /* it is no longer there: out of the list */
      quedan[k] = false;
      continue;
    }
    const std::string sha = it->second, clave = claveNombre(rel);
    if (l.porSha[sha].size() < 2 && l.porNombre[clave].size() < 2) continue;
    std::error_code ec;
    const fs::path ruta = fs::path(carpeta) / rel;
    fs::remove(ruta, ec);
    if (ec) continue;
    /* and their folders, if left empty (without going past Shaders/ or Textures/) */
    for (fs::path d = ruta.parent_path(); d.filename() != "Shaders" && d.filename() != "Textures" && fs::is_empty(d, ec); d = d.parent_path())
      fs::remove(d, ec);
    auto quitar = [&](std::vector<std::string> &v) { v.erase(std::remove(v.begin(), v.end(), rel), v.end()); };
    quitar(l.porSha[sha]), quitar(l.porNombre[clave]);
    l.shaDe.erase(rel);
    quedan[k] = false;
    borrados++;
    if (decir) std::printf("[efectos] borrado %s (bajado de %s): ya habia otro igual o con su nombre\n", rel.c_str(), c[0].c_str());
  }
  std::string txt;
  for (size_t k = 0; k < lineas.size(); k++)
    if (quedan[k]) txt += lineas[k] + "\n";
  escribirEstado("efectos-bajados", txt);
  return borrados;
}

}  // namespace efectos
