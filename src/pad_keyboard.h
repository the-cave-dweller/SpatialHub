/* pad_keyboard.h — (2.0) the controller's on-screen keyboard (src/linux/teclado.cpp shows it and types with it): its pages, where each key
   goes, the ring that the d-pad moves, the shift, and what each key writes. Pure, so tools/prueba_pad_keyboard.cpp tests it.

   Like a phone's (Rodolfo: «tipo linux movil»; Plasma Mobile's has one too): the letters with the ñ, a page of numbers and signs and another
   of signs, the accented vowel by holding its key (the small letter in its corner says which), the shift for one letter or locked (twice in
   a row), the arrows to move the cursor, and the Russian alphabet with a globe key when the interface is in Russian */
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace padkb {

enum class Act { Text, Shift, Page, Back, Enter, Space, Left, Right, Lang };

struct Key {
  std::string text;    /* what it writes (lower case); the label of the others */
  std::string alt;     /* what it writes when held ("" = nothing else) */
  Act act = Act::Text;
  float units = 1.0f;  /* its width, in keys */
  int toPage = -1;     /* Act::Page: where it goes */
  /* where Board::place put it, in the panel's points */
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
  int row = 0;
};

enum Page { Letters = 0, Signs = 1, MoreSigns = 2, Cyrillic = 3, kPages = 4 };

/* the XKB keysyms the keys that do not write send */
constexpr uint32_t kBackSpace = 0xff08, kReturn = 0xff0d, kLeft = 0xff51, kRight = 0xff53;
/* held this long, a key writes its other letter (and a held Backspace starts repeating) */
constexpr double kHold = 0.45;
/* the shift pressed twice within this long stays locked */
constexpr double kShiftLock = 0.45;

// A decorations click leaves the focused field active. Reopening needs a text update during the click.
class FieldClick {
public:
  void press(double now) { cancel(); pressedAt_ = now; }
  void release(double now) {
    if (pressedAt_ >= 0.0 && now - pressedAt_ < kHold) deadline_ = now + 0.12;
    else cancel();
  }
  void cancel() { pressedAt_ = deadline_ = -1.0; changed_ = false; }
  void contextChanged() { initialState_ = changed_ = false; }
  void textChanged() {
    if (pressedAt_ >= 0.0 && initialState_) changed_ = true;
  }
  void stateCommitted() {
    // KWin sends one initial snapshot when a window receives text focus.
    textChanged();
    initialState_ = true;
  }
  double deadline() const { return deadline_; }
  bool take(double now) {
    if (deadline_ < 0.0 || now < deadline_) return false;
    const bool changed = changed_;
    cancel();
    return changed;
  }

private:
  bool changed_ = false, initialState_ = false;
  double pressedAt_ = -1.0, deadline_ = -1.0;
};

/* one letter in upper case (ASCII, latin-1 and Cyrillic); anything else as it is */
inline std::string upper(const std::string &s) {
  if (s.empty()) return s;
  const unsigned char c0 = (unsigned char)s[0];
  unsigned cp = 0;
  size_t n = 1;
  if (c0 < 0x80) cp = c0;
  else if ((c0 & 0xE0) == 0xC0 && s.size() >= 2) cp = ((c0 & 0x1Fu) << 6) | ((unsigned char)s[1] & 0x3Fu), n = 2;
  else return s;
  if (n != s.size()) return s;
  if (cp >= 'a' && cp <= 'z') cp -= 32;
  else if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) cp -= 0x20;
  else if (cp >= 0x430 && cp <= 0x44F) cp -= 0x20;
  else if (cp >= 0x450 && cp <= 0x45F) cp -= 0x50;
  else return s;
  std::string out;
  if (cp < 0x80) out += (char)cp;
  else out += (char)(0xC0 | (cp >> 6)), out += (char)(0x80 | (cp & 0x3F));
  return out;
}

class Board {
public:
  /* `cyrillic`: the interface is in Russian, so the letters are Russian (and the globe key goes to the latin ones and back) */
  explicit Board(bool cyrillic = false) : cyr_(cyrillic) {
    build();
    page_ = cyr_ ? Cyrillic : Letters;
    letters_ = page_;
    focus_ = firstFocus();
  }

