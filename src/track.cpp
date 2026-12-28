#include "track.h"
#include "gaze.h"
#include "head_pose.h"
#include "face_mesh.h"   /* (3.1.2) */
#include "face_choice.h"   /* (4.0) */

#include <opencv2/calib3d.hpp>
#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/objdetect/face.hpp>
#include <opencv2/photo.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

/* --------------------------------------------------------------------------
   Camera -> panel transform (SR+CALET), copied from the original project's
   DisplayTransform.swift. Returns centimetres in the panel's space: x to the
   right, y upwards, z towards the viewer.
   -------------------------------------------------------------------------- */
static bool panelTransform(const TrackerTransform &tr, const double point[3], double out[3]) {
  const double radians = 0.017453292519943295;
  const double yAngle = tr.rotationDegrees[1] * radians;
  const double xAngle = tr.rotationDegrees[0] * radians;
  const double zAngle = M_PI + tr.rotationDegrees[2] * radians;
  const double sy = std::sin(yAngle), cy = std::cos(yAngle);
  const double sx = std::sin(xAngle), cx = std::cos(xAngle);
  const double sz = std::sin(zAngle), cz = std::cos(zAngle);
  if (std::fabs(cy) <= 1e-12 || std::fabs(cx) <= 1e-12) return false;
  const double y = tr.translationCentimetres[1] / cy + point[1];
  const double z = point[2];
  const double z1 = z * cy + sy * y;
  const double inverseX = 1.0 / cx;
  const double tilt = std::atan(sx * inverseX * cy);
  const double st = std::sin(tilt), ct = std::cos(tilt);
  const double x1 = point[0] + inverseX * tr.translationCentimetres[0];
  const double x2 = -st * z1 + ct * x1;
  const double y1 = -z * sy + cy * y;
  out[0] = x2 * cz + sz * y1;
  out[1] = cz * y1 - x2 * sz;
  out[2] = ct * z1 + tr.translationCentimetres[2] + st * x1;
  for (int i = 0; i < 3; i++)
    if (!std::isfinite(out[i])) return false;
  return true;
}

/* (3.1.2) a rotation of the face in the left camera's frame (head_pose.h's model frame) as yaw, pitch and roll on the panel */
static bool panelAngles(const TrackerTransform &xform, const cv::Matx33d &rotation, TrackSample &out) {
  const double forward[3] = {-rotation(0, 2), -rotation(1, 2), -rotation(2, 2)};
  const double up[3] = {-rotation(0, 1), -rotation(1, 1), -rotation(2, 1)};
  const double zero[3]{};
  double origin[3], normal[3], top[3];
  if (!panelTransform(xform, zero, origin) || !panelTransform(xform, forward, normal) ||
      !panelTransform(xform, up, top)) return false;
  // Subtract the camera origin so translations and mounting offset do not become angles.
  const double forwardX = normal[0] - origin[0], forwardY = origin[1] - normal[1];
  const double forwardZ = origin[2] - normal[2], upY = top[1] - origin[1];
  if (!(forwardZ > 0.34 && upY > 0.48)) {
    out.headAngleWhy = "facing away from the panel";
    return false;
  }
  constexpr double degrees = 57.29577951308232;
  out.yawDegrees = std::atan2(forwardX, forwardZ) * degrees;
  out.pitchDegrees = std::atan2(forwardY, std::hypot(forwardX, forwardZ)) * degrees;
  out.rollDegrees = std::atan2(top[0] - origin[0], upY) * degrees;
  return true;
}

static bool headAngles(const CameraCalibration &calib, const TrackerTransform &xform,
                       const headpose::Landmarks &points, double height, TrackSample &out) {
  cv::Matx33d rotation;
  if (!headpose::orientation(points, calib, rotation, height, &out.headAngleRms)) {
    out.headAngleWhy = headpose::refusal();
    return false;
  }
  return panelAngles(xform, rotation, out);
}

/* Triangulation identical to the original project's odyssey_stereo_triangulate(): P0 = [I|0], P1 = [R|t], undistorted
   points, and then the real reprojection error is measured against both cameras. */
/* matrices of the two views from the factory calibration */
static void stereoMatrices(const CameraCalibration &calib, cv::Mat &K0, cv::Mat &D0, cv::Mat &K1,
                           cv::Mat &D1, cv::Mat &R, cv::Mat &t) {
  double k0[9] = {calib.leftIntrinsics[0], 0, calib.leftIntrinsics[2], 0,
                  calib.leftIntrinsics[1], calib.leftIntrinsics[3], 0, 0, 1};
  double k1[9] = {calib.rightIntrinsics[0], 0, calib.rightIntrinsics[2], 0,
                  calib.rightIntrinsics[1], calib.rightIntrinsics[3], 0, 0, 1};
  double d0[8], d1[8], rv[3], tt[3];
  for (int i = 0; i < 8; i++) {
    d0[i] = calib.leftDistortion[i];
    d1[i] = calib.rightDistortion[i];
  }
  for (int i = 0; i < 3; i++) {
    rv[i] = calib.rotationVector[i];
    tt[i] = calib.translation[i];
  }
  K0 = cv::Mat(3, 3, CV_64F, k0).clone();
  K1 = cv::Mat(3, 3, CV_64F, k1).clone();
  D0 = cv::Mat(1, 8, CV_64F, d0).clone();
  D1 = cv::Mat(1, 8, CV_64F, d1).clone();
  t = cv::Mat(3, 1, CV_64F, tt).clone();
  cv::Mat rvec(3, 1, CV_64F, rv);
  cv::Rodrigues(rvec, R);
}

static bool triangulate(const CameraCalibration &calib, const double pixels[4], double minDepth,
                        double maxError, double point[3], double *error, std::string *err) {
  try {
    cv::Mat K0, D0, K1, D1, R, t;
    stereoMatrices(calib, K0, D0, K1, D1, R, t);
    cv::Mat identity = cv::Mat::eye(3, 3, CV_64F), zero = cv::Mat::zeros(3, 1, CV_64F);
    cv::Mat P0, P1;
    cv::hconcat(identity, zero, P0);
    cv::hconcat(R, t, P1);
    std::vector<cv::Point2d> left{{pixels[0], pixels[1]}}, right{{pixels[2], pixels[3]}};
    cv::undistortPoints(left, left, K0, D0);
    cv::undistortPoints(right, right, K1, D1);
    cv::Mat hom;
    cv::triangulatePoints(P0, P1, left, right, hom);
    const double inverse = 1.0 / hom.at<double>(3, 0);
    for (int axis = 0; axis < 3; axis++) point[axis] = inverse * hom.at<double>(axis, 0);
    for (int axis = 0; axis < 3; axis++)
      if (!std::isfinite(point[axis])) return false;

    std::vector<cv::Point3d> object{{point[0], point[1], point[2]}};
    std::vector<cv::Point2d> back0, back1;
    cv::Mat rv0, rv1;
    cv::Rodrigues(identity, rv0);
    cv::Rodrigues(R, rv1);
    cv::projectPoints(object, rv0, zero, K0, D0, back0);
    cv::projectPoints(object, rv1, t, K1, D1, back1);
    const double e0 = std::hypot(pixels[0] - back0[0].x, pixels[1] - back0[0].y);
    const double e1 = std::hypot(pixels[2] - back1[0].x, pixels[3] - back1[0].y);
    *error = std::max(e0, e1);
    if (*error > maxError || point[2] < minDepth) {
      char buf[160];
      std::snprintf(buf, sizeof buf, "triangulacion descartada (error %.2f px, z %.1f mm)", *error,
                    point[2]);
      if (err) *err = buf;
      return false;
    }
    return true;
  } catch (const cv::Exception &e) {
    if (err) *err = std::string("OpenCV: ") + e.what();
    return false;
  }
}

static double measureFaceHeight(const CameraCalibration &calib, const headpose::Landmarks &left,
                                const headpose::Landmarks &right, double eyeDepth) {
  constexpr int indices[]{0, 1, 3, 4};
  std::array<cv::Vec3d, 4> face;
  for (size_t i = 0; i < face.size(); ++i) {
    const auto &a = left[indices[i]], &b = right[indices[i]];
    const double pixels[]{a.x, a.y, b.x, b.y};
    double error;
    if (!triangulate(calib, pixels, 180.0, 3.0, face[i].val, &error, nullptr) ||
        std::abs(face[i][2] - eyeDepth) > 110.0)
      return 0.0;
  }
  return headpose::stereoHeight(face);
}

