/* hub_pages.h — (2.8.0) the hub's page registry. Each tab or page of the settings panel is registered once with its number
   (what the rest of the panel knows it by: panel_layout.h), its name, its title, the note under its title and the
   function that fills its rows. preferencias.cpp registers the built-in ones in their old order; a plugin's panel module
   adds pages after them (plugin_panel.h). What used to be the chain of `if (st.pestana == N)` that filled the rows and the
   fixed lists of titles and notes is read from here, so the panel draws exactly what it drew before.

   A page whose `available` is false fills the rows of `fallback` instead (Fondos without its switch on falls back to the
   games' list, as it always did). Header-only and generic over the context the fillers take; tools/test_hub_pages.cpp */
#pragma once

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace hubpages {

template <class Ctx>
struct Page {
  int tab = -1;                                       /* its number; plugins' start at panellayout::kTabsThereAre */
  std::string key;                                    /* "juegos", "fondos", "<plugin>:<page>" */
  std::function<std::string(const Ctx &)> title;     /* "" hides it (a page that does not apply here) */
  std::function<std::string(const Ctx &)> note;       /* the text under the title; none: the page has no note */
  std::function<bool(const Ctx &)> available;         /* none: always */
  std::function<void(Ctx &)> rows;
  std::string plugin;                                 /* the plugin it comes from; "" built in */
};

template <class Ctx>
class Registry {
 public:
  void add(Page<Ctx> p) {
    for (Page<Ctx> &q : pages_)
      if (q.tab == p.tab) {
        q = std::move(p);
        return;
      }
    pages_.push_back(std::move(p));
  }
  /* takes out every page of a plugin (it was turned off or removed) */
  void removePlugin(const std::string &plugin) {
    std::vector<Page<Ctx>> keep;
    for (Page<Ctx> &p : pages_)
      if (p.plugin != plugin) keep.push_back(std::move(p));
    pages_ = std::move(keep);
  }
  const Page<Ctx> *at(int tab) const {
    for (const Page<Ctx> &p : pages_)
      if (p.tab == tab) return &p;
    return nullptr;
  }
  const std::vector<Page<Ctx>> &pages() const { return pages_; }
  /* the next free number for a plugin's page */
  int nextTab(int least) const {
    int n = least;
    for (const Page<Ctx> &p : pages_) n = std::max(n, p.tab + 1);
    return n;
  }
  /* the titles by number, "" for a number no page has */
  std::vector<std::string> titles(const Ctx &c) const {
    std::vector<std::string> out;
    for (const Page<Ctx> &p : pages_) {
      if (p.tab < 0) continue;
      if ((size_t)p.tab >= out.size()) out.resize((size_t)p.tab + 1);
      out[(size_t)p.tab] = p.title ? p.title(c) : std::string();
    }
    return out;
  }
  /* the notes by number, as far as the last page that has one */
  std::vector<std::string> notes(const Ctx &c) const {
    std::vector<std::string> out;
    for (const Page<Ctx> &p : pages_) {
      if (p.tab < 0 || !p.note) continue;
      if ((size_t)p.tab >= out.size()) out.resize((size_t)p.tab + 1);
      out[(size_t)p.tab] = p.note(c);
    }
    return out;
  }
  /* fills the rows of `tab`; an unknown tab, or one not available, those of `fallback`. False: nothing was filled */
  bool fill(int tab, int fallback, Ctx &c) const {
    const Page<Ctx> *p = at(tab);
    if (!p || !p->rows || (p->available && !p->available(c))) p = at(fallback);
    if (!p || !p->rows) return false;
    p->rows(c);
    return true;
  }

 private:
  std::vector<Page<Ctx>> pages_;
};

}  // namespace hubpages
