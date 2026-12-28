/* track_facade.cpp — the program's side of track_module.h: HeadTracker's and facewatch's functions as the rest of the program
   calls them, each one handed to the module, which is opened at the first call. Without the module (it is not installed, or
   the OpenCV it was built with is gone) every one of them fails with the reason and the tracker never starts: nothing here
   calls OpenCV, so the program itself does not ask the loader for it. */
#include "track_module.h"

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <mutex>

#include <dlfcn.h>
#include <unistd.h>

namespace trackmodule {
namespace {

struct Opened {
  const Api *api = nullptr;
  State state = State::Missing;
  std::string why;
};

std::string programFolder() {
  char self[PATH_MAX];
  const ssize_t n = ::readlink("/proc/self/exe", self, sizeof self - 1);
  if (n <= 0) return {};
  self[n] = 0;
  const std::string path(self);
  const size_t bar = path.rfind('/');
  return bar == std::string::npos ? std::string() : path.substr(0, bar);
}

Opened openModule() {
  Opened o;
  const char *forced = std::getenv("SPATIALHUB_TRACK_MODULE");
  const std::vector<std::string> files = candidates(forced ? forced : "", programFolder());
  std::string looked;
  for (const std::string &file : files) {
    if (!looked.empty()) looked += ", ";
    looked += file;
    if (::access(file.c_str(), F_OK) != 0) continue;
    /* its own scope: the program needs nothing of OpenCV's by name, only the table */
    void *handle = ::dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
      const char *said = ::dlerror();
      o.state = State::Unloadable;
      o.why = describe(o.state, said ? said : file);
      return o;
    }
    using Entry = const Api *(*)();
    const Entry entry = reinterpret_cast<Entry>(::dlsym(handle, kEntry));
    const Api *api = entry ? entry() : nullptr;
    std::string differs = "it has no " + std::string(kEntry);
    if (!api || !sameBuild(*api, &differs)) {
      /* left open: closing a library that started threads or registered itself is worse than its few pages */
      o.state = State::Foreign;
      o.why = describe(o.state, file + ": " + differs);
      return o;
    }
    o.api = api;
    o.state = State::Ready;
    o.why = describe(o.state, file + ", OpenCV " + (api->opencv ? api->opencv : "?"));
    return o;
  }
  o.state = State::Missing;
  o.why = describe(o.state, looked.empty() ? "the program's own folder is unknown" : "looked for at " + looked);
  return o;
}

/* once per process, on whichever thread asks first */
const Opened &opened() {
  static const Opened o = openModule();
  return o;
}

/* The table, or nothing with the reason: in `err` for the caller to tell, which is what the tracker's own calls do. A call
   with nowhere to put it says it itself with `say`, once per process, so that the log has the reason exactly once per path. */
const Api *api(std::string *err, bool say = false) {
  const Opened &o = opened();
  if (o.api) return o.api;
  if (err) *err = o.why;
  else if (say) {
    static std::once_flag once;
    std::call_once(once, [&o] {
      std::fprintf(stderr, "[rastreo] %s\n", o.why.c_str());
      std::fflush(stderr);
    });
  }
  return nullptr;
}

}  // namespace

State state(std::string *why) {
  const Opened &o = opened();
  if (why) *why = o.why;
  return o.state;
}

}  // namespace trackmodule

bool HeadTracker::init(const CameraCalibration &calib, const TrackerTransform &xform, const TrackSettings &set, std::string *err) {
  const trackmodule::Api *m = trackmodule::api(err);
  return m && m->init(this, calib, xform, set, err);
}

bool HeadTracker::process(const uint8_t *left, const uint8_t *right, int w, int h, TrackSample &out, std::string *err) {
  const trackmodule::Api *m = trackmodule::api(err);
  return m && m->process(this, left, right, w, h, out, err);
}

bool HeadTracker::processMono(const uint8_t *gray, int w, int h, TrackSample &out, std::string *err) {
  const trackmodule::Api *m = trackmodule::api(err);
  return m && m->processMono(this, gray, w, h, out, err);
}

bool HeadTracker::submitEyes(const double pixels[4], TrackSample &out, std::string *err) {
  const trackmodule::Api *m = trackmodule::api(err);
  return m && m->submitEyes(this, pixels, out, err);
}

bool HeadTracker::projectPoint(const double point[3], double pixels[4], std::string *err) {
  const trackmodule::Api *m = trackmodule::api(err);
  return m && m->projectPoint(this, point, pixels, err);
}

bool HeadTracker::decodeFrame(const uint8_t *data, size_t size, int width, int height, bool mjpeg, std::vector<uint8_t> &grayLeft,
                              std::vector<uint8_t> &grayRight, int &viewW, int &viewH, std::string *err) {
  const trackmodule::Api *m = trackmodule::api(err);
  return m && m->decodeFrame(data, size, width, height, mjpeg, grayLeft, grayRight, viewW, viewH, err);
}

bool HeadTracker::decodeMono(const uint8_t *data, size_t size, int width, int height, bool mjpeg, std::vector<uint8_t> &gray,
                             std::string *err) {
  const trackmodule::Api *m = trackmodule::api(err);
  return m && m->decodeMono(data, size, width, height, mjpeg, gray, err);
}

void HeadTracker::monoSimular(double hFovDegrees, int anchoPx, double caraMm, double distanciaMm, double *pixeles,
                              double *profundidadMm) {
  if (const trackmodule::Api *m = trackmodule::api(nullptr, true)) {
    m->monoSimular(hFovDegrees, anchoPx, caraMm, distanciaMm, pixeles, profundidadMm);
    return;
  }
  if (pixeles) *pixeles = 0.0;
  if (profundidadMm) *profundidadMm = 0.0;
}

bool HeadTracker::describeStill(const std::string &path, const TrackSettings &set, const std::string &dump, HeadTracker &tracker,
                                TrackSample *sample, std::string *info, std::string *err) {
  const trackmodule::Api *m = trackmodule::api(err);
  return m && m->describeStill(path, set, dump, tracker, sample, info, err);
}

void HeadTracker::brilloDeVista(const uint8_t *gray, int w, int h, double *media, double *quemados) {
  if (const trackmodule::Api *m = trackmodule::api(nullptr, true)) {
    m->brilloDeVista(gray, w, h, media, quemados);
    return;
  }
  if (media) *media = 0.0;
  if (quemados) *quemados = 0.0;
}

bool HeadTracker::saveAnnotated(const uint8_t *left, const uint8_t *right, int w, int h, const TrackSettings &set,
                                const std::string &path, std::string *err) {
  const trackmodule::Api *m = trackmodule::api(err);
  return m && m->saveAnnotated(left, right, w, h, set, path, err);
}

namespace facewatch {

bool due(double now, bool viewerWantsFaces, bool game, const std::string &app) {
  /* said only when faces are wanted: the viewer asks on every frame, and most sessions never want them */
  const trackmodule::Api *m = trackmodule::api(nullptr, viewerWantsFaces);
  return m && m->watchDue(now, viewerWantsFaces, game, app);
}

void offer(const uint8_t *rgba, int w, int h, double aspect, int content, const std::string &app, double now) {
  if (const trackmodule::Api *m = trackmodule::api(nullptr)) m->watchOffer(rgba, w, h, aspect, content, app, now);
}

void setModel(const std::string &path) {
  if (const trackmodule::Api *m = trackmodule::api(nullptr)) m->watchSetModel(path);
}

}  // namespace facewatch
