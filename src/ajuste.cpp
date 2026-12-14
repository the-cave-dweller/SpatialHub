/* ajuste.cpp — the three files of the live settings channel (see ajuste.h). */
#include "ajuste.h"

#include "util.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <memory>
#include <set>
#include <sstream>
#include <system_error>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/file.h>
#include <unistd.h>
#endif

namespace ajuste {

/* The sane limits: they are the same the keys and the shader impose. Going beyond fixes nothing (the weave comes out grey or
   the depth leaves the lens's budget per eye). */
const std::vector<Clave> &claves() {
  static const std::vector<Clave> k = {
      {"fase", "fase de la trama", -1.0, 1.0, 0.0005, false},
      {"paso", "paso de la lente", 0.5, 2.0, 0.0002, false},
      {"filtro", "filtro de la trama", 0.0, 30.0, 0.5, false},
      {"crosstalk", "crosstalk", -0.2, 0.2, 0.002, false},
      /* the EVEN crosstalk compensation (v0.83): how much of the other eye's image is subtracted over the whole screen.
         `crosstalk` above only weighs towards the edges (in the centre it is worth 0). */
      {"crosstalk_base", "crosstalk parejo", 0.0, 0.25, 0.002, false},
      {"conv", "convergencia", -0.05, 0.05, 0.0005, false},
      {"rampa_x", "rampa de fase en x", -0.05, 0.05, 0.00001, false},
      {"rampa_y", "rampa de fase en y", -0.05, 0.05, 0.00001, false},
      {"fondo", "ganancia del fondo", 0.2, 2.0, 0.05, false},
      {"frente", "ganancia del frente", 0.2, 2.0, 0.05, false},
      {"empuje_fondo", "empuje del fondo", -20.0, 20.0, 0.5, false},
      {"empuje_frente", "empuje del frente", -20.0, 20.0, 0.5, false},
      {"planos", "dureza de los dos planos", 0.0, 1.0, 0.05, false},
      {"muestras", "muestras intermedias", 0.0, 3.0, 1.0, true},
      {"temblor", "temblor del desplazamiento", 0.0, 2.0, 0.01, false},
      {"canto", "ancho del puente del canto", 0.0005, 0.05, 0.0005, false},
      {"fase_temblor", "temblor de la fase", 0.0, 1.0, 0.01, false},
      {"relieve", "3D Salida", 0, 100, 1, true},
      {"apoyo", "plano de apoyo", 0, 100, 1, true},
  };
  return k;
}

const Clave *buscarClave(const std::string &nombre) {
  for (const Clave &c : claves())
    if (nombre == c.nombre) return &c;
  return nullptr;
}

std::string rutaAjuste() { return rutaEstadoOdyssey("ajuste"); }
std::string rutaEstado() { return rutaEstadoOdyssey("estado"); }
std::string rutaHistorial() { return rutaEstadoOdyssey("preferencias.log"); }
std::string rutaHub() { return rutaEstadoOdyssey("hub"); }

bool esOrden(const std::string &nombre) {
  return nombre == "overlay" || nombre == "camara" || nombre == "mono";
}

/* The file's orders that carry a word or a path instead of a number: `leer` collects them in its text map. `camara` and
   `mono` are attended by the watcher; `capa` is attended by the VIEWER (`capa = ocultar|mostrar|alternar` is the key
   Ctrl+Shift+F1 sent by file, for when another full-screen window holds the display's keyboard), and `legado` is attended
   by the VIEWER too (legacy mode: factory weave, no converter and simple pill). `vista` is the VIEWER's as well: `vista =
   1` asks it to dump the camera's frame to `camara.jpg` some eight times per second instead of every two seconds, which is
   what the settings window's Previsualizacion checkbox needs to show the camera live while a session is open; `vista = 0`
   gives it back its calm pace. */
static bool esOrdenTexto(const std::string &nombre) {
  return nombre == "camara" || nombre == "mono" || nombre == "capa" || nombre == "3d" ||
         nombre == "legado" || nombre == "vista" || nombre == "barra" || nombre == "dividido_suavizado" ||
         nombre == "cargar_red" ||   /* `cargar_red = si` (v0.94): the depth network just downloaded, to the viewer */
         nombre == "modelo_video" ||   /* (v1.16) `modelo_video = PATH|no`: the video network, set or removed in the panel */
         nombre == "profundidad_compacta" || nombre == "depth_comparison" ||
         nombre == "mando_pastilla" || nombre == "mando_escritorio" || nombre == "mando_formato_3d" ||
         nombre == "ver_profundidad" ||   /* (v1.16) `ver_profundidad = 1|0`: the debug view, from the panel */
         nombre == "ver_mezcla" ||        /* `ver_mezcla = 0..100`: standalone depth divider */
         nombre == "depth_blend" ||       /* `depth_blend = 0..100`: how much of the image shows through the depth map */
         nombre == "monitor" ||   /* (v1.17) `monitor = a,b,...|no`: what the FPS box watches */
         nombre == "profundidad_dlss" || nombre == "fuente_profundidad" || nombre == "hud_plano" || nombre == "hud_exclude_small" ||   /* (v1.18) those of «Juegos con DLSS», at once */
         nombre == "full3d_vista" || nombre == "full3d_mirada" || nombre == "full3d_recenter" ||
         nombre == "full3d_recenter_id" ||
         nombre == "pildora_oem" ||   /* (v1.48) the OEM mode's pill, from the 3D tab */
         nombre == "idioma" ||        /* `idioma = fr` (v1.07): the panel changed the language; the pill too */
         nombre == "atajos" ||        /* `atajos = recargar` (v1.09): a shortcut was changed in the panel */
         nombre == "preajuste" ||     /* `preajuste = 0|1|2`: the performance mode */
         /* (v1.14) the pill's FPS box and the layer's FPS limit, at once. MEASURED when testing the limit: `fps_juego` was
            not in this list and the settings window's order never reached the viewer (the switch only counted from the next
            video) */
         nombre == "fps_juego" || nombre == "capa_fps_tope" ||
         /* (v1.38) the same had happened to the style: taken for a number, it only showed up in the next session. And the
            video box's switch, which used to take up to 2 s. tools/prueba_ordenes.cpp checks this list against vkview.cpp */
         nombre == "fps_estilo" || nombre == "fps_video";
}

bool esPalabra(const std::string &nombre) { return esOrdenTexto(nombre); }

static std::string recortar(std::string s) {
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
  size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r')) ++i;
  return s.substr(i);
}

static std::string numeroADouble(std::string v) {
  for (char &c : v)
    if (c == ',') c = '.';
  return v;
}

static std::string expandir(const std::string &ruta) {
  if (ruta.size() > 1 && ruta[0] == '~') {
    const char *home = std::getenv("HOME");
    return std::string(home ? home : "") + ruta.substr(1);
  }
  return ruta;
}

bool leer(std::map<std::string, double> &numeros, std::string &modelo,
          std::map<std::string, std::string> *texto) {
  numeros.clear();
  modelo.clear();
  if (texto) texto->clear();
  std::string contenido;
  if (!readSmallFile(rutaAjuste(), contenido)) return false;   /* without a channel there is nothing to apply */
  size_t inicio = 0;
  while (inicio <= contenido.size()) {
    size_t fin = contenido.find('\n', inicio);
    if (fin == std::string::npos) fin = contenido.size();
    const std::string l = recortar(contenido.substr(inicio, fin - inicio));
    inicio = fin + 1;
    if (l.empty() || l[0] == '#') continue;
    const size_t eq = l.find('=');
    if (eq == std::string::npos) continue;
    std::string k = strLower(recortar(l.substr(0, eq)));
    const std::string v = recortar(l.substr(eq + 1));
    if (k == "modelo") {
      if (!v.empty()) modelo = expandir(v);
      continue;
    }
    if (k == "borrar" || k == "limpiar") continue;   /* it is not a number: it is an order */
    if (esOrdenTexto(k)) {
      if (texto) (*texto)[k] = v;
      continue;   /* `camara`, `mono`: a word, not a number */
    }
    double d = std::strtod(numeroADouble(v).c_str(), nullptr);
    if (const Clave *c = buscarClave(k)) {
      if (d < c->minimo) d = c->minimo;
      if (d > c->maximo) d = c->maximo;
      if (c->entero) d = std::floor(d + 0.5);
    }
    numeros[k] = d;
  }
  return true;
}

bool Lector::cambio(std::map<std::string, double> &numeros, std::string &modelo,
                    std::map<std::string, std::string> *texto) {
  std::error_code ec;
  const std::string ruta = rutaAjuste();
  const auto tam = (long long)std::filesystem::file_size(ruta, ec);
  if (ec) {
    marca_ = -1; numeros.clear(); modelo.clear();
    if (texto) texto->clear();
    return false;   /* there is no file */
  }
  const auto mt = std::filesystem::last_write_time(ruta, ec);
  if (ec) { marca_ = -1; return false; }
  const long long mtime = (long long)std::chrono::duration_cast<std::chrono::nanoseconds>(mt.time_since_epoch()).count();
  const long long marca = mtime * 1024 + tam;
  if (marca == marca_) return false;
  marca_ = marca;
  return leer(numeros, modelo, texto);
}

bool escribir(const std::map<std::string, double> &numeros, const std::string &modelo, std::string *err) {
  return escribir(numeros, modelo, std::map<std::string, std::string>(), err);
}

bool escribir(const std::map<std::string, double> &numeros, const std::string &modelo,
              const std::map<std::string, std::string> &ordenes, std::string *err) {
  /* The file is an ORDER, not the viewer's memory: it is rewritten WHOLE with what is being sent now, without dragging along
     earlier commands. If it did, a number somebody later changed with the keys inside the viewer would go back when another
     number is sent again. */
  std::string texto = "# The viewer's live settings: written by the settings window or"
                      " `spatialhub ctl tuning`, read by the viewer every tenth of a second.\n"
                      "# Loose numbers, with the same words as serve.conf; all of it is removed with"
                      " `spatialhub ctl tuning clear`.\n";
  for (const auto &kv : numeros) {
    if (kv.first == "modelo") continue;
    texto += kv.first + " = " + std::to_string(kv.second) + "\n";
  }
  /* `modelo` can also come inside `numeros` (the window sends it that way at times). */
  std::string pedido = modelo;
  for (const auto &kv : numeros)
    if (kv.first == "modelo") pedido = kv.second;
  if (!pedido.empty()) texto += "modelo = " + pedido + "\n";
  for (const auto &kv : ordenes)
    if (esOrdenTexto(kv.first) && !kv.second.empty()) texto += kv.first + " = " + kv.second + "\n";

  const std::string destino = rutaAjuste();
  const std::string temporal = destino + ".tmp";
  FILE *f = std::fopen(temporal.c_str(), "we");
  if (!f) {
    if (err) *err = "no se pudo escribir " + temporal + ": " + std::strerror(errno);
    return false;
  }
  std::fputs(texto.c_str(), f);
  std::fclose(f);
  if (std::rename(temporal.c_str(), destino.c_str()) != 0) {
    if (err) *err = "no se pudo dejar en su sitio " + destino + ": " + std::strerror(errno);
    return false;
  }
  return true;
}

void escribirEstado(const std::string &texto) {
  const std::string destino = rutaEstado();
  const std::string temporal = destino + ".tmp";
  FILE *f = std::fopen(temporal.c_str(), "we");
  if (!f) return;
  std::fputs(texto.c_str(), f);
  std::fputc('\n', f);
  std::fclose(f);
  std::rename(temporal.c_str(), destino.c_str());   /* so that nobody reads it half done */
}

void registrar(const std::string &clave, const std::string &antes, const std::string &ahora,
               const std::string &modelo, const char *fuente) {
  const std::string ruta = rutaHistorial();
  std::error_code ec;
  const auto grande = std::filesystem::file_size(ruta, ec);
  if (!ec && grande > 256u * 1024u) std::filesystem::rename(ruta, ruta + ".anterior", ec);
  FILE *f = std::fopen(ruta.c_str(), "ae");
  if (!f) return;
  char hora[32] = {0};
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
  localtime_r(&t, &tm);
  std::strftime(hora, sizeof hora, "%Y-%m-%d %H:%M:%S", &tm);
  std::fprintf(f, "%s  %-14s %-12s -> %-12s  red %s  por %s\n", hora, clave.c_str(), antes.c_str(),
               ahora.c_str(), modelo.empty() ? "sin conversor" : modelo.c_str(), fuente ? fuente : "?");
  std::fclose(f);
}

void escribirEstadoHub(const std::string &texto) {
  const std::string destino = rutaHub();
  const std::string temporal = destino + ".tmp";
  FILE *f = std::fopen(temporal.c_str(), "we");
  if (!f) return;
  std::fputs(texto.c_str(), f);
  std::fputc('\n', f);
  std::fclose(f);
  std::rename(temporal.c_str(), destino.c_str());   /* so that nobody reads it half done */
}

/* `key = value` pairs of a state file. */
static std::map<std::string, std::string> paresDe(const std::string &ruta) {
  std::map<std::string, std::string> pares;
  std::string contenido;
  if (!readSmallFile(ruta, contenido)) return pares;
  size_t inicio = 0;
  while (inicio <= contenido.size()) {
    size_t fin = contenido.find('\n', inicio);
    if (fin == std::string::npos) fin = contenido.size();
    const std::string l = recortar(contenido.substr(inicio, fin - inicio));
    inicio = fin + 1;
    if (l.empty() || l[0] == '#') continue;
    const size_t eq = l.find('=');
    if (eq == std::string::npos) continue;
    std::string v = recortar(l.substr(eq + 1));
    /* the comment at the end of the line is not part of the value (see loadServeCfg) */
    for (size_t h = v.find('#'); h != std::string::npos; h = v.find('#', h + 1))
      if (h > 0 && (v[h - 1] == ' ' || v[h - 1] == '\t')) {
        v = recortar(v.substr(0, h));
        break;
      }
    pares[strLower(recortar(l.substr(0, eq)))] = v;
  }
  return pares;
}

std::map<std::string, std::string> leerEstado() { return paresDe(rutaEstado()); }

std::string rutaCamaraVista() { return rutaEstadoOdyssey("camara.jpg"); }

bool escribirCamaraVista(const std::vector<uint8_t> &jpeg, std::string *err) {
  /* the frame exactly as the camera delivered it (MJPG): it is not re-encoded, so that the window shows exactly what the
     tracking is seeing. It is left atomically, like everything here. */
  if (jpeg.empty() || jpeg.size() > 8u * 1024u * 1024u) return false;
  const std::string destino = rutaCamaraVista();
  const std::string temporal = destino + ".tmp";
  FILE *f = std::fopen(temporal.c_str(), "wb");
  if (!f) {
    if (err) *err = "no se pudo escribir " + temporal + ": " + std::strerror(errno);
    return false;
  }
  const size_t escritos = std::fwrite(jpeg.data(), 1, jpeg.size(), f);
  std::fclose(f);
  if (escritos != jpeg.size()) {
    if (err) *err = "cuadro truncado en " + temporal;
    return false;
  }
  if (std::rename(temporal.c_str(), destino.c_str()) != 0) {
    if (err) *err = "no se pudo dejar en su sitio " + destino + ": " + std::strerror(errno);
    return false;
  }
  return true;
}

std::map<std::string, std::string> leerServeConf() { return paresDe(rutaServeConf()); }
std::map<std::string, std::string> leerEstadoHub() { return paresDe(rutaHub()); }

std::string textoAjuste() {
  std::string s;
  readSmallFile(rutaAjuste(), s);
  return s;
}

std::vector<std::string> historial(int n) {
  std::string s;
  std::vector<std::string> lineas;
  if (!readSmallFile(rutaHistorial(), s)) return lineas;
  size_t inicio = 0;
  while (inicio <= s.size()) {
    size_t fin = s.find('\n', inicio);
    if (fin == std::string::npos) fin = s.size();
    const std::string l = recortar(s.substr(inicio, fin - inicio));
    inicio = fin + 1;
    if (!l.empty()) lineas.push_back(l);
    if (fin == s.size()) break;
  }
  if (n > 0 && (int)lineas.size() > n) lineas.erase(lineas.begin(), lineas.end() - n);
  return lineas;
}

/* ---------------- the defaults and those saved per network ---------------- */

std::string rutaServeConf() {
  /* the same path the watcher reads (src/main.cpp), so that "factory" means the same here and there: what the program
     brings, corrected with what the user put in serve.conf. */
  return rutaConfigOdyssey("serve.conf");
}

std::map<std::string, double> valoresFabrica() {
  /* The numbers the viewer starts with, read from the code: weave.h (10 of filter, 1 of pitch and of gains, 0 for the rest),
     vkui.h and vkview.cpp (3D Output 50 and rest plane 55 as soon as the weave is on), and the jitter and the edge VkWeave
     brings. They are not limits: they are the real starting values. */
  static const struct { const char *clave; double valor; } kFabrica[] = {
      {"fase", 0.0},          {"paso", 1.0},          {"filtro", 10.0},
      {"crosstalk", 0.0},     {"crosstalk_base", 0.0128535}, {"conv", 0.0}, {"rampa_x", 0.0},
      {"rampa_y", 0.0},       {"rampa_x_teclas", 0.0}, {"rampa_y_teclas", 0.0},
      {"fondo", 1.0},         {"frente", 1.0},        {"empuje_fondo", 0.0},
      {"empuje_frente", 0.0}, {"planos", 0.0},        {"muestras", 0.0},
      {"temblor", 0.25},      {"canto", 0.004},       {"fase_temblor", 0.0},
      {"relieve", 50.0},      {"apoyo", 55.0},
  };
  std::map<std::string, double> v;
  for (const auto &f : kFabrica) v[f.clave] = f.valor;
  /* serve.conf rules on top: it uses the same words as this channel. */
  for (const auto &par : paresDe(rutaServeConf())) {
    const Clave *c = buscarClave(par.first);
    if (!c) continue;                     /* `modo`, `pantalla`, `espera`... are not weave numbers */
    double d = std::strtod(numeroADouble(par.second).c_str(), nullptr);
    if (d < c->minimo) d = c->minimo;
    if (d > c->maximo) d = c->maximo;
    if (c->entero) d = std::floor(d + 0.5);
    v[par.first] = d;
  }
  return v;
}

bool fijarEnServeConf(const std::map<std::string, std::string> &settings, std::string *err) {
  if (settings.empty()) return true;
  const std::string ruta = rutaServeConf();
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(ruta).parent_path(), ec);
  if (ec) {
    if (err) *err = "Could not create the settings folder: " + ec.message();
    return false;
  }
  // Lock a separate file: renaming serve.conf replaces its inode. Hold this
  // lock from the initial read through the backup and the final replacement.
  const std::string lockPath = ruta + ".lock";
  const auto closeLock = [](FILE *file) { std::fclose(file); };
  std::unique_ptr<FILE, decltype(closeLock)> lock(std::fopen(lockPath.c_str(), "ae"), closeLock);
  if (!lock) {
    if (err) *err = "Could not open the settings lock: " + std::string(std::strerror(errno));
    return false;
  }
  int locked;
#ifdef _WIN32
  /* Windows: the lock file's first byte, held until it is closed */
  OVERLAPPED whole{};
  locked = LockFileEx((HANDLE)_get_osfhandle(_fileno(lock.get())), LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &whole) ? 0 : -1;
  if (locked != 0) errno = EACCES;
#else
  do {
    locked = ::flock(::fileno(lock.get()), LOCK_EX);
  } while (locked != 0 && errno == EINTR);
#endif
  if (locked != 0) {
    if (err) *err = "Could not lock the settings: " + std::string(std::strerror(errno));
    return false;
  }