/* (3.1.2) how long the tracker waits for the face mesh's answer once its own work on the frame is done: the mesh started with
   the frame and takes some 3.5 ms, YuNet and the match some 5 */
constexpr double kMeshWaitMs = 3.0;

static double nowSeconds() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double HeadTracker::ahora() const { return reloj_ >= 0.0 ? reloj_ : nowSeconds(); }

bool HeadTracker::init(const CameraCalibration &calib, const TrackerTransform &xform,
                       const TrackSettings &set, std::string *err) {
  if (!set.mono && !calib.valid) {
    if (err) *err = "hace falta la calibracion de fabrica (ctl calib)";
    return false;
  }
  if (set.mono && (set.hFovDegrees < 20.0 || set.hFovDegrees > 170.0)) {
    if (err) *err = "el campo horizontal de la webcam ha de estar entre 20 y 170 grados";
    return false;
  }
  if (set.mono && set.faceWidthMillimetres < 80.0) {
    if (err) *err = "el ancho de cara ha de ser de al menos 80 mm";
    return false;
  }
  set_ = set;
  calib_ = calib;
  xform_ = xform;
  modelHeightCount_ = 0;
  modelHeightAttempts_ = 0;
  modelHeight_ = headpose::kDefaultHeight;
  monoHeights_.clear();
  monoHeightFitted_ = false;
  if (set_.model.empty()) {
    if (err) *err = "falta el modelo de cara (--track-model)";
    return false;
  }
  if (set_.detectWidth % 32 || set_.detectHeight % 32) {
    if (err) *err = "el tamano de deteccion ha de ser multiplo de 32";
    return false;
  }
  /* (2.0) OpenCV's pool (TBB on Arch) in two threads. With its default, one per logical CPU, the 31 helpers stayed
     spinning between camera frames. MEASURED on 2 Dec in the installed Full 3D (9950X3D, 32 threads): 974 % CPU in the
     process, 31 threads at ~30 % each, a third of it in the kernel and ~25,000 involuntary switches per second each, for
     two YuNet passes per frame at 60 fps; next to it the hub's covers had 81 late frames in 17 s. The same work apart
     (a saved camera frame, 448x320, 60 fps), CPU and median per frame: 32 threads 975 % and 6.9 ms; 6 threads 181 % and
     5.6 ms; 4 threads 119 % and 5.2 ms; 2 threads 80 % and 6.7 ms; 1 thread 70 % and 11.8 ms. In one thread a frame is
     ~10.3 ms of work (decoding 1.3, each view's YuNet 4.3): every helper beyond the second adds more waiting than it saves
     (a later round: 4 threads 95 % and 4.1 ms, 2 threads 66 % and 5.6 ms; the two views at once, one thread each, 62 % and
     6.2 ms). Two keep the frame as quick as it was with 32. OPENCV_FOR_THREADS_NUM sets another number without
     rebuilding (1 = no helpers); it is read here because OpenCV with TBB does not read it at start (MEASURED: with =4 it
     stayed at 32). */
  static const bool openCvThreads = [] {
    const char *e = std::getenv("OPENCV_FOR_THREADS_NUM");
    cv::setNumThreads(e && *e ? std::max(1, std::atoi(e)) : std::min(2, std::max(1, cv::getNumberOfCPUs())));
    /* to stderr: headstream's stdout is the panel's pipe of poses */
    std::fprintf(stderr, "[rastreo] OpenCV in %d threads\n", cv::getNumThreads());
    return true;
  }();
  (void)openCvThreads;
  /* (3.1.2) the face mesh for the head's angles (face_mesh.h): the stereo camera's path, beside YuNet's model */
  mesh_.reset();
  haveSeed_ = false;
  const char *meshEnv = std::getenv("SPATIALHUB_FACE_MESH");
  if (!set_.mono && set_.faceMesh && !(meshEnv && std::strcmp(meshEnv, "0") == 0)) {
    std::string path = set_.faceMeshModel;
    if (path.empty()) {
      const size_t slash = set_.model.find_last_of('/');
      path = (slash == std::string::npos ? std::string(".") : set_.model.substr(0, slash)) + "/face_landmarks_detector.tflite";
    }
    std::string why;
    auto worker = std::make_shared<facemesh::Worker>();
    if (::access(path.c_str(), R_OK) != 0) {
      std::fprintf(stderr, "[head angle] no face mesh at %s: the angles come from YuNet's five points\n", path.c_str());
    } else if (!worker->start(path, calib_, &why)) {
      std::fprintf(stderr, "[head angle] the face mesh could not load (%s): the angles come from YuNet's five points\n", why.c_str());
    } else {
      mesh_ = worker;
      std::fprintf(stderr, "[head angle] face mesh (MediaPipe, 478 points) in a thread of its own at nice 19, one core at most %.0f %%: %s\n",
                   facemesh::kMostCoreShare * 100.0, path.c_str());
    }
  }
  ready_ = true;
  haveLast_ = false;
  misses_ = 0;
  saltos_ = 0;
  err_.clear();
  return true;
}

/* looks for the largest face and takes both eyes out (YuNet: 4-5 right eye, 6-7 left eye, in coordinates of the input
   image). */
