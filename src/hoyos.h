/* hoyos.h — the holes each eye leaves when its half of the image moves.
   When the frame is shifted for the left and the right eye, behind the edge of a near object there is no colour to put:
   Samsung's program fills there (warp.least_hole, warp.hole_edge, inpaint.push/pull). Here the colour is not filled, the
   MAP is, at its destination: each eye gets its own map, already placed where it will fall, so that the weave shader reads
   the right depth there and fetches the object's colour instead of stretching the background over the edge.
   The output is interleaved (R = left eye, G = right eye) because the shader reads both from the same texelFetch: that way
   the cost on the card does not rise compared with reading a single map. */
#pragma once
#include <cstdint>

/* mapa: n x n, one byte per point (255 = nearest). ganMapPx: how much one full unit of the map shifts, in points of the
   map itself (convGain_ x map width). plano: the map value that stays put, in 0..1. rg: output, 2 bytes per point.
   Returns how many points had to be filled between both eyes (so that it can be measured without a display; if hoyos is
   not null, it gets the same number there). */
int rellenarVistas(const uint8_t *mapa, int n, float ganMapPx, float plano, uint8_t *rg, int *hoyos);

/* whether to fill: ODYSSEYVK_HOYOS=0 turns it off (then both channels carry the raw map, which is the behaviour of v0.35
   and earlier) */
bool hoyosActivo();