  std::string contenido;
  const bool existia = readSmallFile(ruta, contenido);
  if (!existia && (std::filesystem::exists(ruta, ec) || ec)) {
    if (err) *err = "Could not read the existing settings: " + ruta;
    return false;
  }
  std::vector<std::string> lineas;
  size_t inicio = 0;
  while (inicio <= contenido.size()) {
    size_t fin = contenido.find('\n', inicio);
    const bool ultimo = (fin == std::string::npos);
    if (ultimo) fin = contenido.size();
    lineas.push_back(contenido.substr(inicio, fin - inicio));
    inicio = fin + 1;
    if (ultimo) break;
  }
  std::set<std::string> updated;
  for (std::string &l : lineas) {
    const std::string limpio = recortar(l);
    if (limpio.empty() || limpio[0] == '#') continue;
    const size_t eq = limpio.find('=');
    if (eq == std::string::npos) continue;
    const auto setting = settings.find(strLower(recortar(limpio.substr(0, eq))));
    if (setting == settings.end()) continue;
    l = setting->first + " = " + setting->second;
    updated.insert(setting->first);
  }
  for (const auto &[key, value] : settings) {
    if (updated.count(key)) continue;
    // Insert new keys before the final empty line.
    const auto end = recortar(lineas.back()).empty() ? lineas.end() - 1 : lineas.end();
    lineas.insert(end, key + " = " + value);
  }
  while (lineas.size() > 1 && recortar(lineas.back()).empty() && recortar(lineas[lineas.size() - 2]).empty())
    lineas.pop_back();
  std::string salida;
  for (size_t i = 0; i < lineas.size(); i++)
    if (i + 1 < lineas.size() || !lineas[i].empty()) salida += lineas[i] + "\n";

