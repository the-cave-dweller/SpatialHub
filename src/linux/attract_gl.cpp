/* attract_gl.cpp — (v1.72) see attract_gl.h */
#include "attract_gl.h"

#include "attract.h"

#if defined(HAVE_ATTRACT)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstring>

#if !defined(HAVE_ATTRACT)
struct AttractGl::Impl {};
AttractGl::AttractGl() : d(nullptr) {}
AttractGl::~AttractGl() {}
bool AttractGl::open(wl_display *, wl_surface *, int, int, const std::vector<Cover> &, std::string *err, const Cover *) {
  if (err) *err = "made without EGL";
  return false;
}
bool AttractGl::draw(double, double, std::string *, bool) { return false; }
bool AttractGl::read(std::vector<uint8_t> &, int *, int *) { return false; }
bool AttractGl::setCover(int, const Cover &) { return false; }
bool AttractGl::label(const Cover &) { return false; }
#else

namespace {
const char *const kVert = R"(#version 300 es
precision highp float;
uniform vec2 uScreen;      // pixels
uniform vec3 uCentre;      // from the middle of the screen
uniform vec2 uCard;        // the card, in pixels
uniform vec4 uMore;        // what the quad adds on each side: left, top, right, bottom
uniform float uYaw, uPitch, uMirror, uFar;
out vec2 vAt;              // from the card's middle, in pixels
out vec2 vScreen;
const vec2 kCorner[4] = vec2[4](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(1, 1));
void main() {
  vec2 c = kCorner[gl_VertexID];
  if (uFar <= 0.0) {                       // the background
    vAt = c * uScreen * 0.5;
    vScreen = c;
    gl_Position = vec4(c.x, -c.y, 0.0, 1.0);
    return;
  }
  vec2 q = c * uCard * 0.5 + vec2(c.x < 0.0 ? -uMore.x : uMore.z, c.y < 0.0 ? -uMore.y : uMore.w);
  vAt = q;
  float y = q.y * (uMirror > 0.5 ? -1.0 : 1.0);
  vec3 p = vec3(q.x, y * cos(uPitch), y * sin(uPitch));                      // about its horizontal axis
  p = vec3(p.x * cos(uYaw) - p.z * sin(uYaw), p.y, p.x * sin(uYaw) + p.z * cos(uYaw)) + uCentre;   // and its vertical one
  vScreen = vec2(0.0);
  gl_Position = vec4(p.x * 2.0 / uScreen.x, -p.y * 2.0 / uScreen.y, 0.0, (uFar - p.z) / uFar);
}
)";
const char *const kFrag = R"(#version 300 es
precision highp float;
in vec2 vAt;
in vec2 vScreen;
out vec4 o;
uniform int uWhat;         // 0 background, 1 card, 2 its reflection, 3 text, 4 launcher floor, 5 launcher sleeve, 6 launcher reflection
uniform sampler2D uTex;
uniform vec2 uCard, uScreen;
uniform vec3 uGlow, uAccent;
uniform float uLight, uAlpha, uTime, uFront;
float box(vec2 p, vec2 b, float r) { vec2 q = abs(p) - b + r; return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r; }
float noise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
void main() {
  if (uWhat == 4) {
    vec2 p = vScreen;
    // Diffuse light behind the covers and a shallow pool at the foot of the artwork.
    float wall = max(0.0, 1.0 - dot(p * vec2(0.71, 0.89), p * vec2(0.71, 0.89)));
    vec2 pool = vec2(p.x * 1.18, (p.y - 0.39 + 0.16 * p.x * p.x) * 4.6);
    vec3 c = vec3(0.021, 0.025, 0.032) + uAccent * (0.023 + 0.085 * wall * wall);
    c += mix(uAccent, uGlow, 0.65) * 0.28 * exp(-dot(pool, pool));
    c += (noise(gl_FragCoord.xy) - 0.5) / 255.0;
    o = vec4(c * uAlpha, uAlpha);
    return;
  }
  if (uWhat == 0) {
    vec2 p = vScreen;                      // -1 to 1, y downwards
    vec3 c = mix(vec3(0.010, 0.012, 0.030), vec3(0.026, 0.022, 0.070), smoothstep(1.2, -0.4, length(p * vec2(0.7, 1.0))));
    float floorY = p.y - 0.60;
    c += uGlow * 0.55 * exp(-pow(p.x * 0.95, 2.0) * 1.6) * exp(-pow(floorY * 3.4, 2.0));       // the light on the floor
    c += uGlow * 0.16 * exp(-dot(p * vec2(0.9, 1.5), p * vec2(0.9, 1.5)) * 1.1);               // and behind the middle one
    c += vec3(0.05, 0.02, 0.12) * exp(-pow(p.x + 0.75 * sin(uTime * 0.11), 2.0) * 2.0) * exp(-pow(p.y + 0.25, 2.0) * 2.0);
    c *= 1.0 - 0.45 * smoothstep(0.7, 1.6, length(p));
    c += (noise(gl_FragCoord.xy) - 0.5) / 255.0;
    o = vec4(max(c, 0.0) * uAlpha, uAlpha);
    return;
  }
  if (uWhat == 3) {
    o = texture(uTex, clamp(vAt / uCard + 0.5, 0.0, 1.0)) * uAlpha;
    return;
  }
  float r = uCard.x * 0.030;
  float s = box(vAt, uCard * 0.5, r), px = max(fwidth(s), 1e-4);
  float in_ = clamp(0.5 - s / px, 0.0, 1.0);
  vec2 uv = clamp(vAt / uCard + 0.5, 0.0, 1.0);
  bool mirror = uWhat == 2 || uWhat == 6;
  vec3 c = texture(uTex, uv, mirror ? 2.5 : 0.0).rgb;
  if (mirror) {
    float down = 1.0 - uv.y;               // the mirror's nearest edge is the card's bottom
    float a = in_ * 0.30 * exp(-down * 4.2) * uAlpha;
    if (uWhat == 6) a *= 1.30 * (1.0 - smoothstep(0.06, 0.46, down));
    o = vec4(c * uLight * a, a);
    return;
  }
  float sweep = fract(uTime * 0.085) * 3.2 - 1.1;
  float offset = (uv.x * 0.8 + uv.y * 0.35 - sweep) * 7.0;
  float band = exp(-offset * offset);
  if (uWhat == 5) {
    // Keep the bright lip thin, with a short falloff outside the artwork.
    float edge = clamp(1.3 - abs(s / px), 0.0, 1.0);
    vec3 lip = mix(uGlow, vec3(1.0), 0.28);
    float falloff = max(0.0, 1.0 - max(s, 0.0) / max(3.0, uCard.x * 0.04));
    float halo = (1.0 - in_) * falloff * falloff * (0.21 + 0.21 * uFront);
    float a = max(in_, edge) * uAlpha;
    vec3 art = c * uLight + vec3(0.040) * band * uFront;
    vec3 rgb = mix(art, lip * uLight, edge * 0.85) * a;
    o = vec4(rgb + uGlow * uLight * halo * uAlpha, a);
    return;
  }
  c = c * uLight + vec3(0.13) * band * uFront;
  float rim = exp(-pow(s / (uCard.x * 0.0065), 2.0)), halo = exp(-max(s, 0.0) / (uCard.x * 0.055)) * (1.0 - in_);
  vec3 neon = mix(uGlow, vec3(1.0), 0.25 * rim);
  float a = in_ * uAlpha;
  vec3 rgb = c * a + neon * (rim * (0.55 + 0.45 * uFront) + halo * (0.22 + 0.38 * uFront)) * uAlpha * uLight;
  o = vec4(rgb, a);
}
)";
}  // namespace

