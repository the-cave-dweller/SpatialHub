/* trackfeed.cpp — the tracking thread. See trackfeed.h. */
#include "trackfeed.h"

#include "calib.h"
#include "camera.h"
#include "util.h"

#include <chrono>
#include <cstring>

static double reloj() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void TrackFeed::note(const std::string &text) {
  std::lock_guard<std::mutex> guard(mu_);
  st_.note = text;
}

bool TrackFeed::start(const TrackFeedOptions &opts, std::string *err) {
  opts_ = opts;
  stop_ = false;
  st_ = TrackFeedState{};
  if (opts_.model.empty() || !fileExists(opts_.model)) {
    if (err) *err = "no se encontro el modelo de cara (" + opts_.model + "): bajaolo con tools/descargar-modelo.sh";
    return false;
  }
  std::string local;
  if (!Camera::pickDevice(opts_.device, &local)) {
    if (err) *err = local;
    return false;
  }
  st_.camera = opts_.device;
  /* Which camera it is gets noted for the pill and for the settings window: the monitor's built-in one is "3D Studio", any
     other is the fallback. */
  {
    Camera::Info info;
    if (Camera::describe(opts_.device, &info)) {
      st_.nombre = info.nombre;
      st_.esMonitor = info.esMonitor;
    }
  }
  /* The kind of camera decides everything else. The monitor's (04e8:20d7) delivers a 1280x480 frame with the two views side
     by side and is factory calibrated: there both eyes are triangulated. Any other webcam plugged in is a single
     uncalibrated view, and there the tracking goes by the width of the face; it is less fine in distance, but still moves
     the weave. */
  mono_ = opts_.fuerzaMono >= 0 ? opts_.fuerzaMono == 1 : !Camera::esEstereoDelMonitor(opts_.device);
  opts_.set.mono = mono_;
  st_.mono = mono_;
  /* Without its calibration the two views are of no use. The camera is not opened for nothing: the 04e8:20d7 does not take
     well a stream set up with nobody reading it (it stops answering S_FMT and the monitor has to be turned off to revive
     it). */
  if (!mono_ && !loadFactoryCalib(opts_.calibDir, &calib_, &xform_, &local)) {
    note(local);
    st_.uncalibrated = true;
    if (err) *err = local;
    return false;
  }
  if (!cam_.open(opts_.device, &local)) {
    if (err) *err = "abrir " + opts_.device + ": " + local;
    return false;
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
  const Intento *intentos = mono_ ? listaMono : listaEstereo;
  const size_t cuentaIntentos = mono_ ? sizeof listaMono / sizeof listaMono[0]
                                      : sizeof listaEstereo / sizeof listaEstereo[0];
  bool abierto = false;
  for (size_t numero = 0; numero < cuentaIntentos && !abierto; numero++) {
    const Intento &intento = intentos[numero];
    if (!cam_.setFormat(intento.w, intento.h, intento.fourcc, intento.fps, &local)) continue;
    if (!cam_.start(&local)) continue;
    char texto[80];
    std::snprintf(texto, sizeof texto, "%s %dx%d @ %d%s", intento.fourcc, cam_.width(), cam_.height(),
                  intento.fps, mono_ ? " (una vista, por la cara)" : " (dos vistas, calibrada)");
    st_.mode = texto;
    st_.jpeg = cam_.mjpeg();
    abierto = true;
    modoW_ = cam_.width();
    modoH_ = cam_.height();
    modoFps_ = intento.fps;
    modoCuatro_ = intento.fourcc;
    break;
  }
  if (!abierto) {
    cam_.close();
    if (err) *err = "la camara " + opts_.device + " no acepto ningun modo (ultimo fallo: " + local + ")";
    return false;
  }
  startedAt_ = reloj();
  th_ = std::thread(&TrackFeed::run, this);
  running_ = true;
  return true;
}

bool TrackFeed::reabrirCamara(std::string *err) {
  if (modoCuatro_.empty()) return false;
  cam_.stop();
  cam_.close();
  std::this_thread::sleep_for(std::chrono::milliseconds(400));
  std::string local;
  if (!cam_.open(opts_.device, &local)) {
    if (err) *err = "abrir: " + local;
    return false;
  }
  if (!cam_.setFormat(modoW_, modoH_, modoCuatro_, modoFps_, &local)) {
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
  std::string err;
  if (mono_)
    note("webcam normal: la distancia sale del ancho de la cara (aproximada)");
  HeadTracker tracker;
  if (!tracker.init(calib_, xform_, opts_.set, &err)) {
    note("rastreador: " + err);
    /* if we leave without reading, the stream is released first (see start) */
    cam_.stop();
    cam_.close();
    return;
  }
  std::vector<uint8_t> izquierda, derecha;
  int vw = 0, vh = 0;
  int sinCuadro = 0, malDecodificados = 0, contados = 0;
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
  while (!stop_) {
    const uint8_t *datos = nullptr;
    size_t bytes = 0;
    if (!cam_.read(&datos, &bytes, 250, &err)) {
      if (++sinCuadro % 20 == 1) note("camara: " + err);
      /* Three seconds without a single frame: the camera hung on the stream. The only clean recovery is to close the device
         and set it up again; do not touch the USB bus (a control reset leaves the monitor's camera dead until the monitor
         is power cycled). After the first attempt, it is retried every 40 waiting frames. */
      if (sinCuadro == 12 || (sinCuadro > 12 && sinCuadro % 40 == 0)) {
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
    const double taken = cam_.capturedAt();
    {
      uint64_t h = 1469598103934665603ull ^ (uint64_t)bytes;
      for (size_t i = 0; i + 8 <= bytes; i += 8) {
        uint64_t w = 0;
        std::memcpy(&w, datos + i, 8);
        h = (h ^ w) * 1099511628211ull;
      }
      const double tp = reloj();
      if (h != lastPicture || pictureAt < 0.0) lastPicture = h, pictureAt = tp;
      else if (tp - pictureAt > 3.0) {
        pictureAt = tp;
        cam_.release();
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
    cam_.release();
    {
      std::lock_guard<std::mutex> guard(mu_);
      st_.frames++;
    }
    if (!decodificado) {
      if (++malDecodificados % 30 == 1) note("cuadro: " + err);
      continue;
    }
    TrackSample muestra;
    if (mono_)
      tracker.processMono(izquierda.data(), vw, vh, muestra, &err);
    else
      tracker.process(izquierda.data(), derecha.data(), vw, vh, muestra, &err);
    const double t = reloj();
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
      st_.note = muestra.reason;
      /* Five seconds of camera and not one face: it is almost always that the face is out of the field, not that the camera
         is wrong. The monitor's two views look straight ahead, so one has to be centred below them. It is checked without
         setting up a session with `ctl track`, and the picture the camera sees comes out with
         `ffmpeg -f v4l2 -input_format mjpeg -video_size 1280x480 -i /dev/video0 -frames:v 1 /tmp/ir.png`. */
      if (st_.good == 0 && st_.frames > 240)
        st_.note += " (la cara no entra en el campo de la camara: date un centro bajo la camara del monitor)";
    }
    st_.age = acceptedAt_ < 0.0 ? -1.0 : t - acceptedAt_;
    if (t > startedAt_) st_.cameraFps = (double)st_.frames / (t - startedAt_);
  }
}

void TrackFeed::stop() {
  if (!running_) return;
  stop_ = true;
  cam_.stop();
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
