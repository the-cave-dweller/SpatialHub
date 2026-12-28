// Link with SpatialHub's viewer objects in place of main, with -fno-access-control.
// Exercise the real handoff without opening any screen capture, compositor or device.
#include "linux/see_through.h"
#include "vkweave.h"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace desk3d;
static void check(bool value, const char *why) {
  if (!value) throw std::runtime_error(why);
}

int main() {
  SeeThrough capture;
  capture.changed_ = [] {};
  VkWeave viewer;
  viewer.withScenes(true);
  auto anchor = std::make_shared<SeeScene>(SeeScene{{{"other", 700, 150, 800, 300}, {"front", 0, 0, 810, 600, true}},
            {{"panel", 0, 0, 2560, 40, false, true}}, {"DP", true, 0, 0, 2560, 1440}, 3840, 2160, {}});
  capture.scene(anchor);
  auto mask = std::make_shared<SeeThroughFrame>();
  mask->video = std::make_shared<SeeVideo>();
  capture.ready_ = mask;
  capture.readyScene_ = anchor;
  std::array<float, 8> rects{};
  auto show = [&](const SeeScene &onScreen) {
    auto f = capture.frame(&onScreen, rects);
    check(f == mask, "lost the published mask");
    viewer.setDesktopSeeThrough(f, rects);
    check(viewer.seeFrame_ == mask, "viewer lost the mask");
  };
  show(*anchor);
  viewer.seeSince_ = 1.0;
  auto last = anchor;
  int live = 0;
  for (int i = 1; i <= 1200; ++i) {
    auto wanted = std::make_shared<SeeScene>(*anchor);
    auto &v = wanted->stack.back();
    v.x = i * 31 % 2100 - 75;
    v.y = i * 13 % 1100 - 50;
    capture.scene(wanted, false, true);
    check(capture.revision_ == 2 && capture.scene_ == anchor, "worker rebuilt per event");
    if (i % 5 == 0) {
      auto sample = std::make_shared<SeeVideoPicture>();
      sample->at = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
      mask->video->latest = sample;
      ++live;
    }
    // The compositor can be a frame behind the input events.
    show(*last);
    check(rects[4] == std::lround(1.5 * last->stack.back().x) &&
          rects[5] == std::lround(1.5 * last->stack.back().y), "mask led the captured image");
    show(*wanted);
    check(viewer.seeSince_ == 1.0 && viewer.seeRects_ == rects &&
          viewer.videoPicture_ == mask->video->latest, "fade restarted or video stopped");
    last = wanted;
  }
  capture.scene(last);
  show(*last);
  check(capture.revision_ == 3 && rects[2] > 0, "lost translation before the final upload");
  auto back = std::make_shared<SeeScene>(*anchor);
  back->stack.back().x = 24;
  capture.scene(back, false, true);
  show(*back);
  check(rects[4] == 36, "second drag was applied to the wrong anchor");
  capture.scene(back);
  capture.readyScene_ = back;
  show(*back);
  check(rects == std::array<float, 8>{} && viewer.seeSince_ == 1.0, "double shift after release");
  auto popup = std::make_shared<SeeScene>(*back);
  popup->blocked.push_back({"menu", 15, 100, 120, 90, false, true});
  capture.scene(popup, false, true);
  check(!capture.frame(popup.get(), rects), "a popup retained a stale mask");
  capture.scene(nullptr, true);
  check(!capture.scene_ && !capture.ready_ && capture.suspended_, "fullscreen suspension lost");
  std::printf("OK: 1200 moves, %d video updates, delayed capture, re-grab, release, popup and fullscreen. No fade reset.\n", live);
}
