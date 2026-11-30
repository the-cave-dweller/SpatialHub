/* glimport.h — turns a DMA-BUF frame from the compositor into an OpenGL texture.
   KWin delivers the window as a DMA-BUF with the GPU vendor's modifier, so copying the bytes with the CPU does not work
   (NVIDIA leaves them in block-linear memory): they have to be imported with eglCreateImageKHR and used directly on the
   GPU, without a copy. */
#ifndef ODYSSEY_GLIMPORT_H
#define ODYSSEY_GLIMPORT_H

#include "frame.h"  /* GpuFrame: the compositor's DMA-BUF frame */
#include "glutil.h" /* defines GL_GLEXT_PROTOTYPES before GL/gl.h */

#include <cstdint>
#include <string>
#include <vector>

class GpuImporter {
public:
  /* Requires a current OpenGL context (GLFW window created). */
  bool init(std::string *err = nullptr);
  void destroy();
  bool ok() const { return ok_; }

  /* Returns the texture holding that frame. The compositor's buffers are reused, so each fd is imported only once and
     afterwards only the texture changes. */
  GLuint upload(const GpuFrame &f, std::string *err = nullptr);

  /* Diagnostics. */
  const std::string &method() const { return method_; }
  const std::string &lastError() const { return err_; }
  int imported() const { return static_cast<int>(cache_.size()); }
  /* last texture delivered: used to repeat the frame when no new one arrives */
  GLuint lastTexture() const { return lastTex_; }

private:
  struct Entry {
    int fd = -1;
    uint64_t modifier = 0;
    int stride = 0, w = 0, h = 0;
    void *image = nullptr; /* EGLImageKHR */
    GLuint tex = 0;
  };

  void *createImage(const GpuFrame &f, std::string *err);

  std::vector<Entry> cache_;
  GLuint lastTex_ = 0;
  void *dpy_ = nullptr;  /* EGLDisplay */
  void *createImageFn_ = nullptr;
  void *targetStorageFn_ = nullptr; /* glEGLImageTargetTextureStorageEXT */
  void *target2dFn_ = nullptr;      /* glEGLImageTargetTexture2DOES (alternative) */
  bool ok_ = false;
  std::string method_, err_;
};

/* Quad passes and a program that only samples a texture: used to dump to PNG the real content of an imported texture
   (command line check). */
GLuint glImportBlitProgram();
bool glImportReadback(GLuint srcTex, int w, int h, std::vector<uint8_t> &rgbaTopFirst, std::string *err);

#endif
