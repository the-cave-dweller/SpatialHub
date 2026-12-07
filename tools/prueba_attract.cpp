/* prueba_attract.cpp — the panel at rest (src/attract.h), without a window: when the covers come and go, where each one is, and the head.

     g++ -std=c++17 -O2 -Isrc tools/prueba_attract.cpp -o /tmp/prueba_attract && /tmp/prueba_attract */
#include "attract.h"

#include <cstdio>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

int main() {
  using namespace attract;
  char t[200], t2[200];
  check(waitFor(15, true) == 15 && waitFor(15, false) == 0 && waitFor(0, true) == 0 && waitFor(0, false) == 0 && waitFor(90, false) == 0, "15 s in Juegos, never on any other page, 0 is never");
  check(clampWait(-3) == 0 && clampWait(0) == 0 && clampWait(1) == kWaitMin && clampWait(8) == 8 && clampWait(1000) == kWaitMax, "the wait is 0 or between 5 and 300 s");
  check(stepWait(8, 1) == 10 && stepWait(10, 1) == 15 && stepWait(8, -1) == 5 && stepWait(10, -1) == 5 && stepWait(5, -1) == 0 && stepWait(0, -1) == 0 && stepWait(0, 1) == kWaitMin && stepWait(300, 1) == 300 && stepWait(298, 1) == 300 && stepWait(300, -1) == 295, "the spinner goes by 5 s, never at the bottom, 300 at the top");
  {   /* the whole walk is reachable and stays inside */
    int x = 0, n = 0;
    for (; n < 100 && stepWait(x, 1) != x; n++) x = stepWait(x, 1);
    check(x == kWaitMax && n == kWaitMax / kWaitStep, "up from never reaches 300 s in 60 steps");
    for (n = 0; x > 0 && n < 100; n++) x = stepWait(x, -1);
    check(x == 0 && n == kWaitMax / kWaitStep, "and down reaches never");
  }
  {   /* it comes after the wait, not before, and goes when it is woken */
    Rest r;
    double came = -1.0;
    for (double x = 0.0; x < 30.0; x += 0.01) if (r.step(x, 2.0, 15.0, true)) came = x;
    std::snprintf(t, sizeof t, "touched at 2 s, it comes at %.2f", came);
    check(std::fabs(came - 17.0) < 0.02 && r.phase == Rest::On, t);
    r.wake(30.0);
    check(r.phase == Rest::Leaving && std::fabs(r.amount(30.0) - 1.0) < 1e-9, "woken, it leaves from where it was");
    r.step(30.0 + kLeave + 0.01, 30.0, 15.0, true);
    check(r.phase == Rest::Off && r.amount(31.0) == 0.0, "and it is gone");
  }
  {   /* half way in */
    Rest r;
    r.step(15.0, 0.0, 15.0, true);
    const double half = r.amount(15.0 + 0.5 * kEnter);
    r.wake(15.0 + 0.5 * kEnter);
    const double after = r.amount(15.0 + 0.5 * kEnter);
    std::snprintf(t, sizeof t, "woken half way in: %.3f and %.3f", half, after);
    check(std::fabs(half - after) < 1e-9 && half > 0.3 && half < 0.7, t);
    r.wake(15.0 + 0.5 * kEnter + 0.1);
    check(r.amount(15.0 + 0.5 * kEnter + 0.1) < after, "waking it again does not bring it back");
  }
  {   /* something opens while it is out */
    Rest r;
    r.step(15.0, 0.0, 15.0, true);
    r.step(20.0, 0.0, 15.0, true);
    r.step(20.1, 0.0, 15.0, false);
    check(r.phase == Rest::Leaving, "with something half done it goes");
    Rest n;
    bool came = false;
    for (double x = 0.0; x < 200.0; x += 0.1) came = came || n.step(x, 0.0, 0.0, true) || n.step(x, 0.0, 15.0, false);
    check(!came, "never with 0 seconds nor when it may not");
  }
  {   /* (v1.89) a wide screen: smaller covers, more of them and further to the sides; up to 16:9, as it was */
    const double H = 1440.0;
    double tall[3], far[3], seen[3], ratios[3] = {16.0 / 9.0, 3440.0 / 1440.0, 5120.0 / 1440.0};
    bool front = true, grows = true;
    for (int a = 0; a < 3; a++) {
      const double W = ratios[a] * H, r = reach(24, wide(W, H));
      tall[a] = onRing(0.0, W, H, 24, 0.0).h, far[a] = 0.0, seen[a] = 0.0;
      double last = -1.0;
      for (double d = 0.0; d <= r; d += 0.05) {
        Pose p = onRing(d, W, H, 24, 0.0);
        const double sx = p.x * kEye * H / (kEye * H - p.z);
        far[a] = std::max(far[a], sx / (0.5 * W));
        if (d <= 1.0) grows = grows && sx > last, last = sx;
        keepFront(p, H);
        front = front && facing(p, H) >= -1e-6;
      }
      for (int k = 0; k < 24; k++) seen[a] += onRing(away(k, 0.0, 24), W, H, 24, 0.0).alpha > 0.0;
    }
    std::snprintf(t, sizeof t, "16:9, 21:9, 32:9: covers of %.2f, %.2f, %.2f of the height, %.0f, %.0f, %.0f of them, out to %.2f, %.2f, %.2f of the half", tall[0] / H, tall[1] / H, tall[2] / H, seen[0], seen[1],
                  seen[2], far[0], far[1], far[2]);
    check(std::fabs(tall[0] / H - 0.56) < 1e-9 && tall[0] > tall[1] && tall[1] > tall[2] && seen[0] <= seen[1] && seen[1] < seen[2] && far[1] > 0.78 && far[2] > 0.78 && far[2] < 1.0, t);
    check(front && grows, "and none shows its back, with the middle ones one after the other");
    check(std::fabs(wide(3840, 2160)) < 1e-9 && wide(2048, 1536) == 0.0 && wide(5120, 1440) == 1.0 && std::fabs(reach(24) - 4.6) < 1e-9, "a 16:9 or a 4:3 screen, as always");
  }
  {   /* the turn: still, and then to the next one, without jumps */
    double last = 0.0, fastest = 0.0;
    bool back = false;
    for (double x = 0.0; x < 120.0; x += 1.0 / 60.0) {
      const double a = turn(x);
      back = back || a < last - 1e-12, fastest = std::max(fastest, (a - last) * 60.0), last = a;
    }
    std::snprintf(t, sizeof t, "the turn never goes back and passes %.2f covers a second at most", fastest);
    check(!back && fastest < 1.2, t);
    check(turn(kStay * 0.9) == 0.0 && std::fabs(turn((kStay + kPass) * 3.0) - 3.0) < 1e-9, "it stays on each one");
  }
  for (int n : {3, 4, 5, 6, 14, 24}) {   /* the ring: one in the middle, the nearest the biggest, none twice */
    const double W = 3840, H = 2160;
    int seen = 0, middle = 0;
    bool order = true, inside = true;
    double lastZ = 1e9;
    for (double d = 0.0; d <= reach(n); d += 0.25) {
      const Pose p = onRing(d, W, H, n, 0.0);
      order = order && p.z <= lastZ + 1e-9, lastZ = p.z;
    }
    for (int k = 0; k < n; k++) {
      const double d = away(k, 7.0, n);
      inside = inside && d >= -0.5 * n - 1e-9 && d <= 0.5 * n + 1e-9;
      seen += onRing(d, W, H, n, 0.0).alpha > 0.0, middle += std::fabs(d) < 1e-9;
    }
    std::snprintf(t, sizeof t, "%d covers: %d seen, %d in the middle", n, seen, middle);
    check(middle == 1 && order && inside && seen >= std::min(n, 3) - 1 && seen <= 10, t);
  }
  {   /* from the grid and back to it, exactly */
    Pose grid, ring = onRing(1.0, 3840, 2160, 6, 3.0);
    grid.x = -900, grid.y = 300, grid.h = 480;
    const Pose a = between(grid, ring, 0.0, 1.0), b = between(grid, ring, 1.0, 1.0);
    check(a.x == grid.x && a.y == grid.y && a.h == grid.h && std::fabs(b.x - ring.x) < 1e-9 && std::fabs(b.yaw - ring.yaw) < 1e-9, "it leaves from its box in the grid and goes back to it");
  }
  {   /* the head */
    Head h;
    double step = 0.0, last = 0.0;
    for (int k = 0; k < 120; k++) h.follow(true, 25.0, 0.0, 60.0, 1.0 / 60.0), step = std::max(step, std::fabs(h.x - last)), last = h.x;
    std::snprintf(t, sizeof t, "a head 25 cm to the right: %.2f, at most %.3f a frame", h.x, step);
    check(h.x > 0.9 && h.x <= 1.0 && step < 0.15, t);
    for (int k = 0; k < 30; k++) h.follow(false, 0, 0, 0, 1.0 / 60.0);
    const double soon = h.x;
    for (int k = 0; k < 600; k++) h.follow(false, 0, 0, 0, 1.0 / 60.0);
    check(soon > 0.4 && std::fabs(h.x) < 0.01, "without a face, back to the middle and slowly");
    Pose p, q;
    double pitch = 0.0, pitch2 = 0.0;
    towardsHead(p, pitch, 0.0, 0.0, 2160);
    check(p.x == 0.0 && p.yaw == 0.0 && pitch == 0.0, "in the middle nothing is tilted");
    towardsHead(q, pitch2, 5.0, -5.0, 2160);
    check(std::fabs(q.yaw + kHeadYaw) < 1e-12 && std::fabs(pitch2 - kHeadPitch) < 1e-12 && q.x < 0.0, "and it has a limit");
  }
  {   /* (v1.81) what is being played: its cover and its text, the two in the middle and inside any screen */
    bool inside = true, apart = true, centred = true;
    const double sizes[5][2] = {{3840, 2160}, {1600, 1200}, {3440, 1440}, {1280, 720}, {5120, 1440}};
    for (const auto &s : sizes)
      for (double part : {0.1, 0.5, 1.0}) {
        const double W = s[0], H = s[1], tw = part * playingTextRoom(W, H);
        for (double u = 0.0; u < 30.0; u += 0.37) {
          const Playing p = playing(H, tw, true, u);
          const double w = p.cover.h * 2.0 / 3.0, left = p.cover.x - 0.5 * w, right = p.textX + 0.5 * tw;
          inside = inside && left > -0.5 * W + 0.04 * H && right < 0.5 * W - 0.04 * H && std::fabs(p.cover.y) + 0.5 * p.cover.h < 0.40 * H;
          apart = apart && p.textX - 0.5 * tw - (p.cover.x + 0.5 * w) > 0.05 * H;
          centred = centred && std::fabs(left + right) < 1.0;
        }
      }
    check(inside && apart && centred, "what is being played: the cover and its text, in the middle, apart and inside the screen");
    check(playing(2160, 600, false, 3.0).textX == 0.0 && playing(2160, 0, true, 3.0).cover.x == 0.0, "without a cover the text alone, and without a text the cover alone");
  }
  {   /* (v1.83) no cover shows its back, however many there are and wherever the head is; and those that did not are left as they were */
    double before = 1.0, after = 1.0, moved = 0.0, jump = 0.0;
    for (int n = kLeast; n <= kMost; n++)
      for (double hx : {-1.0, -0.5, 0.0, 0.5, 1.0}) {
        double last = 1e9;
        for (double d = -reach(n); d <= reach(n); d += 0.01) {
          Pose p = onRing(d, 3840, 2160, n, 1.0);
          double pitch = 0.0;
          towardsHead(p, pitch, hx, 0.0, 2160);
          const double was = facing(p, 2160), yaw = p.yaw;
          keepFront(p, 2160);
          before = std::min(before, was), after = std::min(after, facing(p, 2160));
          if (was > 0.30) moved = std::max(moved, std::fabs(p.yaw - yaw));
          if (last < 1e8) jump = std::max(jump, std::fabs(p.yaw - last));
          last = p.yaw;
        }
      }
    std::snprintf(t, sizeof t, "no cover shows its back: at the worst %.2f (before, %.2f); the rest turn as they did (%.4f) and without a jump (%.4f)", after, before, moved, jump);
    check(before < 0.0 && after > 0.20 && moved < 1e-9 && jump < 0.02, t);
  }
  {   /* (v1.84) up and down, with the heads of Rodolfo's log: resting 4.7 cm over the middle at 69 cm, it rises 2.6 and goes back */
    Head h;
    auto pitchOf = [](const Head &a) {
      Pose p;
      double pitch = 0.0;
      towardsHead(p, pitch, a.x, a.y, 2160);
      return pitch * 57.2958;
    };
    for (int k = 0; k < 120; k++) h.follow(true, 0.0, 4.7, 69.0, 1.0 / 60.0);
    const double still = pitchOf(h);
    for (int k = 0; k < 60; k++) h.follow(true, 0.0, 7.3, 69.0, 1.0 / 60.0);
    const double up = pitchOf(h);
    for (int k = 0; k < 60; k++) h.follow(true, 0.0, 2.1, 69.0, 1.0 / 60.0);
    const double down = pitchOf(h);
    for (int k = 0; k < 600; k++) h.follow(true, 0.0, 40.0, 69.0, 1.0 / 60.0);
    const double most = pitchOf(h);
    std::snprintf(t, sizeof t, "up and down: still %.2f degrees, 2.6 cm up %.1f, 2.6 down %.1f, and never over %.1f", still, up, down, most);
    check(std::fabs(still) < 0.1 && up > 6.5 && down < -6.0 && most < 17.3, t);
    double lean[3] = {0.0, 0.0, 0.0};
    for (int k = 0; k < 3; k++) {
      Pose p = onRing((double)k, 3840, 2160, 6, 0.0);
      towardsHead(p, lean[k], 0.0, -1.0, 2160);
    }
    check(lean[0] == kHeadPitch && lean[1] < lean[0] && lean[2] < 0.75 * lean[0] && lean[2] > 0.4 * lean[0], "the one in the middle carries it, and those at the sides less and less");
    for (int k = 0; k < 600; k++) h.follow(false, 0.0, 0.0, 0.0, 1.0 / 60.0);
    check(std::fabs(pitchOf(h)) < 0.3, "and without a face, upright again");
    Head s;
    s.follow(true, 0.0, 4.7, 69.0, 1.0 / 60.0);
    double step = 0.0, last = 0.0;
    for (int k = 0; k < 120; k++) s.follow(true, 0.0, 4.7 + 0.15 * (k % 2 ? 1.0 : -1.0), 69.0, 1.0 / 60.0), step = std::max(step, std::fabs(pitchOf(s) - last)), last = pitchOf(s);
    std::snprintf(t, sizeof t, "a pose that trembles 1.5 mm moves it %.2f degrees a frame", step);
    check(step < 0.15, t);
  }
  {   /* (2.4.1) Full 3D mode's up and down (UpDown), as the session that opened at 05:17 had it: 2 s without a face, then the face 9.9 cm under
         the top edge, 70 cm away, the head's slider at 189 % and the limit 0.6 x 1.5 views */
    UpDown u;
    const double dt = 1.0 / 165.0, gain = 1.89, most = 0.9;
    double t = 0.0, worst = 0.0;
    for (; t < 2.0; t += dt) u.step(false, 0.0, 70.0, gain, most, dt);
    for (; t < 5.0; t += dt) worst = std::max(worst, std::fabs(u.step(true, 9.9, 70.0, gain, most, dt)));
    std::snprintf(t2, sizeof t2, "the face comes after 2 s: the desktop does not jump (at most %.3f views; the 2.4.1 installed on 2 Dec gave 1.58)", worst);
    check(worst < 0.01, t2);
    double v = 0.0;
    for (double e = 0.0; e < 0.5; e += dt) v = u.step(true, 11.9, 70.0, gain, most, dt), t += dt;
    std::snprintf(t2, sizeof t2, "2 cm down: %.2f views, against the head (what is near goes up)", v);
    check(v > 0.3 && v < 0.75, t2);
    for (double e = 0.0; e < 0.5; e += dt) v = u.step(true, 31.9, 70.0, gain, most, dt), t += dt;
    std::snprintf(t2, sizeof t2, "20 cm down at 189 %%: %.3f views, never over the limit of 0.9", v);
    check(v <= most + 1e-9 && v > 0.85, t2);
    UpDown w;
    for (double e = 0.0; e < 1.0; e += dt) w.step(true, 9.9, 70.0, gain, most, dt);
    for (double e = 0.0; e < 0.5; e += dt) v = w.step(true, 11.9, 70.0, gain, most, dt);
    for (double e = 0.0; e < 90.0; e += dt) v = w.step(true, 11.9, 70.0, gain, most, dt);
    std::snprintf(t2, sizeof t2, "still at the new height for 90 s: back to %.3f views, slowly (45 s)", v);
    check(v < 0.1 && v > 0.0, t2);
    for (double e = 0.0; e < 2.0; e += dt) v = w.step(true, 11.9, 70.0, gain, 0.0, dt);
    check(v == 0.0, "turned off: back to exactly 0");
  }
  {
    UpDown before, desktop;
    const double limit = 1.5 * kDesktopVerticalLimit;
    before.step(true, 9.9, 70.0, 2.0, 0.9, 0.0);
    desktop.step(true, 9.9, 70.0, 2.0 * kDesktopVerticalGain, limit, 0.0);
    const double smallBefore = before.step(true, 10.9, 70.0, 2.0, 0.9, 0.5);
    const double smallNow = desktop.step(true, 10.9, 70.0, 2.0 * kDesktopVerticalGain, limit, 0.5);
    check(smallNow > smallBefore && smallNow < 0.55, "small vertical movement has more relief at 200 percent");
    const double far = desktop.step(true, 35.0, 70.0, 2.0 * kDesktopVerticalGain, limit, 1.0);
    check(far > 0.9 && far <= limit && limit < 1.5, "vertical movement approaches a soft limit below the horizontal one");
  }
  std::printf("%s\n", bad ? "FAILED" : "all right");
  return bad != 0;
}
