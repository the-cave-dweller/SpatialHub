/* weave.h — the panel's real weave: it generates, per column, the view each eye gets.
   It is the same model the Odyssey 3D firmware uses (DimencoWeaving): for each corner of the screen v2 (phase
   coefficients), v3 (tangent of the eye-screen direction) and v4 (phase ramp per channel) are computed, and the GPU's
   interpolator rebuilds the field, which is affine. */
#ifndef ODYSSEY_WEAVE_H
#define ODYSSEY_WEAVE_H

#include "glutil.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

struct EyePose {
  double x = 0.0;        /* cm, screen frame (0 = horizontal centre) */
  double y = 8.3916;     /* cm downwards from the screen's centre */
  double z = 65.1113;    /* cm of distance to the screen */
};

struct WeaveTuning {
  /* slope of the triangular filter between views: going from one view to the other takes 1/slope of the cycle. Samsung's is
     10 (almost a step). On 26 Nov a default of 4 was tried so that, when moving the head, the other eye's image came in
     little by little, and Rodolfo saw a guitar's strings double («duplica cuerdas»); trying live between 10 and 100 %, the
     choice was
     10. In the panel: «Suavizar entre las vistas» (`filtro` in serve.conf). */
  float filterSlope = 10.0f;
  float xtalkFac = 0.0128535f; /* static crosstalk (pre-distortion) */
  float xtalkDyn = 0.0f;       /* crosstalk dependent on the pupil's position */
  float contrast = 1.0f;
  float corrAScale = 1.0f;
  float conv = 0.0f;           /* convergence: horizontal shift of one view */
  float align = 0.0f;          /* global phase offset (cycles) to align with the physical lens */
  float pitch = 1.0f;          /* scale of the phase ramp (effective pitch of the lens) */
  /* Extra phase ramp, in cycles per panel pixel, which is ADDED to the configuration's (`rampa_x` / `rampa_y` in
     serve.conf). It moves only the pitch of the written grid, without touching the offsets between channels: if the written
     pitch does not match the panel lens's, the two patterns beat and thick bands come out all over the image. `pitch` is no
     use for that because it scales the whole lens ramp and loosens the slant (measured, v0.42).
     Keys: `[` and `]` in x, `;` and `'` in y; `8` sets them to zero. */
  float rampaDX = 0.0f;
  float rampaDY = 0.0f;
  /* Layers by depth: how much the relief is stretched on EACH SIDE of the rest plane.
     `ganFondo` rules over what lies behind the screen (it pushes it inwards) and `ganFrente` over what comes out of it. Both
     at 1 is the usual behaviour; raising `ganFondo` moves the background back without touching the foreground, which is what
     the Windows converter does with the bands of `scene_dspr` (near_diff_scale -0.5 · far_diff_scale 1.0) and with the signs
     of `dspr_scale(-)` / `dspr_scale(+)`.
     The official limit per eye (+12.67 points outwards and 9.98 inwards over 3840) is applied AFTER this scaling, so
     however much it is raised it does not leave Samsung's budget. Keys: `j`/`k` the background, `u`/`i` the front, 0.05 at
     a time. */
  float ganFondo = 1.0f;
  float ganFrente = 1.0f;
  /* Push per layer: besides stretching, each band can get a FIXED shift, in panel points, added to the one it already gets
     by its depth. It serves to take a whole band to a given plane (subtitles, windows, the background of the shot) without
     depending on where the rest plane falls. It is the `far_diff_popup -1.0` of the bands of `scene_dspr` and the
     `depth_offset` of the `overlay` layer of `degraph` in the Windows config. Positive = out of the screen. 0 is as it was.
     Keys: `h`/`l` the background and `y`/`o` the front, 0.5 points at a time. */
  float empFondo = 0.0f;
  float empFrente = 0.0f;
  /* Two planes (parallax by sheets, as on the Nintendo 3DS). How much the depth map is squashed towards the only TWO values
     `DepthNet` finds in the frame: 0 leaves the usual continuous depth (what the program starts with and what was there
     until now) and 1 leaves two flat sheets, each with its shift, which are then placed with `j`/`k` (behind), `u`/`i` (in
     front), `h`/`l` and `y`/`o` (fixed push of each sheet). It is not a weave number: it is applied on the map, on the CPU,
     and that is why it does not go in the weave's block nor spend bandwidth. Keys: `g` raises the hardness and `v` lowers
     it, 0.1 at a time. */
  float planos = 0.0f;
  /* Intermediate samples between the two sheets (v0.50). With the two sheets and low hardness the middle stretch is a ramp:
     the gradient between one layer and the other is noticeable. Each sample adds a level half way with its own plateau, so
     the centre looks solid and the step between levels is still smooth (that is why the edge neither breaks nor flickers).
     0 = the usual continuous ramp, 1 = back / middle / front, up to 3. It is not a weave number either: it lives in the
     map. Keys: `n` adds a sample and `m` removes it. */
  int muestras = 0;
  bool capaTocada = false;   /* at least one layer key pressed: the viewer's values rule */
  bool weave = true;
  bool topBottom = false;      /* top and bottom video instead of side by side */
  bool swapLR = false;         /* inverted depth -> toggle */
  /* Single-eye pattern (v0.59): 0 = normal image, 1 = left view white and right view black, 2 = the other way round. It
     serves to measure the pitch against the LENS, not against a Windows photo: with one eye closed, if the written pitch is
     the lens's the open eye sees the whole screen in a single tone; if not, it sees diagonal black/white bands, and the
     wider they are, the closer. Key `b` (goes round 0 -> 1 -> 2 -> 0); `8` turns it off. Only in the Vulkan viewer. */
  int unOjo = 0;
};