  const std::string temporal = ruta + ".tmp";
  FILE *f = std::fopen(temporal.c_str(), "we");
  if (!f) {
    if (err) *err = "no se pudo escribir " + temporal + ": " + std::strerror(errno);
    return false;
  }
  const bool written = std::fwrite(salida.data(), 1, salida.size(), f) == salida.size();
  const bool closed = std::fclose(f) == 0;
  if (!written || !closed) {
    if (err) *err = "Could not finish writing the settings: " + ruta;
    ::unlink(temporal.c_str());
    return false;
  }
  if (existia) {
    // Preserve the documented backup name and only replace it with a complete copy.
    const std::string backup = ruta + ".auterior";
    const std::string stagedBackup = backup + ".tmp";
    if (!std::filesystem::copy_file(ruta, stagedBackup, std::filesystem::copy_options::overwrite_existing, ec) ||
        std::rename(stagedBackup.c_str(), backup.c_str()) != 0)
      ::unlink(stagedBackup.c_str());
  }
  if (std::rename(temporal.c_str(), ruta.c_str()) != 0) {
    if (err) *err = "no se pudo dejar en su sitio " + ruta + ": " + std::strerror(errno);
    ::unlink(temporal.c_str());
    return false;
  }
  return true;
}

bool fijarEnServeConf(const std::string &clave, const std::string &valor, std::string *err) {
  return fijarEnServeConf({{clave, valor}}, err);
}

