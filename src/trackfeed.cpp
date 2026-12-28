/* trackfeed.cpp — the tracking thread. See trackfeed.h. */
#include "trackfeed.h"
#include "camera_hang.h"   /* (3.0.56) */
#include "headrecord.h"    /* (3.1.2) */

#include "calib.h"
#include "camera.h"
#include "idioma.h"   /* the notes go to the settings panel: the interface language */
#include "track_module.h"   /* (3.6.28) */
#include "util.h"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>

static double reloj() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void TrackFeed::note(const std::string &text) {
  std::lock_guard<std::mutex> guard(mu_);
  st_.note = idioma::tr(text.c_str());
}

bool TrackFeed::start(const TrackFeedOptions &opts, std::string *err, Attempt attempt) {
  if (opener_.joinable()) opener_.join();
  opts_ = opts;
  stop_ = false;
  gazeRequested_ = opts.set.sampleGaze;
  headAnglesRequested_ = opts.set.sampleHeadAngles;
  return open(attempt, err);
}

void TrackFeed::startInBackground(const TrackFeedOptions &opts, Attempt attempt) {
  if (opener_.joinable() || running_) return;
  opts_ = opts;
  stop_ = false;
  /* set here, on the caller's thread: sampleGaze()/sampleHeadAngles() during the opening must not be overwritten */
  gazeRequested_ = opts.set.sampleGaze;
  headAnglesRequested_ = opts.set.sampleHeadAngles;
  openerDone_ = false;
  opener_ = std::thread([this, attempt] {
    std::string error;
    openerOk_ = open(attempt, &error);
    openerError_ = error;
    openerDone_ = true;
  });
}

TrackFeed::Opening TrackFeed::poll(std::string *err) {
  if (!opener_.joinable()) return Opening::Idle;
  if (!openerDone_) return Opening::Busy;
  opener_.join();
  if (err) *err = openerError_;
  return openerOk_ ? Opening::Ready : Opening::Failed;
}

bool TrackFeed::open(Attempt attempt, std::string *err) {
  const TrackFeedOptions &opts = opts_;
  {
    std::lock_guard<std::mutex> guard(mu_);
    st_ = TrackFeedState{};
  }
  /* (3.6.28) the tracker is in a module opened at run time (track_module.h): without it the camera is left alone */
  if (std::string why; trackmodule::state(&why) != trackmodule::State::Ready) {
    if (err) *err = why;
    return false;
  }
  if (opts_.model.empty() || !fileExists(opts_.model)) {
    if (err) *err = "no se encontro el modelo de cara (" + opts_.model + "): bajaolo con tools/descargar-modelo.sh";
    return false;
  }
  const std::string monitor = opts.webcamOnly ? std::string() : Camera::monitorDevice(opts.device);
  std::string monitorError, webcamError;
  /* (3.0.56) a monitor camera that hung earlier and has not been enumerated again since: straight to the webcam (camera_hang.h) */
  const bool hung = !monitor.empty() && camhang::remembered(monitor);
  if (hung) monitorError = "the monitor's camera " + monitor + " hung earlier (VIDIOC_S_FMT: EIO) and has not been reset; turn the monitor off and on to use it";
  const Startup stereo = monitor.empty() || hung ? Startup::Failed : openDevice(monitor, false, &monitorError);
  if (stereo == Startup::Ready) camhang::forget();
  if (stereo != Startup::Ready) {
    if (opts.monitorOnly || (stereo == Startup::Busy && attempt == Attempt::CanRetry)) {
      if (err) *err = monitor.empty() ? "no stereo monitor camera was found" : monitorError;
      return false;
    }
    if (openWebcam(&webcamError) != Startup::Ready) {
      if (err) *err = monitorError.empty() ? webcamError : monitorError + "; webcam: " + webcamError;
      return false;
    }
    if (!monitorError.empty()) {
      std::fprintf(stderr, "[rastreo] using the webcam after stereo startup failed: %s\n", monitorError.c_str());
      std::lock_guard<std::mutex> guard(mu_);
      st_.standInFor = monitorError;
    }
  }
  if (stop_) {   /* the viewer closed while the camera was opening: release it at once */
    cam_.close();
    if (err) *err = "stopped while the camera was opening";
    return false;
  }
  running_ = true;
  th_ = std::thread(&TrackFeed::run, this);
  return true;
}

