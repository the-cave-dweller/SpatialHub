// c++ -std=c++17 -pthread -Isrc tools/test_panel_library.cpp -o test_panel_library
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "panel_library.h"
#include <cassert>
#include <cstdio>
#include <thread>

template<class Done> void eventually(Done done) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (!done()) {
    assert(std::chrono::steady_clock::now() < end);
    std::this_thread::yield();
  }
}

int main() {
  std::vector<prefs::Juego> games(3);
  games[0].id = "123";
  games[1].id = "456";
  games[1].installed = false;
  games[2].id = "heroic:gog:222";
  games[2].store = stores::kHeroic;
  {
    PanelLibrary pending;
    std::promise<void> started, resume;
    auto gate = resume.get_future().share();
    pending.discover([&](const std::atomic<bool> &cancelled) {
      started.set_value();
      gate.wait();
      assert(!cancelled);
      return games;
    });
    started.get_future().wait();
    std::vector<prefs::Juego> result;
    assert(!pending.takeCatalog(result));
    resume.set_value();
    eventually([&] { return pending.takeCatalog(result); });
    assert(result.size() == 3 && result[0].id == "123");
    assert(!pending.takeCatalog(result));
  }
  std::promise<void> started, release;
  auto gate = release.get_future().share();
  std::vector<std::string> checked;
  PanelLibrary jobs;
  assert(!jobs.prepare({}, [](auto) { assert(false); }));
  assert(jobs.prepare(games, [&](const std::string &id) {
    checked.push_back(id);
    started.set_value();
    gate.wait();
  }));
  started.get_future().wait();
  assert(!jobs.takeChecks());
  // A slow folder does not hold the cover reader or the event thread.
  std::promise<void> decoding, resume;
  auto allow = resume.get_future().share();
  auto load = [&](prefs::Juego &game) {
    if (game.id == "123") {
      decoding.set_value();
      allow.wait();
    }
    game.caraW = std::stoi(game.id);
  };
  jobs.requestArt(games, load);
  decoding.get_future().wait();
  assert(!jobs.takeArt(games, load));
  assert(!games[0].caraW);
  // Store refreshes can replace the game without changing the number of rows.
  games.resize(1);
  games[0].id = "7";
  jobs.requestArt(games, load);
  games[0].id = "8";
  jobs.requestArt(games, load);
  resume.set_value();
  eventually([&] { return jobs.takeArt(games, load); });
  assert(games.size() == 1 && games[0].id == "8" && games[0].caraW == 8);
  assert(!jobs.takeArt(games, load));
  release.set_value();
  eventually([&] { return jobs.takeChecks(); });
  assert(checked == std::vector<std::string>{"123"});
  assert(!jobs.takeChecks());

  {
    PanelLibrary batch;
    std::vector<prefs::Juego> many(50);
    for (size_t i=0; i<many.size(); ++i) many[i].id = std::to_string(i);
    many[48].installed = false;
    many[49].store = stores::kHeroic;
    std::atomic<int> active{0}, visits[50]{};
    std::promise<void> releaseBatch;
    const auto gate = releaseBatch.get_future().share();
    assert(batch.prepare(many, [&](const auto &id) {
      assert(++active <= 3);
      ++visits[std::stoi(id)];
      gate.wait();
      --active;
    }, 100));
    eventually([&] { return active == 3; });
    assert(!batch.takeChecks());
    releaseBatch.set_value();
    eventually([&] { return batch.takeChecks(); });
    for (int i=0; i<50; ++i) assert(visits[i] == (i<48 ? 1 : 0));
  }
  int visits = 0;
  {
    std::promise<void> inFirst, stop;
    auto exit = stop.get_future().share();
    games.resize(80);
    PanelLibrary closing;
    assert(closing.prepare(games, [&](const std::string &) {
      ++visits;
      if (visits == 1) inFirst.set_value();
      exit.wait();
    }));
    inFirst.get_future().wait();
    closing.cancel();
    stop.set_value();
  }
  assert(visits == 1);
  std::puts("Panel library: deferred checks, independent art, replacement and cancellation passed");
}