/* ---------------- «do not ask again» ---------------- */

std::string rutaRecordar() { return rutaEstadoOdyssey("recordar"); }
std::string rutaBarra() { return rutaEstadoOdyssey("barra"); }
std::string rutaPanel() { return rutaEstadoOdyssey("panel.pid"); }
std::string panelHiddenPath() { return rutaEstadoOdyssey("panel.hidden"); }
bool panelHidden(long pid) {
  long hidden = 0;
  if (FILE *f = std::fopen(panelHiddenPath().c_str(), "re")) {
    if (std::fscanf(f, "%ld", &hidden) != 1) hidden = 0;
    std::fclose(f);
  }
  return pid > 1 && hidden == pid;
}

/* (v1.18) the pending notice: «time\ncount\ntitle\nline...», written whole in one go (rename) */
bool pedirAviso(const std::string &titulo, const std::vector<std::string> &lineas, int cuenta, std::string *err) {
  const std::string destino = rutaEstadoOdyssey("aviso"), temporal = destino + ".tmp";
  FILE *f = std::fopen(temporal.c_str(), "we");
  if (!f) {
    if (err) *err = "no se pudo escribir " + temporal + ": " + std::strerror(errno);
    return false;
  }
  std::fprintf(f, "%ld\n%d\n%s\n", (long)std::time(nullptr), cuenta, titulo.c_str());
  for (const std::string &l : lineas) std::fprintf(f, "%s\n", l.c_str());
  std::fclose(f);
  if (std::rename(temporal.c_str(), destino.c_str()) != 0) {
    if (err) *err = "no se pudo dejar en su sitio " + destino + ": " + std::strerror(errno);
    return false;
  }
  return true;
}