TrackFeed::Startup TrackFeed::openWebcam(std::string *err) {
  const std::string webcam = Camera::webcamDevice(opts_.device);
  if (!webcam.empty()) return openDevice(webcam, true, err);
  if (err) *err = "no usable webcam was found";
  return Startup::Failed;
}

TrackFeed::Startup TrackFeed::openDevice(const std::string &device, bool mono, std::string *err) {
  std::string local;
  // Load calibration before opening the stereo stream so it always has a reader.
  if (!mono && !loadFactoryCalib(opts_.calibDir, &calib_, &xform_, &local)) {
    std::lock_guard<std::mutex> guard(mu_);
    st_.camera = device;
    st_.esMonitor = true;
    st_.note = idioma::tr(local.c_str());
    st_.uncalibrated = true;
    if (err) *err = local;
    return Startup::Failed;
  }
  if (!cam_.open(device, &local)) {
    if (err) *err = local;
    return cam_.lastErrorCode() == EBUSY ? Startup::Busy : Startup::Failed;
  }
  /* like StereoCamera.swift: 1280x480 MJPG at the highest rate possible */
  struct Intento {
    int w, h, fps;
    const char *fourcc;
  };
  Intento listaEstereo[] = {{1280, 480, 60, "MJPG"}, {1280, 480, 30, "MJPG"},
                            {1280, 480, 15, "YUYV"}, {640, 480, 60, "MJPG"},
                            {640, 480, 30, "YUYV"}};
  /* A normal webcam: first what almost all accept without complaint. MJPG lets the resolution go up without splitting the
     USB; 640x480 YUYV is the safe floor. More pixels = the face box is measured better = finer distances. */
  Intento listaMono[] = {{1280, 720, 30, "MJPG"}, {640, 480, 30, "MJPG"}, {640, 480, 60, "MJPG"},
                         {1280, 720, 15, "MJPG"}, {640, 480, 30, "YUYV"}, {320, 240, 30, "YUYV"}};
  const Intento *intentos = mono ? listaMono : listaEstereo;
  const size_t cuentaIntentos = mono ? sizeof listaMono / sizeof listaMono[0]
                                      : sizeof listaEstereo / sizeof listaEstereo[0];
  for (size_t numero = 0; numero < cuentaIntentos; numero++) {
    const Intento &intento = intentos[numero];
    if (!cam_.setFormat(intento.w, intento.h, intento.fourcc, intento.fps, &local) || !cam_.start(&local)) {
      if (cam_.lastErrorCode() == EBUSY) break;
      /* (3.0.56) EIO: the interface no longer answers, and every other format would wait as long to fail the same way */
      if (cam_.lastErrorCode() == EIO) {
        if (!mono) camhang::remember(device);
        break;
      }
      continue;
    }
    char base[64];
    std::snprintf(base, sizeof base, "%s %dx%d @ %d", intento.fourcc, cam_.width(), cam_.height(), intento.fps);
    const std::string texto = std::string(base) + " (" +
                              idioma::tr(mono ? "una vista, por la cara" : "dos vistas, calibrada") + ")";
    mono_ = opts_.set.mono = mono;
    modoW_ = cam_.width();
    modoH_ = cam_.height();
    modoFps_ = intento.fps;
    modoCuatro_ = intento.fourcc;
    TrackFeedState source;
    source.camera = device;
    source.nombre = Camera::deviceName(device);
    source.esMonitor = !mono;
    source.mode = texto;
    source.jpeg = cam_.mjpeg();
    source.mono = mono;
    std::lock_guard<std::mutex> guard(mu_);
    source.restarts = st_.restarts;
    st_ = std::move(source);
    startedAt_ = reloj();
    acceptedAt_ = sampleAt_ = usualLatency_ = -1.0;
    worstLatency_ = worstSince_ = 0.0;
    ultimo_.clear();
    ultimoNuevo_ = false;
    return Startup::Ready;
  }
  cam_.close();
  if (err) *err = "could not start " + device + " (" + local + ")";
  return cam_.lastErrorCode() == EBUSY ? Startup::Busy : Startup::Failed;
}