/* Corner of the field: the same as Weave::fill but without touching the GL context, so that the Vulkan renderer uses exactly
   the same numbers. */
struct CornerAttrs {
  float v2[2];
  float v3[2];
  float v4[3];
};

struct LensField;
CornerAttrs lensCorner(const LensField &f, const EyePose &e, int W, int H, double ndcX, double ndcY);

/* Analytical model of the lens's field. The lens's are the factory numbers of the unit the program is made with (pitch
   5.415583495 subpixels, slant 0.2892290216, height of the stack 0.2262112749 cm, index 1.52), as lensFromNumbers works them
   out; the phase at the corner, the pixel and the nominal distance were captured from another G90XF (see README).
   (v1.63) The phase at the corner carries 0.568 of a cycle more than what was captured (0.2305, 0.4150 and 0.5996), and ky 0.00003
   cycles per pixel more than the factory numbers give (0.1602204205). Half a cycle: with the field right and that phase, Rodolfo
   saw the left eye's letter with the right one and the other way round (tools/prueba-pantalla.sh letras); before, the field's
   error and the ramps tuned by eye had it turned. The rest, on the panel at 62 to 67 cm, one eye at a time: the ladders (`fase`,
   `zonas`) put the dark's middle one column further, and with the bars the left eye's ghost went away from the top downwards as
   the phase went up, until it was clean everywhere with 0.04 at the top, 0.06 in the middle and 0.08 at the bottom */
struct LensField {
  double kx = 0.5539569287;      /* phase cycles per pixel in x */
  double ky = 0.1602504205;      /* phase cycles per pixel in y (the lens's slope) */
  double c00[3] = {0.79846875, 0.9830390625, 1.167609375}; /* phase at the top left corner */
  double pxPcm = 0.01554;        /* pixel pitch, cm */
  double slant = 0.2892290216;   /* lenticular slope */
  double ezEffRef = 86.45655881; /* effective depth of the stack at the nominal distance */
  double optZ = 65.11129;        /* nominal working distance, cm */
  double fxOverFy = 5.30512527;  /* ratio stack_height/lens_pitch (geometric constant) */
};

/* (v1.63) a lens's four factory numbers, "pitch slant d n" (the pitch in subpixels, the height of the stack in cm, its
   refractive index). False, and F as it was, if they are not understood */