  int page() const { return page_; }
  bool lettersPage() const { return page_ == Letters || page_ == Cyrillic; }
  const std::vector<Key> &keys() const { return pages_[page_]; }
  int focus() const { return focus_; }
  int shift() const { return shift_; }   /* 0 no, 1 the next letter, 2 locked */
  /* what the key shows: the letters in upper case with the shift */
  std::string label(const Key &k) const { return k.act == Act::Text && shift_ > 0 && lettersPage() ? upper(k.text) : k.text; }
  std::string altLabel(const Key &k) const { return k.act == Act::Text && shift_ > 0 && lettersPage() ? upper(k.alt) : k.alt; }

  /* the keys of every page in a box `width` points wide from (x0, y0): rows `keyH` high and `gap` between keys */
  void place(float x0, float y0, float width, float keyH, float gap) {
    for (std::vector<Key> &page : pages_) {
      float most = 0.0f;
      for (int r = 0; r < 4; r++) most = std::fmax(most, rowUnits(page, r));
      const float unit = (width + gap) / most;
      for (int r = 0; r < 4; r++) {
        float x = x0 + 0.5f * (most - rowUnits(page, r)) * unit;
        for (Key &k : page)
          if (k.row == r) {
            k.x = x, k.y = y0 + (float)r * (keyH + gap), k.w = k.units * unit - gap, k.h = keyH;
            x += k.units * unit;
          }
      }
    }
    if (wantX_ < 0.0f && focus_ >= 0) wantX_ = centre(keys()[focus_]);
  }
  static float height(float keyH, float gap) { return 4.0f * keyH + 3.0f * gap; }

  /* the key under a point (with half a gap around each one), -1 if none */
  int hit(float px, float py, float gap = 0.0f) const {
    const std::vector<Key> &ks = keys();
    for (size_t i = 0; i < ks.size(); i++) {
      const Key &k = ks[i];
      if (px >= k.x - gap * 0.5f && px < k.x + k.w + gap * 0.5f && py >= k.y - gap * 0.5f && py < k.y + k.h + gap * 0.5f) return (int)i;
    }
    return -1;
  }

  /* the ring: sideways it goes round its row; up and down, to the key of the next row nearest under it (the column it came from is kept,
     so that going down and up again comes back to the same key) */
  void move(int dx, int dy) {
    const std::vector<Key> &ks = keys();
    if (focus_ < 0 || focus_ >= (int)ks.size()) {
      focus_ = firstFocus();
      return;
    }
    const int row = ks[focus_].row;
    if (dx != 0) {
      std::vector<int> inRow;
      for (size_t i = 0; i < ks.size(); i++)
        if (ks[i].row == row) inRow.push_back((int)i);
      int at = 0;
      for (size_t j = 0; j < inRow.size(); j++)
        if (inRow[j] == focus_) at = (int)j;
      const int n = (int)inRow.size();
      focus_ = inRow[(size_t)(((at + dx) % n + n) % n)];
      wantX_ = centre(ks[focus_]);
    }
    if (dy != 0) {
      const int to = row + (dy > 0 ? 1 : -1);
      if (to < 0 || to > 3) return;
      if (wantX_ < 0.0f) wantX_ = centre(ks[focus_]);
      focus_ = nearestIn(to, wantX_);
    }
  }
  void setFocus(int i) {
    if (i >= 0 && i < (int)keys().size()) focus_ = i, wantX_ = centre(keys()[i]);
  }

  /* what a key does, `held` = it was held kHold: it writes `text` (UTF-8) or sends `keysym`; the shift, the pages and the globe stay here */
  struct Out {
    std::string text;
    uint32_t keysym = 0;
  };
  Out press(int i, bool held, double now) {
    Out o;
    if (i < 0 || i >= (int)keys().size()) return o;
    const Key k = keys()[i];
    switch (k.act) {
      case Act::Text: {
        const std::string &s = held && !k.alt.empty() ? k.alt : k.text;
        o.text = shift_ > 0 && lettersPage() ? upper(s) : s;
        if (shift_ == 1 && lettersPage()) shift_ = 0;
        break;
      }
      case Act::Space: o.text = " "; break;
      case Act::Back: o.keysym = kBackSpace; break;
      case Act::Enter: o.keysym = kReturn; break;
      case Act::Left: o.keysym = kLeft; break;
      case Act::Right: o.keysym = kRight; break;
      case Act::Shift: shiftTap(now); break;
      case Act::Page: setPage(k.toPage < 0 ? letters_ : k.toPage); break;
      case Act::Lang: setPage(letters_ == Cyrillic ? Letters : Cyrillic), letters_ = page_; break;
    }
    return o;
  }
  /* the shift (its key or LB): for the next letter; again at once, locked; again, off */
  void shiftTap(double now) {
    if (shift_ == 0) shift_ = 1, shiftAt_ = now;
    else if (shift_ == 1) shift_ = now - shiftAt_ < kShiftLock ? 2 : 0;
    else shift_ = 0;
  }
  void setShift(int s) { shift_ = s < 0 ? 0 : s > 2 ? 2 : s; }
  /* RB: the letters and the signs, back and forth */
  void toggleSigns() { setPage(lettersPage() ? Signs : letters_); }
  /* to the letters (or to the numbers, for a field of numbers), where it starts each time it comes out */
  void reset(bool numbers) {
    setPage(numbers ? Signs : letters_);
    shift_ = 0;
  }
  bool hasAlt(int i) const { return i >= 0 && i < (int)keys().size() && !keys()[i].alt.empty(); }
  /* the keys that write at once when pressed (the ones with another letter wait to see whether they are held) */
  bool writesOnPress(int i) const { return i >= 0 && i < (int)keys().size() && keys()[i].alt.empty(); }