static bool detectEyes(const uint8_t *gray, int w, int h, const TrackSettings &set,
                       std::vector<cv::Point2f> &eyes, float &score, int &faces, std::string &why,
                       cv::Rect *caja = nullptr, bool *realce = nullptr, headpose::Landmarks *landmarks = nullptr,
                       const facechoice::Lock *lock = nullptr) {
  /* the network is loaded only once: creating it per frame would cost tens of ms */
  static cv::Ptr<cv::FaceDetectorYN> detector;
  static std::string usedModel;
  static int usedW = 0, usedH = 0;
  static float usedScore = -1;
  if (!detector || usedModel != set.model || usedW != set.detectWidth || usedH != set.detectHeight ||
      usedScore != set.score) {
    detector = cv::FaceDetectorYN::create(set.model, "", cv::Size(set.detectWidth, set.detectHeight),
                                          set.score, 0.3f, 5000);
    if (!detector) {
      why = "no se pudo cargar el modelo YuNet";
      return false;
    }
    usedModel = set.model;
    usedW = set.detectWidth;
    usedH = set.detectHeight;
    usedScore = set.score;
  }
  cv::Mat image(h, w, CV_8UC1, (void *)gray);

  /* letterbox: the view shrinks keeping its proportion and is padded with 114 up to the fixed size the network wants, as
     the Mac client does (FaceProcessing.cpp). Before, it was squashed with a plain resize: the face came out deformed and
     when it was next to an edge YuNet simply did not see it. */
  const double escala = std::min((double)set.detectWidth / (double)w,
                                 (double)set.detectHeight / (double)h);
  const int rw = (int)std::lround((double)w * escala), rh = (int)std::lround((double)h * escala);
  const double factor = 1.0 / escala;

  /* (2.0) shrunk while still grey and then made BGR in its place: the same bytes as converting first (checked, 300 frames)
     with a third of the pixels to resize and half the ones to convert (0.20 -> 0.09 ms per view) */
  auto lienzoDe = [&](const cv::Mat &gris) {
    cv::Mat small, lienzo(set.detectHeight, set.detectWidth, CV_8UC3, cv::Scalar(114, 114, 114));
    cv::resize(gris, small, cv::Size(rw, rh));
    cv::Mat inside = lienzo(cv::Rect(0, 0, rw, rh));
    cv::cvtColor(small, inside, cv::COLOR_GRAY2BGR);
    return lienzo;
  };
  auto correr = [&](const cv::Mat &lienzo, cv::Mat &salida) {
    try {
      detector->detect(lienzo, salida);
      return true;
    } catch (const cv::Exception &e) {
      why = std::string("deteccion: ") + e.what();
      return false;
    }
  };

  cv::Mat out;
  if (!correr(lienzoDe(image), out))
    return false;
  if (out.rows == 0 && set.realce) {
    /* the views come from the monitor's infrared sensor with a very flat contrast: the Mac client looks for the face again
      with the contrast stretched when the first pass found nothing (FaceProcessing.cpp: clipLimit 40, tile 8x8). The retry
      only costs in the frames where there was no face. */
    static cv::Ptr<cv::CLAHE> realce_ = cv::createCLAHE(40.0, cv::Size(8, 8));
    cv::Mat igualado;
    realce_->apply(image, igualado);
    if (!correr(lienzoDe(igualado), out))
      return false;
    if (out.rows > 0 && realce)
      *realce = true;
  }
  if (!out.empty()) {
    for (int row = 0; row < out.rows; row++) {
      float *v = out.ptr<float>(row);
      // The box and all five landmarks share the detector's image scale.
      for (int col = 0; col < 14; ++col)
        v[col] = (float)(v[col] * factor);
    }
  }
  faces = out.rows;
  if (out.rows == 0) {
    why = "sin cara";
    return false;
  }
  /* both eyes must fall inside the box and as far apart as they should: it discards false detections with crazy landmarks.
     (4.0) Among the faces left, the one being followed, or on a new search the nearest and most centred (face_choice.h);
     before, the one with the highest score */
  std::vector<facechoice::Face> valid;
  std::vector<int> validRow;
  for (int row = 0; row < out.rows; row++) {
    const float *v = out.ptr<float>(row);
    const double area = (double)v[2] * (double)v[3];
    const double dx = std::fabs((double)v[4] - (double)v[6]), dy = std::fabs((double)v[5] - (double)v[7]);
    const double separacion = std::hypot(dx, dy);
    if (separacion < 0.08 * area / (v[3] > 0 ? v[3] : 1) || separacion > 0.75 * (double)v[2]) continue;
    const bool dentro = v[4] >= v[0] && v[4] <= v[0] + v[2] && v[5] >= v[1] && v[5] <= v[1] + v[3] &&
                        v[6] >= v[0] && v[6] <= v[0] + v[2] && v[7] >= v[1] && v[7] <= v[1] + v[3];
    if (!dentro) continue;
    valid.push_back({0.5 * ((double)v[4] + (double)v[6]), 0.5 * ((double)v[5] + (double)v[7]), separacion, (double)v[14]});
    validRow.push_back(row);
  }
  const int chosen = facechoice::choose(valid.data(), (int)valid.size(), lock ? *lock : facechoice::Lock(), (double)w, (double)h);
  const int best = chosen < 0 ? -1 : validRow[(size_t)chosen];
  if (best < 0) {
    why = "cara descartada por los ojos";
    return false;
  }
  const float *v = out.ptr<float>(best);
  score = v[14];
  eyes = {cv::Point2f(v[4], v[5]), cv::Point2f(v[6], v[7])};
  if (landmarks) {
    for (size_t i = 0; i < landmarks->size(); ++i)
      (*landmarks)[i] = {v[4 + i * 2], v[5 + i * 2]};
  }
  if (caja) *caja = cv::Rect((int)v[0], (int)v[1], (int)v[2], (int)v[3]);
  return true;
}

/* --------------------------------------------------------------------------
   Fine tracking (v0.74): image correlation instead of subtracting YuNet points.
   -------------------------------------------------------------------------- */
/* Two patches, in eye separations. The template followed from frame to frame is wide (from temple to temple): the more
   texture, the firmer. The one compared between the two views is only what lies BETWEEN the eyes: with the head turned, on
   the temple's side the background slips in, which is at another distance, and the match jumped between two places
   (measured: 53.1 -> 48.8 -> 53.1 px during 19 frames with the wide patch; 54.2 / 53.9 / 53.2 with the narrow one). */
static const double kFranjaAncho = 1.6, kFranjaAlto = 0.7;
static const double kParejaAncho = 1.0, kParejaAlto = 0.7;
static const double kSepMin = 16.0, kSepMax = 160.0;         /* believable eye separations (px) */
static const int kFranjaRadio = 12;                          /* search from one frame to the next (px) */
static const double kPuntajePerdido = 0.5;      /* below it, the template is not in the frame */
/* below it for a while, the face changed pose: new template. With 0.7 the template went stale and the maximum jumped 3 px in
   isolated frames (8 jumps in 20 s; with 0.8, one). */
static const double kPuntajeRefresco = 0.8;
static const double kPuntajeDisparidad = 0.6;   /* minimum to trust the match between views */
static const double kTauAncla = 10.0;           /* seconds the anchor takes to follow YuNet */
static const double kDispCaduca = 0.25;         /* seconds the previous disparity holds */
/* Limit of the fine match's reprojection error. A good match has it nailed (measured: 0.82 px as a median and 0.97 at most
   in 1178 frontal frames; 1.01 and 1.16 of p90 with the face sideways at the frame's edge: it is the factory calibration's
   fixed mismatch); a false match goes from 2.5 px up, because it matches the strip with another height. */
static const double kErrorFino = 2.0;
/* (2.0) with the fine tracking hooked, the right view's YuNet runs one frame in this many (10 times a second at 60) */
static const int kDerechaCada = 6;
/* (2.0) seconds without a face after which only one frame in three is looked at */
static const double kSinCaraLento = 1.0;

/* Looks for `plantilla` in `imagen` around the integer corner (x0, y0), up to +-rx and +-ry pixels (fewer if the image ends
   before). Returns the corner found with decimals (parabola through the maximum and its neighbours) and the likeness
   (zero-mean normalised correlation, 1 = identical). False if it does not fit or if the maximum falls on the search's edge:
   there it can be neither refined nor trusted. */
static bool buscarPlantilla(const cv::Mat &imagen, const cv::Mat &plantilla, int x0, int y0, int rx, int ry,
                            double *hx, double *hy, double *parecido) {
  const int w = plantilla.cols, h = plantilla.rows;
  rx = std::min({rx, x0, imagen.cols - (x0 + w)});
  ry = std::min({ry, y0, imagen.rows - (y0 + h)});
  if (rx < 2 || ry < 2) return false;
  cv::Mat res;
  try {
    cv::matchTemplate(imagen(cv::Rect(x0 - rx, y0 - ry, w + 2 * rx, h + 2 * ry)), plantilla, res,
                      cv::TM_CCOEFF_NORMED);
  } catch (const cv::Exception &) {
    return false;
  }
  double maximo = 0;
  cv::Point donde;
  cv::minMaxLoc(res, nullptr, &maximo, nullptr, &donde);
  if (!std::isfinite(maximo) || donde.x == 0 || donde.y == 0 || donde.x == res.cols - 1 ||
      donde.y == res.rows - 1)
    return false;
  auto decimal = [](double a, double b, double c) {
    const double den = a - 2.0 * b + c;
    return std::fabs(den) < 1e-12 ? 0.0 : std::clamp(0.5 * (a - c) / den, -0.5, 0.5);
  };
  const double fx = decimal(res.at<float>(donde.y, donde.x - 1), maximo, res.at<float>(donde.y, donde.x + 1));
  const double fy = decimal(res.at<float>(donde.y - 1, donde.x), maximo, res.at<float>(donde.y + 1, donde.x));
  *hx = (double)(x0 - rx + donde.x) + fx;
  *hy = (double)(y0 - ry + donde.y) + fy;
  *parecido = maximo;
  return true;
}

/* Cuts the template of the eyes' strip centred at (cx, cy). The eyes' midpoint does not change: what is left over when
   rounding the corner is kept by the offset. */
bool HeadTracker::cortarFranja(const uint8_t *left, int w, int h, double cx, double cy, double sep) {
  const int fw = std::max(21, (int)std::lround(kFranjaAncho * sep) | 1);
  const int fh = std::max(11, (int)std::lround(kFranjaAlto * sep) | 1);
  const int x0 = (int)std::lround(cx - 0.5 * fw), y0 = (int)std::lround(cy - 0.5 * fh);
  if (x0 < 0 || y0 < 0 || x0 + fw > w || y0 + fh > h) return false;
  franja_.resize((size_t)fw * (size_t)fh);
  for (int y = 0; y < fh; y++)
    std::memcpy(&franja_[(size_t)y * (size_t)fw], left + (size_t)(y0 + y) * (size_t)w + (size_t)x0, (size_t)fw);
  franjaW_ = fw;
  franjaH_ = fh;
  franjaPos_[0] = x0;
  franjaPos_[1] = y0;
  franjaOff_[0] = cx - ((double)x0 + 0.5 * fw);
  franjaOff_[1] = cy - ((double)y0 + 0.5 * fh);
  franjaSep_ = sep;
  franjaBajos_ = 0;
  return true;
}