bool tomarAviso(std::string &titulo, std::vector<std::string> &lineas, int &cuenta) {
  const std::string ruta = rutaEstadoOdyssey("aviso");
  std::string txt;
  if (!readSmallFile(ruta, txt)) return false;
  ::unlink(ruta.c_str());
  std::vector<std::string> l;
  size_t ini = 0;
  while (ini < txt.size()) {
    size_t fin = txt.find('\n', ini);
    if (fin == std::string::npos) fin = txt.size();
    l.push_back(txt.substr(ini, fin - ini));
    ini = fin + 1;
  }
  if (l.size() < 3 || std::time(nullptr) - std::atol(l[0].c_str()) > 600) return false;
  cuenta = std::atoi(l[1].c_str());
  titulo = l[2];
  lineas.assign(l.begin() + 3, l.end());
  return !titulo.empty();
}

bool pedirRecordar(const std::string &app, const std::string &modo, std::string *err) {
  if (app.empty()) {
    if (err) *err = "no se sabe de que aplicacion es la ventana";
    return false;
  }
  const std::string ruta = rutaRecordar(), temporal = ruta + ".tmp";
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(ruta).parent_path(), ec);
  FILE *f = std::fopen(temporal.c_str(), "we");
  if (!f) {
    if (err) *err = "no se pudo escribir " + temporal + ": " + std::strerror(errno);
    return false;
  }
  std::fprintf(f, "app = %s\nmodo = %s\n", app.c_str(), modo.empty() ? "no" : modo.c_str());
  std::fclose(f);
  if (std::rename(temporal.c_str(), ruta.c_str()) != 0) {
    if (err) *err = "no se pudo dejar en su sitio " + ruta + ": " + std::strerror(errno);
    return false;
  }
  return true;
}