struct AttractGl::Impl {
  EGLDisplay dpy = EGL_NO_DISPLAY;
  EGLContext ctx = EGL_NO_CONTEXT;
  EGLSurface surf = EGL_NO_SURFACE;
  wl_egl_window *win = nullptr;
  int w = 0, h = 0;
  GLuint prog = 0, vao = 0;
  struct Tex {
    GLuint id = 0;
    float glow[3] = {0.3f, 0.5f, 1.0f};
    bool inGrid = false;
    attract::Pose grid;
  };
  std::vector<Tex> tex;
  GLuint caption = 0;   /* (v1.81) and its size */
  int capW = 0, capH = 0;
  GLuint label = 0;     /* (1.98) the name of the carousel's front cover */
  int labW = 0, labH = 0;
  GLint at(const char *n) const { return glGetUniformLocation(prog, n); }
  GLint uScreen = -1, uCentre = -1, uCard = -1, uMore = -1, uYaw = -1, uPitch = -1, uMirror = -1, uFar = -1, uWhat = -1, uGlow = -1, uLight = -1, uAlpha = -1, uTime = -1, uFront = -1, uAccent = -1;
  ~Impl() {
    if (dpy != EGL_NO_DISPLAY) {
      if (ctx != EGL_NO_CONTEXT && surf != EGL_NO_SURFACE && eglMakeCurrent(dpy, surf, surf, ctx)) {
        for (Tex &t : tex) glDeleteTextures(1, &t.id);
        if (caption) glDeleteTextures(1, &caption);
        if (label) glDeleteTextures(1, &label);
        if (vao) glDeleteVertexArrays(1, &vao);
        if (prog) glDeleteProgram(prog);
      }
      eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      if (surf != EGL_NO_SURFACE) eglDestroySurface(dpy, surf);
      if (ctx != EGL_NO_CONTEXT) eglDestroyContext(dpy, ctx);
    }
    if (win) wl_egl_window_destroy(win);
    /* the EGL display stays open: it is the connection's, and it is asked for again the next time */
  }
};

