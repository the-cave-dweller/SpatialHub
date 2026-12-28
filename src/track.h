/* Stereo head tracking: face + eyes with YuNet (OpenCV DNN), triangulation with the factory calibration read through
   SR+CALCAM and conversion to panel space with SR+CALET's transform. Everything OpenCV stays in track.cpp so that the rest
   of the program can be built without OpenCV. */
#pragma once

#include "calib.h"
#include "face_choice.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace facemesh {
class Worker;   /* (3.1.2) face_mesh.h: the head's angles from MediaPipe's mesh */
}

/* One-Euro filter (Casiez, Roussel and Vogel, CHI 2012) for ONE coordinate (v0.60).
   It is a first-order low pass whose cutoff rises with speed: at rest it cuts very low and eats the jitter; in motion it
   opens the cutoff and does not lag. It is needed because the weave is very sensitive to the pose: at 60 cm one centimetre
   of x moves the phase 5.239/60 = 0.087 cycles, and the eye that must see black only has +-0.04 of margin before the red or
   blue subpixel leaks in (black zone +-0.225, subpixels at +-0.185). With the earlier exponential (alpha 0.35 per frame,
   time constant of ~2 frames) the detection's jitter got through almost whole.
   cutoff = minCorte + beta * |filtered speed|; minCorte and corteDeriv in Hz, beta in 1/cm. */
struct FiltroEuro {
  double minCorte = 0.6, beta = 0.01, corteDeriv = 1.0;
  bool listo = false;
  double x = 0.0, dx = 0.0, t = 0.0;
  static double alfa(double corte, double dt) {
    const double tau = 1.0 / (2.0 * M_PI * corte);
    return 1.0 / (1.0 + tau / dt);
  }
  double paso(double valor, double ahora) {
    if (!listo) {
      listo = true;
      x = valor;
      dx = 0.0;
      t = ahora;
      return x;
    }
    double dt = ahora - t;
    if (dt < 1e-4) dt = 1e-4;   /* two samples at the same instant: do not divide by zero */
    if (dt > 0.5) dt = 0.5;     /* after a long gap a huge speed is not trusted */
    t = ahora;
    dx += alfa(corteDeriv, dt) * ((valor - x) / dt - dx);
    x += alfa(minCorte + beta * std::fabs(dx), dt) * (valor - x);
    return x;
  }
  void olvidar() { listo = false; }
};

struct TrackSettings {
  std::string model;                /* YuNet's .onnx */
  float score = 0.5f;               /* face detection threshold; 0.5 like the Mac client */
  double maxReprojectionPx = 10.0;  /* reprojection error allowed (formerly 3 px: it discarded
                                      good triangulations; the Mac client allows 40 px) */
  bool realce = true;               /* retry with CLAHE when no face comes out */
  double minDepthMillimetres = 200; /* minimum distance to the camera */
  double maxJumpCentimetres = 12;   /* maximum jump between accepted frames */
  double smoothing = 0.35;          /* alpha of the exponential filter (0 = no filter); it only counts
                                       with One-Euro off (euroMinCorte <= 0) */
  /* One-Euro (v0.60, see FiltroEuro): minimum cutoff in Hz (<= 0 goes back to the earlier exponential), how much it opens
     per cm/s and the speed's cutoff. ODYSSEYVK_EURO=0 turns it off; "0,6;0,01" changes them. Chosen with
     tools/prueba_euro.cpp (measured noise: z +-3 cm, x +-0.8 cm per frame): the phase jitters 0.015 cycles at the centre
     and 0.033 at the edge (formerly 0.034 and 0.066), within the +-0.04 margin, at the cost of 2.7 cm of lag at 20 cm/s
     (formerly 1.7). With beta 0.25 the detection's noise reads as speed, opens the cutoff and smooths nothing: that is why
     beta is so low. */
  double euroMinCorte = 0.6, euroBeta = 0.01, euroCorteDeriv = 1.0;
  int holdFrames = 40;              /* frames it holds without a face */
  /* Re-engagement (v0.59): CONSECUTIVE frames rejected for jumping after which the new pose is taken as good. Without it, a
     bad pose that slipped in once (measured on the panel: x -22.6 cm with the face centred) left all the good ones "too
     far" and the tracking got stuck on it forever: the detection sets `misses_` to 0 on every frame and `hold` resends the
     old one as fresh. 15 frames are ~0.25 s at 60 fps. */
  int reengancheCuadros = 15;
  int detectWidth = 448, detectHeight = 320;  /* like the hub: 0.7 of the 640x480 view */

