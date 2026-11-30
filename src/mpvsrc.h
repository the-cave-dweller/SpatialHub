/* mpvsrc.h — decoding/playback of SBS video with libmpv (render API, with NVDEC). */
#ifndef ODYSSEY_MPVSRC_H
#define ODYSSEY_MPVSRC_H

#include "glutil.h"

#include <string>

class MpvSrc {
public:
  MpvSrc();
  ~MpvSrc();

  /* Needs a current GL context. */
  bool init(std::string *err);
  void destroy();

  bool load(const std::string &path, std::string *err);
  void createFbo(int w, int h);
  /* Draws the current frame into the FBO and returns its texture. */
  GLuint render();
  GLuint texture() const { return fbo_.tex; }
  GLuint fboId() const { return fbo_.fbo; }

  void togglePause();
  bool paused() const { return paused_; }
  void seek(double seconds);
  void frameStep(int dir);
  void setSpeed(double s);
  double time() const { return time_; }
  double duration() const { return dur_; }
  void poll();          /* reads properties (time, duration, end) */
  bool eof() const { return eof_; }

private:
  void *handle_ = nullptr;    /* mpv_handle* */
  void *renderCtx_ = nullptr; /* mpv_render_context* */
  Fbo fbo_{};
  bool paused_ = false;
  bool eof_ = false;
  double time_ = 0.0, dur_ = 0.0;
};

#endif