AttractGl::AttractGl() : d(new Impl) {}
AttractGl::~AttractGl() { delete d; }

bool AttractGl::open(wl_display *dpy, wl_surface *surf, int w, int h, const std::vector<Cover> &covers, std::string *err, const Cover *caption) {
  auto fails = [&](const char *m) { return (err && (*err = m, true)), false; };
  Impl &s = *d;
  s.w = w, s.h = h;
  s.dpy = eglGetPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, dpy, nullptr);
  if (s.dpy == EGL_NO_DISPLAY || !eglInitialize(s.dpy, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_ES_API)) return fails("EGL does not start");
  const EGLint want[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
  EGLConfig cfg = nullptr;
  EGLint n = 0;
  if (!eglChooseConfig(s.dpy, want, &cfg, 1, &n) || n < 1) return fails("no EGL configuration with transparency");
  const EGLint es3[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE};
  s.ctx = eglCreateContext(s.dpy, cfg, EGL_NO_CONTEXT, es3);
  s.win = wl_egl_window_create(surf, w, h);
  if (s.ctx == EGL_NO_CONTEXT || !s.win) return fails("no OpenGL ES 3 context");
  s.surf = eglCreateWindowSurface(s.dpy, cfg, (EGLNativeWindowType)s.win, nullptr);
  if (s.surf == EGL_NO_SURFACE || !eglMakeCurrent(s.dpy, s.surf, s.surf, s.ctx)) return fails("the surface cannot be drawn on");
  eglSwapInterval(s.dpy, 0);   /* the compositor's frame callback sets the pace */
  auto shader = [&](GLenum kind, const char *src) {
    const GLuint id = glCreateShader(kind);
    glShaderSource(id, 1, &src, nullptr);
    glCompileShader(id);
    GLint ok = 0;
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[400] = "";
      glGetShaderInfoLog(id, sizeof log, nullptr, log);
      if (err) *err = log;
    }
    return id;
  };
  s.prog = glCreateProgram();
  const GLuint v = shader(GL_VERTEX_SHADER, kVert), f = shader(GL_FRAGMENT_SHADER, kFrag);
  glAttachShader(s.prog, v), glAttachShader(s.prog, f);
  glLinkProgram(s.prog);
  glDeleteShader(v), glDeleteShader(f);
  GLint ok = 0;
  glGetProgramiv(s.prog, GL_LINK_STATUS, &ok);
  if (!ok) return (err && err->empty() && (*err = "the shaders do not link", true)), false;
  s.uScreen = s.at("uScreen"), s.uCentre = s.at("uCentre"), s.uCard = s.at("uCard"), s.uMore = s.at("uMore"), s.uYaw = s.at("uYaw"), s.uPitch = s.at("uPitch"), s.uMirror = s.at("uMirror");
  s.uFar = s.at("uFar"), s.uWhat = s.at("uWhat"), s.uGlow = s.at("uGlow"), s.uLight = s.at("uLight"), s.uAlpha = s.at("uAlpha"), s.uTime = s.at("uTime"), s.uFront = s.at("uFront");
  s.uAccent = s.at("uAccent");
  glGenVertexArrays(1, &s.vao);
  for (const Cover &c : covers) {
    if (c.w < 16 || c.h < 16 || c.rgba.size() < (size_t)c.w * c.h * 4u || (int)s.tex.size() >= attract::kMost) continue;
    Impl::Tex t;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, c.w, c.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, c.rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    attract::coverGlow(c.rgba.data(), c.w, c.h, t.glow);
    t.inGrid = c.inGrid;
    t.grid.x = c.x + 0.5 * c.gw - 0.5 * w, t.grid.y = c.y + 0.5 * c.gh - 0.5 * h, t.grid.h = c.gh;
    s.tex.push_back(t);
  }
  if (caption && caption->w > 0 && caption->h > 0 && caption->rgba.size() >= (size_t)caption->w * caption->h * 4u) {
    glGenTextures(1, &s.caption);
    glBindTexture(GL_TEXTURE_2D, s.caption);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, caption->w, caption->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, caption->rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    s.capW = caption->w, s.capH = caption->h;
    if (s.tex.size() > 1) return fails("more than one cover with a caption");
  } else if ((int)s.tex.size() < attract::kLeast) {
    return fails("too few covers");
  }
  return true;
}

