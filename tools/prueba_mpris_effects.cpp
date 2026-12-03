#include "video_profile.h"

#include <cstdio>

using videoprofile::BrowserPlayback;
using videoprofile::BrowserPlaybackSource;
using videoprofile::BrowserPlaybackWatch;
using videoprofile::browserPlayback;

struct ChainTransitions {
  bool active = true;
  int releases = 0;
  int rebuilds = 0;

  void update(bool visible) {
    if (active && !visible) ++releases;
    if (!active && visible) ++rebuilds;
    active = visible;
  }
};

int main() {
  int failures = 0;
  const auto check = [&](bool ok, const char *name) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
  };
  const BrowserPlaybackSource source{"window-1", "firefox", "Example video — Firefox", "DP-2", "DP-2", 100};
  const auto playing = browserPlayback(source.title, "Playing", "Example video");
  const auto paused = browserPlayback(source.title, "Paused", "Example video");
  const auto stopped = browserPlayback(source.title, "Stopped", std::nullopt);
  const auto statusError = browserPlayback(source.title, "", std::nullopt);
  const auto metadataError = browserPlayback(source.title, "Playing", std::nullopt);
  const auto otherTab = browserPlayback(source.title, "Playing", "Another video");
  check(playing == BrowserPlayback::Visible && paused == BrowserPlayback::Visible,
        "confirmed playing and paused video stay eligible");
  check(stopped == BrowserPlayback::Hidden && otherTab == BrowserPlayback::Hidden &&
            browserPlayback(source.title, "Playing", "") == BrowserPlayback::Hidden,
        "confirmed stop, title mismatch and empty reported title clear eligibility");
  check(statusError == BrowserPlayback::Unavailable && metadataError == BrowserPlayback::Unavailable,
        "unreadable status or title does not confirm a stop");

  BrowserPlaybackWatch watch;
  watch.follow(source);
  watch.observe(watch.generation(), statusError, 9.0);
  check(!watch.visible(9.5), "an unavailable reading alone cannot enable effects");
  watch.observe(watch.generation(), playing, 10.0);
  ChainTransitions before, after;
  const BrowserPlayback samples[] = {statusError, playing, metadataError, paused, stopped, statusError, playing};
  double now = 11.0;
  for (const auto sample : samples) {
    watch.observe(watch.generation(), sample, now);
    before.update(sample == BrowserPlayback::Visible);
    after.update(watch.visible(now + 0.5));
    now += 1.0;
  }
  std::printf("Model with an active chain: %d -> %d releases, %d -> %d rebuilds for seven probes\n",
              before.releases, after.releases, before.rebuilds, after.rebuilds);
  check(before.releases == 3 && before.rebuilds == 3 && after.releases == 1 && after.rebuilds == 1,
        "two transient failures avoid two releases and two rebuilds, with the confirmed stop taking effect");

  watch.observe(watch.generation(), paused, 20.0);
  watch.observe(watch.generation(), statusError, 21.0);
  watch.observe(watch.generation(), metadataError, 22.0);
  check(watch.visible(22.5) && !watch.visible(23.0), "the grace period expires three seconds after the last confirmed probe began");
  watch.observe(watch.generation(), statusError, 23.0);
  check(!watch.visible(23.5), "consecutive failures neither extend grace nor reactivate effects");
  watch.observe(watch.generation(), playing, 24.0);
  watch.observe(watch.generation(), otherTab, 25.0);
  check(!watch.visible(25.5), "a confirmed different tab takes effect within the grace period");

  const auto checkSourceChange = [&](const BrowserPlaybackSource &next, const char *name) {
    watch.follow(source);
    const auto oldProbe = watch.generation();
    watch.observe(oldProbe, playing, 30.0);
    watch.observe(oldProbe, statusError, 31.0);
    watch.follow(next);
    watch.observe(oldProbe, playing, 31.0);
    check(!watch.visible(31.5), name);
    watch.follow(source);
    watch.observe(oldProbe, playing, 31.0);
    check(!watch.visible(32.0), "returning to the original source rejects its old in-flight reply");
  };
  auto next = source;
  next.title = "Another video — Firefox";
  checkSourceChange(next, "a title change discards grace and the previous title's reply");
  next = source;
  next.sourceOutput = "DP-3";
  checkSourceChange(next, "moving the browser to a different screen discards grace");
  next = source;
  next.viewerOutput = "DP-3";
  checkSourceChange(next, "changing the viewer output discards grace");
  next = source;
  next.window = "window-2";
  checkSourceChange(next, "a different window with the same title discards grace");
  next = source;
  next.app = "chromium";
  checkSourceChange(next, "changing the browser discards grace");
  next = source;
  next.pid = 101;
  checkSourceChange(next, "a new process with the same app and title discards grace");
  checkSourceChange({}, "a hidden or ineligible source discards grace");
  return failures ? 1 : 0;
}