  /* Fine tracking (v0.74). YuNet gives both eyes separately in each view, with +-3 px of jitter and, worse, a slow bias of
     +-3 px that no filter removes. Measured on 25 Nov over 20 recorded seconds (1186 frames, face at ~65 cm): YuNet's
     disparity is 49.3 px one second and 54.4 two seconds later with the head still, that is +-4 cm of distance, which at
     the screen's edge is +-0.18 cycles of phase against a +-0.04 margin; and the distance between the eyes (which is fixed)
     comes out from 53 to 100 mm. With this on, YuNet only says WHERE the face is:
       - the distance comes from comparing the image of the eye strip between the two views (normalised correlation, with
         fractions of a pixel): +-0.12 px with the head still;
       - the midpoint of the eyes is followed frame by frame with a template of that strip, slowly anchored (10 s) to what
         YuNet says.
     If the correlation finds nothing reliable, that frame goes the earlier way.
     `rastreo_fino = no` in serve.conf (ODYSSEYVK_RASTREO_FINO=0) turns it off. */
  bool fino = true;
  bool sampleGaze = false;
  bool sampleHeadAngles = false;
  /* (3.1.2) the head's angles from MediaPipe's face mesh in a low-priority thread (face_mesh.h), stereo path only; its model
     beside YuNet's unless given. SPATIALHUB_FACE_MESH=0 turns it off */
  bool faceMesh = true;
  std::string faceMeshModel;
  /* The pose filter when it comes from the fine tracking. With the clean measurement there is no need to cut at 0.6 Hz any
     more: measured on the same recording, at 2 Hz the still pose wanders 0.37 cm of x instead of 0.29 (the rest is the
     head, which is not nailed down) and the lag in motion drops from 0.64 to 0.34 cm rms (from 1.18 to 0.68 peak, at
     21 cm/s). Frames that fall back to the earlier way keep euroMinCorte and euroBeta. */
  double euroMinCorteFino = 2.0, euroBetaFino = 0.05;

  /* Fallback path: a normal webcam, which is ONE single view and is not calibrated. The distance comes from the width of
     the face box (ear to ear) and the horizontal field of view the camera is assumed to have. */
  bool mono = false;
  double faceWidthMillimetres = 140.0;  /* ear to ear; Samsung's tracker uses 140
                                           (tracker-ft_user.ini: FaceWidth_mm=140). It is changed without
                                           rebuilding with --track-face. */
  double hFovDegrees = 65.0;
};

struct TrackSample {
  bool detected = false;    /* face in both views */
  bool accepted = false;    /* reliable pose, delivered */
  bool gazeValid = false;
  double gazeX = 0.0, gazeY = 0.0;
  bool headAnglesValid = false;
  double yawDegrees = 0.0, pitchDegrees = 0.0, rollDegrees = 0.0;
  /* (3.1.2) the face model's fit: its reprojection error (px, -1 if it never got that far), what refused it (nullptr when valid
     or not asked), and the five landmarks of the left view it used (YuNet: right eye, left eye, nose, mouth right, mouth left) */
  double headAngleRms = -1.0;
  const char *headAngleWhy = nullptr;
  bool landmarksValid = false;
  double landmarksPx[5][2] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}};
  /* (3.1.2) where the angles came from: 0 none, 1 YuNet's five points, 2 the face mesh (face_mesh.h); the mesh's score, its
     CPU time on this frame (0 when it measured another one), and each iris's place in its eye (eye widths: across the eye
     line, down is +, and along it, the image's right is +; the mean of both eyes) */
  int headAngleSource = 0;
  double meshScore = 0.0, meshCpuMs = 0.0;
  bool irisValid = false;
  double irisAcross = 0.0, irisAlong = 0.0;
  bool predicted = false;   /* the last pose is kept, it is not measured */
  bool relocked = false;    /* a new measurement replaced the held pose after consecutive large changes */
  double eyeMillimetres[3] = {0, 0, 0};  /* midpoint of the eyes, left camera */
  double panelCentimetres[3] = {0, 0, 0}; /* the position the weave uses */
  double rawPanelCentimetres[3] = {0, 0, 0};
  double medianPanelCentimetres[2] = {0, 0};  /* accepted x/y before the pose filter */
  double ipdMillimetres = 0;
  double reprojectionPx = 0;
  bool mono = false;          /* pose taken from a single view (normal webcam) */
  double faceWidthPx = 0;     /* width of the face box, in the mono path */
  int faces = 0;
  int facesLeft = 0, facesRight = 0;  /* faces YuNet saw in each view */
  bool eyesRejected = false;      /* there was a face but the eye check threw it out */
  bool enhanced = false;          /* the frame came from the CLAHE retry */
  int misses = 0;
  double latencyMs = 0;
  std::string reason;       /* why it was not accepted, if so */
  /* Diagnostics (v0.74): each eye as it came out of the detection and the triangulation.
     ojoPx[e] = x,y in the left view and x,y in the right one; ojoMm[e] = 3D point seen from the left camera. Only valid
     with `detected`. */
  double ojoPx[2][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}};
  double ojoMm[2][3] = {{0, 0, 0}, {0, 0, 0}};
  bool fino = false;            /* this frame's pose came from the fine tracking (v0.74) */
  double puntajeFranja = 0;     /* similarity of the template with the frame (0..1) */
  double puntajeDisparidad = 0; /* similarity of the strip between the two views (0..1) */
  double medioPx[4] = {0, 0, 0, 0}; /* midpoint of the eyes: x,y in the left view and in the right one */
};

