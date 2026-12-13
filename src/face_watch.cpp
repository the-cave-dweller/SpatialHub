/* face_watch.cpp — face_watch.h */
#include "face_watch.h"

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/objdetect/face.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

#include <unistd.h>

#include "faceshare.h"
#include "neural_switch.h"

namespace facewatch {
namespace {

struct Job {
  std::vector<uint8_t> rgba;
  int w = 0, h = 0, content = 0;
  double aspect = 16.0 / 9.0;
  std::string app;
};

struct Watcher {
  std::mutex lock;
  std::condition_variable wake;
  bool busy = false, has = false, started = false;
  Job job;
  std::thread thread;
  std::string model;
  double askedAt = -10.0, wantedAt = -10.0;
  std::string checkedApp;
  bool wantedNow = false;
  /* the faces of the last look, for their numbers */
  std::vector<faceshare::Face> last;
  uint32_t nextId = 1;
  /* what it costs, for the log every 30 s */
  double sumMs = 0.0, maxMs = 0.0, saidAt = 0.0;
  long looks = 0, seen = 0;

  void run() {
    cv::Ptr<cv::FaceDetectorYN> detector;
    for (;;) {
      Job j;
      {
        std::unique_lock<std::mutex> g(lock);
        wake.wait(g, [this] { return has; });
        j = std::move(job);
        has = false;
      }
      const auto t0 = std::chrono::steady_clock::now();
      std::vector<faceshare::Face> found;
      const int dw = 480, dh = std::max(120, std::min(480, (int)std::lround(480.0 / std::max(0.5, j.aspect))));
      if (!detector) {
        std::string path = model;
        if (path.empty())
          for (const char *p : {"/usr/share/spatialhub/modelos/face_detection_yunet_2023mar.onnx", "/usr/local/share/odysseyvk/modelos/face_detection_yunet_2023mar.onnx",
                                "/usr/share/odysseyvk/modelos/face_detection_yunet_2023mar.onnx"})
            if (::access(p, R_OK) == 0) {
              path = p;
              break;
            }
        try {
          if (!path.empty()) detector = cv::FaceDetectorYN::create(path, "", cv::Size(dw, dh), 0.6f, 0.3f, 50);
        } catch (const cv::Exception &e) {
          std::fprintf(stderr, "[faces] the face model could not be loaded (%s): %s\n", path.c_str(), e.what());
        }
        if (!detector) {
          std::fprintf(stderr, "[faces] no face model: «Caras con detalle» sees no faces\n");
          std::lock_guard<std::mutex> g(lock);
          busy = false;
          return;   /* the thread ends; offers are dropped from now on (busy stays false, has is never read) */
        }
        std::fprintf(stderr, "[faces] looking for faces with %s at %dx%d\n", path.c_str(), dw, dh);
      }
      cv::Mat rgba(j.h, j.w, CV_8UC4, j.rgba.data()), bgr, small;
      cv::cvtColor(rgba, bgr, cv::COLOR_RGBA2BGR);
      cv::resize(bgr, small, cv::Size(dw, dh), 0, 0, cv::INTER_AREA);
      cv::Mat out;
      try {
        detector->setInputSize(small.size());
        detector->detect(small, out);
      } catch (const cv::Exception &) {
        out.release();
      }
      for (int i = 0; i < out.rows && (int)found.size() < faceshare::kMax; i++) {
        faceshare::Face f{};
        f.x = out.at<float>(i, 0) / dw, f.y = out.at<float>(i, 1) / dh, f.w = out.at<float>(i, 2) / dw, f.h = out.at<float>(i, 3) / dh;
        f.score = out.at<float>(i, 14);
        if (f.w <= 0.0f || f.h <= 0.0f) continue;
        /* its number: the last look's face it overlaps most (a third of their union at least), else a new one */
        float best = 0.33f;
        for (const faceshare::Face &o : last) {
          const float ix = std::max(0.0f, std::min(f.x + f.w, o.x + o.w) - std::max(f.x, o.x));
          const float iy = std::max(0.0f, std::min(f.y + f.h, o.y + o.h) - std::max(f.y, o.y));
          const float inter = ix * iy, uni = f.w * f.h + o.w * o.h - inter;
          if (uni > 0.0f && inter / uni > best) best = inter / uni, f.id = o.id;
        }
        if (f.id == 0) f.id = nextId++;
        found.push_back(f);
      }
      last = found;
      faceshare::publish(found.data(), (int)found.size(), j.content, j.app, dw, dh);
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      sumMs += ms, maxMs = std::max(maxMs, ms), looks++, seen += (long)found.size();
      const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
      if (t - saidAt > 30.0) {
        std::fprintf(stderr, "[faces] %ld looks, %.1f ms each on the CPU (worst %.1f), %.1f faces a look\n", looks, sumMs / looks, maxMs, (double)seen / looks);
        saidAt = t, sumMs = maxMs = 0.0, looks = seen = 0;
      }
      std::lock_guard<std::mutex> g(lock);
      busy = false;
    }
  }
};

Watcher &watcher() {
  static Watcher *w = new Watcher;   /* never destroyed: its thread lives as long as the viewer */
  return *w;
}

}  // namespace

void setModel(const std::string &path) { watcher().model = path; }

bool due(double now, bool viewerWantsFaces, bool game, const std::string &app) {
  Watcher &w = watcher();
  if (now - w.askedAt < 0.1) return false;
  if (!viewerWantsFaces) {
    if (!game) return false;
    if (now - w.wantedAt > 2.0 || w.checkedApp != app) {
      w.checkedApp = app;
      w.wantedAt = now;
      const auto layer = neuralswitch::pluginOf(app);
      w.wantedNow = layer.found && layer.enabled && layer.foveated != "off" && layer.foveated != "no-holds";
    }
    if (!w.wantedNow) return false;
  }
  std::lock_guard<std::mutex> g(w.lock);
  return !w.busy;
}

void offer(const uint8_t *rgba, int width, int height, double aspect, int content, const std::string &app, double now) {
  Watcher &w = watcher();
  if (!rgba || width < 16 || height < 16) return;
  {
    std::lock_guard<std::mutex> g(w.lock);
    if (w.busy) return;
    w.busy = true, w.has = true;
    w.job.rgba.assign(rgba, rgba + (size_t)width * height * 4);
    w.job.w = width, w.job.h = height, w.job.aspect = aspect > 0.1 ? aspect : 16.0 / 9.0, w.job.content = content, w.job.app = app;
    w.askedAt = now;
    if (!w.started) {
      w.started = true;
      w.thread = std::thread([&w] { w.run(); });
      w.thread.detach();
    }
  }
  w.wake.notify_one();
}

}  // namespace facewatch