bool TrackFeed::reabrirCamara(std::string *err) {
  if (modoCuatro_.empty()) return false;
  std::string device = cam_.path().empty() ? state().camera : cam_.path();
  cam_.stop();
  cam_.close();
  std::this_thread::sleep_for(std::chrono::milliseconds(400));
  /* (3.0.56) the monitor's camera is looked for again by its USB ids (Camera::monitorDevice reads sysfs only): turned off and on,
     it comes back under another number. One remembered as hung is not touched (camera_hang.h) */
  if (!mono_) {
    device = Camera::monitorDevice(opts_.device);
    if (device.empty()) {
      if (err) *err = "the monitor's camera is not there (turned off?)";
      return false;
    }
    if (camhang::remembered(device)) {
      if (err) *err = "the monitor's camera " + device + " hung: turn the monitor off and on";
      return false;
    }
  }
  std::string local;
  if (!cam_.open(device, &local)) {
    if (err) *err = "abrir: " + local;
    return false;
  }
  if (!cam_.setFormat(modoW_, modoH_, modoCuatro_, modoFps_, &local)) {
    if (!mono_ && cam_.lastErrorCode() == EIO) camhang::remember(device);
    cam_.close();
    if (err) *err = "formato: " + local;
    return false;
  }
  if (!cam_.start(&local)) {
    cam_.close();
    if (err) *err = "arranque del flujo: " + local;
    return false;
  }
  if (err) err->clear();
  return true;
}

void TrackFeed::run() {
  bool switched;
  do {
    switched = readCamera();
  } while (switched && !stop_);
  cam_.close();
}