bool HeadTracker::afinar(const uint8_t *left, const uint8_t *right, int w, int h, const double ojos[8],
                         double t, double par[4], TrackSample &out) {
  const cv::Mat L(h, w, CV_8UC1, (void *)left), R(h, w, CV_8UC1, (void *)right);
  /* what YuNet says: midpoint and separation in the left view, average disparity of both eyes */
  const double yunX = 0.5 * (ojos[0] + ojos[2]), yunY = 0.5 * (ojos[1] + ojos[3]);
  const double sep = std::hypot(ojos[2] - ojos[0], ojos[3] - ojos[1]);
  const double dYunX = 0.5 * ((ojos[4] - ojos[0]) + (ojos[6] - ojos[2]));
  const double dYunY = 0.5 * ((ojos[5] - ojos[1]) + (ojos[7] - ojos[3]));
  const bool sepVale = sep >= kSepMin && sep <= kSepMax;
  double dt = franjaT_ >= 0.0 ? t - franjaT_ : 1.0 / 60.0;
  dt = std::clamp(dt, 1.0 / 240.0, 0.5);
  franjaT_ = t;

  /* 1. where the eyes' midpoint is in the left view */
  double midX = 0, midY = 0;
  bool hayMedio = false;
  bool cuadra = false;   /* YuNet sees a face of the size of the one we follow */
  if (franjaW_ > 0) {
    const cv::Mat plantilla(franjaH_, franjaW_, CV_8UC1, franja_.data());
    cuadra = sepVale && std::fabs(sep - franjaSep_) < 0.25 * franjaSep_;
    double hx = 0, hy = 0, s = 0;
    if (!buscarPlantilla(L, plantilla, (int)std::lround(franjaPos_[0]), (int)std::lround(franjaPos_[1]),
                         kFranjaRadio, kFranjaRadio, &hx, &hy, &s) ||
        s < kPuntajePerdido) {
      if (++franjaPerdidos_ > 5) franjaW_ = 0;   /* it has gone: start from YuNet */
    } else {
      franjaPerdidos_ = 0;
      franjaPos_[0] = hx;
      franjaPos_[1] = hy;
      const double cx = hx + 0.5 * franjaW_, cy = hy + 0.5 * franjaH_;
      if (cuadra) {
        /* the anchor: at first the average of what was seen (1/n), then a low pass of kTauAncla */
        franjaN_++;
        const double a = std::max(1.0 / (double)franjaN_, dt / kTauAncla);
        double ix = (yunX - cx) - franjaOff_[0], iy = (yunY - cy) - franjaOff_[1];
        if (franjaN_ > 30) {   /* once settled, a crazy YuNet point does not move it more than a normal one */
          const double tope = 0.1 * franjaSep_;
          ix = std::clamp(ix, -tope, tope);
          iy = std::clamp(iy, -tope, tope);
        }
        franjaOff_[0] += a * ix;
        franjaOff_[1] += a * iy;
      }
      midX = cx + franjaOff_[0];
      midY = cy + franjaOff_[1];
      hayMedio = true;
      out.puntajeFranja = s;
      /* the template far from YuNet for a good while = it got stuck to something else: it is remade */
      franjaLejos_ = (cuadra && std::hypot(yunX - midX, yunY - midY) > 0.25 * franjaSep_) ? franjaLejos_ + 1 : 0;
      if (franjaLejos_ > 12) {
        franjaW_ = 0;
        hayMedio = false;
      } else {
        franjaBajos_ = s < kPuntajeRefresco ? franjaBajos_ + 1 : 0;
        const bool otraEscala = cuadra && std::fabs(sep - franjaSep_) > 0.06 * franjaSep_;
        if (franjaBajos_ > 6 || (otraEscala && franjaBajos_ > 0))
          cortarFranja(left, w, h, midX, midY, cuadra ? sep : franjaSep_);
      }
    }
  }
  if (franjaW_ == 0 && sepVale && cortarFranja(left, w, h, yunX, yunY, sep)) {
    franjaN_ = 1;
    franjaPerdidos_ = 0;
    franjaLejos_ = 0;
    midX = yunX;
    midY = yunY;
    hayMedio = true;
    cuadra = true;
    out.puntajeFranja = 1.0;
  }
  if (!hayMedio) return false;

  /* 2. its match in the right view: the CURRENT strip, looked for near the previous disparity and, if it does not appear,
        in a wide window around the one YuNet says */
  const int pw = std::max(21, (int)std::lround(kParejaAncho * franjaSep_) | 1);
  const int ph = std::max(11, (int)std::lround(kParejaAlto * franjaSep_) | 1);
  const int x0 = (int)std::lround(midX - 0.5 * pw), y0 = (int)std::lround(midY - 0.5 * ph);
  const bool previa = t >= dispT_ && t - dispT_ <= kDispCaduca;
  bool medida = false;
  if (x0 >= 0 && y0 >= 0 && x0 + pw <= w && y0 + ph <= h) {
    const cv::Mat parche = L(cv::Rect(x0, y0, pw, ph));
    double rx = 0, ry = 0, s = 0;
    bool ok = previa && buscarPlantilla(R, parche, x0 + (int)std::lround(disp_[0]), y0 + (int)std::lround(disp_[1]),
                                        4, 3, &rx, &ry, &s) && s >= kPuntajeDisparidad;
    if (!ok && cuadra)
      ok = buscarPlantilla(R, parche, x0 + (int)std::lround(dYunX), y0 + (int)std::lround(dYunY), 20, 6, &rx, &ry,
                           &s) && s >= kPuntajeDisparidad;
    /* with a sane YuNet, the match cannot be more than a third of a face away from its own: that way one eye is not matched
       with the other */
    if (ok && cuadra && std::fabs((rx - x0) - dYunX) > std::max(0.35 * franjaSep_, 8.0)) ok = false;
    if (ok) {
      disp_[0] = rx - x0;
      disp_[1] = ry - y0;
      dispT_ = t;
      medida = true;
      out.puntajeDisparidad = s;
    }
  }
  if (!medida && !previa) return false;   /* neither a measurement nor a recent one to hold */
  par[0] = midX;
  par[1] = midY;
  par[2] = midX + disp_[0];
  par[3] = midY + disp_[1];
  return true;
}

