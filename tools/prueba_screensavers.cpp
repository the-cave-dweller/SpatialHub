/* prueba_screensavers.cpp — (2.0) the screen savers (src/screensavers.h), without touching the system.
   g++ -std=c++17 -O1 -Isrc tools/prueba_screensavers.cpp -o /tmp/screensavers && /tmp/screensavers screensavers/1   */
#include "screensavers.h"

#include <cstdio>
#include <fstream>
#include <sstream>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace screensavers;

static std::string readAll(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

int main(int argc, char **argv) {
  CHECK(!Choice{}.on && Choice{}.after == 5, "off as it comes, and at five minutes");
  Choice c;
  c.on = true, c.after = 10, c.mode = kVideo, c.file = "/v/one\ttwo.mp4", c.loop = false, c.many = 160, c.speed = 40, c.behind = kBlack;
  const auto back = parse(lineOf("IVM-1", c) + "\n" + lineOf("SAM-1", Choice{}) + "\nrubbish\n");
  CHECK(back.size() == 2 && back.at("IVM-1").on && back.at("IVM-1").after == 10 && back.at("IVM-1").mode == kVideo && back.at("IVM-1").file == "/v/one two.mp4" && !back.at("IVM-1").loop &&
            back.at("IVM-1").many == 160 && back.at("IVM-1").speed == 40 && back.at("IVM-1").behind == kBlack && !back.at("SAM-1").on,
        "each monitor's, there and back");
  const Choice bad = parse("k\t1\t9999\tnothing\t\t1\t5\t9000\t77").at("k");
  CHECK(bad.mode == "bubbles" && bad.after == 240 && bad.many == kLeast && bad.speed == kMost && bad.behind < kBehinds, "what is not valid, to its limits");
  CHECK(elegant() == 5 && find("cats") && !find("cats")->elegant && folkOf("cats") == 3 && folkOf("bubbles") == 0 && !find("../x"), "the elegant ones, and the others");
  CHECK(find("retro") && !find("retro")->elegant && !find("retro")->covers && folkOf("retro") == 0 && folkOf("toast") == 6,
        "the retro toasters: downloaded, over the windows, a drawing alone; XScreenSaver's stay as they were");
  Choice b;
  CHECK(behindOf(b) == kOwn, "an elegant one covers, with its own ground");
  b.mode = "cats";
  CHECK(behindOf(b) == kWindows, "the kittens go about on the windows");
  b.behind = kSystem;
  CHECK(behindOf(b) == kSystem, "or over the system's wallpaper");
  b.mode = "pipes";
  CHECK(behindOf(b) == kOwn && folkOf("pipes") == 5 && !find("pipes")->elegant && find("pipes")->covers, "the pipes cover the screen, though they are downloaded");
  Choice on;
  on.on = true, on.after = 5;
  CHECK(!starts(on, {299, false, false}) && starts(on, {300, false, false}) && !starts(on, {900, true, false}) && !starts(on, {900, false, true}) && !starts(Choice{}, {900, false, false}), "when it comes out");
  const std::string sha(64, 'a');
  const auto ix = readIndex("cats 100 " + sha + " " + sha + "\n../etc 10 " + sha + "\ntoast 0 " + sha + "\nships 10 short\ngnomes 9999999 " + sha + "\nrodents 7 " + sha);
  CHECK(ix.size() == 2 && ix[0].name == "cats" && ix[0].bytes == 100 && ix[0].sha == sha && ix[1].name == "rodents", "the list of what can be downloaded, only what makes sense");
  CHECK(!isDrawing("") && !isDrawing("<html>not found</html>....") && isDrawing(std::string("\x03\x02\x23\x07", 4) + std::string(16, '\0')) && !isDrawing(std::string("\x03\x02\x23\x07", 4) + std::string(15, '\0')), "what is a drawing");
  if (argc > 1) {   /* those of the repository */
    const std::string dir = argv[1];
    const auto real = readIndex(readAll(dir + "/index"));
    bool whole = true;
    for (const One &o : all()) {
      const Entry *e = nullptr;
      for (const Entry &x : real)
        if (x.name == o.id) e = &x;
      const std::string bytes = readAll(dir + "/" + o.id + ".spv");
      whole = whole && e && bytes.size() == e->bytes && isDrawing(bytes);
      if (o.folk == 6) {   /* and its solids */
        const std::string m = readAll(dir + "/" + o.id + ".mesh");
        bool listed = false;
        for (const Entry &x : real) listed = listed || (x.name == std::string(o.id) + ".mesh" && x.bytes == m.size());
        whole = whole && listed;
      }
    }
    CHECK(whole, "every one is in the repository, as its list says");
  }
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
