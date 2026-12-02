/* barra.h — the player's bar in a split video (side by side).

   With the split video each eye gets one half of the frame stretched to the full width. That is fine for the video, which
   carries two images, but not for what the player paints ON TOP across the window: the progress bar, the buttons, the
   title. That is split in two as well, and each eye sees a different half bar. Rodolfo's complaint with 0.80:
   «la funcion se parte como el video en dos».

   Fix: look at the frame and find the rows where the two halves do NOT match. In a video row the two halves are almost the
   same image (shifted a few points, which is the depth); in a row with the player's bar they look nothing alike (buttons on
   the left in one, on the right in the other; the part of the bar already watched in one and what is left in the other).
   Those rows, at the top and bottom of the screen, are woven in 2D with the WHOLE frame: the bar comes out in one piece and
   where it is seen is where it is clicked. The rest of the screen stays in 3D.

   The detector works on the small copy of the frame the weave already takes out for the converter (518 x 518): per row, the
   average difference between the two halves after searching, piece by piece, the shift that matches them best (up to 12 % of
   each half's width since v0.90: videos with a lot of depth separate their two images up to 6 cm, and with the earlier 3 % a
   very near object was taken for the bar and the strip stayed on). The threshold is set against what the centre rows
   measure, which are video for sure: if they do not match there either, the video is not split and nothing is touched.

   What is seen in those rows is set by the shader (franjaBarra in weave.frag, v0.90): the video goes on, in 2D, soft and
   dimmed, and on top go the player's controls cut out of the frame. */
#ifndef ODYSSEY_BARRA_H
#define ODYSSEY_BARRA_H

#include <cstdint>
#include <vector>

struct Filas2D {
  float arriba = 0.0f;   /* fraction of the height, from the top, that is woven in 2D (0 = nothing) */
  float abajo = 0.0f;    /* the same from the bottom */
};

class DetectorBarra {
 public:
  /* what the last analysis measured, for the log and the test */
  struct Medida {
    float centro = 0.0f;      /* median residue of the centre rows (video for sure) */
    float umbral = 0.0f;      /* from how much a row is taken as painted on top */
    float maxAbajo = 0.0f, maxArriba = 0.0f;   /* the highest residue of each area */
    int filasAbajo = 0, filasArriba = 0;       /* how many rows pass the threshold in each area */
    int fuertesAbajo = 0, fuertesArriba = 0;   /* and how many pass double the threshold */
    bool dividido = true;     /* false: the halves do not match even in the centre (it is not split video) */
  };

  /* `rgba` is the whole frame reduced to w x h (first row at the top); `ahora` in seconds.
     Returns the rows to be woven in 2D right now. It has memory, and setting the strip asks for more than keeping it
     (v0.82):
       - to SET it, two analyses that see it within half a second, each with 4 rows passing the threshold or 2 passing
         double;
       - to KEEP it, 2 rows passing the threshold inside the strip are enough (or one passing double), and it is removed
         0.6 s after not seeing them.
     MEASURED with YouTube's player (session of 25/11, 15:30): when the strip was set only 4 to 6 rows passed the threshold
     (the progress bar; the buttons, with thin strokes, do not reach it), that is just the minimum, and in 30 s the strip was
     removed and set again twice in less than a second (0.3 s and 0.8 s). */
  Filas2D analizar(const uint8_t *rgba, int w, int h, double ahora, Medida *m = nullptr);
  void olvidar();
  Filas2D actual() const { return puesta_; }

 private:
  struct Zona {
    double previa = -1.0;     /* the previous analysis that saw it whole (two are needed to set it) */
    double ultima = -1.0;     /* when it was last seen, even if just enough to keep it */
    float extension = 0.0f;   /* how far it reaches (it keeps the largest while it lasts) */
    bool puesta = false;
  };
  Zona abajo_, arriba_;
  Filas2D puesta_;
};

/* How much the video itself separates its two images (v0.83). It is what decides whether a split video can be watched as it
   is: on this panel the normal video converter never separates more than some 4 mm, and an object the video brings at 4 cm
   is seen double (MEASURED by Rodolfo on 25/11: 2..3 mm normally, almost 4 cm in what is very near). It is measured matching
   blocks of the left image against the right one on the small copy of the frame; the figures are a FRACTION OF THE WIDTH of
   the image (which on screen is the panel's width), positive in front of the screen and negative behind. */
struct Separacion {
  bool valida = false;     /* false: there were no blocks with enough texture that matched */
  float normal = 0.0f;     /* the median: where the scene is */
  float cerca = 0.0f;      /* the nearest: the third block from the top (it forgives two false matches) */
  float lejos = 0.0f;      /* the farthest: the third from the bottom */
  int bloques = 0;         /* how many blocks went into the count */
};
Separacion medirSeparacion(const uint8_t *rgba, int w, int h);

/* Each row's residue (0..255): average difference between the left and right halves with the best shift. Rows not requested
   come out as -1. `cada` > 1 measures one row in every so many in the centre (only the median is needed there). Exposed for
   the test. */
bool sideBySideCentreMatches(const uint8_t *rgba, int width, int height);
std::vector<float> residuoPorFila(const uint8_t *rgba, int w, int h, int cadaCentro = 1);

#endif
