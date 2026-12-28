/* track_module.cpp — the module's side of track_module.h: the table the program calls the tracker and the face watcher
   through. It is the only symbol the module shows; everything else in it (track.cpp, face_watch.cpp) is built hidden. */
#include "track_module.h"

#include <opencv2/core/version.hpp>

namespace {

bool init(HeadTracker *tracker, const CameraCalibration &calib, const TrackerTransform &xform, const TrackSettings &set,
          std::string *err) {
  return tracker->init(calib, xform, set, err);
}
bool process(HeadTracker *tracker, const uint8_t *left, const uint8_t *right, int w, int h, TrackSample &out, std::string *err) {
  return tracker->process(left, right, w, h, out, err);
}
bool processMono(HeadTracker *tracker, const uint8_t *gray, int w, int h, TrackSample &out, std::string *err) {
  return tracker->processMono(gray, w, h, out, err);
}
bool submitEyes(HeadTracker *tracker, const double *pixels, TrackSample &out, std::string *err) {
  return tracker->submitEyes(pixels, out, err);
}
bool projectPoint(HeadTracker *tracker, const double *point, double *pixels, std::string *err) {
  return tracker->projectPoint(point, pixels, err);
}

const trackmodule::Api kApi = {
    trackmodule::kBuild,
    sizeof(HeadTracker),
    sizeof(TrackSample),
    sizeof(TrackSettings),
    CV_VERSION,
    init,
    process,
    processMono,
    submitEyes,
    projectPoint,
    &HeadTracker::decodeFrame,
    &HeadTracker::decodeMono,
    &HeadTracker::monoSimular,
    &HeadTracker::describeStill,
    &HeadTracker::brilloDeVista,
    &HeadTracker::saveAnnotated,
    &facewatch::due,
    &facewatch::offer,
    &facewatch::setModel,
};

}  // namespace

extern "C" __attribute__((visibility("default"))) const trackmodule::Api *spatialhub_track_module() { return &kApi; }