bool HeadTracker::process(const uint8_t *left, const uint8_t *right, int w, int h, TrackSample &out,
                          std::string *err) {
  out = TrackSample{};
  if (!ready_) {
    if (err) *err = "el rastreador no esta preparado";
    return false;
  }
  const double t0 = nowSeconds();
  std::vector<cv::Point2f> eyesL, eyesR;
  float scoreL = 0, scoreR = 0;
  std::string whyL, whyR;
  bool realceL = false, realceR = false;
  /* (2.0) YuNet is ~84 % of a frame's work (4.3 ms per view in one thread, of ~10.3), so it is only run where its answer is
     used (Rodolfo: «me importa el rendimiento mayormente»). The pose is the same or steadier; MEASURED on the replays in
     CAMBIOS.md.
     - Nobody in front for a second: one frame in three is looked at, and the others count as frames without a face (the
       pose is held the same time). Without a face every frame cost four passes (each view, and again with CLAHE): 139-157 %
       CPU against 76-86 % with one. Finding the face again takes at most two frames more. */
  const double tNow = ahora();
  if (sinCaraDesde_ >= 0.0 && tNow - sinCaraDesde_ > kSinCaraLento && ++sinCaraSalto_ % 3 != 0) {
    out.reason = "sin cara";
    hold(out);
    out.latencyMs = (nowSeconds() - t0) * 1000.0;
    return true;
  }
  /* (3.1.2) the face mesh measures the left view in its own thread while YuNet looks for the face here; its answer is asked for
     once YuNet and the match between the views are done (anglesFromLeft). YuNet's last points start it when it has no face */
  const uint64_t meshFrame = ++frameNo_;
  const double meshAt = tNow;
  if (mesh_ && set_.sampleHeadAngles) {
    headpose::Landmarks seed;
    for (size_t i = 0; i < seed.size(); ++i) seed[i] = {seed_[i][0], seed_[i][1]};
    mesh_->post(left, w, h, meshFrame, meshAt, haveSeed_ ? &seed : nullptr);
    char line[320];
    if (mesh_->summary(meshAt, line, sizeof line)) std::fprintf(stderr, "%s\n", line);
  }
  const bool fittingFace = set_.sampleHeadAngles && modelHeightAttempts_ < kFaceFitAttempts &&
                           modelHeightCount_ < modelHeightSamples_.size();
  headpose::Landmarks landmarks, rightLandmarks;
  facechoice::Lock followed = followed_;
  followed.on = followedAt_ >= 0.0 && tNow - followedAt_ <= facechoice::kHold;
  const bool okL = detectEyes(left, w, h, set_, eyesL, scoreL, out.facesLeft, whyL, nullptr, &realceL,
                             set_.sampleGaze || set_.sampleHeadAngles ? &landmarks : nullptr, &followed);
  if (out.facesLeft > 0) sinCaraDesde_ = -1.0, sinCaraSalto_ = 0;
  else if (sinCaraDesde_ < 0.0) sinCaraDesde_ = tNow;
  /*   - Without a face in the left view there is no pose: the right one is not looked at.
       - With the fine tracking hooked (last frame's strip matched between the views), the distance comes from that match,
         looked for within +-4 px of the last one: the right view's YuNet would only be its wide search and its check that
         one eye is not matched with the other, which that narrow search cannot do. Its eyes are the left ones moved by the
         last disparity, and it is still run one frame in kDerechaCada (and on the frame after any that did not match). */
  const bool enganchado = finoEnganchado_;
  finoEnganchado_ = false;
  bool okR = false, stereoLandmarks = false;
  if (okL && set_.fino && enganchado && franjaW_ > 0 && derechaSaltada_ + 1 < kDerechaCada) {
    derechaSaltada_++;
    const cv::Point2f d((float)disp_[0], (float)disp_[1]);
    eyesR = {eyesL[0] + d, eyesL[1] + d};
    scoreR = scoreL;
    out.facesRight = out.facesLeft;
    okR = true;
  } else if (okL) {
    derechaSaltada_ = 0;
    /* (4.0) the same face as in the left view: the one nearest to it there */
    const facechoice::Lock sameFace{true, 0.5 * (double)(eyesL[0].x + eyesL[1].x), 0.5 * (double)(eyesL[0].y + eyesL[1].y),
                                    std::hypot((double)(eyesL[0].x - eyesL[1].x), (double)(eyesL[0].y - eyesL[1].y))};
    okR = detectEyes(right, w, h, set_, eyesR, scoreR, out.facesRight, whyR, nullptr, &realceR,
                     fittingFace ? &rightLandmarks : nullptr, &sameFace);
    if (fittingFace) {
      ++modelHeightAttempts_;
      stereoLandmarks = okR;
    }
  }
  /* (3.1.2) the head's direction needs only the left view's five points, fresh in every frame that found the face there. Before,
     it was measured only on the frames whose POSITION was measured too, so a frame whose position was held (the fine match
     between the views did not convince, the right view lost the face) had no angles either. MEASURED in Rodolfo's probe of
     7 Dec (stereo camera, «siguiendo», fino on): with the head held at a side edge or the eyes on the top edge, «valid 0» for
     three seconds in a row while the position kept being tracked. The position's hold is a quarter of a second; the angles
     do not need it */
  auto anglesFromLeft = [&]() {
    if (!okL || !set_.sampleHeadAngles) return;
    for (size_t i = 0; i < landmarks.size(); ++i) seed_[i][0] = landmarks[i].x, seed_[i][1] = landmarks[i].y;
    haveSeed_ = true;
    if (mesh_) {
      /* (3.1.2) the mesh's angles only, never YuNet's in between: they carry another bias (some +18° of yaw), and the neutral
         would jump. Without the mesh's answer (late, or no face) this frame has no angles and the point holds */
      facemesh::Result r;
      const bool have = mesh_->take(meshFrame, meshAt, kMeshWaitMs, r);
      out.meshScore = r.score, out.meshCpuMs = r.frame == meshFrame ? r.cpuMs : 0.0, out.headAngleRms = r.rmsPx;
      out.irisValid = have && r.irisValid, out.irisAcross = r.irisAcross, out.irisAlong = r.irisAlong;
      if (have && r.valid) {
        out.headAnglesValid = panelAngles(xform_, r.rotation, out);
        if (out.headAnglesValid) out.headAngleWhy = nullptr, out.headAngleSource = 2;
      } else {
        out.headAngleWhy = !have ? "the mesh is late" : r.why ? r.why : "mesh refused";
      }
    } else if (modelHeightAttempts_ >= kFaceFitAttempts || modelHeightCount_ == modelHeightSamples_.size()) {
      out.headAnglesValid = headAngles(calib_, xform_, landmarks, modelHeight_, out);
      if (out.headAnglesValid) out.headAngleWhy = nullptr, out.headAngleSource = 1;
    } else {
      out.headAngleWhy = "fitting the face's proportions";
    }
    for (size_t i = 0; i < landmarks.size(); ++i) out.landmarksPx[i][0] = landmarks[i].x, out.landmarksPx[i][1] = landmarks[i].y;
    out.landmarksValid = true;
  };
  out.faces = out.facesLeft + out.facesRight;
  out.enhanced = realceL || realceR;
  out.eyesRejected = whyL == "cara descartada por los ojos" || whyR == "cara descartada por los ojos";
  out.detected = okL && okR;
  if (!out.detected) {
    out.reason = okL ? whyR : whyL;
    hold(out);
    anglesFromLeft();
    out.latencyMs = (nowSeconds() - t0) * 1000.0;
    return true;
  }
  misses_ = 0;

  double mid[3] = {0, 0, 0};
  double worstError = 0;
  double eyePoint[2][3];
  int good = 0;
  /* fine way (v0.74): the midpoint followed with the template and its match by correlation. For the ipd and the diagnosis,
     each eye is its YuNet point in the left view with the common disparity. */
  if (set_.fino) {
    const double ojos[8] = {eyesL[0].x, eyesL[0].y, eyesL[1].x, eyesL[1].y,
                            eyesR[0].x, eyesR[0].y, eyesR[1].x, eyesR[1].y};
    double par[4], punto[3], error = 0;
    std::string why;
    bool finoVale = afinar(left, right, w, h, ojos, ahora(), par, out) &&
                    triangulate(calib_, par, set_.minDepthMillimetres, set_.maxReprojectionPx, punto, &error, &why);
    if (finoVale && error > kErrorFino) {
      finoVale = false;
      dispT_ = -1e9;   /* that disparity is not kept for the next frame */
    }
    if (finoVale) {
      out.fino = true;
      finoEnganchado_ = out.puntajeDisparidad > 0.0;   /* matched in this frame, not the last one held */
      for (int k = 0; k < 4; k++) out.medioPx[k] = par[k];
      for (int e = 0; e < 2; e++) {
        const double pixels[4] = {ojos[2 * e], ojos[2 * e + 1], ojos[2 * e] + (par[2] - par[0]),
                                  ojos[2 * e + 1] + (par[3] - par[1])};
        double p3[3] = {punto[0], punto[1], punto[2]}, e3 = 0;
        triangulate(calib_, pixels, 0.0, 1e9, p3, &e3, nullptr);
        for (int k = 0; k < 4; k++) out.ojoPx[e][k] = pixels[k];
        for (int k = 0; k < 3; k++) out.ojoMm[e][k] = eyePoint[e][k] = p3[k];
      }
      /* the point delivered is the triangulated midpoint, not the average of both eyes */
      for (int k = 0; k < 3; k++) mid[k] = punto[k];
      worstError = error;
      good = 3;
      finoT_ = ahora();
    } else if (ahora() >= finoT_ && ahora() - finoT_ <= kDispCaduca) {
      /* An isolated frame without the fine way (the template did not appear, the match does not convince): the pose is held
         for a quarter of a second before falling to the earlier way, which measures another distance (+-4 cm of bias) and
         caused a jerk. Measured in the second recording, with the face sideways and at the frame's edge: the earlier way
         gave from 66 cm to 114 m. */
      out.reason = "rastreo fino sin medida: se aguanta la pose";
      hold(out);
      anglesFromLeft();
      out.latencyMs = (nowSeconds() - t0) * 1000.0;
      return true;
    }
  }
  /* the usual way: right eye and left eye, each with its YuNet match in the other view */
  for (int e = 0; e < 2 && good < 3; e++) {
    const double pixels[4] = {eyesL[e].x, eyesL[e].y, eyesR[e].x, eyesR[e].y};
    double point[3], error = 0;
    std::string why;
    if (!triangulate(calib_, pixels, set_.minDepthMillimetres, set_.maxReprojectionPx, point, &error,
                     &why)) {
      out.reason = why;
      continue;
    }
    eyePoint[good][0] = point[0];
    eyePoint[good][1] = point[1];
    eyePoint[good][2] = point[2];
    for (int k = 0; k < 4; k++) out.ojoPx[e][k] = pixels[k];
    for (int k = 0; k < 3; k++) out.ojoMm[e][k] = point[k];
    good++;
    worstError = std::max(worstError, error);
  }
  if (good < 2) {
    if (out.reason.empty()) out.reason = "no se pudieron triangular los dos ojos";
    hold(out);
    anglesFromLeft();
    out.latencyMs = (nowSeconds() - t0) * 1000.0;
    return true;
  }
  if (good < 3) {
    for (int i = 0; i < 3; i++) mid[i] = 0.5 * (eyePoint[0][i] + eyePoint[1][i]);
    out.reason.clear();
  }
  out.eyeMillimetres[0] = mid[0];
  out.eyeMillimetres[1] = mid[1];
  out.eyeMillimetres[2] = mid[2];
  out.ipdMillimetres = std::hypot(std::hypot(eyePoint[1][0] - eyePoint[0][0], eyePoint[1][1] - eyePoint[0][1]),
                                  eyePoint[1][2] - eyePoint[0][2]);
  out.reprojectionPx = worstError;

  double raw[3] = {0, 0, 0};
  const double centimetres[3] = {mid[0] * 0.1, mid[1] * 0.1, mid[2] * 0.1};
  if (!panelTransform(xform_, centimetres, raw)) {
    out.reason = "la transformada al panel fallo";
    hold(out);
    anglesFromLeft();
    out.latencyMs = (nowSeconds() - t0) * 1000.0;
    return true;
  }
  publish(raw, out);
  if (out.accepted && !out.predicted) {   /* (4.0) the face being followed, for the next frames' choice (face_choice.h) */
    followed_ = {true, 0.5 * (double)(eyesL[0].x + eyesL[1].x), 0.5 * (double)(eyesL[0].y + eyesL[1].y),
                 std::hypot((double)(eyesL[0].x - eyesL[1].x), (double)(eyesL[0].y - eyesL[1].y))};
    followedAt_ = tNow;
  }
  if (set_.sampleGaze && out.accepted && !out.predicted) {
    gaze::Point measured;
    out.gazeValid = gaze::relativePupils(left, w, h, {eyesL[0].x, eyesL[0].y}, {eyesL[1].x, eyesL[1].y},
                                       {landmarks[2].x, landmarks[2].y}, measured);
    out.gazeX = measured.x;
    out.gazeY = measured.y;
  }
  if (set_.sampleHeadAngles) {
    // Reuse detections from both views during startup, then keep the fit for this session.
    if (stereoLandmarks && out.accepted && !out.predicted) {
      const double height = measureFaceHeight(calib_, landmarks, rightLandmarks, mid[2]);
      if (height > 0.0) {
        modelHeightSamples_[modelHeightCount_++] = height;
        if (modelHeightCount_ == modelHeightSamples_.size()) {
          std::sort(modelHeightSamples_.begin(), modelHeightSamples_.end());
          if (modelHeightSamples_[3] - modelHeightSamples_[1] <= 8.0) {
            modelHeight_ = modelHeightSamples_[2];
            std::printf("[head angle] fitted face proportions from the stereo views\n");
            std::fflush(stdout);
          }
        }
      }
    }
    anglesFromLeft();
  }
  out.latencyMs = (nowSeconds() - t0) * 1000.0;
  return true;
}

