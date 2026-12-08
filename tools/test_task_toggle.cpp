// (3.1.2) the hub's task bar entry hides and shows it (src/task_toggle.h).
//   c++ -std=c++20 -Isrc tools/test_task_toggle.cpp -o /tmp/t && /tmp/t
#include <cstdio>

#include "task_toggle.h"

static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

int main() {
  namespace T = tasktoggle;
  using D = T::Do;
  T::Watch w;
  check(T::step(w, true, false, false) == D::Nothing, "the first look only learns");
  check(T::step(w, true, false, false) == D::Nothing, "nothing changed: nothing");
  check(T::step(w, true, true, false) == D::Hide, "the entry minimised (a click while active): hide");
  check(T::step(w, true, true, true) == D::Nothing, "still minimised: nothing more");
  check(T::step(w, true, false, true) == D::Show, "back from minimised (clicked again): show");
  check(T::step(w, true, false, false) == D::Nothing, "shown: nothing more");
  // the panel hid by the launcher and minimised its own entry: that echo does nothing; the next click shows it
  T::Watch l;
  T::step(l, true, false, false);
  check(T::relaunch(false) == D::Hide && T::relaunch(true) == D::Show, "the launcher again: the other way round");
  check(T::step(l, true, true, true) == D::Nothing, "its own minimising, seen back: nothing");
  check(T::step(l, true, false, true) == D::Show, "then a click on the task: show");
  // shown by the launcher, the panel unminimises its entry: that echo does nothing either
  T::Watch s;
  T::step(s, true, true, true);
  check(T::step(s, true, false, false) == D::Nothing, "its own unminimising while shown: nothing");
  // no entry (the task bar entry turned off, or no window protocol): nothing, and it learns again when it comes
  T::Watch n;
  T::step(n, true, false, false);
  check(T::step(n, false, true, false) == D::Nothing, "no entry: nothing");
  check(T::step(n, true, true, false) == D::Nothing, "the entry back: it learns first");
  // the fade
  check(T::fade(0.0, 0.14) == 1.0f && T::fade(0.14, 0.14) == 0.0f && T::fade(0.07, 0.14) > 0.5f && T::fade(0.1, 0.0) == 0.0f, "the fade: 1 to 0");
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
