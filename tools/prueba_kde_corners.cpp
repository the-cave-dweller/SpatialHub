/* prueba_kde_corners.cpp — (2.2) KDE's screen corners held while the hub is open (src/kde_corners.h), without touching the system.
   g++ -std=c++17 -O1 -Isrc tools/prueba_kde_corners.cpp -o /tmp/kde_corners && /tmp/kde_corners   */
#include "kde_corners.h"

#include <cstdio>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace kdecorners;

int main() {
  CHECK(delayIn("") == -1 && delayIn("[Windows]\nBorderlessMaximizedWindows=false\n") == -1, "not there");
  CHECK(delayIn("[Desktops]\nElectricBorderDelay=5\n[Windows]\nElectricBorderDelay=150\n[Xwayland]\nScale=1\n") == 150, "only [Windows]'s");
  CHECK(delayIn("[Windows]\r\nElectricBorderDelay[$i]=300\r\n") == 300 && delayIn("[Windows]\nElectricBorderDelay=x\n") == -1, "with [$i] and CRLF; and what is not a number");
  CHECK(delayIn("[Windows][Something]\nElectricBorderDelay=9\n") == -1, "not a subgroup's");
  CHECK(pushbackIn("[Windows]\nElectricBorderPushbackPixels=0\n") == 0 && pushbackIn("[Windows]\nElectricBorderPushbackPixels=-3\n") == 0 &&
            pushbackIn("[Windows]\nElectricBorderDelay=9\n") == -1,
        "the pushback: a negative one is none, as KWin takes it");
  Held h;
  CHECK(heldOf(heldText({4242, 150, 0}), h) && h.pid == 4242 && h.original == 150 && h.pushback == 0, "the note, there and back");
  CHECK(heldOf("4242 150\n", h) && h.pushback == kUntouched, "a note without the pushback: not changed");
  CHECK(heldOf(heldText({7, -1}), h) && h.original == -1, "with the key not there");
  CHECK(!heldOf("", h) && !heldOf("abc", h) && !heldOf("0 150", h) && !heldOf("12", h) && !heldOf("12 -7", h), "a broken note is not one");
  CHECK(restoreTo({1, 150}, kHeld) == 150 && restoreTo({1, -1}, kHeld) == -1, "back to what there was");
  CHECK(restoreTo({1, 150}, 300) == -2 && restoreTo({1, 150}, -1) == -2, "changed in KDE meanwhile: it stays");
  CHECK(restoreTo({1, kHeld}, kHeld) == -1, "a note that says it was held already: KDE's own");
  CHECK(pushbackBack({1, 75, 0}, kPushback) == 0 && pushbackBack({1, 75, kUntouched}, kPushback) == -2 && pushbackBack({1, 75, 0}, 3) == -2,
        "the pushback back, only if the hub changed it and nobody since");
  std::printf(failures ? "%d FAILED\n" : "all ok\n", failures);
  return failures ? 1 : 0;
}