class HeadTracker {
public:
  bool init(const CameraCalibration &calib, const TrackerTransform &xform, const TrackSettings &set,
            std::string *err = nullptr);
  void sampleGaze(bool on) { set_.sampleGaze = on; }
  void sampleHeadAngles(bool on) { set_.sampleHeadAngles = on; }

  /* Passes the luminance of each view (w x h, no row padding). */
  bool process(const uint8_t *left, const uint8_t *right, int w, int h, TrackSample &out,
               std::string *err = nullptr);

  /* Decodes the frame as the camera delivers it (MJPG or YUYV, 1280x480 with the two views side by side) and extracts the
     luminance of each half. */
  static bool decodeFrame(const uint8_t *data, size_t size, int width, int height, bool mjpeg,
                          std::vector<uint8_t> &grayLeft, std::vector<uint8_t> &grayRight, int &viewW,
                          int &viewH, std::string *err = nullptr);

  /* A single view (whatever webcam): side, up/down and distance come from the face box, without calibration or
     triangulation. */
  bool processMono(const uint8_t *gray, int w, int h, TrackSample &out, std::string *err = nullptr);

  /* Decodes a frame from a normal webcam (MJPG or YUYV, a single view). */
  static bool decodeMono(const uint8_t *data, size_t size, int width, int height, bool mjpeg,
                         std::vector<uint8_t> &gray, std::string *err = nullptr);

  /* The mono path's maths, to check it without a camera: how many pixels a face of `caraMm` at `distanciaMm` measures with
     the field `hFovDegrees` on a row of `anchoPx` pixels, and the inverse. */
  static void monoSimular(double hFovDegrees, int anchoPx, double caraMm, double distanciaMm,
                          double *pixeles, double *profundidadMm);

  /* A single eye described by its pixels in the two views (left x,y and right x,y) and the whole chain behind it:
     triangulation, transform to the panel and smoothing. It is the simulation's path, to look at the geometry without a
     camera. */
  bool submitEyes(const double pixels[4], TrackSample &out, std::string *err = nullptr);

  /* Projects a known 3D point (millimetres, left camera) onto the two views with the factory calibration: for the
     simulation. */
  bool projectPoint(const double point[3], double pixels[4], std::string *err = nullptr);

  /* Forgets the stored pose: useful between separate tests. */
  void reset() {
    haveLast_ = false;
    misses_ = 0;
    saltos_ = 0;
    for (int i = 0; i < 3; i++) {
      history_[i].clear();
      euro_[i].olvidar();
    }
    franjaW_ = franjaH_ = 0;
    franjaT_ = -1.0;
    dispT_ = -1e9;
    finoT_ = -1e9;
    finoEnganchado_ = false;
    derechaSaltada_ = 0;
    sinCaraDesde_ = -1.0;
    sinCaraSalto_ = 0;
  }