bool tomarRecordar(std::string &app, std::string &modo) {
  const std::string ruta = rutaRecordar();
  if (::access(ruta.c_str(), R_OK) != 0) return false;   /* the normal case: there is no message */
  const std::map<std::string, std::string> pares = paresDe(ruta);
  ::unlink(ruta.c_str());
  const auto a = pares.find("app"), m = pares.find("modo");
  if (a == pares.end() || m == pares.end() || a->second.empty()) return false;
  app = strLower(a->second);
  modo = strLower(m->second);
  if (modo != "sbs" && modo != "tb" && modo != "conv" && modo != "flat" && modo != "suave")
    modo.clear();   /* `no` and anything odd */
  return true;
}

std::vector<std::pair<std::string, std::string>> leerAutoEnServeConf() {
  std::vector<std::pair<std::string, std::string>> rules;
  std::string contents;
  if (!readSmallFile(rutaServeConf(), contents)) return rules;
  std::istringstream lines(contents);
  for (std::string line; std::getline(lines, line);) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos || strLower(recortar(line.substr(0, eq))) != "auto") continue;
    std::string value = line.substr(eq + 1);
    if (const size_t comment = value.find('#'); comment != std::string::npos) value.resize(comment);
    std::replace(value.begin(), value.end(), ',', ' ');
    std::istringstream pairs(value);
    for (std::string pair; pairs >> pair;) {
      const size_t colon = pair.find(':');
      if (colon == std::string::npos || colon == 0) continue;
      const std::string app = strLower(pair.substr(0, colon)), mode = strLower(pair.substr(colon + 1));
      const auto old = std::find_if(rules.begin(), rules.end(), [&](const auto &r) { return r.first == app; });
      if (old == rules.end()) rules.emplace_back(app, mode);
      else old->second = mode;
    }
  }
  return rules;
}