void HeadTracker::hold(TrackSample &out) {
  out.misses = ++misses_;
  if (haveLast_ && misses_ <= set_.holdFrames) {
    out.accepted = true;
    out.predicted = true;
    for (int i = 0; i < 3; i++) out.panelCentimetres[i] = last_[i];
  }
}

/* median of three samples (like the hub) + jump guard + exponential filter */
bool HeadTracker::publish(const double raw[3], TrackSample &out) {
  double observation[3];
  for (int i = 0; i < 3; i++) {
    out.rawPanelCentimetres[i] = raw[i];
    history_[i].push_back(raw[i]);
    if (history_[i].size() > 3) history_[i].erase(history_[i].begin());
    std::vector<double> orden = history_[i];
    std::sort(orden.begin(), orden.end());
    observation[i] = orden[orden.size() / 2];
  }
  /* First lock: not with a SINGLE sample, which is when a bad one slips in most easily (at the start, the face comes in
       half). With three the median already works. */
  if (!haveLast_ && history_[0].size() < 3) {
    out.reason = "enganchando: faltan muestras para la mediana";
    hold(out);
    return false;
  }
  const double distancia = std::hypot(std::hypot(observation[0] - last_[0], observation[1] - last_[1]),
                                      observation[2] - last_[2]);
  if (haveLast_ && distancia > set_.maxJumpCentimetres) {
    if (++saltos_ < set_.reengancheCuadros) {
      out.reason = "salto demasiado grande, se descarta el cuadro";
      hold(out);
      return false;
    }
    /* Many jumps in a row: the wrong one was the kept pose, not the new ones. The observation (already a median of three) is
       adopted without a filter, like a first lock. */
    out.reason = "re-enganche: la pose guardada era la que estaba mal";
    haveLast_ = false;
    out.relocked = true;
  }
  saltos_ = 0;
  if (set_.euroMinCorte > 0.0) {
    const double ahora = this->ahora();
    for (int i = 0; i < 3; i++) {
      FiltroEuro &f = euro_[i];
      f.minCorte = out.fino ? set_.euroMinCorteFino : set_.euroMinCorte;
      f.beta = out.fino ? set_.euroBetaFino : set_.euroBeta;
      f.corteDeriv = set_.euroCorteDeriv;
      if (!haveLast_) f.olvidar();   /* first lock or re-lock: no history to drag along */
      last_[i] = f.paso(observation[i], ahora);
    }
  } else {
    const double alpha = set_.smoothing <= 0 ? 1.0 : set_.smoothing;
    for (int i = 0; i < 3; i++)
      last_[i] = haveLast_ ? last_[i] + (observation[i] - last_[i]) * alpha : observation[i];
  }
  haveLast_ = true;
  lastTime_ = this->ahora();
  out.accepted = true;
  out.medianPanelCentimetres[0] = observation[0];
  out.medianPanelCentimetres[1] = observation[1];
  for (int i = 0; i < 3; i++) out.panelCentimetres[i] = last_[i];
  return true;
}

/* ---------- the single-view way: any webcam -------------------------
   The monitor's infrared camera brings two calibrated views and can be
   triangulated. A normal webcam does not: it has a single image and no
   calibration, so the pose comes from the face's box. The focal length is
   deduced from the horizontal field assumed for it (--track-fov); with that,
   a face `caraMm` wide that takes `caraPx` pixels in the image is at
   `f * caraMm / caraPx`. The distance number is coarse (YuNet's box changes
   with beard, glasses or hair) but the face's centre and side are good, and to
   refine the distance there is the pill's slider. */