bool AttractGl::draw(double amount, double t, std::string *err, bool show) {
  Impl &s = *d;
  if (!s.prog || !eglMakeCurrent(s.dpy, s.surf, s.surf, s.ctx)) return (err && (*err = "no context", true)), false;
  const int n = (int)s.tex.size();
  const double turned = s.caption ? 0.0 : steered_ ? turned_ : attract::turn(t);
  const attract::Playing now = attract::playing(s.h, s.capW, n > 0, t);
  glViewport(0, 0, s.w, s.h);
  glDisable(GL_DEPTH_TEST), glDisable(GL_CULL_FACE);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(s.prog);
  glBindVertexArray(s.vao);
  glUniform2f(s.uScreen, (float)s.w, (float)s.h);
  glUniform1f(s.uTime, (float)std::fmod(t, 4096.0));
  /* the light of the one in the middle, passing from one to the next */
  float light[3] = {0.0f, 0.0f, 0.0f};
  for (int k = 0; k < n; k++) {
    const double near = std::max(0.0, 1.0 - std::fabs(attract::away(k, turned, n)));
    for (int c = 0; c < 3; c++) light[c] += (float)near * s.tex[(size_t)k].glow[c];
  }
  if (s.caption && n == 0) light[0] = 0.28f, light[1] = 0.46f, light[2] = 1.0f;   /* without a cover, the program's blue */
  const bool launcher = steered_ && !s.caption;
  if (launcher) glUniform3fv(s.uAccent, 1, accent_);
  glUniform1i(s.uWhat, launcher ? 4 : 0);
  glUniform1f(s.uFar, 0.0f);
  glUniform3fv(s.uGlow, 1, light);
  glUniform1f(s.uAlpha, (float)attract::smooth(amount * 1.6));
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  /* from the furthest to the nearest */
  std::vector<std::pair<double, int>> order;
  for (int k = 0; k < n; k++) {
    const double dd = s.caption ? 0.0 : attract::away(k, turned, n);
    if (s.caption || std::fabs(dd) <= attract::reach(n, attract::wide(s.w, s.h))) order.push_back({dd, k});
  }
  std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return std::fabs(a.first) > std::fabs(b.first); });
  const double far = attract::kEye * s.h, floorY = 0.295 * s.h;
  glUniform1f(s.uFar, (float)far);
  for (int pass = 2; pass >= 1; pass--)
    for (const auto &it : order) {
      const Impl::Tex &tx = s.tex[(size_t)it.second];
      attract::Pose ring;
      if (launcher) ring = attract::inLauncher(it.first, s.w, s.h, n, t);
      else if (s.caption) ring = now.cover;
      else ring = attract::onRing(it.first, s.w, s.h, n, t);
      attract::Pose from = tx.grid;
      if (!tx.inGrid) from = ring, from.alpha = 0.0, from.z -= 0.5 * s.h, from.y += 0.10 * s.h;
      attract::Pose p = attract::between(from, ring, amount, it.first);
      double pitch = 0.0;
      attract::towardsHead(p, pitch, headX_ * amount, headY_ * amount, s.h);
      attract::keepFront(p, s.h);
      if (p.alpha <= 0.002 || p.z > 0.8 * far) continue;
      const float ch = (float)p.h, cw = ch * 2.0f / 3.0f, glow = launcher ? std::max(3.0f, cw * 0.04f) : cw * 0.22f;
      glUniform1i(s.uWhat, launcher ? pass + 4 : pass);
      glUniform2f(s.uCard, cw, ch);
      glUniform1f(s.uYaw, (float)p.yaw);
      glUniform1f(s.uPitch, (float)(pass == 2 ? -pitch : pitch));
      glUniform1f(s.uLight, (float)p.light);
      glUniform1f(s.uFront, (float)attract::smooth(1.0 - std::fabs(it.first)));
      glUniform3fv(s.uGlow, 1, tx.glow);
      glBindTexture(GL_TEXTURE_2D, tx.id);
      if (pass == 2) {   /* on the floor: the same one upside down under it, fading */
        glUniform1f(s.uMirror, 1.0f);
        glUniform4f(s.uMore, 0.0f, 0.0f, 0.0f, 0.0f);
        glUniform1f(s.uAlpha, (float)(p.alpha * attract::smooth(2.0 * amount - 1.0)));
        // Mirror about this posed sleeve's lower edge so the two share depth even at full head tilt.
        const double floor = launcher ? p.y + 0.5 * p.h * std::cos(pitch) : floorY;
        glUniform3f(s.uCentre, (float)p.x, (float)(2.0 * floor - p.y), (float)p.z);
      } else {
        glUniform1f(s.uMirror, 0.0f);
        glUniform4f(s.uMore, glow, glow, glow, glow);
        glUniform1f(s.uAlpha, (float)p.alpha);
        glUniform3f(s.uCentre, (float)p.x, (float)p.y, (float)p.z);
      }
      glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
  if (s.caption) {   /* (v1.81) what is being played, beside it: it comes in from a little to the right */
    const float in = (float)attract::smooth(2.0 * amount - 1.0);
    glUniform1i(s.uWhat, 3);
    glUniform2f(s.uCard, (float)s.capW, (float)s.capH);
    glUniform4f(s.uMore, 0.0f, 0.0f, 0.0f, 0.0f);
    glUniform1f(s.uYaw, 0.0f), glUniform1f(s.uPitch, 0.0f), glUniform1f(s.uMirror, 0.0f);
    glUniform1f(s.uAlpha, in);
    /* on whole pixels when it is still: the letters stay sharp */
    const double left = std::floor(0.5 * s.w + now.textX - 0.5 * s.capW + 0.5) + 0.5 * s.capW - 0.5 * s.w, top = std::floor(0.5 * s.h + now.textY - 0.5 * s.capH + 0.5) + 0.5 * s.capH - 0.5 * s.h;
    glUniform3f(s.uCentre, (float)(left + (1.0 - in) * 0.03 * s.h), (float)top, 0.0f);
    glBindTexture(GL_TEXTURE_2D, s.caption);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }
  if (s.label && launcher) {   /* (1.98) the carousel's: the name, centred under the front cover */
    glUniform1i(s.uWhat, 3);
    glUniform2f(s.uCard, (float)s.labW, (float)s.labH);
    glUniform4f(s.uMore, 0.0f, 0.0f, 0.0f, 0.0f);
    glUniform1f(s.uYaw, 0.0f), glUniform1f(s.uPitch, 0.0f), glUniform1f(s.uMirror, 0.0f);
    glUniform1f(s.uAlpha, (float)attract::smooth(2.0 * amount - 1.0));
    // Reserve room for a wrapped title and keep its baseline steady as the covers turn.
    const double top = std::min(0.325 * s.h, 0.48 * s.h - s.labH);
    const double cx = std::floor(0.5 * s.w - 0.5 * s.labW + 0.5) + 0.5 * s.labW - 0.5 * s.w, cy = std::floor(0.5 * s.h + top + 0.5) + 0.5 * s.labH - 0.5 * s.h;
    glUniform3f(s.uCentre, (float)cx, (float)cy, 0.0f);
    glBindTexture(GL_TEXTURE_2D, s.label);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }
  if (show && !eglSwapBuffers(s.dpy, s.surf)) return (err && (*err = "eglSwapBuffers", true)), false;
  return true;
}

