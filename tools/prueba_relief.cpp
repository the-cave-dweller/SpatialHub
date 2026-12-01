/* prueba_relief.cpp — the presets of the relief (src/relief_presets.h), alone: that 100 is exactly what Auto did, that above 100 no
   more than the limits is asked for, the plane over time, and the memory of each game's line.

     g++ -std=c++17 -O1 -Isrc tools/prueba_relief.cpp src/util.cpp -o /tmp/prueba_relief && /tmp/prueba_relief
   It writes the memory in a folder of its own (HOME is changed here), never in the real one. */
#include "relief_memory.h"

#include <cstdio>
#include <cstdlib>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

int main() {
  using namespace relief;
  char home[] = "/tmp/prueba-relief-XXXXXX";
  if (!mkdtemp(home) || setenv("HOME", home, 1) != 0 || unsetenv("XDG_STATE_HOME") != 0) return 2;
  /* what Auto did, written as the viewer had it */
  auto before = [](float p, float lo, float hi, float T, float least, float most) {
    float g = std::min(0.0033f * T / std::max(hi - p, 0.02f), 0.0026f * T / std::max(p - lo, 0.02f));
    return std::max(least, std::min(g, most));
  };
  const float least = 0.00104f, most = (0.00104f + 0.5f * 0.00972f) * 2.0f * 1.15f;
  bool same = true, plane = true, inside = true, more = true, subject = true, capped = true;
  Plane still;
  for (float lo = 0.0f; lo <= 0.3f; lo += 0.05f)
    for (float hi = lo + 0.02f; hi <= 1.0f; hi += 0.07f)
      for (float p = lo; p <= hi; p += 0.03f) {
        same = same && autoGain(p, p, lo, hi, 1.15f, least, most, 1.0f) == before(p, lo, hi, 1.15f, least, most) && gainFactor(100) == 1.0f;
        plane = plane && still.follow(p, p / 0.7f, lo, hi, balance(100), 0.1, false) == 0.0f;
        const float g0 = autoGain(p, p, lo, hi, 1.15f, 0.0f, 1.0f, 1.0f);
        for (int margin : {0, 15, 25, 50})
          for (int st = 110; st <= kStrengthMost; st += 10) {
            Plane q;
            q.share = balance(st);
            const float T = 1.0f + (float)margin / 100.0f;
            const float P = p + q.follow(p, p / 0.7f, lo, hi, balance(st), 0.0, true);
            const float g = autoGain(P, p, lo, hi, T, 0.0f, 1.0f, mostShared(margin)), gr = autoGain(p, p, lo, hi, T, 0.0f, 1.0f, 1.0f);
            capped = capped && g <= gr * mostShared(margin) * 1.0001f && g * (hi - P) <= kOuter * T * 1.0001f && g * (P - lo) <= kInner * T * 1.0001f;
          }
        for (int st = 110; st <= kStrengthMost; st += 10) {
          Plane q;
          q.share = balance(st);
          const float P = p + q.follow(p, p / 0.7f, lo, hi, balance(st), 0.0, true), g = autoGain(P, p, lo, hi, 1.15f, 0.0f, 1.0f, mostShared(15));
          /* the 2 and 98 % quantiles do not pass their limits (but for the 0.02 floor of the formula) */
          inside = inside && g * (hi - P) <= kOuter * 1.15f * 1.0001f && g * (P - lo) <= kInner * 1.15f * 1.0001f;
          if (hi - lo > 0.2f) more = more && g >= g0 * 0.9999f;
          subject = subject && P <= std::max(p, p / 0.7f) + 1e-5f;
          capped = capped && g <= g0 * mostShared(15) * 1.0001f;
        }
      }
  check(same, "strength 100: the gain is the one Auto computed");
  check(plane, "strength 100: the plane is exactly the subject's");
  check(inside, "above 100: what sticks out of the limits is the same 2 %");
  check(more, "above 100: never less gain");
  check(subject, "above 100: the subject is never left behind the screen");
  check(capped, "above 100: the move gives no more than its share of gain");
  check(gainFactor(80) == 0.8f && balance(80) == 0.0f, "80: the gain by 0.8 and the plane stays");
  check(balance(150) == 1.0f && gainFactor(150) == 1.0f && strengthIn(400) == 150 && strengthIn(-3) == 60, "150 is the end, and what is past it is cut");
  {
    const float P = evenPlane(0.0f, 1.0f), g = autoGain(P, P, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f);
    check(std::fabs(g * (1.0f - P) - kOuter) < 1e-6f && std::fabs(g * P - kInner) < 1e-6f, "the even plane reaches both limits at once");
  }
  {
    const float e = evenPlane(0.0f, 0.8f);   /* 0.353, with the subject at 0.5 */
    Plane q;
    q.share = 1.0f;
    q.follow(0.2f, 0.5f, 0.0f, 0.4f, 1.0f, 0.1, true);
    const float first = 0.2f + q.follow(0.2f, 0.5f, 0.0f, 0.8f, 1.0f, 0.1, false);
    float there = 0.0f;
    for (int k = 0; k < 200; k++) there = 0.2f + q.follow(0.2f, 0.5f, 0.0f, 0.8f, 1.0f, 0.1, false);
    check(first < evenPlane(0.0f, 0.4f) + 0.02f && std::fabs(there - e) < 0.012f, "the plane goes to the even one little by little");
    float back = 1.0f;
    for (int k = 0; k < 30; k++) back = q.follow(0.2f, 0.5f, 0.0f, 0.8f, 0.0f, 0.1, false);
    check(back == 0.0f, "and back to the one it had, exactly, in three seconds");
    q.share = 1.0f;
    check(std::fabs(0.2f + q.follow(0.2f, 0.5f, 0.0f, 0.8f, 1.0f, 0.0, true) - e) < 1e-4f, "at once on a shot change");
    Plane flat;
    flat.share = 1.0f;
    check(flat.follow(0.5f, 0.6f, 0.48f, 0.53f, 1.0f, 0.0, true) == 0.0f, "an almost flat scene: it does not move");
    Plane pressed;   /* a preset pressed: the share comes in a third of a second */
    pressed.follow(0.2f, 0.5f, 0.0f, 0.8f, 0.0f, 0.0, true);
    float soon = 0.0f;
    for (int k = 0; k < 14; k++) soon = pressed.follow(0.2f, 0.5f, 0.0f, 0.8f, 0.5f, 0.05, false);
    check(soon > 0.85f * 0.5f * (e - 0.2f), "a preset pressed is there within 0.7 s");
    /* the subject goes back and the range grows at once: the plane does not go past where it ends */
    Plane run;
    run.share = 1.0f;
    float focus = 0.30f, worst = 0.0f, prev = 0.0f;
    run.follow(0.7f * focus, focus, 0.0f, 0.6f, 1.0f, 0.0, true);
    for (int k = 0; k < 400; k++) {
      focus += (0.75f - focus) * (1.0f - (float)std::exp(-0.05 / kEvenSeconds));
      const float rest = 0.7f * focus, p = rest + run.follow(rest, focus, 0.0f, 0.95f, 1.0f, 0.05, false);
      if (k > 0) worst = std::max(worst, prev - p);
      prev = p;
    }
    check(worst < 0.0005f, "the plane does not go back once it is going");
    /* the subject sits at the foreground: the move is the one the subject allows */
    Plane held;
    held.share = 1.0f;
    check(0.1f + held.follow(0.1f, 0.14f, 0.0f, 0.9f, 1.0f, 0.0, true) <= 0.14f + 1e-6f, "never past the subject");
  }
  check(takesParallax(60) && !takesParallax(-1) && !takesParallax(0), "a parallax that was never set, or is off, no preset changes it");
  check(mostShared(15) > 1.2499f && mostShared(15) < 1.2501f && mostShared(25) < 1.151f && mostShared(50) == 1.0f, "the margin and the move stay under x1.25 together");
  /* the presets: medium is what there was, the three are different and within their sliders */
  for (int w : {(int)kVideo, (int)kOem, (int)kGame}) {
    const Preset *p = presetsOf(w);
    check(p[1].margin == 15 && p[1].strength == 100, "medium: margin 15 and strength 100");
    for (int k = 0; k < 3; k++) {
      check(which(w, p[k].margin, p[k].strength, p[k].parallax) == k, "each preset is recognised");
      check(p[k].margin >= 0 && p[k].margin <= 25 && p[k].strength == strengthIn(p[k].strength) && p[k].parallax <= (w == kVideo ? 100 : 200), "and is within its sliders (reach not past x1.25)");
    }
    check(p[0].margin <= p[1].margin && p[1].margin <= p[2].margin && p[0].strength <= p[1].strength && p[1].strength <= p[2].strength && p[0].parallax <= p[1].parallax && p[1].parallax <= p[2].parallax, "in order");
  }
  check(presetsOf(0) == nullptr && which(0, 15, 100, 60) == -1 && which(kGame, 16, 100, 150) == -1, "by hand");
  check(which(kVideo, 15, 100, -1) == 1, "a parallax never set counts as medium's");
  /* the memory */
  relief::Preset m{};
  check(reliefmem::parse(" 12 130 200", &m) && m.margin == 12 && m.strength == 130 && m.parallax == 200, "a line is read");
  check(reliefmem::parse("90 900 900", &m) && m.margin == 50 && m.strength == 150 && m.parallax == 200, "and cut to the sliders");
  check(!reliefmem::parse("12 x 3", &m) && !reliefmem::parse("", &m), "what is not three numbers is not taken");
  check(reliefmem::store("999000001", {0, 80, 100}) && reliefmem::store("999000001:oem", {20, 100, 200}) && reliefmem::of("999000001", &m) && m.strength == 80, "stored and read back");
  check(reliefmem::of(reliefmem::keyOf("999000001", true), &m) && m.parallax == 200 && !reliefmem::of("1", &m), "the OEM mode has its own line");
  check(!reliefmem::store("", {0, 80, 100}) && !reliefmem::store("a=b", {0, 80, 100}), "without a game there is nothing to store");
  check(reliefmem::keyOf("0", false).empty() && reliefmem::keyOf("gamescope-wl", false).empty() && reliefmem::keyOf("default", true).empty() && reliefmem::keyOf("Game.exe", true) == "Game.exe:oem", "games that share a name have no line");
  {
    std::ofstream f(reliefmem::path(), std::ios::app);   /* a comment and a line of something else are not lost */
    f << "# mine\nodd line\n999000002 = 15 100\n";
  }
  check(reliefmem::store("999000001", {25, 115, 70}), "a line is replaced");
  std::ifstream f(reliefmem::path());
  std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  check(all.find("# mine\n") != std::string::npos && all.find("odd line\n") != std::string::npos && all.find("999000002 = 15 100\n") != std::string::npos &&
            all.find("999000001 = 25 115 70\n") != std::string::npos && all.find("= 0 80 100") == std::string::npos, "and the file's other lines stay");
  check(strengthFrom("115") == 115 && strengthFrom("1,2") == 100 && strengthFrom("") == 100 && strengthFrom("auto") == 100 && strengthFrom("59") == 100 && strengthFrom("150 ") == 150, "a strength that is not one is the default");
  std::printf("%s\n", bad ? "FAILED" : "all ok");
  return bad != 0;
}
