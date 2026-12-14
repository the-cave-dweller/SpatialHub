/* plugin_panel.h — (2.8.0) the hub's side of plugins' panel modules (include/spatialhub/plugin.h, SHP_PANEL_*). Each installed
   plugin that is enabled, applies here and names a `panel` module is opened once per process; its pages go into the page registry
   (hub_pages.h) after the built-in ones, and its rows are drawn by the hub as its own. Row ids reach preferencias.cpp's `aplicar`
   as "plg:<plugin id>:<row id>" and are handed back to the module without that prefix.

   A module that cannot be opened, speaks another ABI or has no pages is left out with one line in the log, and the hub goes on as if
   it were not installed. A text field (SHP_ROW_TEXT) is shown with its value; typing in it is not offered yet.

   SPATIALHUB_PLUGINS=0 opens none (tests that must look like before). Only preferencias.cpp includes it. */
#pragma once

#ifdef _WIN32
#include "plataforma.h"   /* plat::loadModule (LoadLibraryExW) */
#else
#include <dlfcn.h>
#endif

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "../include/spatialhub/plugin.h"
#include "idioma.h"
#include "plugin_catalog.h"
#include "vkui.h"

namespace pluginpanel {

/* one opened module */
struct Loaded {
  std::string id, dir;
  void *library = nullptr;
  const ShpPanelModule *module = nullptr;
  void *self = nullptr;
  ShpPanelHost host{};
  std::string configPath, stateDir, configDir;
  std::vector<std::pair<std::string, std::string>> lang;   /* Spanish, this language's; from the plugin's lang.tsv */
  std::vector<std::unique_ptr<std::string>> kept;          /* translations handed out (they must outlive the call) */
  /* while `rows` runs: where its rows go */
  std::vector<Hud::ItemPanel> *items = nullptr;
  std::vector<std::string> *ids = nullptr;
  std::string notice;
  bool refill = false;
};

inline std::vector<std::unique_ptr<Loaded>> &loaded() {
  static std::vector<std::unique_ptr<Loaded>> l;
  return l;
}

inline void hostLog(void *c, const char *line) {
  std::fprintf(stderr, "[%s] %s\n", static_cast<Loaded *>(c)->id.c_str(), line ? line : "");
}
inline const char *hostTr(void *c, const char *spanish) {
  Loaded *p = static_cast<Loaded *>(c);
  if (!spanish) return "";
  const char *ours = idioma::tr(spanish);
  if (std::strcmp(ours, spanish) != 0 || idioma::actual() == 0) return ours;   /* the hub knows it, or the language is Spanish */
  for (const auto &[es, here] : p->lang)
    if (es == spanish && !here.empty()) {
      p->kept.push_back(std::make_unique<std::string>(here));
      return p->kept.back()->c_str();
    }
  return spanish;
}
inline std::string str(const char *s) { return s ? std::string(s) : std::string(); }
inline void hostAddRow(void *c, const ShpRow *r) {
  Loaded *p = static_cast<Loaded *>(c);
  if (!p->items || !r || r->struct_size < offsetof(ShpRow, reserved)) return;
  Hud::ItemPanel it;
  switch (r->kind) {
  case SHP_ROW_SECTION: it.tipo = Hud::ItemPanel::Seccion; break;
  case SHP_ROW_INFO: it.tipo = Hud::ItemPanel::Info; break;
  case SHP_ROW_SWITCH: it.tipo = Hud::ItemPanel::Interruptor; break;
  case SHP_ROW_SLIDER: it.tipo = Hud::ItemPanel::Deslizador; break;
  case SHP_ROW_CHOICE: it.tipo = Hud::ItemPanel::Desplegable; break;
  case SHP_ROW_BUTTON: it.tipo = Hud::ItemPanel::Boton; break;
  case SHP_ROW_TEXT: it.tipo = Hud::ItemPanel::Texto; break;
  default: return;
  }
  it.rotulo = str(r->label), it.valorTexto = str(r->value_text), it.ayuda = str(r->help), it.nota = str(r->note);
  it.valor = r->value != 0 && !(r->flags & SHP_ROW_GREY);
  if (r->kind == SHP_ROW_SLIDER && r->max > r->min) it.frac = (r->number - r->min) / (r->max - r->min);
  for (uint32_t k = 0; k < r->option_count && r->options; k++) it.opciones.push_back(str(r->options[k]));
  it.elegido = r->chosen;
  if (r->kind == SHP_ROW_CHOICE && it.valorTexto.empty() && it.elegido >= 0 && (size_t)it.elegido < it.opciones.size())
    it.valorTexto = it.rotulo + " · " + it.opciones[(size_t)it.elegido];
  p->items->push_back(std::move(it));
  p->ids->push_back(r->id && r->id[0] ? "plg:" + p->id + ":" + r->id : std::string());
}
inline void hostNotice(void *c, const char *text) { static_cast<Loaded *>(c)->notice = str(text); }
inline void hostRefill(void *c) { static_cast<Loaded *>(c)->refill = true; }

/* a plugin's lang.tsv: Spanish, then the languages in idioma's order after it (English, French, German, Chinese, Japanese, Russian) */
inline void readLang(Loaded &p, const std::string &path) {
  std::string text;
  if (!plugins::readText(path, &text)) return;
  const int lang = idioma::actual();
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    std::vector<std::string> cols;
    for (size_t a = 0; a <= line.size();) {
      const size_t b = std::min(line.find('\t', a), line.size());
      cols.push_back(line.substr(a, b - a));
      a = b + 1;
    }
    if (lang > 0 && (size_t)lang < cols.size()) p.lang.push_back({cols[0], cols[(size_t)lang]});
  }
}