bool HeadTracker::processMono(const uint8_t *gray, int w, int h, TrackSample &out, std::string *err) {
  out = TrackSample{};
  out.mono = true;
  if (!ready_) {
    if (err) *err = "el rastreador no esta preparado";
    return false;
  }
  const double t0 = nowSeconds();
  std::vector<cv::Point2f> ojos;
  float puntaje = 0.0f;
  int caras = 0;
  std::string porQue;
  cv::Rect caja;
  headpose::Landmarks landmarks{};
  const double tNow = ahora();
  facechoice::Lock followed = followed_;
  followed.on = followedAt_ >= 0.0 && tNow - followedAt_ <= facechoice::kHold;
  if (!detectEyes(gray, w, h, set_, ojos, puntaje, caras, porQue, &caja, nullptr, set_.sampleHeadAngles ? &landmarks : nullptr, &followed)) {
    out.detected = false;
    out.faces = caras;
    out.reason = porQue;
    out.latencyMs = (nowSeconds() - t0) * 1000.0;
    hold(out);
    return true;
  }
  const double fov = set_.hFovDegrees;
  const double focal = (0.5 * (double)w) / std::tan(0.5 * fov * CV_PI / 180.0);
  /* a frontal face measures some 150 mm from ear to ear; the distance comes from there. If the box comes out absurd (stuck
     to the camera or outside the image), it stays within the range the weave can follow. */
  const double caraPx = caja.width > 1 ? (double)caja.width : 1.0;
  double z = focal * set_.faceWidthMillimetres / caraPx;
  if (z < set_.minDepthMillimetres) z = set_.minDepthMillimetres;
  if (z > 3000.0) z = 3000.0;
  const double x = ((double)caja.x + 0.5 * (double)caja.width - 0.5 * (double)w) * z / focal;
  const double y = (0.5 * (double)h - ((double)caja.y + 0.5 * (double)caja.height)) * z / focal;
  out.detected = true;
  out.faces = caras;
  out.faceWidthPx = caraPx;
  out.eyeMillimetres[0] = x;
  out.eyeMillimetres[1] = y;
  out.eyeMillimetres[2] = z;
  out.latencyMs = (nowSeconds() - t0) * 1000.0;
  /* Without calibration the step to the screen is direct: the webcam sits at the monitor's top edge, more or less centred,
     and the panel measures in centimetres. `y` upwards, which is how the viewer expects it. The camera looks at the viewer,
     so the image's right is the viewer's left: `x` turns over, as the stereo path's panelTransform turns it (its 180° about z).
     A webcam's picture is not mirrored (checked on an HP 320 FHD: printed text reads the right way round); this path used
     to keep the image's x, so a head moving right was measured moving left */
  const double cm[3] = {-x * 0.1, y * 0.1, z * 0.1};
  const bool published = publish(cm, out);
  if (published && out.accepted && !out.predicted && ojos.size() >= 2) {   /* (4.0) the face being followed (face_choice.h) */
    followed_ = {true, 0.5 * (double)(ojos[0].x + ojos[1].x), 0.5 * (double)(ojos[0].y + ojos[1].y),
                 std::hypot((double)(ojos[0].x - ojos[1].x), (double)(ojos[0].y - ojos[1].y))};
    followedAt_ = tNow;
  }
  /* (2.7.9) where the head points, for the foveated neural rendering: the same face model as the stereo path, on a pinhole
     camera made of the assumed field, and the camera's frame taken as the panel's the way the position above is: x turned
     over (the image's right is the viewer's left), y up, z the distance. Yaw grows to the viewer's right and pitch downwards,
     as the stereo path's headAngles */
  if (published && set_.sampleHeadAngles && out.accepted && !out.predicted) {
    CameraCalibration pinhole;
    pinhole.leftIntrinsics[0] = pinhole.leftIntrinsics[1] = focal;
    pinhole.leftIntrinsics[2] = 0.5 * (double)w, pinhole.leftIntrinsics[3] = 0.5 * (double)h;
    pinhole.valid = true;
    /* (3.0.56) the face model's height (eyes to mouth) fitted to this face, as the stereo path does from its two views. With
       the default 45 mm, a usual face (55–65 mm) did not fit the model: the reprojection error came out near 6 px, over the
       limit, and some nine poses in ten had no angles (Rodolfo's HP 320: «valid 0» for 20 s in a row); the few that passed
       carried a bias of tens of degrees. Until it is fitted, each frame takes its own best height, so the angles are there
       from the first frame */
    cv::Matx33d rotation;
    bool solved = false;
    if (monoHeightFitted_) {
      solved = headpose::orientation(landmarks, pinhole, rotation, modelHeight_);
    } else {
      const double bestHeight = headpose::bestHeight(landmarks, pinhole, rotation, &solved);
      if (bestHeight > 0.0) monoHeights_.push_back(bestHeight);
      if (monoHeights_.size() >= 15) {
        std::vector<double> h = monoHeights_;
        std::nth_element(h.begin(), h.begin() + (long)h.size() / 2, h.end());
        modelHeight_ = h[h.size() / 2], monoHeightFitted_ = true;
        std::printf("[head angle] fitted the webcam's face height: %.1f mm from eyes to mouth\n", modelHeight_);
        std::fflush(stdout);
      }
    }
    if (solved) {
      const double forwardX = rotation(0, 2), forwardY = -rotation(1, 2), forwardZ = rotation(2, 2);
      if (forwardZ > 0.42) {
        constexpr double degrees = 57.29577951308232;
        out.yawDegrees = std::atan2(forwardX, forwardZ) * degrees;
        out.pitchDegrees = std::atan2(forwardY, std::hypot(forwardX, forwardZ)) * degrees;
        out.rollDegrees = 0.0;
        out.headAnglesValid = true;
      }
    }
  }
  return published;
}

void HeadTracker::monoSimular(double hFovDegrees, int anchoPx, double caraMm, double distanciaMm,
                              double *pixeles, double *profundidadMm) {
  const double focal = (0.5 * (double)anchoPx) / std::tan(0.5 * hFovDegrees * CV_PI / 180.0);
  const double px = focal * caraMm / (distanciaMm > 1.0 ? distanciaMm : 1.0);
  if (pixeles) *pixeles = px;
  if (profundidadMm) *profundidadMm = focal * caraMm / (px > 1.0 ? px : 1.0);
}

bool HeadTracker::submitEyes(const double pixels[4], TrackSample &out, std::string *err) {
  out = TrackSample{};
  if (!ready_) {
    if (err) *err = "el rastreador no esta preparado";
    return false;
  }
  double point[3], error = 0;
  std::string why;
  if (!triangulate(calib_, pixels, set_.minDepthMillimetres, set_.maxReprojectionPx, point, &error,
                   &why)) {
    out.reason = why;
    hold(out);
    return true;
  }
  out.detected = true;
  out.reprojectionPx = error;
  for (int i = 0; i < 3; i++) out.eyeMillimetres[i] = point[i];
  const double centimetres[3] = {point[0] * 0.1, point[1] * 0.1, point[2] * 0.1};
  double raw[3];
  if (!panelTransform(xform_, centimetres, raw)) {
    out.reason = "la transformada al panel fallo";
    hold(out);
    return true;
  }
  publish(raw, out);
  return true;
}

bool HeadTracker::projectPoint(const double point[3], double pixels[4], std::string *err) {
  try {
    cv::Mat K0, D0, K1, D1, R, t;
    stereoMatrices(calib_, K0, D0, K1, D1, R, t);
    cv::Mat identity = cv::Mat::eye(3, 3, CV_64F), zero = cv::Mat::zeros(3, 1, CV_64F);
    cv::Mat rv0, rv1;
    cv::Rodrigues(identity, rv0);
    cv::Rodrigues(R, rv1);
    std::vector<cv::Point3d> obj{{point[0], point[1], point[2]}};
    std::vector<cv::Point2d> a, b;
    cv::projectPoints(obj, rv0, zero, K0, D0, a);
    cv::projectPoints(obj, rv1, t, K1, D1, b);
    pixels[0] = a[0].x;
    pixels[1] = a[0].y;
    pixels[2] = b[0].x;
    pixels[3] = b[0].y;
    return true;
  } catch (const cv::Exception &e) {
    if (err) *err = std::string("OpenCV: ") + e.what();
    return false;
  }
}