bool AttractGl::setCover(int k, const Cover &c) {
  Impl &s = *d;
  if (k < 0 || k >= (int)s.tex.size() || c.w < 16 || c.h < 16 || c.rgba.size() < (size_t)c.w * c.h * 4u) return false;
  if (!s.prog || !eglMakeCurrent(s.dpy, s.surf, s.surf, s.ctx)) return false;
  Impl::Tex &t = s.tex[(size_t)k];
  glBindTexture(GL_TEXTURE_2D, t.id);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, c.w, c.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, c.rgba.data());
  glGenerateMipmap(GL_TEXTURE_2D);
  attract::coverGlow(c.rgba.data(), c.w, c.h, t.glow);
  t.inGrid = false;
  return true;
}

bool AttractGl::label(const Cover &c) {
  Impl &s = *d;
  if (!s.prog || !eglMakeCurrent(s.dpy, s.surf, s.surf, s.ctx)) return false;
  if (c.w <= 0 || c.h <= 0 || c.rgba.size() < (size_t)c.w * c.h * 4u) {
    if (s.label) glDeleteTextures(1, &s.label);
    s.label = 0, s.labW = s.labH = 0;
    return true;
  }
  if (!s.label) {
    glGenTextures(1, &s.label);
    glBindTexture(GL_TEXTURE_2D, s.label);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  glBindTexture(GL_TEXTURE_2D, s.label);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, c.w, c.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, c.rgba.data());
  s.labW = c.w, s.labH = c.h;
  return true;
}

bool AttractGl::read(std::vector<uint8_t> &rgba, int *w, int *h) {
  Impl &s = *d;
  if (!s.prog || !eglMakeCurrent(s.dpy, s.surf, s.surf, s.ctx)) return false;
  std::vector<uint8_t> up((size_t)s.w * s.h * 4u);
  glReadPixels(0, 0, s.w, s.h, GL_RGBA, GL_UNSIGNED_BYTE, up.data());
  rgba.resize(up.size());
  for (int y = 0; y < s.h; y++) std::memcpy(rgba.data() + (size_t)y * s.w * 4u, up.data() + (size_t)(s.h - 1 - y) * s.w * 4u, (size_t)s.w * 4u);
  *w = s.w, *h = s.h;
  return true;
}
#endif