bool TrackFeed::readCamera() {
  std::string err;
  if (mono_)
    note("webcam normal: la distancia sale del ancho de la cara (aproximada)");
  HeadTracker tracker;
  if (!tracker.init(calib_, xform_, opts_.set, &err)) {
    note("rastreador: " + err);
    /* if we leave without reading, the stream is released first (see start) */
    return false;
  }
  std::vector<uint8_t> izquierda, derecha;
  int vw = 0, vh = 0;
  int sinCuadro = 0, malDecodificados = 0, contados = 0, recoveryAttempts = 0;
  const bool canFallBack = !mono_ && !opts_.monitorOnly;
  /* (v1.49) it starts over by itself when it gets stuck (Rodolfo: «se estanco el trackeo de ojos, cuando pase puedes
     reiniciarlo solito?»): a camera that repeats the same picture to the byte (a live sensor never does) is opened again, and
     a face with no pose of its own for 3 s (each frame held: a template that clung to something else) forgets what it had */
  uint64_t lastPicture = 0;
  double pictureAt = -1.0, measuredAt = -1.0;
  auto restarted = [&](const char *why) {
    std::lock_guard<std::mutex> guard(mu_);
    st_.restarts++;
    st_.restartWhy = why;
  };
  auto switchToWebcam = [&] {
    if (!canFallBack || stop_ || recoveryAttempts++ < 2) return false;
    cam_.close();
    std::string error;
    if (openWebcam(&error) != Startup::Ready) {
      // The caller now reopens the same stereo mode, the first retry of the next pair.
      recoveryAttempts = 1;
      note("retrying the stereo camera after webcam fallback failed: " + error);
      return false;
    }
    const char *why = "the stereo camera stopped delivering frames; using the webcam";
    restarted(why);
    {
      std::lock_guard<std::mutex> guard(mu_);
      st_.standInFor = "the stereo camera stopped delivering frames";
    }
    std::fprintf(stderr, "[rastreo] %s\n", why);
    return true;
  };
  while (!stop_) {
    const uint8_t *datos = nullptr;
    size_t bytes = 0;
    if (!cam_.read(&datos, &bytes, 250, &err)) {
      if (++sinCuadro % 20 == 1) note("camara: " + err);
      if (sinCuadro >= 12) searching_ = true;
      /* Three seconds without a single frame: the camera hung on the stream. The only clean recovery is to close the device
         and set it up again; do not touch the USB bus (a control reset leaves the monitor's camera dead until the monitor
         is power cycled). After the first attempt, it is retried every 40 waiting frames. */
      if (sinCuadro == 12 || (sinCuadro > 12 && sinCuadro % 40 == 0)) {
        if (switchToWebcam()) return true;
        std::string rerr;
        if (reabrirCamara(&rerr)) {
          sinCuadro = 0;
          note("camara: flujo reabierto");
        } else {
          note("camara: reapertura fallida, " + rerr);
          std::this_thread::sleep_for(std::chrono::seconds(2));
        }
      }
      continue;
    }
    sinCuadro = 0;
    searching_ = false;
    const double taken = cam_.capturedAt();
    bool freshPicture = false;
    {
      uint64_t h = 1469598103934665603ull ^ (uint64_t)bytes;
      for (size_t i = 0; i + 8 <= bytes; i += 8) {
        uint64_t w = 0;
        std::memcpy(&w, datos + i, 8);
        h = (h ^ w) * 1099511628211ull;
      }
      const double tp = reloj();
      freshPicture = h != lastPicture || pictureAt < 0.0;
      if (freshPicture) lastPicture = h, pictureAt = tp;
      else if (tp - pictureAt > 3.0) {
        pictureAt = tp;
        cam_.release();
        if (switchToWebcam()) return true;
        std::string rerr;
        if (reabrirCamara(&rerr)) {
          restarted("the camera was repeating the same picture: its stream was opened again");
        } else {
          note("camara: reapertura fallida, " + rerr);
          std::this_thread::sleep_for(std::chrono::seconds(2));
        }
        continue;
      }
    }
    bool decodificado = false;
    if (mono_) {
      decodificado = HeadTracker::decodeMono(datos, bytes, cam_.width(), cam_.height(), cam_.mjpeg(),
                                             izquierda, &err);
      vw = cam_.width();
      vh = cam_.height();
    } else {
      decodificado = HeadTracker::decodeFrame(datos, bytes, cam_.width(), cam_.height(), cam_.mjpeg(),
                                              izquierda, derecha, vw, vh, &err);
    }
    /* Every 20 frames (3 or 4 per second) the raw frame is kept as the camera delivered it: it is a memcpy of some 100 KB
       and only the drawing loop asks for it, to dump it to ~/.local/state/odysseyvk/camara.jpg. That way the settings
       window shows what is being seen without opening the device itself, which would be busy. */
    if (cam_.mjpeg() && ++contados % 20 == 0) {
      std::lock_guard<std::mutex> guard(mu_);
      ultimo_.assign(datos, datos + bytes);
      ultimoNuevo_ = true;
    }
    /* (3.1.2) a record with pictures keeps the camera's own frame (headrecord.h) */
    static thread_local headrecord::Recorder recorder;
    const bool recording = recorder.wanted(reloj());
    static thread_local std::vector<uint8_t> recordedJpeg;
    recordedJpeg.clear();
    if (recording && recorder.pictures() && cam_.mjpeg()) recordedJpeg.assign(datos, datos + bytes);
    cam_.release();
    {
      std::lock_guard<std::mutex> guard(mu_);
      st_.frames++;
    }
    if (!decodificado) {
      if (++malDecodificados % 30 == 1) note("cuadro: " + err);
      if (canFallBack && malDecodificados % 30 == 0) {
        if (switchToWebcam()) return true;
        std::string error;
        if (reabrirCamara(&error)) restarted("the camera was producing unreadable frames: its stream was opened again");
        else note("the camera could not restart after unreadable frames: " + error);
      }
      continue;
    }
    malDecodificados = 0;
    if (freshPicture) recoveryAttempts = 0;
    TrackSample muestra;
    /* (3.1.2) `spatialhub headrecord` or the head probe asked for a record of every frame: the angles and the pupils are measured
       for it even if nothing else wants them now */
    tracker.sampleGaze(gazeRequested_ || recording);
    tracker.sampleHeadAngles(headAnglesRequested_ || recording);
    if (mono_)
      tracker.processMono(izquierda.data(), vw, vh, muestra, &err);
    else
      tracker.process(izquierda.data(), derecha.data(), vw, vh, muestra, &err);
    const double t = reloj();
    if (recording) recorder.frame(muestra, t, izquierda.data(), vw, vh, recordedJpeg.data(), recordedJpeg.size());
    if (measuredAt < 0.0 || !muestra.detected || (muestra.accepted && !muestra.predicted)) {
      measuredAt = t;
    } else if (t - measuredAt > 3.0) {
      measuredAt = t;
      tracker.reset();
      restarted("there was a face and no pose of its own for 3 s: what it had is forgotten");
    }
    std::lock_guard<std::mutex> guard(mu_);
    st_.cara = muestra.detected;
    if (muestra.accepted) {
      st_.sample = muestra;
      st_.seen = true;
      st_.good++;
      if (muestra.fino && !muestra.predicted) st_.finos++;
      if (muestra.relocked) st_.relocks++;
      acceptedAt_ = sampleAt_ = t;
      st_.note.clear();
      if (taken > 0.0 && t >= taken && t - taken < 0.25 && !muestra.predicted) {
        const double latency = t - taken;
        usualLatency_ = usualLatency_ < 0.0 ? latency : usualLatency_ + 0.02 * (latency - usualLatency_);
        sampleAt_ = taken + usualLatency_;   /* (a moment after the pose itself when this one was quicker than usual) */
        if (t - worstSince_ > 1.0) worstSince_ = t, worstLatency_ = 0.0;
        worstLatency_ = std::max(worstLatency_, latency);
        st_.latencyMs = usualLatency_ * 1000.0;
        st_.latencyWorstMs = worstLatency_ * 1000.0;
      }
    } else if (!muestra.reason.empty()) {
      st_.note = idioma::tr(muestra.reason.c_str());
      /* Five seconds of camera and not one face: it is almost always that the face is out of the field, not that the camera
         is wrong. The monitor's two views look straight ahead, so one has to be centred below them. It is checked without
         setting up a session with `ctl track`, and the picture the camera sees comes out with
         `ffmpeg -f v4l2 -input_format mjpeg -video_size 1280x480 -i /dev/video0 -frames:v 1 /tmp/ir.png`. */
      if (st_.good == 0 && st_.frames > 240)
        st_.note += " " + std::string(idioma::tr("(la cara no entra en el campo de la camara: date un centro bajo la camara del monitor)"));
    }
    st_.age = acceptedAt_ < 0.0 ? -1.0 : t - acceptedAt_;
    if (t > startedAt_) st_.cameraFps = (double)st_.frames / (t - startedAt_);
  }
  return false;
}

void TrackFeed::stop() {
  stop_ = true;
  /* An opening in progress cannot be interrupted (it is a blocking ioctl); it sees stop_ when it returns and closes the
     camera, so the thread is only waited for. */
  if (opener_.joinable()) opener_.join();
  if (!running_) return;
  stop_ = true;
  if (th_.joinable()) th_.join();
  cam_.close();
  running_ = false;
}

bool TrackFeed::ultimoCuadro(std::vector<uint8_t> *out) {
  std::lock_guard<std::mutex> guard(mu_);
  if (!ultimoNuevo_ || ultimo_.empty()) return false;
  ultimoNuevo_ = false;
  if (out) *out = ultimo_;
  return true;
}

TrackFeedState TrackFeed::state() const {
  std::lock_guard<std::mutex> guard(mu_);
  TrackFeedState copia = st_;
  if (acceptedAt_ >= 0.0) copia.age = reloj() - acceptedAt_, copia.sampleAge = reloj() - sampleAt_;
  return copia;
}
