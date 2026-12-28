#pragma once

#include "pad_launcher.h"
#include "games_order.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

// Both the input graph and the HUD use these same half-open grid rectangles.
// Retain the original action IDs for requests to the running viewer.
namespace dashboard {
using A = padlauncher::Action;
enum Page { Home, Games, Picture, Tools, Options };
// The glass and caption are baked once. The jacket moves separately.
struct PlayingPanel {
  std::vector<uint8_t> rgba;
  int w = 0, h = 0;
  float center = 0, coverX = 0, coverY = 0, coverW = 0, coverH = 0;
};
struct Game {
  std::string id, name;
  std::shared_ptr<const std::vector<uint8_t>> pixels{};
  int width = 0, height = 0;
  bool recent = false;
  std::shared_ptr<const std::vector<uint8_t>> backdrop{};
  std::string store = "Steam";
  std::shared_ptr<const PlayingPanel> panel{};
  long long lastPlayed = 0;
};
struct Tile {
  A action = A::None;
  int x = 0, y = 0, w = 0, h = 0, game = -1, source = -1;
};
inline bool pinnable(A a) {
  return a > A::None && a < A::Console && a != A::Play && a != A::Resume && a != A::Hub;
}
struct Model {
  bool console = false, neural = false, offload = false;
  bool active = false, depth = true, fonds = false, playing = false, gameActive = false, full = false, confirming = false;
  int page = 0, focus = 0, lastRow = 0;
  // Keep the recent-game order intact for Home. Only this index is alphabetical.
  struct Source {
    std::string name;
    int count = 0;
  };
  struct Letter {
    std::string label;
    int first;
  };
  std::vector<Source> sources;
  std::vector<std::pair<int, std::string>> accounts;
  std::vector<Letter> letters;
  std::vector<int> order;
  std::string filter;
  int position = 0;
  bool storeView = false, listView = false, fromHome = false;
  struct Parent {
    int page = -1, focus = 0;
    bool stores = false, library = false;
  } parent;
  std::vector<std::pair<std::string, std::string>> outputs;
  int screen = -1;
  bool picking() const { return screen >= 0 && screen < int(outputs.size()); }
  void pickScreen(int step) {
    if (playing || confirming || outputs.empty()) return;
    const int n = int(outputs.size());
    if (!picking()) {
      screen = 0;
      for (int i = 0; i < n; ++i)
        if (outputs[i].first == output) screen = i;
    }
    screen = (screen + step + n) % n;
  }
  bool canOpenSettings() const { return !confirming && !picking() && section() != Options; }
  bool settingsHint() const {
    return canOpenSettings() && !browsing() && (section() != Home || !pinned(A::Settings));
  }
  void settings(const padlauncher::State &s) {
    if (!canOpenSettings()) return;
    const Parent origin{page, focus, storeView, fromHome};
    // Only video playback hides Games. Settings is always the final page.
    turn(pages() - 1 - page, s);
    parent = origin;
  }
  static constexpr int capacity = 5, listCapacity = 6;
  std::string output, clock, mediaTitle, rate, fps, generator, notice;
  std::vector<Game> games;
  std::vector<Tile> tiles;
  std::vector<A> pins;
  std::array<int, 5> last{};
  int pages() const { return playing && !gameActive ? 4 : 5; }
  Page section(int i) const { return static_cast<Page>(i + (playing && !gameActive && i > 0)); }
  Page section() const { return section(page); }
  Tile current() const { return focus >= 0 && focus < (int)tiles.size() ? tiles[focus] : Tile{}; }
  bool pinned(A a) const { return std::find(pins.begin(), pins.end(), a) != pins.end(); }
  bool nowPlaying() const { return gameActive && section() == Games; }
  std::string query;
  int findStart = -1;
  bool found = false;
  bool beginFind() {
    if (!acceptsPointer() || !browsing() || !listView || confirming || picking() || findStart >= 0) return false;
    query.clear();
    findStart = position;
    found = true;
    return true;
  }
  void findTitle(const std::string &value) {
    if (findStart < 0) return;
    query = value;
    const auto key = games::sortKey(value);
    found = key.empty();
    int next = findStart;
    if (!key.empty()) {
      for (int i = 0; i < int(order.size()); ++i) {
        const auto match = games::sortKey(games[order[i]].name).find(key);
        if (match == std::string::npos) continue;
        if (!found || match == 0) next = i;
        found = true;
        if (!match) break;
      }
    }
    selectCover(next);
  }
  void endFind(bool accept) {
    if (findStart >= 0 && (!accept || !found)) selectCover(findStart);
    findStart = -1;
    query.clear();
  }
  bool acceptsPointer() const { return active && !playing; }
  // A pointer selects a neighbour first. Only a second gesture on the
  // centred game may request the launch confirmation.
  bool clickTile(int index) {
    if (!acceptsPointer() || confirming || picking() || index < 0 || index >= int(tiles.size())) return false;
    if (browsing() && index != focus) {
      selectCover(position + index - focus);
      return false;
    }
    focus = index;
    return true;
  }
  bool browsing() const { return !playing && section() == Games && !storeView && !order.empty(); }
  bool nested() const { return picking() || parent.page >= 0 || (section() == Games && (storeView || fromHome)); }
  int currentLetter() const {
    int n = 0;
    while (n + 1 < int(letters.size()) && letters[n + 1].first <= position) ++n;
    return n;
  }
  void indexGames() {
    sources.clear();
    order.clear();
    letters.clear();
    if (playing) return;
    for (int i = 0; i < int(games.size()); ++i) {
      const auto &name = games[i].store;
      auto it = std::find_if(sources.begin(), sources.end(), [&](const Source &s) { return s.name == name; });
      if (it == sources.end()) sources.push_back({name, 1});
      else ++it->count;
      if (filter.empty() || name == filter) order.push_back(i);
    }
    if (order.empty() && !filter.empty()) {
      filter.clear();
      indexGames();
      return;
    }
    std::sort(sources.begin(), sources.end(), [](const Source &a, const Source &b) {
      if ((a.name == "Steam") != (b.name == "Steam")) return a.name == "Steam";
      return a.name < b.name;
    });
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return games::before(games[a].name, games[b].name); });
    for (int i = 0; i < int(order.size()); ++i) {
      const auto initial = games::letterOf(games[order[i]].name);
      if (letters.empty() || initial != letters.back().label) letters.push_back({initial, i});
    }
    position = std::clamp(position, 0, std::max(0, int(order.size()) - 1));
  }
  void restore(const std::string &id) {
    for (int i = 0; i < int(order.size()); ++i)
      if (games[order[i]].id == id) { position = i; return; }
  }
  // The middle cover owns focus. On short shelves every game appears once.
  void covers() {
    if (playing) return;
    tiles.clear();
    const int total = int(order.size());
    if (!total) {
      focus = 0;
      tiles.push_back({A::Stores, 0, 0, 6, 6});
      tiles.push_back({A::Integrations, 6, 0, 6, 6});
      return;
    }
    const int n = std::min(listView ? listCapacity : capacity, total);
    // Keep the neighbours in view, including at the end of a partial page.
    const int first = std::clamp(position - (n - 1) / 2, 0, total - n);
    focus = listView ? position - first : n / 2;
    for (int i = 0; i < n; ++i) {
      const int index = order[(position - focus + i + total) % total];
      tiles.push_back(listView ? Tile{A::Play, 0, i, 10, 1, index} : Tile{A::Play, i * 2, 0, 2, 6, index});
    }
  }
  void selectCover(int target) {
    if (!browsing() || confirming) return;
    const int n = int(order.size());
    position = (target % n + n) % n;
    covers();
  }
  void jump(int step) {
    if (browsing() && letters.size() > 1) {
      const int n = int(letters.size());
      selectCover(letters[(currentLetter() + step + n) % n].first);
    }
  }
  void changeView() {
    if (!browsing() || confirming) return;
    listView = !listView;
    covers();
  }
  void showStores(const padlauncher::State &s) {
    if (playing || section() != Games || confirming) return;
    storeView = !storeView;
    focus = 0;
    compose(s);
    if (storeView && !filter.empty())
      for (int i = 0; i < int(tiles.size()); ++i)
        if (tiles[i].action == A::Filter && tiles[i].source >= 0 && sources[tiles[i].source].name == filter) focus = i;
  }
  bool enter(const padlauncher::State &s) {
    if (confirming || picking()) return false;
    const auto t = current();
    if (t.action == A::Settings) {
      settings(s); // Legacy Home shortcuts stay inside the controller dashboard.
      return true;
    }
    if (playing) return false;
    if (t.action == A::Library && section() == Home) {
      turn(1, s);
      fromHome = true;
    } else if (t.action == A::Stores) {
      showStores(s);
    } else if (t.action == A::Filter && storeView) {
      const std::string id = order.empty() ? "" : games[order[position]].id;
      filter = t.source < 0 ? "" : sources[t.source].name;
      position = 0;
      indexGames();
      restore(id);
      showStores(s);
    } else return false;
    return true;
  }
  bool back(const padlauncher::State &s) {
    if (picking()) screen = -1;
    else if (confirming) confirming = false;
    else if (parent.page >= 0) {
      last[page] = focus;
      page = parent.page;
      focus = parent.focus;
      storeView = parent.stores;
      fromHome = parent.library;
      parent = {};
      compose(s);
    } else if (storeView) showStores(s);
    else if (nested()) turn(-1, s);
    else return false;
    return true;
  }
  void reset(const padlauncher::State &s) {
    playing = s.media || s.game;
    gameActive = s.game;
    console = false;
    active = true;
    query.clear();
    findStart = -1;
    page = focus = lastRow = position = 0;
    parent = {};
    screen = -1;
    outputs.clear();
    accounts.clear();
    storeView = listView = fromHome = false;
    order.clear(); letters.clear(); sources.clear(); filter.clear();
    confirming = false;
    last = {};
  }
  bool available(A a, const padlauncher::State &s) const {
    switch (a) {
    case A::Console:
      return !playing && !console;
    case A::SteamStore:
      return !playing && (console || storeView);
    case A::SteamFriends:
    case A::BigPicture:
    case A::ExitConsole:
      return !playing && console;
    case A::Desktop:
      return !console;
    case A::Play:
    case A::Stores:
    case A::Filter:
    case A::Accounts:
    case A::Account:
    case A::Library:
    case A::Integrations:
      return !playing;
    case A::Background:
      return !playing && fonds;
    case A::Upscaling:
      return s.media && !s.game;
    case A::Hub:
      return s.game;
    case A::Camera:
      return depth;
    case A::Neural:
      return neural;
    case A::Offload:
      return offload;
    case A::Settings:
      return section() == Home;
    case A::Display:
      return true;
    case A::Resume:
      return playing;
    case A::PlayPause:
      return s.media && !s.game && s.kdeShortcuts;
    case A::Exclude3D:
      return depth && !playing && s.exclusionAvailable;
    case A::Overview:
    case A::Screenshot:
      return s.kdeShortcuts;
    case A::Debug:
      return s.media || (depth && !s.game);
    case A::WindowPlacement:
      return !playing && s.placementAvailable;
    case A::MoveHub:
    case A::None:
    case A::Count:
      return false;
    default:
      return s.shows(a);
    }
  }
  void compose(const padlauncher::State &s) {
    tiles.clear();
    auto add = [&](A a, int x, int y, int w, int h, int game = -1) { tiles.push_back({a, x, y, w, h, game}); };
    std::vector<A> list;
    auto push = [&](A a) {
      if (available(a, s) && std::find(list.begin(), list.end(), a) == list.end())
        list.push_back(a);
    };
    auto collect = [&](std::initializer_list<A> a) {
      for (A v : a)
        push(v);
    };
    switch (section()) {
    case Home: {
      const bool art = !games.empty();
      add(playing ? A::Resume : art ? A::Play : A::Library, 3, 0, 6, 4, art ? 0 : -1);
      for (auto a : pins)
        if (pinnable(a))
          push(a);
      if (console)
        collect({A::ExitConsole, A::Library, A::BigPicture, A::SteamStore, A::SteamFriends, A::Effects, A::Controller, A::Display});
      else if (s.game)
        collect({A::Effects, A::FrameGen, A::Fps, A::Pill, A::RecenterFace, A::Steam, A::VmGuide, A::Hub, A::Desktop});
      else if (s.media)
        collect({A::PlayPause, A::VideoFormat, A::FrameGen, A::Fps, A::Pill, A::Effects, A::Debug, A::Desktop});
      else {
        push(A::Console);
        if (art)
          push(A::Library);
        collect({A::Effects, A::Controller, A::Display, A::Background, A::Plugins, A::Integrations});
      }
      collect({A::Effects, A::Smooth, A::Controller, A::Display, A::Interface, A::Offload, A::Camera, A::Program, A::Smoke});
      if (!art && !playing)
        list.erase(std::remove(list.begin(), list.end(), A::Library), list.end());
      for (int i = 0; i < 3; ++i)
        add(list[i], 0, i * 2, 3, 2);
      for (int i = 0; i < 2; ++i)
        add(list[i + 3], 3 + i * 3, 4, 3, 2);
      for (int i = 0; i < 3; ++i)
        add(list[i + 5], 9, i * 2, 3, 2);
      break;
    }
    case Games: {
      if (playing) {
        // Background jackets are scenery. They never enter the input graph.
        storeView = listView = confirming = fromHome = false;
        focus = 0;
        add(A::Resume, 0, 0, 12, 6, games.empty() ? -1 : 0);
        break;
      }
      if (order.empty() && !games.empty()) indexGames();
      if (!storeView) {
        const int saved = focus;
        covers();
        if (order.empty()) focus = saved;
        break;
      }
      if (!order.empty()) {
        push(A::Filter);
        for (size_t i = 0; i < sources.size(); ++i) list.push_back(A::Filter);
      }
      push(A::SteamStore);
      for (size_t i = 0; i < accounts.size(); ++i) list.push_back(A::Account);
      collect({A::Accounts, A::Integrations});
      break;
    }
    case Picture:
      collect({A::Effects, A::Neural, A::Display, A::Upscaling, A::FrameGen, A::Smooth, A::Offload, A::Camera, A::VideoFormat});
      break;
    case Tools:
      collect({A::Hub, A::Pill, A::Fps, A::Debug, A::PlayPause, A::RecenterFace, A::Steam, A::VmGuide, A::WindowPlacement, A::Overview, A::Screenshot,
               A::ExitConsole, A::Desktop, A::Plugins, A::Smoke, A::Exclude3D});
      break;
    case Options:
      collect({A::Controller, A::Interface, A::Background, A::Program});
      break;
    }
    if (tiles.empty()) {
      const int count = (int)list.size(), cols = count == 4 ? 2 : count <= 6 ? 3 : 4, rows = (count + cols - 1) / cols;
      for (int i = 0; i < count; ++i) {
        int n = std::min(cols, count - i / cols * cols), x = (i % cols) * 12 / n, row = i / cols;
        add(list[i], x, row * 6 / rows, (i % cols + 1) * 12 / n - x, (row + 1) * 6 / rows - row * 6 / rows);
        if (list[i] == A::Filter) tiles.back().source = i - 1;
        if (list[i] == A::Account) tiles.back().source = int(std::count(list.begin(), list.begin() + i, A::Account));
      }
    }
    focus = std::clamp(focus, 0, std::max(0, (int)tiles.size() - 1));
  }
  void turn(int step, const padlauncher::State &s) {
    if (confirming)
      return;
    if (picking()) return;
    parent = {};
    last[page] = storeView ? 0 : focus;
    storeView = fromHome = false;
    page = (page + pages() + step) % pages();
    focus = last[page];
    lastRow = 0;
    compose(s);
  }
  void move(pad::Button key) {
    if (nowPlaying() || confirming || tiles.empty())
      return;
    const auto cur = current();
    const int dx = (key == pad::Right) - (key == pad::Left), dy = (key == pad::Down) - (key == pad::Up);
    if (!dx && !dy)
      return;
    if (picking()) { pickScreen(dx + dy); return; }
    if (browsing()) {
      if (listView ? dy : dx) selectCover(position + (listView ? dy : dx));
      else jump(listView ? dx : dy);
      return;
    }
    const int u = dx ? cur.x : cur.y, w = dx ? cur.w : cur.h;
    int v = dx ? cur.y : cur.x, h = dx ? cur.h : cur.w;
    if (section() == Home && focus == 0 && dx)
      v = lastRow * 2, h = 2;
    int best = 10000, next = focus;
    for (int i = 0; i < (int)tiles.size(); ++i) {
      const auto &t = tiles[i];
      const int a = dx ? t.x : t.y, b = dx ? t.y : t.x, l = dx ? t.w : t.h, m = dx ? t.h : t.w;
      const int dist = dx + dy > 0 ? a - u - w : u - a - l;
      if (dist < 0)
        continue;
      const int overlap = std::min(v + h, b + m) - std::max(v, b);
      const int score = dist * 50 + (overlap > 0 ? 0 : 100) + std::abs(2 * v + h - 2 * b - m);
      if (score < best)
        best = score, next = i;
    }
    if (section() == Home && next == 0)
      lastRow = std::min(1, cur.y / 2);
    focus = next;
  }
};
} // namespace dashboard