inline bool lensFromNumbers(std::string text, LensField &f) {
  for (char &c : text)
    if (c == ',') c = '.';   /* serve.conf's decimals */
  double pitch = 0.0, slant = 0.0, d = 0.0, n = 0.0;
  if (std::sscanf(text.c_str(), "%lf %lf %lf %lf", &pitch, &slant, &d, &n) != 4) return false;
  if (!(pitch > 3.0 && pitch < 9.0 && std::fabs(slant) < 1.0 && d > 0.05 && d < 1.0 && n > 1.1 && n < 2.0)) return false;
  f.kx = 3.0 / pitch;
  f.ky = f.kx * slant;
  f.slant = slant;
  f.fxOverFy = d / (n * pitch / 3.0 * f.pxPcm);
  f.ezEffRef = f.optZ / std::sqrt(1.0 - 1.0 / (n * n));
  return true;
}

/* (v1.63) the lens of this unit: ODYSSEYVK_LENTE (`lente` in serve.conf) if it is set, and if not the one above. `given`:
   whether it was set and understood */
inline LensField lensOfThisUnit(bool *given = nullptr) {
  LensField f;
  const char *e = std::getenv("ODYSSEYVK_LENTE");
  const bool ok = e && lensFromNumbers(e, f);
  if (given) *given = ok;
  return f;
}

/* What is woven with when there are no correction maps, neither this panel's nor the default ones (calib.h). Map A is a phase (255 = one turn) and its mean is not zero: 23 and 31 in the two units known, so with A=0
   the whole picture would be 0.09 to 0.12 turns off. Measured on the two units, the phase error flat maps leave is 0.028
   and 0.032 turns on average (p95 0.094 and 0.082); the other unit's maps leave 0.037 (0.087). */
constexpr uint8_t kFlatCorrA = 27, kFlatCorrB = 128;

class Weave {
public:
  bool init(std::string *err);
  void destroy();

  void setPanelSize(int w, int h);
  void setEye(const EyePose &e) { eye_ = e; }
  const EyePose &eye() const { return eye_; }
  void setTuning(const WeaveTuning &t) { tune_ = t; }
  /* 3 = lens and scaler ready · 1 or 2 = only one · 0 = none (indicator in the corner). */
  void setHud(int st) { hud_ = st; }
  /* v=0 at the top (0) or v=1 at the top (1, what mpv produces with FLIP_Y=1 and the test pattern). */
  void setSrcFlipY(int f) { srcFlipY_ = f; }
  const WeaveTuning &tuning() const { return tune_; }
  void setField(const LensField &f) { field_ = f; }
  const LensField &field() const { return field_; }

  /* The panel's correction maps (greys). Without files, or with ones that cannot be read, the flat ones (kFlatCorrA and
     kFlatCorrB). Until it is called, A=0 and B=128 (--no-corr). */
  void setCorrectionsFromPng(const std::string &a, const std::string &b);
  bool correctionsLoaded() const { return corrReal_; }

  /* Computes the attributes of the 4 corners for the current eye and uploads the VBO. */
  void refreshCorners();
  CornerAttrs fill(double ndcX, double ndcY) const;

  /* Draws the weave using an SBS texture (left half = the file's left view). */
  void draw(GLuint srcTex);

private:
  GLuint prog_ = 0, vao_ = 0, vbo_ = 0, corrA_ = 0, corrB_ = 0;
  GLint uRes_ = -1, uFS_ = -1, uXTF_ = -1, uXTD_ = -1, uContrast_ = -1, uCAS_ = -1, uConv_ = -1, uAlign_ = -1,
      uPitch_ = -1, uRampaX_ = -1, uRampaY_ = -1, uWeave_ = -1, uSwap_ = -1, uHud_ = -1, uLayout_ = -1, uFlipY_ = -1, uCorrA_ = -1, uCorrB_ = -1, uSrc_ = -1;
  int W_ = 3840, H_ = 2160, hud_ = 0, srcFlipY_ = 1;
  bool corrReal_ = false;
  EyePose eye_{};
  WeaveTuning tune_{};
  LensField field_{};
};

#endif