  void setPage(int p) {
    if (p < 0 || p >= kPages || (p == Cyrillic && !cyr_) || p == page_) return;
    /* the ring stays at the same height and as near the same column as it can; before place() there are no columns: the middle */
    const bool placed = !keys().empty() && keys().front().w > 0.0f;
    float wx = -1.0f;
    int row = 1;
    if (placed && focus_ >= 0 && focus_ < (int)keys().size()) row = keys()[focus_].row, wx = centre(keys()[focus_]);
    page_ = p;
    if (p == Letters || p == Cyrillic) letters_ = p;
    focus_ = wx >= 0.0f ? nearestIn(row, wx) : firstFocus();
    wantX_ = wx;
  }

private:
  static float centre(const Key &k) { return k.x + k.w * 0.5f; }
  static float rowUnits(const std::vector<Key> &page, int r) {
    float u = 0.0f;
    for (const Key &k : page)
      if (k.row == r) u += k.units;
    return u;
  }
  int nearestIn(int row, float x) const {
    const std::vector<Key> &ks = keys();
    int best = -1;
    float bestD = 1e9f;
    for (size_t i = 0; i < ks.size(); i++)
      if (ks[i].row == row) {
        const float d = std::fabs(centre(ks[i]) - x);
        if (d < bestD) bestD = d, best = (int)i;
      }
    return best < 0 ? 0 : best;
  }
  /* the middle of the second row: the g (or the р) */
  int firstFocus() const {
    const std::vector<Key> &ks = keys();
    std::vector<int> inRow;
    for (size_t i = 0; i < ks.size(); i++)
      if (ks[i].row == 1) inRow.push_back((int)i);
    return inRow.empty() ? 0 : inRow[(inRow.size() - 1) / 2];
  }

