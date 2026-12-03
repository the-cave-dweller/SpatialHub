/* prueba_pad_keyboard.cpp — the controller's on-screen keyboard (src/pad_keyboard.h), alone: the rows fill the panel, the ring goes round
   its row and down and up again to the same key, the held vowel writes its accent, the shift for one letter and locked, the pages and the
   Russian letters.

     g++ -std=c++17 -O1 -Isrc tools/prueba_pad_keyboard.cpp -o /tmp/prueba_pad_keyboard && /tmp/prueba_pad_keyboard */
#include "pad_keyboard.h"

#include <cmath>
#include <cstdio>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

static int find(const padkb::Board &b, const char *text) {
  for (size_t i = 0; i < b.keys().size(); i++)
    if (b.keys()[i].text == text) return (int)i;
  return -1;
}
static std::string focused(const padkb::Board &b) { return b.keys()[(size_t)b.focus()].text; }

int main() {
  check(padkb::upper("ñ") == "Ñ" && padkb::upper("á") == "Á" && padkb::upper("q") == "Q", "upper case: ñ, á, q");
  check(padkb::upper("я") == "Я" && padkb::upper("ё") == "Ё" && padkb::upper("1") == "1" && padkb::upper("€") == "€", "upper case: я, ё; 1 and € as they are");

  {
    padkb::Board fresh;   /* the keyboard comes out (reset) before its keys are placed: the ring in the middle, not at the edge */
    fresh.reset(false);
    fresh.place(0.0f, 0.0f, 1000.0f, 50.0f, 8.0f);
    check(focused(fresh) == "g", "coming out before being placed: the ring on the g");
    fresh.reset(true);
    check(fresh.page() == padkb::Signs && fresh.keys()[(size_t)fresh.focus()].row == 1, "a field of numbers: the numbers page, same row");
  }
  padkb::Board b;
  b.place(0.0f, 0.0f, 1000.0f, 50.0f, 8.0f);
  bool full = true;
  for (int r = 0; r < 4; r++) {
    float left = 1e9f, right = -1e9f;
    for (const padkb::Key &k : b.keys())
      if (k.row == r) left = std::fmin(left, k.x), right = std::fmax(right, k.x + k.w);
    if (std::fabs(left) > 0.01f || std::fabs(right - 1000.0f) > 0.01f) full = false, std::printf("     row %d: %.2f..%.2f\n", r, left, right);
  }
  check(full, "the four rows of the letters fill the panel from edge to edge");
  check(focused(b) == "g", "it starts on the g, in the middle");
  for (int i = 0; i < 6; i++) b.move(1, 0);
  check(focused(b) == "a", "six to the right from the g: round the row to the a");
  b.setFocus(find(b, "g"));
  b.move(0, 1);
  const std::string under = focused(b);
  b.move(0, -1);
  check((under == "c" || under == "v") && focused(b) == "g", "down from the g, under it (c or v), and up again: the g");
  b.move(0, -1);
  b.move(0, -1);
  check(focused(b) == "t" || focused(b) == "y", "up from the g to the top row, and no further");
  b.move(0, 1), b.move(0, 1), b.move(0, 1), b.move(0, 1);
  check(b.keys()[(size_t)b.focus()].row == 3, "down to the last row, and no further");

  const int e = find(b, "e");
  check(b.press(e, false, 0.0).text == "e" && b.press(e, true, 0.0).text == "é", "the e writes e; held, é");
  check(b.hasAlt(e) && !b.writesOnPress(e) && b.writesOnPress(find(b, "w")), "the e waits to see whether it is held; the w writes at once");
  b.shiftTap(1.0);
  check(b.shift() == 1 && b.label(b.keys()[(size_t)e]) == "E", "shift: the keys show upper case");
  check(b.press(find(b, "ñ"), false, 1.2).text == "Ñ" && b.shift() == 0, "shift + ñ = Ñ, and the shift goes off");
  b.shiftTap(2.0), b.shiftTap(2.2);
  check(b.shift() == 2, "the shift twice in a row: locked");
  check(b.press(e, true, 2.5).text == "É" && b.press(find(b, "a"), false, 2.6).text == "A" && b.shift() == 2, "locked: É and A, and it stays");
  b.shiftTap(3.0);
  check(b.shift() == 0, "a third time: off");
  b.shiftTap(4.0), b.shiftTap(5.0);
  check(b.shift() == 0, "twice but slowly: on and off");

  check(b.press(find(b, "back"), false, 6.0).keysym == padkb::kBackSpace && b.press(find(b, "enter"), false, 6.0).keysym == padkb::kReturn,
        "backspace and Enter send their keys");
  check(b.press(find(b, " "), false, 6.0).text == " ", "the space bar writes a space");
  const padkb::Key &q = b.keys()[(size_t)find(b, "q")];
  check(b.hit(q.x + q.w * 0.5f, q.y + q.h * 0.5f) == find(b, "q") && b.hit(-50.0f, -50.0f) < 0, "the mouse on the q is the q; outside, nothing");

  b.press(find(b, "?123"), false, 7.0);
  check(b.page() == padkb::Signs && b.press(find(b, "1"), false, 7.0).text == "1", "?123: the numbers");
  check(b.press(find(b, "?"), true, 7.0).text == "¿" && b.press(find(b, "!"), true, 7.0).text == "¡", "held ? and !: ¿ and ¡");
  b.shiftTap(7.1);
  check(b.press(find(b, "1"), false, 7.2).text == "1" && b.shift() == 1, "the shift does not touch the numbers (it waits for a letter)");
  b.toggleSigns();
  check(b.page() == padkb::Letters, "RB: back to the letters");
  b.toggleSigns();
  b.press(find(b, "=\\<"), false, 8.0);
  check(b.page() == padkb::MoreSigns && find(b, "€") >= 0, "=\\<: the other signs");
  b.toggleSigns();
  check(b.page() == padkb::Letters, "RB from the other signs: the letters");
  b.reset(true);
  check(b.page() == padkb::Signs && b.shift() == 0, "a field of numbers starts on the numbers");

  padkb::Board ru(true);
  ru.place(0.0f, 0.0f, 1100.0f, 50.0f, 8.0f);
  check(ru.page() == padkb::Cyrillic && focused(ru) == "р", "in Russian: the Russian letters, starting on the р");
  check(ru.press(find(ru, "е"), true, 0.0).text == "ё", "held е: ё");
  ru.press(find(ru, "lang"), false, 1.0);
  check(ru.page() == padkb::Letters && find(ru, "lang") >= 0, "the globe: the latin letters (and the globe to go back)");
  ru.press(find(ru, "lang"), false, 2.0);
  check(ru.page() == padkb::Cyrillic, "the globe again: the Russian ones");
  ru.toggleSigns();
  ru.toggleSigns();
  check(ru.page() == padkb::Cyrillic, "RB twice: back to the Russian letters, not the latin ones");
  check(find(b, "lang") < 0, "without Russian there is no globe");

  padkb::FieldClick click;
  click.stateCommitted();
  click.textChanged();
  click.press(1.0);
  click.release(1.1);
  check(!click.take(1.3), "a title bar click with stale text state keeps the keyboard hidden");
  click.press(2.0);
  click.contextChanged();
  click.textChanged();
  click.stateCommitted();
  click.release(2.1);
  check(!click.take(2.3), "the initial text snapshot after a window gets focus does not reopen the keyboard");
  click.press(3.0);
  click.stateCommitted();
  click.release(3.1);
  check(!click.take(3.15) && click.take(3.3), "a fresh text commit from a pad click can reopen the keyboard");
  click.press(4.0);
  click.release(4.1);
  click.textChanged();
  check(click.take(4.3), "a delayed text update can confirm the click after the button is released");
  click.press(5.0);
  click.stateCommitted();
  click.release(5.6);
  check(!click.take(5.8), "a window drag cannot reopen the keyboard");
  click.press(6.0);
  click.release(6.1);
  click.stateCommitted();
  click.cancel();
  check(!click.take(6.3), "hiding the keyboard cancels a pending reopen");

  std::printf("%s\n", bad ? "SOMETHING FAILED" : "all good");
  return bad ? 1 : 0;
}
