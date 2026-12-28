// Build with c++ -std=c++17 -Isrc -Iinclude tools/test_pad_resume.cpp -o test_pad_resume
#include "pad_resume.h"
#include <cstdio>
#include <cstdlib>
#include <unistd.h>

static int failures;
void check(bool ok, const char *description) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", description);
  if (!ok) ++failures;
}

int main() {
  using namespace padresume;
  char tmp[] = "./resume-XXXXXX";
  if (!mkdtemp(tmp)) return 2;
  setenv("XDG_RUNTIME_DIR", tmp, 1);
  check(marker().empty(), "ignore a relative runtime directory");
  char *dir = realpath(tmp, nullptr);
  if (!dir) return 2;
  setenv("XDG_RUNTIME_DIR", dir, 1);
  free(dir);
  const std::vector<std::string> ids{"header", "juego:a", "juego:b", "other", "juego:a", "juego:b"};
  const std::vector<std::string> shuffled{"header", "juego:b", "other", "juego:c", "juego:b", "juego:a"};
  const auto grid = capture(ids, 5, "juego:b", false);
  const auto recent = capture(ids, 2, "juego:b", false);
  check(grid.row(shuffled) == 4 && recent.row(shuffled) == 1, "reordered games keep the same copy in recent or alphabetical");
  check(recent.row({"juego:b"}) == 0 && recent.row({"juego:c"}) == -1, "missing copy falls back only to the same game");
  check(!capture(ids, 5, "juego:a", false) && !capture(ids, 0, "header", false), "a stale row cannot start another game");
  const auto carousel = capture(ids, -1, "juego:epic:one two", true);
  check(carousel && carousel.carousel && carousel.row(ids) < 0, "carousel selection can be outside a filtered grid");
  check(save(grid, 100) && take(110).row(shuffled) == 4 && !take(111), "consume the saved selection once across panel processes");
  check(save(grid, 100) && save(carousel, 150) && take(160).id == carousel.id, "an accepted launch replaces the previous choice");
  check(save(grid, 100) && !take(99) && save(grid, 100) && !take(100+86401), "expire stale records and reject a clock moving backwards");
  check(!save({"juego:a\nother", 0, false}, 100), "reject a malformed id");
  if (auto *bad = std::fopen(marker().c_str(), "w")) {
    std::fputs("not a position", bad);
    std::fclose(bad);
  } else return 2;
  check(!take(102), "ignore invalid marker contents");
  check(rmdir(tmp)==0, "no files retained after use");
  Reconnect r;
  check(!r.changed(0) && !r.block(false), "no block during normal use");
  check(r.changed(1) && r.block(false) && !r.changed(1) && r.block(false), "block a button held on a new device");
  check(r.block(true) && !r.block(false), "consume the stale release but accept the next press");
  check(r.changed(3) && r.block(true) && !r.block(true), "a replacement with the same device count cancels pending actions");
  float x = 0.8f, y = 0.2f;
  r.right.filter(x, y);
  check(x == 0 && y == 0, "a deflected stick cannot move the returning selection");
  r.right.filter(x, y);
  x = 0.8f;
  r.right.filter(x, y);
  check(x == 0.8f, "allow motion after centering");
  return failures != 0;
}
