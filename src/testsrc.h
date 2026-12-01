/* testsrc.h — side-by-side test pattern to align the weave and check depth. */
#ifndef ODYSSEY_TESTSRC_H
#define ODYSSEY_TESTSRC_H

#include "glutil.h"

#include <string>

class TestSrc {
public:
  bool init(std::string *err);
  void destroy();
  void createFbo(int w, int h);
  /* Draws the pattern into the FBO and returns its texture (SBS w x h, each half w/2 x h). */
  GLuint render(double t, int xoffPx, int yoffPx);
  GLuint texture() const { return fbo_.tex; }
  GLuint fboId() const { return fbo_.fbo; }

private:
  GLuint prog_ = 0, vao_ = 0;
  GLint uRes_ = -1, uT_ = -1, uOff_ = -1;
  Fbo fbo_{};
};

#endif