bool fijarAutoEnServeConf(const std::string &app, const std::string &modo, std::string *err) {
  const std::string ruta = rutaServeConf();
  std::string contenido;
  const bool existia = readSmallFile(ruta, contenido);
  std::vector<std::string> lineas;
  size_t inicio = 0;
  while (inicio < contenido.size()) {
    size_t fin = contenido.find('\n', inicio);
    if (fin == std::string::npos) fin = contenido.size();
    lineas.push_back(contenido.substr(inicio, fin - inicio));
    inicio = fin + 1;
  }
  bool cambio = false;
  std::vector<std::string> salen;
  for (const std::string &l : lineas) {
    const std::string limpio = recortar(l);
    const size_t eq = limpio.find('=');
    if (limpio.empty() || limpio[0] == '#' || eq == std::string::npos ||
        strLower(recortar(limpio.substr(0, eq))) != "auto") {
      salen.push_back(l);
      continue;
    }
    /* auto = mpv:sbs, haruna:tb  -> only this application's pair is removed */
    std::string resto, par;
    const std::string valor = limpio.substr(eq + 1) + ",";
    for (char c : valor) {
      if (c != ',' && c != ' ' && c != '\t') {
        par += c;
        continue;
      }
      if (par.empty()) continue;
      const size_t dd = par.find(':');
      if (dd != std::string::npos && strLower(par.substr(0, dd)) == app) {
        cambio = true;
      } else {
        resto += (resto.empty() ? "" : ", ") + par;
      }
      par.clear();
    }
    if (!resto.empty()) salen.push_back("auto = " + resto);
  }
  if (!modo.empty()) {
    salen.push_back("auto = " + app + ":" + modo);
    cambio = true;
  }
  if (!cambio) return true;   /* it was not noted and there is nothing to note */
  std::string salida;
  for (const std::string &l : salen) salida += l + "\n";
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(ruta).parent_path(), ec);
  if (existia)
    std::filesystem::copy_file(ruta, ruta + ".auterior", std::filesystem::copy_options::overwrite_existing, ec);
  const std::string temporal = ruta + ".tmp";
  FILE *f = std::fopen(temporal.c_str(), "we");
  if (!f) {
    if (err) *err = "no se pudo escribir " + temporal + ": " + std::strerror(errno);
    return false;
  }
  std::fputs(salida.c_str(), f);
  std::fclose(f);
  if (std::rename(temporal.c_str(), ruta.c_str()) != 0) {
    if (err) *err = "no se pudo dejar en su sitio " + ruta + ": " + std::strerror(errno);
    return false;
  }
  return true;
}

int diferencias(const std::map<std::string, double> &numeros, const std::map<std::string, double> &base,
                std::vector<std::string> *nombres) {
  int n = 0;
  for (const auto &kv : numeros) {
    const auto it = base.find(kv.first);
    const double ref = it == base.end() ? 0.0 : it->second;
    if (std::fabs(kv.second - ref) > 1e-6) {
      ++n;
      if (nombres) nombres->push_back(kv.first);
    }
  }
  return n;
}

std::string rutaPerfiles() { return rutaAjusteOdyssey("perfiles"); }   /* (v1.18) a setting: in ~/.config/spatialhub */