  void build() {
    auto row = [](std::vector<Key> &page, int r, const std::vector<std::pair<const char *, const char *>> &keys) {
      for (const auto &k : keys) {
        Key key;
        key.text = k.first, key.alt = k.second ? k.second : "", key.row = r;
        page.push_back(key);
      }
    };
    auto special = [](std::vector<Key> &page, int r, Act act, const char *label, float units, int toPage = -1) {
      Key key;
      key.text = label, key.act = act, key.units = units, key.row = r, key.toPage = toPage;
      page.push_back(key);
    };
    /* the last row of every page: the other page, the globe (with two alphabets), the comma, the arrows around the space, the full stop
       and Enter; the space takes what is left of the row */
    auto bottom = [&](std::vector<Key> &page, const char *pageLabel, int toPage, float rowWidth) {
      special(page, 3, Act::Page, pageLabel, 1.5f, toPage);
      float used = 1.5f + 1.0f + 1.0f + 1.0f + 1.0f + 1.5f;
      if (cyr_) special(page, 3, Act::Lang, "lang", 1.0f), used += 1.0f;
      row(page, 3, {{",", ";"}});
      special(page, 3, Act::Left, "left", 1.0f);
      special(page, 3, Act::Space, " ", rowWidth - used);
      special(page, 3, Act::Right, "right", 1.0f);
      row(page, 3, {{".", ":"}});
      special(page, 3, Act::Enter, "enter", 1.5f);
    };
    const char *abc = cyr_ ? "АБВ" : "ABC";
    std::vector<Key> &lat = pages_[Letters];
    row(lat, 0, {{"q", nullptr}, {"w", nullptr}, {"e", "é"}, {"r", nullptr}, {"t", nullptr}, {"y", nullptr}, {"u", "ú"}, {"i", "í"}, {"o", "ó"}, {"p", nullptr}});
    row(lat, 1, {{"a", "á"}, {"s", nullptr}, {"d", nullptr}, {"f", nullptr}, {"g", nullptr}, {"h", nullptr}, {"j", nullptr}, {"k", nullptr}, {"l", nullptr}, {"ñ", nullptr}});
    special(lat, 2, Act::Shift, "shift", 1.5f);
    row(lat, 2, {{"z", nullptr}, {"x", nullptr}, {"c", "ç"}, {"v", nullptr}, {"b", nullptr}, {"n", nullptr}, {"m", nullptr}});
    special(lat, 2, Act::Back, "back", 1.5f);
    bottom(lat, "?123", Signs, 10.0f);

    std::vector<Key> &sg = pages_[Signs];
    row(sg, 0, {{"1", nullptr}, {"2", nullptr}, {"3", nullptr}, {"4", nullptr}, {"5", nullptr}, {"6", nullptr}, {"7", nullptr}, {"8", nullptr}, {"9", nullptr}, {"0", nullptr}});
    row(sg, 1, {{"@", nullptr}, {"#", nullptr}, {"$", "€"}, {"%", nullptr}, {"&", nullptr}, {"-", "_"}, {"+", "="}, {"(", "["}, {")", "]"}, {"/", "\\"}});
    special(sg, 2, Act::Page, "=\\<", 1.5f, MoreSigns);
    row(sg, 2, {{"*", "^"}, {"\"", "«"}, {"'", "`"}, {":", "~"}, {";", "|"}, {"!", "¡"}, {"?", "¿"}});
    special(sg, 2, Act::Back, "back", 1.5f);
    bottom(sg, abc, -1, 10.0f);

    std::vector<Key> &more = pages_[MoreSigns];
    row(more, 0, {{"~", nullptr}, {"`", nullptr}, {"|", nullptr}, {"^", nullptr}, {"°", nullptr}, {"¬", nullptr}, {"€", nullptr}, {"£", nullptr}, {"¥", nullptr}, {"¢", nullptr}});
    row(more, 1, {{"_", nullptr}, {"=", nullptr}, {"{", nullptr}, {"}", nullptr}, {"[", nullptr}, {"]", nullptr}, {"<", nullptr}, {">", nullptr}, {"\\", nullptr}, {"ü", "Ü"}});
    special(more, 2, Act::Page, "?123", 1.5f, Signs);
    row(more, 2, {{"¡", nullptr}, {"¿", nullptr}, {"«", nullptr}, {"»", nullptr}, {"·", nullptr}, {"§", nullptr}, {"©", nullptr}});
    special(more, 2, Act::Back, "back", 1.5f);
    bottom(more, abc, -1, 10.0f);

    if (cyr_) {
      std::vector<Key> &ru = pages_[Cyrillic];
      row(ru, 0, {{"й", nullptr}, {"ц", nullptr}, {"у", nullptr}, {"к", nullptr}, {"е", "ё"}, {"н", nullptr}, {"г", nullptr}, {"ш", nullptr}, {"щ", nullptr}, {"з", nullptr}, {"х", nullptr}});
      row(ru, 1, {{"ф", nullptr}, {"ы", nullptr}, {"в", nullptr}, {"а", nullptr}, {"п", nullptr}, {"р", nullptr}, {"о", nullptr}, {"л", nullptr}, {"д", nullptr}, {"ж", nullptr}, {"э", nullptr}});
      special(ru, 2, Act::Shift, "shift", 1.0f);
      row(ru, 2, {{"я", nullptr}, {"ч", nullptr}, {"с", nullptr}, {"м", nullptr}, {"и", nullptr}, {"т", nullptr}, {"ь", "ъ"}, {"б", nullptr}, {"ю", nullptr}});
      special(ru, 2, Act::Back, "back", 1.0f);
      bottom(ru, "?123", Signs, 11.0f);
    }
  }

  std::vector<Key> pages_[kPages];
  bool cyr_ = false;
  int page_ = Letters, letters_ = Letters;
  int focus_ = 0;
  float wantX_ = -1.0f;
  int shift_ = 0;
  double shiftAt_ = -10.0;
};

}  // namespace padkb
