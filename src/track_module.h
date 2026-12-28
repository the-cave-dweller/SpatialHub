/* track_module.h — (3.6.28) the head tracker (track.cpp) and the face watcher (face_watch.cpp) are the only code that calls
   OpenCV. They are built into a module of their own, lib/odysseyvk/spatialhub-track.so, which the program opens the first time
   it needs one of them, instead of the program being linked with OpenCV.

   Why: OpenCV's libraries change their file name with every minor release (libopencv_core.so.501 is 5.1) and their C++ symbols
   carry a dated namespace, so a program linked with them does not start at all once the distribution brings the next OpenCV:
   the loader refuses it before main(), as it did with ONNX Runtime on 21 Dec 2026 (ort_runtime.h). With the module the program
   starts, everything that does not follow the head works, and the tracker says what is missing until the module is rebuilt for
   the new OpenCV.

   The two sides are always built together from the same sources, so what crosses is the program's own types, by pointer and
   by reference. `Api` is a table of plain functions, one per out-of-line member of HeadTracker and per function of facewatch:
   the module fills it (track_module.cpp) and the program's HeadTracker and facewatch are forwarders that call through it
   (track_facade.cpp). `build` and the sizes are compared before the first call, so a module left behind by another version is
   refused instead of trusted. */
#pragma once

#include "face_watch.h"
#include "track.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace trackmodule {

inline constexpr char kEntry[] = "spatialhub_track_module";
inline constexpr char kFile[] = "spatialhub-track.so";
/* the folder of the installation the module lives in, from the folder of the program (PREFIX/bin) */
inline constexpr char kInstalled[] = "../lib/odysseyvk";

/* raised when the table changes shape without the program's version changing */
#define SPATIALHUB_TRACK_TABLE "1"
#ifdef ODYSSEYVK_VERSION
inline constexpr char kBuild[] = ODYSSEYVK_VERSION "/" SPATIALHUB_TRACK_TABLE;
#else
inline constexpr char kBuild[] = "unversioned/" SPATIALHUB_TRACK_TABLE;
#endif

struct Api {
  const char *build;                              /* kBuild of the module's side */
  size_t trackerSize, sampleSize, settingsSize;   /* sizeof of what crosses, as the module sees it */
  const char *opencv;                             /* the OpenCV it was built with, for the log */

  bool (*init)(HeadTracker *, const CameraCalibration &, const TrackerTransform &, const TrackSettings &, std::string *);
  bool (*process)(HeadTracker *, const uint8_t *, const uint8_t *, int, int, TrackSample &, std::string *);
  bool (*processMono)(HeadTracker *, const uint8_t *, int, int, TrackSample &, std::string *);
  bool (*submitEyes)(HeadTracker *, const double *, TrackSample &, std::string *);
  bool (*projectPoint)(HeadTracker *, const double *, double *, std::string *);

  bool (*decodeFrame)(const uint8_t *, size_t, int, int, bool, std::vector<uint8_t> &, std::vector<uint8_t> &, int &, int &,
                      std::string *);
  bool (*decodeMono)(const uint8_t *, size_t, int, int, bool, std::vector<uint8_t> &, std::string *);
  void (*monoSimular)(double, int, double, double, double *, double *);
  bool (*describeStill)(const std::string &, const TrackSettings &, const std::string &, HeadTracker &, TrackSample *,
                        std::string *, std::string *);
  void (*brilloDeVista)(const uint8_t *, int, int, double *, double *);
  bool (*saveAnnotated)(const uint8_t *, const uint8_t *, int, int, const TrackSettings &, const std::string &, std::string *);

  bool (*watchDue)(double, bool, bool, const std::string &);
  void (*watchOffer)(const uint8_t *, int, int, double, int, const std::string &, double);
  void (*watchSetModel)(const std::string &);
};

/* Ready: opened and of this build. NotBuilt: the program was built without OpenCV. Missing: there is no module file.
   Unloadable: the file is there and the loader refused it (the OpenCV it was built with is gone). Foreign: it opened and it
   belongs to another build of the program */
enum class State { Ready, NotBuilt, Missing, Unloadable, Foreign };

/* Where the module is looked for, in order: `forced` (SPATIALHUB_TRACK_MODULE) and nothing else when it is given; otherwise
   beside the program (a build tree) and in the installation's lib/odysseyvk. */
inline std::vector<std::string> candidates(const std::string &forced, const std::string &programFolder) {
  std::vector<std::string> files;
  if (!forced.empty()) {
    files.push_back(forced);
    return files;
  }
  if (programFolder.empty()) return files;
  files.push_back(programFolder + "/" + kFile);
  files.push_back(programFolder + "/" + kInstalled + "/" + kFile);
  return files;
}

/* Whether a table that opened may be called: same build, same sizes. `why` gets what differs. */
inline bool sameBuild(const Api &api, std::string *why) {
  const std::string theirs = api.build ? api.build : "";
  if (theirs != kBuild) {
    if (why) *why = "it is of build " + (theirs.empty() ? std::string("unknown") : theirs) + " and this program is " + kBuild;
    return false;
  }
  if (api.trackerSize != sizeof(HeadTracker) || api.sampleSize != sizeof(TrackSample) || api.settingsSize != sizeof(TrackSettings)) {
    if (why) *why = "its tracker types have another size than this program's";
    return false;
  }
  return true;
}

/* What the log, `spatialhub doctor` and the tracker's own error say for each state. `detail`: the file that was opened and its
   OpenCV when Ready, the loader's words when Unloadable, what differs when Foreign, where it was looked for when Missing. */
inline std::string describe(State state, const std::string &detail) {
  const std::string rest = ": the picture does not follow the head and everything else works; ";
  switch (state) {
    case State::Ready: return "the tracking module is open (" + detail + ")";
    case State::NotBuilt: return "this program was built without OpenCV: there is no head tracking";
    case State::Missing:
      return "head tracking is off, its module " + std::string(kFile) + " is not installed (" + detail + ")" + rest +
             "install SpatialHub again";
    case State::Unloadable:
      return "head tracking is off, its module could not be loaded (" + detail + ")" + rest +
             "it was built for another OpenCV: update SpatialHub (`spatialhub update`) or install it again, which builds it for "
             "the OpenCV of this system";
    case State::Foreign:
      return "head tracking is off, its module belongs to another version (" + detail + ")" + rest + "install SpatialHub again";
  }
  return {};
}

/* The module as this process has it: opened at the first call and kept for the life of the process (never closed: its threads
   and OpenCV's own stay). `why`: describe() of the state. Defined in track_facade.cpp; without OpenCV it is NotBuilt. */
#ifdef HAVE_OPENCV
State state(std::string *why = nullptr);
#else
inline State state(std::string *why = nullptr) {
  if (why) *why = describe(State::NotBuilt, {});
  return State::NotBuilt;
}
#endif

}  // namespace trackmodule