/* the module's library: dlopen on Linux, LoadLibraryExW on Windows (plataforma.h) */
inline void *openLibrary(const std::string &path, std::string &why) {
#ifdef _WIN32
  void *lib = plat::loadModule(path);
  if (!lib) why = "could not load " + path;
#else
  void *lib = ::dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!lib) why = ::dlerror();
#endif
  return lib;
}
inline void *librarySymbol(void *lib, const char *name) {
#ifdef _WIN32
  return plat::moduleSymbol(lib, name);
#else
  return ::dlsym(lib, name);
#endif
}
inline void closeLibrary(void *lib) {
#ifdef _WIN32
  plat::freeModule(lib);
#else
  ::dlclose(lib);
#endif
}

/* opens the panel modules of the plugins the catalogue shows here. Called once per process; `facts` decides `requires` */
inline void open(const plugins::Facts &facts) {
  static bool done = false;
  if (done) return;
  done = true;
  if (const char *e = std::getenv("SPATIALHUB_PLUGINS"); e && std::strcmp(e, "0") == 0) return;
  const std::vector<plugins::Installed> inst = plugins::installed();
  for (const plugins::Item &item : plugins::catalogue(inst, facts, plugins::choices())) {
    if (!item.installed || !item.shown() || !item.installed->abiOk || item.installed->manifest.panel.empty()) continue;
    const std::string path = item.installed->module(item.installed->manifest.panel);
    if (path.empty()) continue;
    std::string why;
    void *lib = openLibrary(path, why);
    if (!lib) {
      std::fprintf(stderr, "[plugins] %s: %s\n", item.entry.id.c_str(), why.c_str());
      continue;
    }
    auto entry = reinterpret_cast<ShpPanelEntry>(librarySymbol(lib, SHP_PANEL_ENTRY_SYMBOL));
    const ShpPanelModule *m = entry ? entry(SHP_ABI_VERSION) : nullptr;
    if (!m || m->struct_size < sizeof(ShpPanelModule) || m->abi_version != SHP_ABI_VERSION || !m->rows || m->page_count == 0 || !m->pages) {
      std::fprintf(stderr, "[plugins] %s: no panel module of ABI %u in %s\n", item.entry.id.c_str(), SHP_ABI_VERSION, path.c_str());
      closeLibrary(lib);
      continue;
    }
    auto p = std::make_unique<Loaded>();
    p->id = item.entry.id, p->dir = item.installed->dir, p->library = lib, p->module = m;
    p->configPath = plugins::settingsPath(p->id), p->stateDir = plugins::stateDir(p->id), p->configDir = plugins::configDir();
    if (!item.installed->manifest.lang.empty()) readLang(*p, item.installed->module(item.installed->manifest.lang));
    p->host.struct_size = sizeof(ShpPanelHost), p->host.abi_version = SHP_ABI_VERSION, p->host.context = p.get();
    p->host.log = hostLog, p->host.tr = hostTr, p->host.add_row = hostAddRow, p->host.notice = hostNotice, p->host.refill = hostRefill;
    p->host.plugin_dir = p->dir.c_str(), p->host.config_path = p->configPath.c_str(), p->host.state_dir = p->stateDir.c_str();
    p->host.config_dir = p->configDir.c_str();
    p->self = m->create ? m->create(&p->host) : nullptr;
    if (m->create && !p->self) {
      std::fprintf(stderr, "[plugins] %s: its panel module declined to start\n", p->id.c_str());
      closeLibrary(lib);
      continue;
    }
    std::fprintf(stderr, "[plugins] %s %s: %u page(s) in the hub\n", p->id.c_str(), str(m->version).c_str(), m->page_count);
    loaded().push_back(std::move(p));
  }
}

inline Loaded *byId(const std::string &id) {
  for (auto &p : loaded())
    if (p->id == id) return p.get();
  return nullptr;
}

/* the rows of one of a module's pages */
inline void rows(Loaded &p, uint32_t page, std::vector<Hud::ItemPanel> &items, std::vector<std::string> &ids) {
  p.items = &items, p.ids = &ids;
  p.module->rows(p.self, page);
  p.items = nullptr, p.ids = nullptr;
}
inline std::string note(Loaded &p, uint32_t page) {
  if (!p.module->note) return {};
  char buf[128] = {};
  const int n = p.module->note(p.self, page, buf, sizeof buf);
  return n > 0 ? std::string(buf, std::min((size_t)n, sizeof buf - 1)) : std::string();
}
inline bool applies(Loaded &p, uint32_t page, const ShpPlace &place) { return !p.module->applies || p.module->applies(p.self, page, &place); }

/* "plg:<id>:<row>" from the hub: true when the page must be filled again */
inline bool apply(const std::string &id, int sub, float frac, bool released, std::string *notice) {
  const size_t colon = id.find(':', 4);
  if (id.rfind("plg:", 0) != 0 || colon == std::string::npos) return false;
  Loaded *p = byId(id.substr(4, colon - 4));
  if (!p || !p->module->apply) return false;
  const std::string row = id.substr(colon + 1);
  ShpAction a{};
  a.struct_size = sizeof a, a.id = row.c_str(), a.sub = sub, a.fraction = frac, a.released = released ? 1u : 0u;
  p->notice.clear(), p->refill = false;
  const bool changed = p->module->apply(p->self, 0, &a) != 0;
  if (notice && !p->notice.empty()) *notice = p->notice;
  return changed || p->refill;
}

}  // namespace pluginpanel