std::map<std::string, std::map<std::string, double>> leerPerfiles() {
  std::map<std::string, std::map<std::string, double>> todo;
  std::string contenido;
  if (!readSmallFile(rutaPerfiles(), contenido)) return todo;
  std::string seccion;
  size_t inicio = 0;
  while (inicio <= contenido.size()) {
    size_t fin = contenido.find('\n', inicio);
    if (fin == std::string::npos) fin = contenido.size();
    const std::string l = recortar(contenido.substr(inicio, fin - inicio));
    inicio = fin + 1;
    if (l.empty() || l[0] == '#') continue;
    if (l.front() == '[') {
      const size_t eq = l.find('=');
      const size_t cierre = l.find(']');
      if (eq == std::string::npos || cierre == std::string::npos || cierre < eq) {
        seccion.clear();
        continue;
      }
      seccion = expandir(recortar(l.substr(eq + 1, cierre - eq - 1)));
      continue;
    }
    if (seccion.empty()) continue;
    const size_t eq = l.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = strLower(recortar(l.substr(0, eq)));
    if (!buscarClave(k)) continue;   /* if the file is meddled with by hand, the unknown is ignored */
    const std::string valor = recortar(l.substr(eq + 1));
    todo[seccion][k] = std::strtod(numeroADouble(valor).c_str(), nullptr);
  }
  return todo;
}

static bool escribirPerfiles(const std::map<std::string, std::map<std::string, double>> &todo,
                             std::string *err) {
  const std::string destino = rutaPerfiles();
  const std::string temporal = destino + ".tmp";
  FILE *f = std::fopen(temporal.c_str(), "we");
  if (!f) {
    if (err) *err = "no se pudo escribir " + temporal + ": " + std::strerror(errno);
    return false;
  }
  std::fputs("# The numbers left set for each network (.onnx). They serve two purposes: knowing which\n"
             "# network differs from its defaults, and being able to go back with the revert button.\n"
             "# Lines may be removed by hand if needed; what is unknown is ignored.\n",
             f);
  for (const auto &p : todo) {
    std::fprintf(f, "\n[ruta=%s]\n", p.first.c_str());
    for (const auto &kv : p.second) std::fprintf(f, "%s = %s\n", kv.first.c_str(),
                                                 std::to_string(kv.second).c_str());
  }
  std::fclose(f);
  if (std::rename(temporal.c_str(), destino.c_str()) != 0) {
    if (err) *err = "no se pudo dejar en su sitio " + destino + ": " + std::strerror(errno);
    return false;
  }
  return true;
}

bool guardarPerfil(const std::string &modelo, const std::map<std::string, double> &numeros,
                   std::string *err) {
  if (modelo.empty()) {
    if (err) *err = "no hay red que anotar";
    return false;
  }
  auto todo = leerPerfiles();
  if (todo[modelo] == numeros) return true;   /* no rewriting for its own sake */
  todo[modelo] = numeros;
  return escribirPerfiles(todo, err);
}

bool borrarPerfil(const std::string &modelo, std::string *err) {
  auto todo = leerPerfiles();
  if (!todo.count(modelo)) return true;
  todo.erase(modelo);
  return escribirPerfiles(todo, err);
}

std::string rutaSeleccion() { return rutaAjusteOdyssey("seleccion"); }   /* (v1.18) a setting: in ~/.config/spatialhub */

std::vector<std::string> leerSeleccion() {
  std::vector<std::string> rutas;
  std::string contenido;
  if (!readSmallFile(rutaSeleccion(), contenido)) return rutas;
  size_t inicio = 0;
  while (inicio <= contenido.size()) {
    size_t fin = contenido.find('\n', inicio);
    if (fin == std::string::npos) fin = contenido.size();
    const std::string l = recortar(contenido.substr(inicio, fin - inicio));
    inicio = fin + 1;
    if (l.empty() || l[0] == '#') continue;
    rutas.push_back(expandir(l));
  }
  return rutas;
}

bool guardarSeleccion(const std::vector<std::string> &rutas, std::string *err) {
  const std::string destino = rutaSeleccion();
  const std::string temporal = destino + ".tmp";
  FILE *f = std::fopen(temporal.c_str(), "we");
  if (!f) {
    if (err) *err = "no se pudo escribir " + temporal + ": " + std::strerror(errno);
    return false;
  }
  std::fputs("# The networks the settings window has at hand (the list on the right). They are just\n"
             "# paths: the viewer does not read them. One per line.\n", f);
  for (const std::string &r : rutas) std::fprintf(f, "%s\n", r.c_str());
  std::fclose(f);
  if (std::rename(temporal.c_str(), destino.c_str()) != 0) {
    if (err) *err = "no se pudo dejar en su sitio " + destino + ": " + std::strerror(errno);
    return false;
  }
  return true;
}

}  /* namespace ajuste */