  /* Checks detection and geometry on a file (PNG/JPG) with the two views side by side, without touching the camera. */
  static bool describeStill(const std::string &path, const TrackSettings &set,
                            const std::string &dump, HeadTracker &tracker, TrackSample *sample,
                            std::string *info, std::string *err = nullptr);

  /* Saves a JPEG with the faces and the eyes marked, to review the detection. */
  /* average brightness and percentage of burnt pixels of a grayscale view */
  static void brilloDeVista(const uint8_t *gray, int w, int h, double *media, double *quemados);

  static bool saveAnnotated(const uint8_t *left, const uint8_t *right, int w, int h,
                            const TrackSettings &set, const std::string &path,
                            std::string *err = nullptr);

  const std::string &lastError() const { return err_; }

  /* Hand-set clock (seconds), to replay a recording with its own times: the pose filter depends on the time between
     frames. Negative = the real clock. */
  void fijarReloj(double t) { reloj_ = t; }

private:
  struct Eye {
    bool ok = false;
    double pixelLeft[2] = {0, 0}, pixelRight[2] = {0, 0};
  };

  void hold(TrackSample &out);
  bool publish(const double raw[3], TrackSample &out);
  /* fine tracking: from YuNet's eyes (x,y of each eye on the left and then on the right) to the midpoint followed with the
     template and its pair in the other view (par = left x,y, right x,y) */
  bool afinar(const uint8_t *left, const uint8_t *right, int w, int h, const double ojos[8], double t,
              double par[4], TrackSample &out);
  bool cortarFranja(const uint8_t *left, int w, int h, double cx, double cy, double sep);

  TrackSettings set_;
  CameraCalibration calib_;
  TrackerTransform xform_;
  bool ready_ = false, haveLast_ = false;
  double last_[3] = {0, 0, 0};
  double lastTime_ = 0;
  int misses_ = 0;
  /* (4.0) the face being followed, as last measured in the left (or only) view, and when: face_choice.h */
  facechoice::Lock followed_;
  double followedAt_ = -1.0;
  int saltos_ = 0;   /* consecutive frames rejected for jumping (see reengancheCuadros) */
  FiltroEuro euro_[3];
  double reloj_ = -1.0;
  double ahora() const;
  /* fine tracking (v0.74): the template of the eye strip in the left view. It is kept as loose bytes so that this header
     still knows nothing about OpenCV. */
  std::vector<uint8_t> franja_;
  int franjaW_ = 0, franjaH_ = 0;      /* 0 = there is no template */
  double franjaPos_[2] = {0, 0};       /* its corner in the current frame (with decimals) */
  double franjaOff_[2] = {0, 0};       /* midpoint of the eyes minus the template's centre */
  double franjaSep_ = 0;               /* eye separation (px) it was cut with */
  int franjaN_ = 0;                    /* samples the anchor to YuNet has so far */
  int franjaPerdidos_ = 0, franjaBajos_ = 0, franjaLejos_ = 0;
  double franjaT_ = -1.0;              /* previous frame's clock */
  double disp_[2] = {0, 0};            /* last good disparity of the strip (x, y) */
  double dispT_ = -1e9;                /* and when it was measured */
  double finoT_ = -1e9;                /* last frame that came out the fine way */
  /* (2.0) YuNet only where it is used (process): the last frame matched the fine way, frames in a row the right view was
     not looked at, since when there is no face in the left view (-1 = there is one) and the frames skipped meanwhile */
  bool finoEnganchado_ = false;
  int derechaSaltada_ = 0;
  double sinCaraDesde_ = -1.0;
  int sinCaraSalto_ = 0;
  static constexpr int kFaceFitAttempts = 12;
  std::array<double, 5> modelHeightSamples_{};
  size_t modelHeightCount_ = 0;
  int modelHeightAttempts_ = 0;
  double modelHeight_ = 0.0;
  /* (3.1.2) the face mesh's thread (null when off or unavailable), this tracker's frame count and YuNet's last five points of
     the left view, which start the mesh when it has no face of its own */
  std::shared_ptr<facemesh::Worker> mesh_;
  uint64_t frameNo_ = 0;
  bool haveSeed_ = false;
  double seed_[5][2] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}};
  /* (3.0.56) the webcam's face height: the best of each of the first frames, then their median for the session */
  std::vector<double> monoHeights_;
  bool monoHeightFitted_ = false;
  std::vector<double> history_[3];
  std::string err_;
};
