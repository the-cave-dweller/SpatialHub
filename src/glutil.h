/* glutil.h — loading OpenGL 3.3 core, programs and textures (without GLEW). */
#ifndef ODYSSEY_GLUTIL_H
#define ODYSSEY_GLUTIL_H

#ifndef _WIN32   /* Windows has no OpenGL viewer: only the PNG functions below (src/windows/png_wic.cpp) */
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <GL/glext.h>
#endif

#include <cstdint>
#include <string>
#include <vector>

#ifndef _WIN32
/* Checks shader compile/link errors. */
GLuint glCompileShaderSrc(GLenum type, const char *src, std::string *err);
GLuint glLinkProgram(const char *vs, const char *fs, std::string *err);
void glCheckErr(const char *where);

/* Creates a 2D RGBA8 texture from pixels (origin at the bottom, like OpenGL). */
GLuint glTexFromRGBA(int w, int h, const uint8_t *rgba, bool linear);
/* Creates a 2D R8 texture from a grayscale map. */
GLuint glTexFromR8(int w, int h, const uint8_t *gray, bool linear);

#endif

/* Writes an RGBA PNG (pixels with the first row at the top). Needs libpng. */
bool glPngSave(const std::string &path, int w, int h, const uint8_t *rgbaTopFirst);

/* Loads an 8-bit PNG returning RGBA (origin at the top). Needs libpng; without it, returns empty. */
bool pngLoadRGBA(const std::string &path, int &w, int &h, std::vector<uint8_t> &rgba);

#ifndef _WIN32
struct Fbo {
  GLuint fbo = 0, tex = 0;
  int w = 0, h = 0;
  void create(int width, int height);
  void bind() { glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); }
  void unbind() { glBindFramebuffer(GL_FRAMEBUFFER, 0); }
  void destroy();
};
#endif

#endif