bool HeadTracker::describeStill(const std::string &path, const TrackSettings &set,
                                const std::string &dump, HeadTracker &tracker, TrackSample *sample,
                                std::string *info, std::string *err) {
  try {
    cv::Mat image = cv::imread(path, cv::IMREAD_GRAYSCALE);
    if (image.empty()) {
      if (err) *err = "no se pudo leer " + path;
      return false;
    }
    const int half = image.cols / 2;
    cv::Mat left = image(cv::Rect(0, 0, half, image.rows)).clone();
    cv::Mat right = image(cv::Rect(image.cols - half, 0, half, image.rows)).clone();
    for (int view = 0; view < 2; view++) {
      cv::Mat &m = view ? right : left;
      std::vector<cv::Point2f> eyes;
      float score = 0;
      int faces = 0;
      std::string why;
      char texto[420];
      if (!detectEyes(m.data, m.cols, m.rows, set, eyes, score, faces, why)) {
        std::snprintf(texto, sizeof texto, "vista %s: %s", view ? "derecha" : "izquierda", why.c_str());
      } else {
        std::snprintf(texto, sizeof texto,
                      "vista %s: %d cara(s), %d ojos, puntaje %.2f, ojo der (%.1f, %.1f), ojo izq (%.1f, %.1f)",
                      view ? "derecha" : "izquierda", faces, (int)eyes.size(), score, eyes[0].x,
                      eyes[0].y, eyes[1].x, eyes[1].y);
      }
      if (info) {
        if (!info->empty()) *info += "\n";
        *info += texto;
      }
    }
    if (!dump.empty()) {
      std::string d;
      if (!saveAnnotated(left.data, right.data, left.cols, left.rows, set, dump, &d) && err) *err = d;
    }
    if (sample) {
      std::string porque;
      tracker.process(left.data, right.data, left.cols, left.rows, *sample, &porque);
      char texto[240];
      std::snprintf(texto, sizeof texto,
                    "geometria: camara (%.1f, %.1f, %.1f) mm, panel (%.2f, %.2f, %.2f) cm, ipd %.1f mm, error %.2f px, %s%s",
                    sample->eyeMillimetres[0], sample->eyeMillimetres[1], sample->eyeMillimetres[2],
                    sample->panelCentimetres[0], sample->panelCentimetres[1], sample->panelCentimetres[2],
                    sample->ipdMillimetres, sample->reprojectionPx,
                    sample->accepted ? (sample->predicted ? "mantenida" : "valida") : "descartada",
                    (porque.empty() ? sample->reason : porque).c_str());
      if (info) {
        if (!info->empty()) *info += "\n";
        *info += texto;
      }
    }
    return true;
  } catch (const cv::Exception &e) {
    if (err) *err = std::string("OpenCV: ") + e.what();
    return false;
  }
}

bool HeadTracker::decodeFrame(const uint8_t *data, size_t size, int width, int height, bool mjpeg,
                              std::vector<uint8_t> &grayLeft, std::vector<uint8_t> &grayRight,
                              int &viewW, int &viewH, std::string *err) {
  try {
    cv::Mat frame;
    if (mjpeg) {
      frame = cv::imdecode(cv::Mat(1, (int)size, CV_8UC1, (void *)data), cv::IMREAD_GRAYSCALE);
    } else {
      /* packed YUYV 4:2:2, as the device delivers it */
      cv::Mat yuyv(height, width, CV_8UC2, (void *)data);
      cv::cvtColor(yuyv, frame, cv::COLOR_YUV2GRAY_YUYV);
    }
    if (frame.empty() || frame.cols != width || frame.rows != height) {
      if (err)
        *err = "el cuadro decodificado no cuadra (" + std::to_string(frame.cols) + "x" +
               std::to_string(frame.rows) + ")";
      return false;
    }
    const int half = frame.cols / 2;
    /* CAREFUL: the frame's region is NOT contiguous (the frame is twice as wide), so it has to be cloned before copying it
       to flat bytes. Without the clone, rows of the other view were copied and the detector got a mixed frame: it never
       found the face. */
    const cv::Mat left = frame(cv::Rect(0, 0, half, frame.rows)).clone();
    const cv::Mat right = frame(cv::Rect(frame.cols - half, 0, half, frame.rows)).clone();
    grayLeft.assign(left.data, left.data + left.total() * left.elemSize());
    grayRight.assign(right.data, right.data + right.total() * right.elemSize());
    viewW = half;
    viewH = frame.rows;
    return true;
  } catch (const cv::Exception &e) {
    if (err) *err = std::string("OpenCV al decodificar: ") + e.what();
    return false;
  }
}

bool HeadTracker::decodeMono(const uint8_t *data, size_t size, int width, int height, bool mjpeg,
                             std::vector<uint8_t> &gray, std::string *err) {
  try {
    cv::Mat frame;
    if (mjpeg) {
      frame = cv::imdecode(cv::Mat(1, (int)size, CV_8UC1, (void *)data), cv::IMREAD_GRAYSCALE);
    } else {
      cv::Mat yuyv(height, width, CV_8UC2, (void *)data);
      cv::cvtColor(yuyv, frame, cv::COLOR_YUV2GRAY_YUYV);
    }
    if (frame.empty() || frame.cols != width || frame.rows != height) {
      if (err)
        *err = "el cuadro decodificado no cuadra (" + std::to_string(frame.cols) + "x" +
               std::to_string(frame.rows) + ")";
      return false;
    }
    if (frame.type() != CV_8UC1) {
      cv::Mat g;
      cv::cvtColor(frame, g, cv::COLOR_BGR2GRAY);
      frame = g;
    }
    gray.assign(frame.data, frame.data + (size_t)frame.total() * frame.elemSize());
    return true;
  } catch (const cv::Exception &e) {
    if (err) *err = std::string("OpenCV al decodificar: ") + e.what();
    return false;
  }
}

void HeadTracker::brilloDeVista(const uint8_t *gray, int w, int h, double *media, double *quemados) {
  if (!gray || w <= 0 || h <= 0) { *media = 0; *quemados = 0; return; }
  const cv::Mat vista(h, w, CV_8UC1, (void *)gray);
  *media = cv::mean(vista)[0];
  *quemados = 100.0 * (double)cv::countNonZero(vista > 250) / (double)vista.total();
}

bool HeadTracker::saveAnnotated(const uint8_t *left, const uint8_t *right, int w, int h,
                                const TrackSettings &set, const std::string &path,
                                std::string *err) {
  try {
    cv::Mat combo(h, w * 2, CV_8UC1);
    memcpy(combo.data, left, (size_t)w * h);
    memcpy(combo.data + (size_t)w * h, right, (size_t)w * h);
    cv::Mat color;
    cv::cvtColor(combo, color, cv::COLOR_GRAY2BGR);
    for (int view = 0; view < 2; view++) {
      std::vector<cv::Point2f> eyes;
      float score = 0;
      int faces = 0;
      std::string why;
      const uint8_t *base = view ? right : left;
      if (!detectEyes(base, w, h, set, eyes, score, faces, why)) continue;
      for (size_t e = 0; e < eyes.size(); e++) {
        const cv::Point2f p(eyes[e].x + (float)view * (float)w, eyes[e].y);
        cv::circle(color, p, 4, view ? cv::Scalar(0, 255, 255) : cv::Scalar(0, 128, 255), 1);
      }
      char text[64];
      std::snprintf(text, sizeof text, "%s %d caras %.2f", view ? "D" : "I", faces, score);
      cv::putText(color, text, cv::Point(8 + view * w, 20), cv::FONT_HERSHEY_SIMPLEX, 0.5,
                  cv::Scalar(255, 255, 255), 1);
    }
    if (!cv::imwrite(path, color)) {
      if (err) *err = "no se pudo escribir " + path;
      return false;
    }
    return true;
  } catch (const cv::Exception &e) {
    if (err) *err = std::string("OpenCV al anotar: ") + e.what();
    return false;
  }
}
