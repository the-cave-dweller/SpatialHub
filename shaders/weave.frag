#version 450
#extension GL_GOOGLE_include_directive : require
/* The Odyssey 3D's weave, a port of the hub's pixel shader (validated in GL).
   A uniform block carries the values of the lens's field at the four corners (TL, TR, BL, BR) and the field is rebuilt per
   pixel: the field is affine, so the corners' bilinear interpolation is exact.

   base  = v2.x*inversesqrt(1+|v3|^2) - 2*v2.y*(corrB-0.5) + corrA
   phase = fract(base + v4[c]*pitch + align - 0.25)
   weight = triangular filter between the right view and the left one                        */
layout(set = 0, binding = 0) uniform sampler2D uSrc;    /* stereo: side by side or top and bottom */
layout(set = 0, binding = 1) uniform sampler2D uCorrA;  /* correction map A (R8) */
layout(set = 0, binding = 2) uniform sampler2D uCorrB;  /* correction map B (R8) */
layout(set = 0, binding = 4) uniform sampler2D uDepth;  /* depth (R8G8: .r left eye, .g right eye, 255 = near).
   Each channel is the same map already put in that eye's destination place and with the hole the shift leaves filled in;
   src/hoyos.cpp does it. With ODYSSEYVK_HOYOS=0 both channels bring the raw map and the result is v0.35's.
   With the fine edges (v0.89, tun10.y) it is the map exactly as the network gives it, in .r, and if tun10.w = 1 it also
   brings in .gba the colour of the image that gave it (the small copy the network saw). */
layout(set = 0, binding = 5) uniform sampler2D uFino;   /* fine edges: the source's depth already refined, at screen size, left done by the refining pass
   (tun4.w = 3) before the weave. It goes in two channels: .r the high 8 bits and .g the low 8 (r + g/255); in .b, how much
   of the object the pixel has by its colour (0 = background, 1 = object, only next to the edges). Only valid with
   tun10.z = 1. */
layout(set = 0, binding = 6) uniform sampler2D uSal;    /* the last estimation's saliency (v1.12), one cell every 8 map points, 1 = the point that weighs
   most when choosing the plane. Only the debug view reads it (tun11.y); without it, it is the spare black image. */

layout(set = 0, binding = 7) uniform sampler2D uPack;     /* (2.0) a screen saver, drawn for each eye, one half each (see scene) */
layout(set = 0, binding = 8) uniform sampler2D uPackNear; /* and how near what is seen of it is */
layout(set = 0, binding = 9) uniform sampler2D uRearWindow;
layout(set = 0, binding = 10) uniform sampler2D uComparisonSource;
layout(set = 0, binding = 11) uniform sampler2D uBackdrop;   /* (3.6.32) Full 3D: the desktop's own window, wallpaper and icons */
layout(set = 0, binding = 12) uniform sampler2D uSeeThrough; /* .r how much of it is seen through the window over it · .g its depth there */
layout(set = 0, binding = 13) uniform sampler2D uBackdropAverage;   /* that desktop without its detail (src/see_split.h) */

layout(set = 0, binding = 3) uniform WeaveParams {
    vec2 v2c[4];   /* v2 field at TL, TR, BL, BR */
    vec2 v3c[4];   /* v3 field at TL, TR, BL, BR */
    vec3 v4c[4];   /* phase ramp per channel at TL, TR, BL, BR (integer subtracted) */
    vec4 res;      /* x, y of the window · z slope of the filter · w static crosstalk */
    vec4 tun1;     /* x dynamic crosstalk · y contrast · z scale of corrA · w convergence */
    vec4 tun2;     /* x phase offset · y lens pitch · z weave active · w swap eyes */
    vec4 tun3;     /* x bottom rows in 2D (fraction of the height, split video) · y layout (0 side by side, 1 top and bottom) · z invert Y · w depth */
    vec4 tun4;     /* 2D/3D converter: x active · y how much each eye shifts · z reference plane ·
                      w 1 = pure copy · 2 = converter on but without a map yet · 3 = refining pass (v0.89) */
    vec4 tun5;     /* fine converter: x jitter of the shift in pixels · y/z limits per eye in pixels (0 = no limit) */
    vec4 tun6;     /* measurement: x jitter of the weave's own phase, in cycles (0 = off) */
    vec4 tun7;     /* layers: x/y scale of what is behind / what is in front (0 or 1 = without scaling) ·
                      z/w fixed shift of that band, in panel points (0 = nothing) */
    vec4 tun8;     /* the map's guided upscaling (v0.62): x active · y colour likeness (RGB 0..1) ·
                      z width of the distance weight in map points · w smooth compression at the
                      limits (v0.64, 1 = on) */
    vec4 tun9;     /* motion parallax (v0.67): x how much the head has moved, in half eye distances
                      (0 = still; it already brings its gain and its limit of +-1) ·
                      subject enhancement (v0.68): y the subject's depth in the map (< 0 = use the
                      rest plane) · z strength (0 = off) · w top rows in 2D (like tun3.x) */
    vec4 tun10;    /* softened split video (v0.83): x = 1 the source brings two images side by side and the
                      converter works only with the left one, stretched to the full width ·
                      y = 1 fine edges (v0.89): the map comes exactly as the network gives it (without
                      spreading per eye) and each eye's view is SEARCHED point by point, see buscaVista ·
                      z = 1 the refined depth is already done in uFino (see profFuente) ·
                      w = 1 the map brings in .gba the colour of the image that gave it (1.5 for a game) · w = 2 (v1.45) and the depth is the
                      game's own, exact: where the colour cannot decide, the map does · w = 3 the game's, as before 1.43 · w = 4
                      (v1.47) the game's, with each point's colour read from the image of NOW */
    vec4 tun11;    /* x = 1: the player bar's rows are shown whole and as they are, as from v0.81 to v0.89
                      (`barra_2d = entera`), instead of the new strip (v0.90) ·
                      y = 1: side-by-side depth comparison, y = 2: compact preview ·
                      z: divider position in comparison, image blend in compact preview ·
                      w (v1.18): the side by side split video is "full" (each image at its size, with black
                      bars above and below): how much each view is enlarged vertically, from 1 to 2 (0 = half,
                      nothing); see aProporcion */
    vec4 tun12;    /* ShaderBeam: x shader mode (-1 output-rate gain, 0 off, 1 CRT beam, 2 simple BFI)
                      · y panel refreshes per CRT refresh (165/60 = 2.75) · z raster phase from 0 to 1 · w gain */
    vec4 tun13;    /* x panel gamma (2.2; (v1.70) negative = a plain power, see hazALineal) · y scan direction (0 none, 1 from top to bottom, 2 from bottom to top, 3
                      from left to right, 4 from right to left) · z: BFI lit flag, CRT modulation minus one, or flat gain · w the
                      debug view: 0 no, 1 + where the bars are at (from 0 to 1) */
    vec4 tun14;    /* (v1.18) the box the player painted over the split video (the thumbnail when hovering the time
                      bar; src/recuadro.h): x0, y0, x1, y1 in the window, from 0 to 1 and with y from the top.
                      Without a box, x1 <= x0 */
    vec4 tun15;    /* (v1.25) ShaderBeam's debug view (haz.h, Zona): x the line (to its left without the beam, to its
                      right with it) · y, z from where to where the bars' band goes · w from which x they are painted
                      (the edge of the hole the panel leaves). All in parts of the screen */
    vec4 tun16;    /* (v1.66) with the window in HDR10 (native_out.frag): xyz, the matrix from sRGB to the panel's colours
                      (panel_colour.h), row by row in tun16, tun17 and tun18 · w how much of it is applied, 0 = nothing */
    vec4 tun17;    /* w = 1 the workshop's three parts (ODYSSEYVK_HDR10=3); over 1, the test's two sides (=4): not converted up to w - 1 */
    vec4 tun18;    /* xyz: the colour matrix's third row (see tun16) · w (2.4.1) up-and-down motion parallax, Full 3D mode only: how much the head has
                      moved DOWN from where it rests, in half eye distances (0 = still); both eyes the same, see vistaV */
    vec4 tun19;    /* Full 3D desktop composition: x = scene (0 none, 9 SBS wallpaper, 13 screen saver),
                      y = ordinary video wallpaper, w = scene opacity ·
                      z: in the depth comparison, how much of the image shows through the map side (0 = only the map) */
    vec4 rearRect[4];   /* desktop rectangles for the left, right, top and bottom strips */
    vec4 rearFront;  /* the window that occludes it: left, top, right, bottom */
    vec4 rearSample[4]; /* strip width, height and row offset in texture UV, plus the rear window's depth */
    vec4 gazeFront;     /* focused desktop window's bounds, or zero */
    vec4 gazeTilt;      /* xy direction, z tinted share, w glass atlas: 1 desktop, 2 also rear app */
    vec4 seeThrough;    /* x correction, y effects split, z low-resolution live video on binding 7, w native desktop height */
    vec4 dragFrom, dragTo;
    vec4 slit;
} P;

layout(location = 0) in vec2 fuv;
layout(location = 0) out vec4 o;
/* (2.0) with Full 3D mode's things or without them: without, the compiler does not get to see them */
layout(constant_id = 0) const bool kScenes = false;

#ifdef SPATIALHUB_FLAT_OUTPUT
#define WEAVE_ENABLED false
#else
#define WEAVE_ENABLED (P.tun2.z != 0.0)
#endif

// The dedicated refinement module always writes the packed depth attachment.
// Keep the general module available for all draws and as a refinement fallback.
#if defined(SPATIALHUB_REFINE_PASS)
#define DRAW_MODE 3.0
#elif defined(SPATIALHUB_FULL_SOURCE_WEAVE) || defined(SPATIALHUB_FLAT_OUTPUT)
#define DRAW_MODE 0.0
#else
#define DRAW_MODE P.tun4.w
#endif

// The full-source pipeline is selected only for a complete image with a refined
// map and no player strips or player box. Both eyes still use the normal search.
#ifdef SPATIALHUB_FULL_SOURCE_WEAVE
#define HAS_REFINED_DEPTH true
#define USE_FINE_CONVERTER true
#define PLAYER_FEATURE(test) false
#else
#define HAS_REFINED_DEPTH (P.tun10.z == 1.0)
#define USE_FINE_CONVERTER (P.tun4.x == 1.0 && P.tun10.y == 1.0)
#define PLAYER_FEATURE(test) (test)
#endif

/* (v1.66) the colour of one eye, in what the window asks for in HDR10. It is done here, with each eye on its own, and not afterwards:
   in the woven image the three channels of a point may belong to different eyes, and any mix of them lights one eye with the other's */
vec3 toPanel(vec3 c)
{
    float k = P.tun16.w;
    if (P.tun17.w == 1.0) {
        float part = fract(gl_FragCoord.x * 5.0 / P.res.x) * 3.0;
        k = part >= 1.0 && part < 2.0 ? k : 0.0;
    } else if (P.tun17.w > 1.0 && gl_FragCoord.x < (P.tun17.w - 1.0) * P.res.x) {
        k = 0.0;
    }
    if (k == 0.0) return c;
    vec3 l = pow(max(c, 0.0), vec3(2.2));
    vec3 m = vec3(dot(P.tun16.xyz, l), dot(P.tun17.xyz, l), dot(P.tun18.xyz, l));
    return pow(max(mix(l, m, k), 0.0), vec3(1.0 / 2.2));
}

/* The source image as the converter (and flat 2D) sees it. Normally it is the whole frame. With tun10.x = 1 the frame
   brings two images side by side (a split video) and here only the left one exists, stretched to the full width: that way
   the normal video converter puts ITS relief, which never goes past this panel's budget, on a video whose own relief
   exceeds it (v0.83). The limit on the right keeps the linear filter from bringing the other image's first column. */
/* (v1.18) The "full" split video (src/proporcion.h): each half brings its image at its size, with black bars above and
   below, and stretched to the full width it is twice as wide as it is. Here the view's point `q` (0..1 on the screen) goes
   to the point of the half it gets with the image enlarged `s` times vertically (what it takes to remove the bars, up to 2)
   and to `s`/2 of the width (whole with s = 2; narrower and with black on the sides if the bars were thin). false = it
   falls outside the image: black */
/* (v1.18) The window's point `w` (and from the top) falls in the player's box (tun14) */
bool enRecuadro(vec2 w)
{
    return PLAYER_FEATURE(P.tun14.z > P.tun14.x && w.x >= P.tun14.x && w.x <= P.tun14.z && w.y >= P.tun14.y && w.y <= P.tun14.w);
}

bool aProporcion(inout vec2 q)
{
    float s = P.tun11.w;
    if (s < 1.0) return true;
    q.y = 0.5 + (q.y - 0.5) / s;
    q.x = 0.5 + (q.x - 0.5) * (2.0 / s);
    return q.x >= 0.0 && q.x <= 1.0;
}

vec3 sourceImage(sampler2D image, vec2 q)
{
    if (PLAYER_FEATURE(P.tun10.x == 1.0)) {
        if (!aProporcion(q)) return vec3(0.0);
        q.x = min(clamp(q.x, 0.0, 1.0) * 0.5, 0.5 - 0.5 / float(textureSize(image, 0).x));
        /* (v1.18) where the player's box fell on the left image, what the right one shows */
        if (enRecuadro(vec2(q.x, P.tun3.z == 1.0 ? 1.0 - q.y : q.y))) q.x += 0.5;
    }
    return texture(image, q).rgb;
}

// Same RG8 encoding as paintSeeThrough. Filtering coverage turns a single pixel of
// wallpaper into a translucent frame. G's top bit marks a changing wallpaper pixel.
#include "see_drag.glsl"
vec2 deskCell(vec2 uv) {
    return seeCellAt(uv, P.dragFrom, P.dragTo, int(P.seeThrough.w));
}
bool bareDesk(vec2 m) { return m.r > 0.5 / 255.0 && m.r < 1.5 / 255.0; }
float deskDepth(vec2 m) { return m.g > 0.5 ? m.g - 128.0 / 255.0 : m.g; }
float deskShare(vec2 m) { return m.r >= 2.5 / 255.0 && !glassCode(m.r) ? m.r : 0.0; }

/* (3.6.32) With effects on, the source comes without the detail of the desktop that is seen through the windows
   (src/see_split.h): here it is put back, in its place. surfaceColour puts it at its depth */
vec3 withDesktop(vec3 c, vec2 q)
{
    if (!kScenes || P.seeThrough.y == 0.0) return c;
    if (P.tun3.z == 1.0) q.y = 1.0 - q.y;
    vec2 m = deskCell(q);
    float part = m.g > 0.5 ? 0.0 : deskShare(m);
    if (part < 0.006) return c;
    return clamp(c + part * (textureLod(uBackdrop, q, 0.0).rgb - textureLod(uBackdropAverage, q, 0.0).rgb), 0.0, 1.0);
}
vec3 fuente(vec2 q)
{
    return withDesktop(sourceImage(uSrc, q), q);
}

vec3 depthComparisonSource(vec2 q)
{
    if (P.tun3.z == 1.0) q.y = 1.0 - q.y;
    return sourceImage(uComparisonSource, q);
}

/* One half of the stereo. fuv.y=0 is the top of the screen. */
vec3 srcHalf(vec2 uv, float which)
{
    if (P.tun3.y == 0.0 && !aProporcion(uv)) return vec3(0.0);   /* (v1.18) the full split one, at its proportion */
    vec2 s = (P.tun3.y == 0.0) ? vec2(which + uv.x * 0.5, uv.y)     /* side by side: 0=left, 0.5=right */
                               : vec2(uv.x, which + uv.y * 0.5);     /* top and bottom: 0=bottom, 0.5=top */
    /* (v1.18) where the player's box fell on this half, what the other one shows */
    if (P.tun3.y == 0.0 && enRecuadro(s)) s.x += (s.x < 0.5) ? 0.5 : -0.5;
    if (P.tun3.z == 1.0)
        s.y = 1.0 - s.y;
    return texture(uSrc, s).rgb;
}

/* --- depth map: cubic interpolation with the slope of its own basis ---------- The map arrives at 518 x 518 and the screen
   is 3840, that is one map point covers almost 8 pixels. With the usual linear filter the relief comes out broken -- the
   map's points are noticed as steps -- and the slope, measured one point away, jumps suddenly: that is where the edge was
   trimmed and objects' borders got lost. With Catmull-Rom's cubic basis (which goes through the points) the surface comes
   out continuous, and the slope comes from that same basis's derivative: the map's 16 reads are done only once. */
vec4 crBase(float t) {
    float t2 = t * t, t3 = t2 * t;
    return 0.5 * vec4(-t3 + 2.0 * t2 - t, 3.0 * t3 - 5.0 * t2 + 2.0, -3.0 * t3 + 4.0 * t2 + t, t3 - t2);
}
vec4 crDeriv(float t) {
    float t2 = t * t;
    return 0.5 * vec4(-3.0 * t2 + 4.0 * t - 1.0, 9.0 * t2 - 10.0 * t, -9.0 * t2 + 8.0 * t + 1.0, 3.0 * t2 - 2.0 * t);
}
/* returns in .x/.y the left eye's value and how much it changes per map point horizontally, and in .z/.w the same for the
   right eye. Both channels come in the same texture, so the map's 16 reads are not doubled: each read brings both values. */
vec4 mapaCubico(vec2 uv) {
    ivec2 tam = textureSize(uDepth, 0);
    vec2 p = uv * vec2(tam) - 0.5;
    ivec2 i = ivec2(floor(p));
    vec2 f = p - vec2(i);
    vec4 ax = crBase(f.x), ex = crDeriv(f.x), ay = crBase(f.y);
    vec4 v = vec4(0.0);
    for (int r = 0; r < 4; r++) {
        int y = clamp(i.y + r - 1, 0, tam.y - 1);
        for (int c = 0; c < 4; c++) {
            int x = clamp(i.x + c - 1, 0, tam.x - 1);
            vec2 d = texelFetch(uDepth, ivec2(x, y), 0).rg;
            if (kScenes && P.gazeFront.z > 0.0) d.y = d.x;
            v.x += ay[r] * ax[c] * d.x;
            v.y += ay[r] * ex[c] * d.x;
            v.z += ay[r] * ax[c] * d.y;
            v.w += ay[r] * ex[c] * d.y;
        }
    }
    return v;
}

/* --- the map's guided upscaling (v0.62, the Windows converter's `jbu`) ----------------- The map arrives at 518 x 518 and
   is stretched to 3840 x 2160 (7.4 x 4.2 px per point). With the cubic an object's edge is left as a staircase of ~4 rows
   and, in the transition strip, the shift changes little by little and stretches the colour horizontally: the comb on the
   microphone's edges Rodolfo saw (25 Nov). Here each pixel looks at the 3 x 3 map points around it and weighs them by
   distance and by how much the colour THAT point is going to show (the image in its place minus its shift) resembles the
   colour the pixel is going to show (with the cubic's coarse shift). That way the map's edge falls exactly on the image's
   edge. Simulated beforehand with the real 3840 x 2160 frame and its map (scratchpad sim_jbu.py): the microphone's border
   no longer comes out stepped. */
/* --- smooth compression at the limits (v0.64, Windows's dspr.compress) ------------------ Read from the NV assembly in the
   Hub's cache (glfx/binary/dspr.compress.bin): away from the centre, s' = c + (s - c) / (1 + |s - c| k), with k per side.
   Here the centre is the rest plane (s = 0, slope 1: the subject is not deformed) and k comes from asking that the farthest
   possible point of each side fall exactly on the limit. Before, it was a clamp: with "3D Output" at 50 it squashed 23.8 %
   of the image against the limit on average (56 % in the worst of 22 real frames), and all that was left on ONE plane: the
   difference between background and farther background, or between front and nearer front, was lost. Compressed, each depth
   keeps its place. `smaxF`/`smaxB` = the largest possible shift in front/behind. */
float compSuave(float s, float arriba, float abajo, float smaxF, float smaxB) {
    if (P.tun8.w != 1.0)
        return s;
    if (s > 0.0) {
        float k = smaxF > arriba ? (1.0 / arriba - 1.0 / smaxF) : 0.0;
        return s / (1.0 + s * k);
    }
    float k = smaxB > abajo ? (1.0 / abajo - 1.0 / smaxB) : 0.0;
    return s / (1.0 - s * k);
}
float desplazGuia(float d, float gF, float gN) {
    float s = (d - P.tun4.z) * P.tun4.y * (d < P.tun4.z ? gF : gN);
    float arriba = P.tun5.y > 0.0 ? P.tun5.y / P.res.x : 1.0;
    float abajo = P.tun5.z > 0.0 ? P.tun5.z / P.res.x : 1.0;
    float smaxF = max(0.0, 1.0 - P.tun4.z) * P.tun4.y * gN;
    float smaxB = max(0.0, P.tun4.z) * P.tun4.y * gF;
    return clamp(compSuave(s, arriba, abajo, smaxF, smaxB), -abajo, arriba);
}
/* ---- fine edges (v0.89) --------------------------------------------------------------------- Until v0.88 the map was
   spread per eye on the CPU, at its size (518 points: one every 7.4 screen pixels), and the shader read each eye's pixel's
   depth from there. A near object's edge was then placed with the MAP's precision, different in each eye. MEASURED with a
   scene of known edge: next to the edge, a strip of 10..12 pixels (1.6..1.9 mm) wrong in each eye (the object's border
   repeated in one, eaten in the other), which with the head tilted reached 30..36 pixels (4.7..5.6 mm). It is the "ghost of
   1 to 1.5 mm next to some planes when moving the head" Rodolfo saw.

   Now the map arrives as it is (it is the SOURCE image's depth) and for each pixel of each eye the source point that falls
   there is searched, like somebody looking at a relief from one side: it advances from the nearest towards the background
   until it hits the surface, and whatever is in front wins. That way each eye's edge is the image's same edge, shifted what
   it should be, and the two eyes agree. Where an object, on shifting, uncovers background the image does not bring, it is
   filled with the background next to it seen mirrored (not with the object's border repeated nor stretching a streak). */

/* The complete shift a map depth `d` gets: the relief, the fixed push per layer and the limits per eye with their smooth
   compression. It is the "height" of the relief being traversed. */
float desplazTotal(float d, float gF, float gN) {
    float s = (d - P.tun4.z) * P.tun4.y * (d < P.tun4.z ? gF : gN);
    if (P.tun7.z != 0.0 || P.tun7.w != 0.0) {
        float banda = 0.5 + 0.5 * smoothstep(-1.5, 1.5, s * P.res.x);
        s += mix(P.tun7.z, P.tun7.w, banda) / P.res.x;
    }
    if (P.tun5.y > 0.0 || P.tun5.z > 0.0) {
        float arriba = P.tun5.y > 0.0 ? P.tun5.y / P.res.x : 1.0;
        float abajo = P.tun5.z > 0.0 ? P.tun5.z / P.res.x : 1.0;
        float smaxF = max(0.0, 1.0 - P.tun4.z) * P.tun4.y * gN;
        float smaxB = max(0.0, P.tun4.z) * P.tun4.y * gF;
        s = clamp(compSuave(s, arriba, abajo, smaxF, smaxB), -abajo, arriba);
    }
    return s;
}

/* The source's colour at `uv` (screen coordinates: it takes care of the top row) and its average over a square of some `r`
   screen pixels around (four reads in a cross). The average gets grain and fine texture out of the way, which is what
   confuses when comparing colours point by point, and does not move the edge: the midpoint of a blurred edge still falls
   where it was. */
vec3 colorFuente(vec2 uv) {
    vec2 q = uv;
    if (P.tun3.z == 1.0)
        q.y = 1.0 - q.y;
    return fuente(q);
}
vec3 colorMedio(vec2 uv, vec2 r) {
    vec2 t = r / P.res.xy;
    return 0.25 * (colorFuente(uv + vec2(-t.x, -t.y)) + colorFuente(uv + vec2(t.x, -t.y)) +
                   colorFuente(uv + vec2(-t.x, t.y)) + colorFuente(uv + vec2(t.x, t.y)));
}

/* The source's depth at `uv`, with the edge in its place.

   The map arrives at 518 x 518: one point every 7.4 x 4.2 pixels, and at an object's edge the network (and the filter that
   cleans it) leave a ramp of two or three points, that is 15 to 22 pixels of transition centred MORE OR LESS on the image's
   edge (MEASURED in 8 real frames, 741 edges, without the dilation: median at 1.9 pixels from the colour's edge, 80 %
   between -0.9 and +6.1). Shifted as it is, that ramp stretches the object's border and the background next to it like
   rubber, and what ends up misplaced is seen double when comparing the two eyes.

   Here, where the map jumps (more than ~2 pixels of shift between two neighbouring points), the ramp is changed for a step:
   each pixel stays either with the background or with the object, and ITS COLOUR decides. The 4 x 4 map points around are
   looked at; each one votes for its side (those in the middle of the ramp hardly vote: they are neither one thing nor the
   other) with more strength the nearer it is and the more the image's colour there resembles the pixel's. That way the step
   falls on the IMAGE's edge, pixel by pixel, and on each side that side's flat value is left. Where colour cannot tell
   (background and object of the same tone) the ramp's half decides, as there it does not matter. On flat areas and gentle
   slopes nothing changes: the usual interpolation comes out. */
vec2 afinar(vec2 uv, float gF, float gN) {
    vec2 tam = vec2(textureSize(uDepth, 0));
    vec2 p = uv * tam - 0.5;
    vec2 base = floor(p);
    vec2 f = p - base;
    /* 16 points with 4 reads: each one brings a 2 x 2 square (w = top left, z = top right, x = bottom left, y = bottom
       right) */
    vec4 g00 = textureGather(uDepth, (base + vec2(0.0, 0.0)) / tam, 0);
    vec4 g10 = textureGather(uDepth, (base + vec2(2.0, 0.0)) / tam, 0);
    vec4 g01 = textureGather(uDepth, (base + vec2(0.0, 2.0)) / tam, 0);
    vec4 g11 = textureGather(uDepth, (base + vec2(2.0, 2.0)) / tam, 0);
    float D[16];
    D[0] = g00.w;  D[1] = g00.z;  D[2] = g10.w;  D[3] = g10.z;
    D[4] = g00.x;  D[5] = g00.y;  D[6] = g10.x;  D[7] = g10.y;
    D[8] = g01.w;  D[9] = g01.z;  D[10] = g11.w; D[11] = g11.z;
    D[12] = g01.x; D[13] = g01.y; D[14] = g11.x; D[15] = g11.y;
    float bil = mix(mix(D[5], D[6], f.x), mix(D[9], D[10], f.x), f.y);
    // A shallow step between desktop windows is still a hard boundary.
    // Mixing it can pull a pixel of a neighbouring icon into the frame.
    // Keep smooth sampling within a window, including embedded videos.
    if (P.tun10.w == 5.0 && P.gazeFront.z > 0.0 &&
        (D[5] != D[6] || D[5] != D[9] || D[5] != D[10])) {
        vec4 owners = textureGather(uDepth, uv, 1);
        if (any(notEqual(owners, owners.xxxx))) {
            float own = D[(f.y < 0.5 ? 4 : 8) + (f.x < 0.5 ? 1 : 2)];
            float lo = min(min(D[5], D[6]), min(D[9], D[10]));
            float hi = max(max(D[5], D[6]), max(D[9], D[10]));
            return vec2(own, step(0.5 * (lo + hi), own));
        }
    }
#ifdef SPATIALHUB_REFINE_PASS
    // For positive gains and ordered pushes, the piecewise linear shift, layer
    // blend, compression s/(1+k*abs(s)) and clamp are all monotone. The two
    // endpoints then bound all 16 shifts. With reversed pushes only use this
    // shortcut for at most two consecutive UNORM8 levels (no interior sample).
    vec4 low = min(min(g00, g10), min(g01, g11)), high = max(max(g00, g10), max(g01, g11));
    float dMin = min(min(low.x, low.y), min(low.z, low.w));
    float dMax = max(max(high.x, high.y), max(high.z, high.w));
    if (dMin == dMax) return vec2(bil, 0.0);
    bool adjacent = dMax - dMin < 1.5 / 255.0;
    if (adjacent || (P.tun4.y >= 0.0 && P.tun7.w >= P.tun7.z)) {
        float span = abs(desplazTotal(dMax, gF, gN) * P.res.x - desplazTotal(dMin, gF, gN) * P.res.x);
        // Keep the full calculation close to the threshold for interior values.
        if (span <= (adjacent ? 2.0 : 1.999)) return vec2(bil, 0.0);
    }
#endif
    float H[16];
    float lo = 1e9, hi = -1e9, dlo = 1.0, dhi = 0.0;
    for (int i = 0; i < 16; i++) {
        H[i] = desplazTotal(D[i], gF, gN) * P.res.x;      /* in screen pixels */
        lo = min(lo, H[i]);
        hi = max(hi, H[i]);
        dlo = min(dlo, D[i]);
        dhi = max(dhi, D[i]);
    }
#ifdef SPATIALHUB_REFINE_PASS
    // Every distance weight is in [0, 1]. No weighted pair can cross the cut
    // threshold when the entire neighborhood spans at most two pixels of shift.
    if (hi - lo <= 2.0)
        return vec2(bil, 0.0);
#endif
    /* The largest jump between two neighbouring map points, counting less those far from the pixel (at two points they no
       longer count): that way the edge zone starts and ends little by little, without a grid. */
    float salto = 0.0;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 3; c++) {
            vec2 e1 = vec2(float(c) - 0.5, float(r) - 1.0) - f;          /* sideways pair */
            vec2 e2 = vec2(float(r) - 1.0, float(c) - 0.5) - f;          /* up-down pair */
            salto = max(salto, abs(H[r * 4 + c + 1] - H[r * 4 + c]) * (1.0 - smoothstep(1.2, 2.0, length(e1))));
            salto = max(salto, abs(H[(c + 1) * 4 + r] - H[c * 4 + r]) * (1.0 - smoothstep(1.2, 2.0, length(e2))));
        }
    }
    float zona = smoothstep(2.0, 3.0, salto);
    /* (2.0) Full 3D mode: the map is painted with the windows' rectangles, so its edge is already where the window's is and there is nothing
       to look for in the colour: the nearest point of the map, and between points only where it is smooth (a video's relief) */
    if (P.tun10.w == 5.0) {
        float own = D[(f.y < 0.5 ? 4 : 8) + (f.x < 0.5 ? 1 : 2)];
        float jump = step(0.5, zona);
        float side = hi - lo > 1e-4 ? clamp((desplazTotal(own, gF, gN) * P.res.x - lo) / (hi - lo), 0.0, 1.0) : 0.0;
        return vec2(mix(bil, own, jump), jump * step(0.5, side));
    }
    /* (v1.47) the game's depth with a fast image: no cut (tun10.w goes from 4 to 4.99) */
    if (P.tun10.w > 3.5) zona *= 1.0 - clamp((P.tun10.w - 4.0) / 0.99, 0.0, 1.0);
    if (zona <= 0.0)
        return vec2(bil, 0.0);
    /* Only a NARROW ramp is cut (experimental branch, with the "relief reach"). The threshold above is in pixels of shift,
       and with a reach of x2.88 wide ramps pass it too: the out-of-focus edge of a laptop that in the map goes down over 8
       to 12 points. There the 4 x 4 window does not get to see either side's flat, the value "of each side" is a point of
       the ramp that changes as the window moves, and the cut came out jagged (MEASURED in a row: 62 62 106 111 73 132 132
       89 160, up and down) and the straight edge looked crooked in each eye («las lineas rectas del fantasma se curvearon»,
       Rodolfo, 26 Nov). The pixel's row and column are looked at over 8 points (2 more on each side) and the ramp's width =
       everything it changes / the largest jump between neighbours: an edge of 2 or 3 points gives 2..3.5; an even ramp of
       8, 7. It is cut whole up to 3 and not at all from 4 (with 4..5.5 half of the teeth were left: the laptop's edge, of 5
       points in its lower part). MEASURED at x2.88: 8-level steps 6022 -> 2531 and excess of up-and-down 62.3 -> 13.9; at
       x1, 1117 -> 1105 steps (the real cuts are still there). */
    {
        vec4 hL = textureGather(uDepth, (base + vec2(-2.0, 1.0)) / tam, 0);
        vec4 hR = textureGather(uDepth, (base + vec2(4.0, 1.0)) / tam, 0);
        vec4 vT = textureGather(uDepth, (base + vec2(1.0, -2.0)) / tam, 0);
        vec4 vB = textureGather(uDepth, (base + vec2(1.0, 4.0)) / tam, 0);
        float fila[8] = float[8](mix(hL.w, hL.x, f.y), mix(hL.z, hL.y, f.y), mix(D[4], D[8], f.y), mix(D[5], D[9], f.y),
                                 mix(D[6], D[10], f.y), mix(D[7], D[11], f.y), mix(hR.w, hR.x, f.y), mix(hR.z, hR.y, f.y));
        float col[8] = float[8](mix(vT.w, vT.z, f.x), mix(vT.x, vT.y, f.x), mix(D[1], D[2], f.x), mix(D[5], D[6], f.x),
                                mix(D[9], D[10], f.x), mix(D[13], D[14], f.x), mix(vB.w, vB.z, f.x), mix(vB.x, vB.y, f.x));
        float fLo = 1e9, fHi = -1e9, fSalto = 0.0, cLo = 1e9, cHi = -1e9, cSalto = 0.0;
        float fAntes = 0.0, cAntes = 0.0;
        for (int i = 0; i < 8; i++) {
            float hf = desplazTotal(fila[i], gF, gN) * P.res.x;
            float hc = desplazTotal(col[i], gF, gN) * P.res.x;
            fLo = min(fLo, hf); fHi = max(fHi, hf);
            cLo = min(cLo, hc); cHi = max(cHi, hc);
            if (i > 0) {
                fSalto = max(fSalto, abs(hf - fAntes));
                cSalto = max(cSalto, abs(hc - cAntes));
            }
            fAntes = hf;
            cAntes = hc;
        }
        /* the width in the direction where the map jumps most */
        float ancho = fSalto >= cSalto ? (fHi - fLo) / max(fSalto, 1e-4) : (cHi - cLo) / max(cSalto, 1e-4);
        zona *= 1.0 - smoothstep(3.0, 4.0, ancho);
        if (zona <= 0.0)
            return vec2(bil, 0.0);
    }
    vec2 pxMapa = P.res.xy / tam;                      /* screen pixels per map point */
    vec3 c0 = colorMedio(uv, vec2(1.2));
    float rango = max(hi - lo, 1e-4);
    /* Each side's colour and flat value: the average of ITS map points, weighing by nearness and counting almost only those
       clearly on that side (those in the middle of the ramp are a mix of both and would pull the background towards the
       object and the other way round). */
    vec3 cF = vec3(0.0), cB = vec3(0.0);
    float nF = 0.0, nB = 0.0, sF = 0.0, sB = 0.0;
    vec3 centro[4];                    /* the colour of the four points around the pixel */
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            vec2 q = vec2(float(c) - 1.0, float(r) - 1.0);          /* the point, counted from `base` */
            vec2 e = q - f;
            /* distance weight, which reaches zero exactly where the point leaves the 4 x 4 window */
            float w = exp(-0.3 * dot(e, e)) * (1.0 - smoothstep(1.5, 2.0, abs(e.x))) * (1.0 - smoothstep(1.5, 2.0, abs(e.y)));
            /* That map point's colour. If the map brings it (tun10.w), it is that of the image that gave THAT map: the map
               is renewed some 6 times per second and between one and the next the image keeps moving; with the colours of
               THEN for each side and the pixel of NOW, the edge follows the object even if the map is late (up to one map
               point, 7 pixels). If it does not bring it (a map from a file), it is read from the current image. */
            /* (v1.47) the game's depth (w = 4) is of another frame than the map's colours: it comes one or two frames ahead of
               them (MEASURED in Raji, with the pairing: «taken 2 frames back (0.0945 / 0.1075 / 0.1166)»), and by the time the map
               is on the screen the image has caught up with it. With the colours of THEN, the points of an edge had the depth of
               one moment and the colour of another, and the cut came out with teeth. MEASURED in a simulation with the post
               moving at 300 px/s: wrong points next to the edge 23.5 % with them, 4.3 % with those of now */
            vec3 cq = (P.tun10.w > 0.5 && P.tun10.w < 3.5)
                          ? texelFetch(uDepth, clamp(ivec2(base + q), ivec2(0), ivec2(tam) - 1), 0).gba
                          : colorMedio((base + q + 0.5) / tam, 0.25 * pxMapa);
            if (r >= 1 && r <= 2 && c >= 1 && c <= 2)
                centro[(r - 1) * 2 + (c - 1)] = cq;
            float t = (H[r * 4 + c] - lo) / rango;
            float tf = t * t * t, tb = (1.0 - t) * (1.0 - t) * (1.0 - t);
            tf *= tf;
            tb *= tb;
            cF += w * tf * cq;
            sF += w * tf * D[r * 4 + c];
            nF += w * tf;
            cB += w * tb * cq;
            sB += w * tb * D[r * 4 + c];
            nB += w * tb;
        }
    }
    cF /= max(nF, 1e-6);
    cB /= max(nB, 1e-6);
    /* How much object and how much background the pixel has, by its COLOUR: its place on the line that goes from the
       background's colour to the object's (0 = background, 1 = object). An object's border is not a line: in a video it is
       a mix of several pixels (wider the more out of focus), and this computation says at which point of that mix each
       pixel is. */
    vec3 eje = cF - cB;
    float contraste = dot(eje, eje);
    /* (v1.45) The colour that decides is the average along the edge (ten pixels each way), not the pixel's alone: on a
       dim or patterned border, pixel by pixel, the cut jumped from one row to another and came out with teeth (Rodolfo,
       with Raji's moving posts). MEASURED in a simulation with a half transparent post, the row to row roughness of the
       line: 2.1 -> 1.1 px with the map 8 px late, 0.8 -> 0.4 with none. Along it, so a straight border is not blurred */
    vec2 pxMapaG = P.res.xy / tam;
    vec2 grad = vec2((D[2] + D[6] + D[10] + D[14]) - (D[1] + D[5] + D[9] + D[13]),
                     (D[8] + D[9] + D[10] + D[11]) - (D[4] + D[5] + D[6] + D[7])) / (4.0 * pxMapaG);
    vec3 cTan = c0;
    float gradL = length(grad);
    if (gradL > 1e-6 && (P.tun10.w < 2.5 || P.tun10.w > 3.5)) {
        vec2 paso = vec2(-grad.y, grad.x) / gradL * 2.5 / P.res.xy;
        vec3 acc = c0;
        float tot = 1.0;
        for (int k = 1; k <= 4; k++) {
            float wk = exp(-0.5 * float(k * k) / 7.84);
            acc += wk * (colorFuente(uv + paso * float(k)) + colorFuente(uv - paso * float(k)));
            tot += 2.0 * wk;
        }
        cTan = acc / tot;
    }
    float alfa = clamp(dot(cTan - cB, eje) / max(contraste, 1e-5), 0.0, 1.0);
    /* What the map says on its own (0 = in the background, 1 = in the object, 0.5 = half way up the ramp). Colour rules
       near the map's ramp and stops ruling far from it (at a point and a half): a highlight of the object that resembles
       the background does not take it out of the object, nor does a stain of the background put it in. And if both sides
       are of the same colour, the map rules. */
    float tm = clamp((desplazTotal(bil, gF, gN) * P.res.x - lo) / rango, 0.0, 1.0);
    float lejos = 2.0 * tm - 1.0;
    lejos *= lejos;
    float manda = smoothstep(0.0016, 0.0144, contraste) * (1.0 - lejos * lejos);
    /* The cut: a real step, without intermediate values, along a level line of that mix (the pixel goes with the object as
       soon as it has 3 parts in 10 of it: the object takes its border along, which is preferable to leaving it behind).
       Following a level line of the colour, the cut comes out smooth even if the map comes stepped, and the colour left on
       each side of the cut is the same on all the rows: MEASURED on an out-of-focus shoulder, where the earlier cut (by
       likeness votes) fell half way along the border and jumping from one row to another, and that was seen as a jagged
       line next to the edge. */
    float mezcla = mix(tm, alfa, manda);
    /* With the "relief reach" T > 1 (experimental branch, 26 Nov) the threshold goes down to 0.3 / T: the object takes
       almost all of its border. With 0.3 the border pixels with fewer than 3 parts in 10 of object stayed with the
       background and, on the other side of the hole (now filled with clean background, see rellenoHueco), were seen as a
       thin dark line repeating the outline 15-20 pixels away. What the object takes in excess is almost all background
       colour, and it stays next to the filling, which is background. */
    float umbralCorte = 0.3 / (P.tun5.y > 0.0 ? max(1.0, P.tun5.y / 12.67) : 1.0);
    float duro = mezcla > umbralCorte ? sF / max(nF, 1e-6) : sB / max(nB, 1e-6);
    /* When it is NOT cut, even if the map jumps:
       - If both sides are of the same colour there is no edge to follow, and a cut set by guess in the middle of a drawing
         would look like a tear: the map's smooth ramp is left.
       - If the pixel's colour does not fit what the map believed was here (it is neither that of this place in the image
         that gave the map, nor falls between the background's colour and the object's), the map belongs to ANOTHER image:
         it happens for the fifth of a second after a shot change, until the new map arrives. Cutting there would be
         scattering steps at random over the screen. (A moving object does fit: where the background was there is now object
         colour, or the other way round, and there the cut follows the object.) */
    float fiable = 1.0;
    if (P.tun10.w > 0.5 && P.tun10.w < 3.5) {
        vec3 aqui = mix(mix(centro[0], centro[1], f.x), mix(centro[2], centro[3], f.x), f.y);
        vec3 ahora = colorMedio(uv, 0.5 * pxMapa);       /* the current colour, at the map's scale */
        float igual = 1.0 - smoothstep(0.06, 0.16, length(ahora - aqui));
        float enLinea = 1.0 - smoothstep(0.08, 0.2, length(c0 - (cB + alfa * eje)));
        fiable = max(igual, enLinea);
    }
    float zonaMapa = zona;
    zona *= fiable * smoothstep(0.0016, 0.0144, contraste);
    /* (v1.45) the game's own depth (tun10.w = 2) is exact: where the colour has no say (both sides alike, as a post the game
       fades so that the character can be seen behind), the map's ramp was left smooth, 15 px wide, and it alternated along
       the edge with the stretches that were cut: dents. There the cut is the map's own, through the middle of the ramp */
    float base2 = bil, ladoMapa = 0.0;
    if (P.tun10.w == 2.0) {
        float cercaMapa = tm > 0.5 ? sF / max(nF, 1e-6) : sB / max(nB, 1e-6);
        base2 = mix(bil, cercaMapa, zonaMapa);
        ladoMapa = (tm > 0.5 ? 1.0 : 0.0) * zonaMapa;
    }
    /* the second value is that mix (0 = background, 1 = object): rellenoHueco uses it to know whether a cut splits a sharp
       edge or goes through the middle of a blurred one */
    return vec2(mix(base2, duro, zona), mix(ladoMapa, mezcla, zona));
}

/* The source's refined depth at `uv`. Normally it is already done: the refining pass left it in uFino, one value per screen
   pixel (that way `afinar`, which is expensive, is done ONCE per pixel and not the thirty-odd times each eye's search asks
   for it: MEASURED, 21 ms per frame without the pass against ~1 with it). It is read without interpolating: between one
   pixel and the next there is a clean step, which is what buscaVista needs to know when it has hit an object's side. */
float profFuente(vec2 uv, float gF, float gN) {
    if (HAS_REFINED_DEPTH) {
        ivec2 tam = textureSize(uFino, 0);
        vec4 e = texelFetch(uFino, clamp(ivec2(floor(uv * vec2(tam))), ivec2(0), tam - 1), 0);
        float depth = e.r + e.g / 255.0;
        if (kScenes && P.gazeFront.z > 0.0 && e.a > 0.0) {
            // One plane per window. Bring the corner in the direction of the head forward.
            vec2 pos;
            if (e.a > 0.99) {
                pos = (uv - P.gazeFront.xy - 0.5 * P.gazeFront.zw) / max(P.gazeFront.zw, vec2(0.35));
            } else {
                // Unpack the background pivot from desk3d::windowTilt.
                uint key = uint(e.a * 255.0 + 0.5) - 1u;
                vec2 centre = (vec2(key & 15u, key >> 4u) + 0.5) / vec2(16.0, 15.0);
                pos = 0.60 * (uv - centre);
            }
            depth = clamp(depth + 0.033 * dot(pos, P.gazeTilt.xy), 0.0, 1.0);
        }
        return depth;
    }
    /* Without the refining pass (it does not happen with the converter on and the map ready): the map as it is, bilinear.
       `afinar` used to be called here, and as each eye's search asks for the depth some thirty times, NVIDIA's compiler put
       the whole of `afinar` in each place: with what was added to it on 26 Nov (the ramp's width) the viewer took 18.7 s to
       start without the shader cache, and the first session after installing did not get to open («no inicio», Rodolfo). */
    vec2 tam = vec2(textureSize(uDepth, 0));
    vec2 p = uv * tam - 0.5;
    vec2 b = floor(p), f = p - b;
    vec4 g = textureGather(uDepth, (b + 1.0) / tam, 0);       /* w = (b), z = (b + x), x = (b + y), y = (b + 1) */
    return mix(mix(g.w, g.z, f.x), mix(g.x, g.y, f.x), f.y);
}

/* Vertical motion is measured in screen widths, like depth displacement. Convert it to source rows. */
float vistaV(float vertical) { return vertical * P.res.x / P.res.y; }

vec2 desktopHeadMotion(vec2 pixel, vec2 size, vec2 head) {
    // Let desktop content scroll out of either side without compressing it. Keep the vertical transition near the panels.
    float verticalEdge = min(pixel.y, size.y - pixel.y);
    return vec2(head.x, head.y * smoothstep(0.5, 48.0, verticalEdge));
}

/* An eye's view at uv. Its horizontal position is -1 or +1 plus the shared head motion. The vertical component is
   shared by both eyes. The result contains source offset X, depth (or background shift in a hole), packed hole data,
   and source offset Y. */
vec4 buscaVista(vec2 uv, vec2 view, float gF, float gN) {
    vec2 dir = vec2(view.x, vistaV(view.y));
    float largo = view.y == 0.0 ? abs(view.x) : length(view);
    if (largo < 0.01) {
        return vec4(0.0, profFuente(uv, gF, gN), 0.0, 0.0);
    }
    float arriba = P.tun5.y > 0.0 ? P.tun5.y / P.res.x : 1.0;
    float abajo = P.tun5.z > 0.0 ? P.tun5.z / P.res.x : 1.0;
    float empuje = max(abs(P.tun7.z), abs(P.tun7.w)) / P.res.x;
    float sHi = min(arriba, max(0.0, 1.0 - P.tun4.z) * P.tun4.y * gN + empuje);
    float sLo = -min(abajo, max(0.0, P.tun4.z) * P.tun4.y * gF + empuje);
    float rango = max(sHi - sLo, 1e-6);
    /* one step every two screen pixels: no edge of more than two pixels is skipped */
    int n = int(clamp(ceil(largo * rango * P.res.x * 0.5), 2.0, 26.0));
    float paso = rango / float(n);
    float sA = sHi, hA = desplazTotal(profFuente(uv + dir * sA, gF, gN), gF, gN);
    float sB = sA, hB = hA;
    bool dado = hA >= sA;
    for (int k = 1; k <= n && !dado; k++) {
        sB = sHi - float(k) * paso;
        hB = desplazTotal(profFuente(uv + dir * sB, gF, gN), gF, gN);
        // A diagonal ray can cross a single corner between samples. Include the
        // screen plane explicitly, even when both neighbouring samples are far.
        if (kScenes && P.tun10.w == 5.0 && sA > 0.0 && sB < 0.0 && hB < 0.0 && hA < 0.0) {
            float contact = desplazTotal(profFuente(uv, gF, gN), gF, gN);
            if (contact >= 0.0) {
                sB = 0.0;
                hB = contact;
            }
        }
        // A coarse step can jump past the last visible pixel of a desktop window.
        // Check the previous plane at its projected position before accepting the fall.
        if (kScenes && P.tun10.w == 5.0 && hA >= sB && hA - hB > 0.5 / P.res.x) {
            float contact = desplazTotal(profFuente(uv + dir * hA, gF, gN), gF, gN);
            if (contact >= hA) {
                sB = hA;
                hB = contact;
            }
        }
        if (hB >= sB) {
            dado = true;
        } else {
            sA = sB;
            hA = hB;
        }
    }
    if (!dado) {
        return vec4(dir.x * hB, profFuente(uv + dir * hB, gF, gN), 0.0, dir.y * hB);   /* it should not happen: the background always stops it */
    }
    for (int i = 0; i < 5; i++) {      /* refine between the last free point and the first covered one */
        float sM = 0.5 * (sA + sB);
        float hM = desplazTotal(profFuente(uv + dir * sM, gF, gN), gF, gN);
        if (hM >= sM) {
            sB = sM;
            hB = hM;
        } else {
            sA = sM;
            hA = hM;
        }
    }
    /* If on one side of the point found there is background and on the other the object (a jump of more than 2.5 pixels of
       shift in a stretch of hundredths of a pixel), it has not hit a surface but the object's SIDE: here the object, on
       shifting, uncovered background the image does not bring. It returns where the background next to that edge is (the
       search's last free sample, hundredths of a pixel from the wall), that background's HEIGHT and what part of the hole
       has been covered (almost 0 next to the background, 1 next to the object); the colour is set by rellenoHueco. */
    if (hB - hA > 2.5 / P.res.x) {
        /* and, in the same number, the hole's width in pixels (4 at a time: part + 4 x width) */
        float anchoPx = largo * (hB - hA) * P.res.x;
        return vec4(dir.x * sA, hA, clamp((sB - hA) / (hB - hA), 1e-4, 1.0) + 4.0 * floor(anchoPx + 0.5), dir.y * sA);
    }
    /* a surface: the shift is exactly its height (on flat areas it comes out exact, without the small bias of the search's
       last stretch) */
    float s = clamp(hB, sB, sA);
    return vec4(dir.x * s, profFuente(uv + dir * s, gF, gN), 0.0, dir.y * s);
}

/* Motion parallax (v0.67). Each eye is a camera at position p (left -1, right +1, in half eye distances) and a point with
   shift s is read at q + p s. If the head moves h, the two cameras move with it: p = h -+ 1. What is in front of the screen
   shifts opposite to the head and what is behind with it, as when leaning out of a window. The separation BETWEEN eyes is
   still 2 s: it spends no lens budget and adds no crosstalk; what grows is the stretching at the edges. */
float vistaIzq() { return -1.0 + P.tun9.x; }
float vistaDer() { return 1.0 + P.tun9.x; }
vec3 colorVisto(vec2 uvPantalla, float s, bool izq) {
    vec2 q = uvPantalla;
    if (P.tun3.z == 1.0)
        q.y = 1.0 - q.y;
    return fuente(q + vec2((izq ? vistaIzq() : vistaDer()) * s + P.tun1.w, (P.tun3.z == 1.0 ? -1.0 : 1.0) * vistaV(P.tun18.w) * s));
}
/* (3.6.32) What is seen through a translucent window. The colour read at `at`, on the window's plane, carries the desktop
   of that same point: that share (`part`) is changed for the desktop's point this eye would see there, at the depth it has
   outside the window (`behind`). KWin blends encoded values, so a difference is enough: nothing is divided and no noise
   grows. src/desk_see_through.h makes the map, which is 0 where this does not hold (blur, another window in between). */
struct Seen { float part; vec2 at, behind; };
// A translucent pixel and the adjacent newly exposed strip must project the same
// point for this eye, including tilt-independent vertical translation and relief.
vec2 projectDesktop(vec2 uv, vec2 view, float start, float gF, float gN) {
    vec2 dir = vec2(view.x, vistaV(view.y));
    vec2 q = uv + dir * desplazTotal(start, gF, gN);
    vec2 probe = deskCell(q);
    // In a verified overlap G encodes opacity, never wallpaper depth.
    bool overlap = probe.r < 0.5/255.0 && probe.g > 92.5/255.0 && probe.g < 127.5/255.0;
    return uv + dir * desplazTotal(overlap ? start : deskDepth(probe), gF, gN);
}
vec4 glassTone(vec2 uv, float layer) {
    if (P.gazeTilt.w>0.0) {
        float halfTexel=1.0/float(textureSize(uPackNear,0).y);
        uv.y=(clamp(uv.y,halfTexel,1.0-halfTexel)+layer)*0.5;
    }
    return textureLod(uPackNear,uv,0.0);
}
Seen seenThrough(vec2 at, vec2 view, float gF, float gN, out vec3 soft) {
    soft = vec3(0.0);
    if (!kScenes || P.seeThrough.x + P.seeThrough.y <= 0.0) return Seen(0.0, at, at);
    vec2 m = deskCell(at);
    if (P.gazeTilt.w>1.5 && m.r<0.5/255.0 && m.g>92.5/255.0 && m.g<127.5/255.0) {
        vec4 base=glassTone(at,1.0);
        vec2 dst=fuv+vec2(view.x,vistaV(view.y))*desplazTotal(base.a,gF,gN);
        vec2 mask=deskCell(dst);
        // Never cross into an unverified layer, a control or a menu.
        if (mask.r<0.5/255.0 && mask.g>92.5/255.0 && mask.g<127.5/255.0) {
            vec4 target=glassTone(dst,1.0);
            if (base.a>0.0 && abs(target.a-base.a)<0.002) {
                soft=clamp(target.rgb-base.rgb,-0.12,0.12);
                return Seen(-2.0-(m.g-93.0/255.0)*7.0,at,dst);
            }
        }
        return Seen(0.0,at,at);
    }
    // Negative shares move the blurred background only. Skip sharpening
    // compensation for these pixels and keep the floating gap on the full path.
    float share = glassCode(m.r) ? -float(1 + (int(round(m.r*255.0)) >> 4)) * (8.0/255.0) : deskShare(m);
    if (share == 0.0 || (m.g > 0.5 && P.seeThrough.z == 0.0)) return Seen(0.0, at, at);
    if (share < 0.0) {
        // Skip the reprojection, target checks and second tap on flat glass.
        vec4 tone = glassTone(at,0.0);
        if (tone.a < 0.5/255.0) return Seen(0.0, at, at);
        soft = tone.rgb;
        share *= tone.a;
    }
    vec2 behind = projectDesktop(fuv, view, deskDepth(m), gF, gN);
    vec2 target = deskCell(behind);
    // Restore the pre-effects detail in place if the other end is not safe to move.
    if ((target.g > 0.5 && P.seeThrough.z == 0.0) || target.r < 0.5 / 255.0) behind = at;
    return Seen(share, at, behind);
}
vec3 desktopAt(vec2 q) { return textureLod(uBackdrop, q, 0.0).rgb; }
// The desktop stream contains both Plasma icons and video. Only the changing
// fragments use the smaller image, with normalized coordinates in both axes.
vec3 desktopColour(vec2 q, vec2 m) {
    return m.g > 0.5 && P.seeThrough.z > 0.0 ? textureLod(uPack, q, 0.0).rgb : desktopAt(q);
}
bool videoWallpaperBorder(vec2 uv, vec4 hit) {
    if (hit.z > 0.0 || (P.seeThrough.x <= 0.0 && hit.y <= 0.030)) return false;
    vec2 q = uv + hit.xw;
    // At 4K the desktop map is coarser than the captured color. Include its outward-rounded edge.
    vec2 t = 1.5 / vec2(min(textureSize(uSrc, 0), textureSize(uDepth, 0)));
    vec4 nearby = vec4(textureLod(uDepth, q - t, 0.0).r,
                       textureLod(uDepth, q + vec2(t.x, -t.y), 0.0).r,
                       textureLod(uDepth, q + vec2(-t.x, t.y), 0.0).r,
                       textureLod(uDepth, q + t, 0.0).r);
    // A gradual depth change inside a window, including gaze tilt, can retain its detail.
    return any(greaterThan(abs(nearby - hit.y), vec4(0.06)));
}

/* --- detail enhancement on the subject (v0.68, the Hub's inpaint.unsharp_mask) ----------------- Read from its NV
   assembly: detail = image - blurred image (mip level 2, 4 x 4 points); a noise gate smoothstep(t/2, t, |detail|) with t =
   0.05 (1 + luminance/2); it is added with strength 0.4; and all that only near the subject: it fades with smoothstep(0.2,
   0.3, distance to the focus). A subject sharper than the background stands out from it: it is one of the photographic
   depth cues (selective focus), not one of those of two eyes. Here there are no mips of the source: the blur is four
   bilinear reads at +-1.5 points, which together cover a 5 x 5 square without the centre's cross. `c` is the colour already
   read at `q` (THAT eye's coordinate) and `d` its depth in the map.
   (3.6.32) `seen` is the desktop seen through that point: only the window's own share is enhanced, because the desktop is
   not outside it either, and what is changed for another point of it has to be what was there. */
vec3 enhanceSubject(vec3 c, vec2 q, float d, Seen seen) {
    float fuerza = P.tun9.z;
    if (fuerza <= 0.0)
        return c;
    float suj = P.tun9.y >= 0.0 ? P.tun9.y : P.tun4.z;
    float lejos = smoothstep(0.2, 0.3, abs(d - suj));
    if (lejos >= 1.0)
        return c;                      /* outside the subject the four reads are not spent */
    vec2 t = 1.5 / vec2(textureSize(uSrc, 0));
    if (PLAYER_FEATURE(P.tun10.x == 1.0))
        t.x *= 2.0;                    /* the half image is stretched to double: its points measure double */
    vec3 borroso = 0.25 * (sourceImage(uSrc, q + vec2(-t.x, -t.y)) + sourceImage(uSrc, q + vec2(t.x, -t.y)) +
                           sourceImage(uSrc, q + vec2(-t.x, t.y)) + sourceImage(uSrc, q + vec2(t.x, t.y)));
    vec3 det = c - borroso;
    if (seen.part > 0.0 && P.seeThrough.y == 0.0 && deskCell(seen.at).g < 0.5)
        det -= P.seeThrough.x * seen.part * (desktopAt(seen.at) - 0.25 * (desktopAt(seen.at - t) + desktopAt(seen.at + t) +
                                                         desktopAt(seen.at + vec2(t.x, -t.y)) + desktopAt(seen.at + vec2(-t.x, t.y))));
    float umbral = 0.05 * (1.0 + dot(c, vec3(0.1495, 0.2935, 0.057)));
    float puerta = smoothstep(0.5 * umbral, umbral, length(det));
    // A floating title's clear slit can be much brighter than its glass.
    // A sharpening tap across it would draw a dark copy of the wallpaper
    // in the two adjacent rows. Keep the native edge and the motion delta.
    if (kScenes && P.seeThrough.x > 0.0 && puerta > 0.0 && glassCode(deskCell(seen.at).r)) {
        vec2 row = vec2(0.0, 1.0 / float(textureSize(uSrc, 0).y));
        float upper = max(deskCell(seen.at - row).r, deskCell(seen.at - 2.0 * row).r);
        float lower = max(deskCell(seen.at + row).r, deskCell(seen.at + 2.0 * row).r);
        if (max(upper, lower) >= 254.5 / 255.0) return c;
    }
    vec3 realzado = clamp(c + det * puerta * fuerza, 0.0, 1.0);
    return mix(realzado, c, lejos);
}
vec3 realceSujeto(vec3 c, vec2 q, float d) { return enhanceSubject(c, q, d, Seen(0.0, q, q)); }
// A slit over an application has no desktop share. Its rear plane comes
// from the stack, never from the depth of the active frame around the slit.
// The last row of uSeeThrough holds the z-ordered rectangles (prepareSlit).
vec4 recoverRear(vec2 hidden, vec2 probe, int side);
int slitCoord(int x, int row) {
    ivec2 b = ivec2(round(texelFetch(uSeeThrough, ivec2(x,row), 0).rg*255.0));
    return b.x + b.y*256;
}
int slitLayer(ivec2 p, int row, int count) {
    for (int i=0; i<count; i++) {
        int k = 1 + 5*i;
        ivec4 rect = ivec4(slitCoord(k,row), slitCoord(k+1,row), slitCoord(k+2,row), slitCoord(k+3,row));
        if (seeInside(p,rect)) return k+4;
    }
    return -1;
}
float slitShare(ivec2 pos, int width) {
    int index = pos.y*width + pos.x;
    ivec2 ij = ivec2((index/2)%width, int(P.seeThrough.w) + index/(2*width));
    vec2 pair = texelFetch(uSeeThrough,ij,0).rg;
    return (index & 1)==0 ? pair.r : pair.g;
}
vec3 slitColour(vec3 current, vec2 at, vec2 view, float gF, float gN) {
    bool drag = P.dragFrom.z > P.dragFrom.x;
    ivec2 shift = drag ? ivec2(P.dragTo.xy-P.dragFrom.xy) : ivec2(0);
    ivec4 gap = ivec4(P.slit) + shift.xyxy;
    ivec2 size = textureSize(uSeeThrough,0);
    int row = size.y-1;
    size.y = int(P.seeThrough.w);
    ivec2 p = ivec2(floor(at*vec2(size)));
    if (!seeInside(p,gap) || !seeInside(p,ivec4(0,0,size)) ||
        (drag && !seeInside(p,ivec4(P.dragTo))) || deskCell(at).r > 0.5/255.0) return current;
    ivec2 info = ivec2(round(texelFetch(uSeeThrough,ivec2(0,row),0).rg*255.0));
    ivec2 origin = gap.xy - ivec2(0,info.y);
    float share = slitShare(p-origin,size.x);
    if (share < 54.5/255.0) return current;
    int layer = slitLayer(p,row,info.x);
    if (layer < 0) return current;
    float depth = texelFetch(uSeeThrough,ivec2(layer,row),0).r;
    if (depth == 0.0) return current;
    vec2 hidden = fuv + vec2(view.x, vistaV(view.y))*desplazTotal(depth,gF,gN);
    ivec2 dst = ivec2(floor(hidden*vec2(size)));
    if (!seeInside(dst,ivec4(0,0,size)) || slitLayer(dst,row,info.x)!=layer) return current;
    // Moving windows may not have a current capture. Always prefer the
    // visible native rows. Never borrow a row from text above or below.
    ivec2 q = ivec2(dst.x,clamp(dst.y,gap.y,gap.w-1));
    if (!seeInside(q,gap) || slitLayer(q,row,info.x)!=layer ||
        (drag && !seeInside(q,ivec4(P.dragTo)))) return current;
    float other = slitShare(q-origin,size.x);
    if (abs(other-share)>0.04) return current;
    vec2 here = (vec2(p)+0.5)/vec2(size);
    vec3 target = colorFuente((vec2(q)+0.5)/vec2(size));
    if (dst.y!=q.y && !drag && abs(P.rearSample[2].w-depth)<0.0021 &&
        all(lessThanEqual(abs(P.rearFront.xy*vec2(size)-vec2(origin)),vec2(1.0)))) {
        vec4 patchColour = recoverRear(hidden,here,2);
        target = mix(target,patchColour.rgb,patchColour.a);
    }
    return mix(current,target,P.seeThrough.x*share);
}
/* what an eye sees of a surface */
vec3 surfaceColour(vec2 q, vec4 hit, bool plain, vec2 view, float gF, float gN) {
    vec2 at = fuv + hit.xw;
    if (plain && P.seeThrough.x > 0.0) {
        // Near a cut, constrain bilinear filtering to the same side of the frame.
        vec2 px = at * P.res.xy, centre = floor(px) + 0.5;
        vec2 next = (centre + sign(px - centre)) / P.res.xy;
        vec2 here = deskCell(at);
        bool bare = bareDesk(here);
        bool cutX = bareDesk(deskCell(vec2(next.x, at.y))) != bare;
        bool cutY = bareDesk(deskCell(vec2(at.x, next.y))) != bare;
        bool corner = bareDesk(deskCell(next)) != bare;
        // The desktop texture has the intact footprint even when one tap is under the window.
        if (bare && (here.g < 0.5 || P.seeThrough.z > 0.0) && (cutX || cutY || corner)) return desktopColour(at, here);
        if (cutX) at.x = centre.x / P.res.x;
        if (cutY) at.y = centre.y / P.res.y;
        if (corner && !cutX && !cutY) at = centre / P.res.xy;
        q = vec2(at.x, P.tun3.z == 1.0 ? 1.0 - at.y : at.y);
    }
    vec3 c = sourceImage(uSrc, q);
#ifndef SPATIALHUB_DESKTOP_WEAVE
    if (kScenes && P.seeThrough.x > 0.0 && P.slit.z > P.slit.x)
        c = slitColour(c, at, view, gF, gN);
#endif
    vec3 soft;
    Seen seen = seenThrough(at, view, gF, gN, soft);
    if (!plain) c = enhanceSubject(c, q, hit.y, seen);
    if (seen.part < -1.0)
        return clamp(c-(seen.part+2.0)*P.seeThrough.x*soft,0.0,1.0);
    if (seen.part < 0.0) {
        // Binding 8 is spare on the live desktop. Two linear taps on the
        // tiny shared image, no per-pixel blur kernel or extra render pass.
        vec3 delta = glassTone(seen.behind,0.0).rgb - soft;
        return clamp(c - seen.part * P.seeThrough.x * clamp(delta, -0.22, 0.22), 0.0, 1.0);
    }
    if (seen.part == 0.0) return c;
    vec2 a = deskCell(seen.at), b = deskCell(seen.behind);
    // A clear decoration gap contains only the background. A second
    // subtraction using a different video frame would leave a moving echo.
    if (seen.part >= 254.5/255.0 && P.seeThrough.x >= 1.0 && b.r > 0.5/255.0)
        return desktopColour(seen.behind, b);
    vec3 here = desktopColour(seen.at, a);
    vec3 projected = desktopColour(seen.behind, b);
    // Only the projected rear share of a verified tinted window. Never
    // convolve the composed image. Fully clear strips, shadows and open
    // desktop stay native, as does a layer with no relative displacement.
    if (P.gazeTilt.z > 0.0 && seen.part <= 231.5/255.0) {
        vec2 dp = (seen.behind-seen.at)*P.res.xy;
        float weight = smoothstep(0.25,4.0,dot(dp,dp));
        if (weight > 0.0) {
            vec3 low = glassTone(seen.behind,0.0).rgb;
            projected = mix(projected,low,0.52*weight);
        }
    }
    vec3 change = P.seeThrough.x * (projected - here);
    if (P.seeThrough.y > 0.0 && a.g < 0.5) change += here - textureLod(uBackdropAverage, seen.at, 0.0).rgb;
    return clamp(c + seen.part * change, 0.0, 1.0);
}

vec2 mapaGuiado(vec2 uv, vec2 d0, float gF, float gN) {
    ivec2 tam = textureSize(uDepth, 0);
    vec2 p = uv * vec2(tam) - 0.5;
    ivec2 c = ivec2(floor(p + 0.5));
    vec3 gI = colorVisto(uv, desplazGuia(d0.x, gF, gN), true);
    vec3 gD = colorVisto(uv, desplazGuia(d0.y, gF, gN), false);
    float kr = 1.0 / (2.0 * P.tun8.y * P.tun8.y);
    float ke = 1.0 / (2.0 * P.tun8.z * P.tun8.z);
    vec2 num = vec2(0.0), den = vec2(0.0);
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            ivec2 q = clamp(c + ivec2(dx, dy), ivec2(0), tam - 1);
            vec2 dq = texelFetch(uDepth, q, 0).rg;
            vec2 uq = (vec2(q) + 0.5) / vec2(tam);
            vec2 e = vec2(q) - p;
            float esp = exp(-dot(e, e) * ke);
            vec3 aI = gI - colorVisto(uq, desplazGuia(dq.x, gF, gN), true);
            vec3 aD = gD - colorVisto(uq, desplazGuia(dq.y, gF, gN), false);
            /* the 1e-4 is so that a pixel whose colour resembles no neighbour (noise, a highlight) does not divide by zero:
               it falls to the distance weight, that is to a smooth bilinear */
            float wI = esp * (exp(-dot(aI, aI) * kr) + 1e-4);
            float wD = esp * (exp(-dot(aD, aD) * kr) + 1e-4);
            num += vec2(wI * dq.x, wD * dq.y);
            den += vec2(wI, wD);
        }
    }
    return num / den;
}

/* The colour of an uncovered hole (see buscaVista). `uv` falls on the background pixel next to the cut. `view` gives
   the direction towards the background. The packed data gives the hole's width and the fraction covered, where 0 is
   next to the background and 1 is next to the object. `hFondo` is the background shift.

   There are two kinds of cut and each one asks for its filling:
   - The cut splits a SHARP edge (background on one side, object on the other): the hole is background the image does not
     bring. It is filled with the colour of the background next to the cut, extended and averaged with that right above and
     below (so that each row does not repeat its last pixel in streaks: the comb). It is, on a small scale, what the Hub's
     filling does (inpaint.push/pull).
   - The cut goes through the middle of a BLURRED edge (an out-of-focus shoulder: the colour mix takes ten pixels and on
     both sides of the cut the colour is almost the same). There is no background to make up there: the hole is filled going
     little by little from one side's colour to the other's, that is the edge's gradient goes on, only more stretched out.
     With the background's colour extended a step was left half way along the border, and with the background mirrored or
     read farther away, a dark streak (MEASURED: 171 | 30 30 37 47 | 94 instead of going from 171 to 104).
   Which of the two it is is said by the colour mix the refining pass left in uFino.b: if it is alike on one side and the
   other of the cut (less than 0.2 of difference), the edge is blurred. */
vec3 rellenoHueco(vec2 uv, vec2 view, float parteYAncho, float hFondo, float gF, float gN) {
    vec2 pxl = 1.0 / P.res.xy;
    // Sample along and across the same ray used to reveal the background, including vertical motion.
    vec2 direction = view.y == 0.0 ? vec2(sign(view.x), 0.0) : normalize(view);
    vec2 forward = direction * pxl;
    vec2 across = (view.y == 0.0 ? vec2(0.0, 1.0) : vec2(-direction.y, direction.x)) * pxl;
    vec2 c = (floor(uv * P.res.xy) + 0.5) * pxl;                /* the centre of the background pixel next to the cut */
    /* buscaVista sends in the same number what part of the hole has been covered and its width in pixels */
    float anchoK = floor((parteYAncho - 1e-5) / 4.0);
    float parte = parteYAncho - 4.0 * anchoK;
    // When a game silhouette misses its depth edge by a few texels, copying the
    // first background texel across the whole gap draws a horizontal streak.
    // Look past that uncertainty along the same scanline. Refuse other depths
    // and keep the normal fill for narrow gaps and unsupported backgrounds.
    if (HAS_REFINED_DEPTH && !kScenes && P.tun10.w >= 1.5 && P.tun10.w < 5.0 && anchoK >= 4.0) {
        float reach = clamp(anchoK * 0.55, 6.0, 9.0);
        vec3 sum = vec3(0.0);
        float weight = 0.0;
        for (int i = 0; i < 3; ++i) {
            vec2 tap = c + forward * (reach - 2.0 + float(i) * 2.0);
            float delta = abs(desplazTotal(profFuente(tap, gF, gN), gF, gN) - hFondo) * P.res.x;
            float w = (i == 1 ? 2.0 : 1.0) * (1.0 - smoothstep(0.75, 2.0, delta));
            sum += w * colorFuente(tap);
            weight += w;
        }
        if (weight >= 1.0) {
            vec3 clean = sum / weight;
            vec3 nearEdge = colorFuente(c);
            vec3 inside = colorFuente(c - forward * 2.0);
            float contrast = length(inside - clean);
            float match = length(nearEdge - clean) / max(contrast, 0.06);
            float contamination = smoothstep(0.14, 0.72, match) * smoothstep(0.04, 0.16, contrast);
            return mix(nearEdge, clean, contamination);
        }
    }
    /* With the "relief reach" (experimental branch, 26 Nov) the hole is up to 2.88 times wider and what is below stretched
       it whole: on an out-of-focus edge (a violin's peg against a window) the background pixel next to the cut still
       carries up to 3 parts in 10 of the object, and a streaked grey strip of ~20 pixels, jagged from one row to another,
       surrounded each near object (with x1, ~8). Now, with reach T > 1, the hole is split in two: what it would have with
       x1 (its last part, next to the object) is filled as always, and the rest, next to the background, with CLEAN
       background: the first of the 6 following pixels towards the background that no longer has anything of the object. */
    float alcance = P.tun5.y > 0.0 ? max(1.0, P.tun5.y / 12.67) : 1.0;
    float tramo = anchoK / alcance;                              /* what the hole would measure with x1 */
    float recorrido = parte * anchoK;                            /* pixels from the background's side */
    bool partido = alcance > 1.01 && anchoK > tramo + 0.5;
    if (partido) {
        parte = clamp((recorrido - (anchoK - tramo)) / max(tramo, 1.0), 0.0, 1.0);
        if (HAS_REFINED_DEPTH) {
            ivec2 tam = textureSize(uFino, 0);
            vec2 cl = c;
            for (int k = 0; k < 6; k++) {
                ivec2 p = clamp(ivec2(floor(cl * vec2(tam))), ivec2(0), tam - 1);
                if (texelFetch(uFino, p, 0).b < 0.06)
                    break;
                cl += forward;
            }
            c = cl;
        }
    }
    vec3 cFondo = colorFuente(c);
    float borroso = 0.0;
    if (HAS_REFINED_DEPTH) {
        ivec2 tam = textureSize(uFino, 0);
        ivec2 p = clamp(ivec2(floor(uv * vec2(tam))), ivec2(0), tam - 1);
        float other = view.y == 0.0
            ? texelFetch(uFino, clamp(p - ivec2(direction), ivec2(0), tam - 1), 0).b
            : textureLod(uFino, (vec2(p) + 0.5) / vec2(tam) - forward, 0.0).b;
        borroso = 1.0 - smoothstep(0.2, 0.45, abs(other - texelFetch(uFino, p, 0).b));
    }
    /* sharp edge: the background next to the cut, averaged with its background neighbours */
    vec2 acrossGap = across * (1.0 + 2.0 * parte);
    vec2 punto[3] = vec2[3](c + acrossGap, c - acrossGap, c + 1.5 * forward);
    float peso0[3] = float[3](0.22, 0.22, 0.16);
    vec3 suma = 0.4 * cFondo;
    float peso = 0.4;
    for (int i = 0; i < 3; i++) {
        float h = desplazTotal(profFuente(punto[i], gF, gN), gF, gN);
        float w = abs(h - hFondo) <= 1.25 * pxl.x ? peso0[i] : 0.0;      /* it only counts if it is background too */
        suma += w * colorFuente(punto[i]);
        peso += w;
    }
    vec3 nitido = suma / peso;
    if (borroso <= 0.0)
        return nitido;
    /* blurred edge: from this side of the cut's colour to the other's (the other side is always the pixel next to the cut,
       even if the background was read farther away) */
    vec2 cCorte = (floor(uv * P.res.xy) + 0.5) * pxl;
    vec3 tendido = mix(cFondo, colorFuente(cCorte - forward), parte);
    return mix(nitido, tendido, borroso);
}

bool within(vec2 p, vec2 lo, vec2 hi) {
    return all(greaterThanEqual(p, lo)) && all(lessThan(p, hi));
}

vec4 rearSampleAt(vec2 uv, int side) {
    vec4 rect = P.rearRect[side], sampleRect = P.rearSample[side];
    vec2 q = (uv - rect.xy) / rect.zw;
    if (side < 2) q = q.yx;
    vec2 pad = 0.5 / vec2(textureSize(uRearWindow, 0));
    return textureLod(uRearWindow, clamp(q * sampleRect.xy, pad, sampleRect.xy - pad) + vec2(0.0, sampleRect.z), 0.0);
}

// KWin composites the shadow into the captured background. Estimate only
// neutral attenuation against a clean reference. Reject coloured overlays,
// transparent samples and pixels too dark for a useful ratio.
float shadowTransmission(vec3 screen, vec4 clean) {
    float power = dot(clean.rgb, clean.rgb);
    if (clean.a < 0.98 || power < 0.008) return -1.0;
    float gain = dot(screen, clean.rgb) / power;
    vec3 error = abs(screen - clean.rgb * gain);
    if (gain < 0.45 || gain > 1.035 || max(error.r, max(error.g, error.b)) > 0.025) return -1.0;
    return min(gain, 1.0);
}

float basePlane(vec2 q) {
    ivec2 size = textureSize(uFino, 0);
    vec2 z = texelFetch(uFino, clamp(ivec2(q * vec2(size)), ivec2(0), size - 1), 0).rg;
    return z.r + z.g / 255.0;
}

// Move the shadow with the casting edge. Keep the receiving surface at its
// own coordinates, even where a head turn reveals a new strip of text.
vec3 windowShadow(vec3 colour, vec4 hit, vec2 view, float gF, float gN) {
    bool strips = P.rearSample[0].w > 0.0;
    vec4 front = strips ? P.rearFront : vec4(P.gazeFront.xy, P.gazeFront.xy + P.gazeFront.zw);
    if (!strips && (P.seeThrough.x < 0.99 || P.gazeFront.z <= 0.0)) return colour;
    bool hole = hit.z > 0.0;
    vec2 dir = vec2(view.x, vistaV(view.y));
    vec2 rear = fuv + (hole ? dir * hit.y : hit.xw);
    vec2 outer = max(front.xy - rear, rear - front.zw) * P.res.xy;
    if ((!hole && max(outer.x,outer.y) < 0.0) || max(outer.x,outer.y) > 84.0 ||
        !within(rear, vec2(0.0), vec2(1.0))) return colour;
    // Sample inside the border, beyond fractional-scale coverage texels.
    vec2 inset = 2.0 / vec2(textureSize(uDepth,0));
    if (any(lessThanEqual(front.zw - front.xy, 2.0 * inset))) return colour;
    vec2 edge = clamp(fuv, front.xy + inset, front.zw - inset);
    float depth = profFuente(edge, gF, gN);
    vec2 projected = fuv + dir * desplazTotal(depth, gF, gN);
    vec2 gap = max(front.xy - projected, projected - front.zw) * P.res.xy;
    if (max(gap.x,gap.y) < 0.45 || max(gap.x,gap.y) > 84.0 ||
        !within(projected, vec2(0.0), vec2(1.0)) || length((projected-rear)*P.res.xy) < 0.1) return colour;

    vec4 original, reference;
    vec2 visible = hole ? projected : rear;
    vec2 cell = P.seeThrough.x > 0.0 ? deskCell(visible) : vec2(0.0);
    if (P.seeThrough.x >= 0.99 && bareDesk(cell)) {
        vec2 a = deskCell(rear), b = deskCell(projected);
        if (!bareDesk(b) || !(bareDesk(a) || (hole && abs(a.r - 2.0/255.0) < 0.5/255.0)) ||
            max(a.g,b.g) > 0.5) return colour;
        original = vec4(desktopAt(rear),1.0);
        reference = vec4(desktopAt(projected),1.0);
    } else {
        if (!strips || abs(basePlane(projected) - P.rearSample[0].w) > 0.012 ||
            (!hole && abs(basePlane(rear) - P.rearSample[0].w) > 0.012)) return colour;
        int side = gap.x > gap.y ? (projected.x < front.x ? 0 : 1) : (projected.y < front.y ? 2 : 3);
        vec4 rect = P.rearRect[side];
        if (!within(projected,rect.xy,rect.xy+rect.zw) || !within(rear,rect.xy,rect.xy+rect.zw)) return colour;
        original = rearSampleAt(rear,side);
        reference = rearSampleAt(projected,side);
    }
    float moved = shadowTransmission(colorFuente(projected), reference);
    if (moved < 0.0 || original.a < 0.98) return colour;
    if (hole) {
        // Never replace an unrelated disocclusion or an already clean fill.
        if (moved >= 0.995 || abs(hit.y - desplazTotal(profFuente(projected,gF,gN),gF,gN)) * P.res.x > 1.0)
            return colour;
        return original.rgb * moved;
    }
    float old = shadowTransmission(colorFuente(rear), original);
    if (old < 0.0 || abs(moved - old) < 0.004) return colour;
    return colour * (moved / old);
}

vec4 recoverRear(vec2 hidden, vec2 probe, int side) {
    if (side < 0) return vec4(0.0);
    vec2 lo = P.rearRect[side].xy, hi = lo + P.rearRect[side].zw;
    if (!within(hidden, lo, hi) || !within(probe, lo, hi)) return vec4(0.0);
    vec4 original = rearSampleAt(hidden, side), check = rearSampleAt(probe, side);
    // A visible pixel verifies registration and rejects an out-of-date frame or another window at this edge.
    vec3 delta = abs(check.rgb - colorFuente(probe));
    if (min(original.a, check.a) < 0.98) return vec4(0.0);
    return vec4(original.rgb, 1.0 - smoothstep(0.04, 0.13, max(delta.r, max(delta.g, delta.b))));
}

// The cut is on the front plane. Only its normal coordinate locates the
// last visible column. Its row would pin the fill to the foreground during
// head motion. Preserve the rear plane's continuous row across the whole gap.
vec4 rearColumn(vec2 edge, vec2 hidden, float direction, float shift, float gF, float gN) {
    vec2 size = P.res.xy;
    vec2 column = floor(edge * size) + 0.5;
    vec2 stepX = vec2(sign(direction), 0.0);
    // A top or bottom edge has no foreground immediately across X.
    float inside = desplazTotal(profFuente((column - stepX) / size, gF, gN), gF, gN);
    if (inside - shift < 2.0 / size.x) return vec4(0.0);
    // Keep the bilinear footprint on the same rear surface. Skip a column
    // at the seam, where rounding of the half-size depth map can leave a rim.
    vec2 at = vec2((column.x + stepX.x) / size.x, hidden.y);
    if (!within(at, vec2(0.0), vec2(1.0))) return vec4(0.0);
    vec2 tap = vec2(at.x, (floor(at.y * size.y - 0.5) + 0.5) / size.y);
    float a = desplazTotal(profFuente(tap, gF, gN), gF, gN);
    tap.y += 1.0 / size.y;
    float b = desplazTotal(profFuente(tap, gF, gN), gF, gN);
    if (max(abs(a - shift), abs(b - shift)) > 0.75 / size.x) return vec4(0.0);
    return vec4(colorFuente(at), 1.0);
}

vec3 holeColour(vec2 uv, vec4 hit, vec2 view, float gF, float gN) {
    vec2 edge = uv + hit.xw;
    vec4 recovered = vec4(0.0);
    vec2 hidden = uv + vec2(view.x, vistaV(view.y)) * hit.y;
    bool desktop = kScenes && P.tun10.w == 5.0;
    if (kScenes && P.rearSample[0].w > 0.0) {
        vec2 probe = edge + 2.5 * normalize(view) / P.res.xy;
        float expected = desplazTotal(P.rearSample[0].w, gF, gN);
        float actual = hit.y;
        if (desktop && HAS_REFINED_DEPTH && P.gazeFront.z > 0.0) {
            // The atlas identifies the untilted plane. Only projection uses
            // the tilted displacement returned by the view search.
            actual = desplazTotal(basePlane(edge), gF, gN);
        }
        if (abs(actual - expected) <= 0.009 * P.tun4.y * gF &&
            within(hidden, P.rearFront.xy, P.rearFront.zw)) {
            int sideX = probe.x < P.rearFront.x ? 0 : probe.x >= P.rearFront.z ? 1 : -1;
            int sideY = probe.y < P.rearFront.y ? 2 : probe.y >= P.rearFront.w ? 3 : -1;
            // Verify a side at the projected rear row, perpendicular to the
            // frame. A slanted probe can hit a different row or the front rim.
            vec2 lateral = probe;
            if (desktop && sideX >= 0)
                lateral = vec2((floor(edge.x * P.res.x) + 0.5 + (sideX == 0 ? -2.0 : 2.0)) / P.res.x, hidden.y);
            bool mostlyVertical = abs(view.y) > abs(view.x);
            recovered = recoverRear(hidden, mostlyVertical ? probe : lateral, mostlyVertical ? sideY : sideX);
            if (recovered.a < 0.999) {
                vec4 other = recoverRear(hidden, mostlyVertical ? lateral : probe, mostlyVertical ? sideX : sideY);
                if (other.a > recovered.a) recovered = other;
            }
        }
    }
    if (recovered.a >= 0.999) return recovered.rgb;
    // Only a gap from bare desktop to a single ordinary window can reveal an icon.
    // Keep the rear-window path above and never punch through an overlap, panel or menu.
    if (kScenes && P.tun10.w == 5.0 && P.seeThrough.x > 0.0 && recovered.a == 0.0) {
        vec2 outside = deskCell((floor(edge * P.res.xy) + 0.5) / P.res.xy);
        if (bareDesk(outside) && abs(hit.y - desplazTotal(deskDepth(outside), gF, gN)) * P.res.x < 0.75) {
            vec2 hidden = projectDesktop(uv, view, deskDepth(outside), gF, gN);
            vec2 m = deskCell(hidden);
            // A diagonal ray can enter one side of a corner and exit through the other.
            // At an already visible moving endpoint, use the live source.
            if (within(hidden, vec2(0.0), vec2(1.0)) && (bareDesk(m) || (m.r >= 1.5 / 255.0 && (m.g < 0.5 || P.seeThrough.z > 0.0)))) {
                vec3 real = m.g > 0.5 && bareDesk(m) ? colorFuente(hidden) : desktopColour(hidden, m);
                if (P.seeThrough.x >= 1.0) return real;
                recovered = vec4(real, P.seeThrough.x);
            }
        }
    }
    if (desktop && view.x != 0.0 && (P.seeThrough.x <= 0.0 || !bareDesk(deskCell(edge)))) {
        vec4 visible = rearColumn(edge, hidden, view.x, hit.y, gF, gN);
        if (visible.a > 0.0) return mix(visible.rgb, recovered.rgb, recovered.a);
    }
    return mix(rellenoHueco(edge, view, hit.z, hit.y, gF, gN), recovered.rgb, recovered.a);
}

/* --- the player bar's strips (v0.90) ------------------------------------------- In a split video, the player's bar (and
   the title at the top) is painted ONCE across the window, on top of both images. Since v0.81 those rows are shown whole
   and without splitting, so that the bar comes out in one piece and is where it is clicked with the mouse; but behind the
   bar the two copies of the video were seen, at half width each («toman cuadros congelados del video que se ven fatal»,
   Rodolfo, 25 Nov).

   Now in the strip THE VIDEO goes on (the left image alone, which is the one being seen, in 2D and dimmed with a gradient
   from the inner edge), and on top go only the player's CONTROLS, cut out of the whole frame and put where they really are.
   A control is what meets three things (see `mando`): it shines, it stands out from what surrounds it and it is NOT also in
   the frame's other half; the video comes out twice, once in each half, and an icon or the time, only once. The background
   is cleaned with that same thing: where a control fell on the left image, what the other half shows in that place is
   put. */
float brillo(vec3 c) { return max(c.r, max(c.g, c.b)); }
vec3 cuadroEntero(vec2 uv) {
    vec2 q = uv;
    if (P.tun3.z == 1.0)
        q.y = 1.0 - q.y;
    return textureLod(uSrc, q, 0.0).rgb;
}
/* The brightness of what surrounds `uv` in the whole frame, without looking in its own row (the progress bar is a long
   line): six reads at 90 x 40 and at 64 pixels. */
float brilloAlrededor(vec2 uv) {
    vec2 px = 1.0 / P.res.xy;
    return (brillo(cuadroEntero(uv + vec2(-90.0, -40.0) * px)) + brillo(cuadroEntero(uv + vec2(90.0, -40.0) * px)) +
            brillo(cuadroEntero(uv + vec2(-90.0, 40.0) * px)) + brillo(cuadroEntero(uv + vec2(90.0, 40.0) * px)) +
            brillo(cuadroEntero(uv + vec2(0.0, -64.0) * px)) + brillo(cuadroEntero(uv + vec2(0.0, 64.0) * px))) / 6.0;
}
/* How much of a player control the point `uv` of the whole frame has (0 = video, 1 = control). `alrededor` is its
   neighbourhood's brightness (brilloAlrededor), or a negative number to have it measured here: whoever asks about several
   adjacent points measures it once and passes it. */
float mando(vec2 uv, float alrededor) {
    vec3 c = cuadroEntero(uv);
    float b = brillo(c);
    /* 1) it shines: white or a vivid colour (the red of what was already watched) */
    float llave = smoothstep(0.55, 0.80, b);
    if (llave <= 0.0)
        return 0.0;
    /* 2) it stands out from what surrounds it. A light area of the video does not stand out from itself. */
    if (alrededor < 0.0)
        alrededor = brilloAlrededor(uv);
    float destaca = smoothstep(0.08, 0.22, b - alrededor);
    if (destaca <= 0.0)
        return 0.0;
    /* 3) it is not also in the other half. It is searched on both sides up to 6 % of the frame's width, which is what a
          video may separate its two images (MEASURED in Rodolfo's: up to 58 mm, 10 % of each half's width). MEASURED with a
          test frame: without this, the light bars of a barcode in the video slipped in as controls. */
    vec2 px = 1.0 / P.res.xy;
    float otra = uv.x < 0.5 ? uv.x + 0.5 : uv.x - 0.5;
    float dmin = 10.0;
    for (int k = -38; k <= 38; k++) {
        vec3 d = c - cuadroEntero(vec2(otra + float(k) * 6.0 * px.x, uv.y));
        dmin = min(dmin, dot(d, d));
    }
    float propio = smoothstep(0.012, 0.06, dmin);
    /* ...unless it is a long thin line, which is the progress bar: that one crosses both halves. Long: it goes on 70 pixels
       away on some side. Thin: 18 pixels above and below the colour is already another (the colour is looked at and not the
       brightness: MEASURED, the bar's red over a light video faded to half because the paper underneath shone almost as
       much as it did). */
    float raya = 0.0;
    if (propio < 1.0) {
        float sigue = max(brillo(cuadroEntero(uv + vec2(-70.0, 0.0) * px)), brillo(cuadroEntero(uv + vec2(70.0, 0.0) * px)));
        vec3 a1 = c - cuadroEntero(uv + vec2(0.0, -18.0) * px), a2 = c - cuadroEntero(uv + vec2(0.0, 18.0) * px);
        raya = smoothstep(0.5, 0.7, sigue / b) * smoothstep(0.02, 0.08, min(dot(a1, a1), dot(a2, a2)));
    }
    return llave * destaca * max(propio, raya);
}
/* The left image at the point `qi` of the whole frame, without the controls that fell on it: if there, or two or three
   pixels away, there is a control (half the player's bar falls on the left image, which on being stretched would come out
   deformed), what the other half shows in that place is put. */
vec3 fondoLimpio(vec2 qi) {
    const vec2 cerca[10] = vec2[10](vec2(1.5, 0.0), vec2(-1.5, 0.0), vec2(3.0, 0.0), vec2(-3.0, 0.0), vec2(0.0, 2.0),
                                    vec2(0.0, -2.0), vec2(2.2, 2.0), vec2(-2.2, -2.0), vec2(2.2, -2.0), vec2(-2.2, 2.0));
    vec2 px = 1.0 / P.res.xy;
    qi.x = min(clamp(qi.x, 0.0, 0.5), 0.5 - 0.5 / float(textureSize(uSrc, 0).x));
    vec3 c = cuadroEntero(qi);
    if (brillo(c) < 0.30)
        return c;          /* so dark that neither it nor its border are a control: the most common case under the veil */
    float alrededor = brilloAlrededor(qi);
    float tapado = mando(qi, alrededor);
    for (int k = 0; k < 10 && tapado < 0.3; k++)
        tapado = max(tapado, mando(qi + cerca[k] * px, alrededor));
    if (tapado > 0.0) {
        /* ...unless in the other half there is also a control in that place (the progress bar crosses both, and its button
           with it): then, the video of some rows further up */
        vec2 qo = qi + vec2(0.5, 0.0);
        vec3 otro = mando(qo, -1.0) > 0.2 ? cuadroEntero(qi - vec2(0.0, 12.0 * px.y)) : cuadroEntero(qo);
        c = mix(c, otro, smoothstep(0.0, 0.3, tapado));
    }
    return c;
}
/* The strip's colour at `uv`. `fundido` goes from 0 at the strip's inner edge to 1 a few pixels further in: with it the
   video dims and blurs little by little (frosted glass: that way what is left of the stretched controls, or a piece taken
   from the other eye, is not recognised) and the controls come in, sharp. */
vec3 franjaBarra(vec2 uv, float fundido) {
    /* this point of the left image, in the whole frame: half width */
    vec2 qi = vec2(uv.x * 0.5, uv.y);
    vec2 paso = vec2(0.5, 1.0) / P.res.xy;             /* one screen pixel, in the whole frame */
    float r = 10.0 * fundido;
    vec3 fondo = 0.16 * fondoLimpio(qi);
    for (int k = 0; k < 4; k++) {                       /* one ring half way and another whole */
        float ang = 0.7854 + 1.5708 * float(k);
        fondo += 0.11 * fondoLimpio(qi + 0.5 * r * vec2(cos(ang), sin(ang)) * paso);
    }
    for (int k = 0; k < 8; k++) {
        float ang = 0.7854 * float(k);
        fondo += 0.05 * fondoLimpio(qi + r * vec2(cos(ang), sin(ang)) * paso);
    }
    fondo *= mix(1.0, 0.55, fundido);
    return mix(fondo, cuadroEntero(uv), mando(uv, -1.0) * fundido);
}

/* ---- (2.0) Full 3D mode: what there is on the desktop besides its windows (tun19). `c`, the colour that eye sees; `depth`, of what it sees there;
   `part`, its half ---- */
vec3 scene(vec3 c, vec2 uv, vec2 view, float depth, float gF, float gN, float part)
{
    vec2 direction = vec2(view.x, vistaV(view.y));
    if (P.tun19.x < 9.5) {                                   /* 9: a video of two images, behind everything. Plasma leaves black where there is neither an icon nor a widget */
        float there = (1.0 - smoothstep(0.012, 0.030, depth)) * P.tun19.w;
        if (there <= 0.0) return c;
        float own = max(c.r, max(c.g, c.b));
        for (int k = 0; k < 8; k++) {
            vec3 n = fuente(uv + direction * desplazTotal(0.0, gF, gN) + vec2(cos(0.785 * float(k)), sin(0.785 * float(k))) * 3.0 / P.res.xy);
            own = max(own, max(n.r, max(n.g, n.b)));
        }
        vec2 wallpaperUv = uv + direction * desplazTotal(0.16, gF, gN);
        float x = clamp(wallpaperUv.x, 0.0005, 0.9995);
        float y = view.y == 0.0 ? uv.y : clamp(wallpaperUv.y, 0.0005, 0.9995);
        return mix(c, texture(uSal, vec2(part + 0.5 * x, y)).rgb, (1.0 - smoothstep(0.02, 0.10, own)) * there);
    }
    /* 13: a screen saver, which was drawn for each eye before (scene_pass.h): the left one's view in the left half. Its colour, premultiplied, and how
       near it is: a nearer window hides it */
    ivec2 at = ivec2(gl_FragCoord.xy) + ivec2(part < 0.25 ? int(P.res.x) : 0, 0);
    float d = texelFetch(uPackNear, at, 0).r;
    vec4 w = texelFetch(uPack, at, 0);
    /* (2.4.1) it was drawn moved for each eye sideways only (head.glsl's how.w): up and down it is moved here, by the shift of how near it is at
       this point, between two rows so that it slides without steps */
    if (view.y != 0.0) {
        /* (2.6.17) g: how near it is for this shift; a covering video with depth is near in r (it hides the windows) and at its own depth in g */
        float dy = view.y * desplazTotal(texelFetch(uPackNear, at, 0).g, gF, gN) * P.res.x;
        float f = floor(dy), t = dy - f;
        int alto = textureSize(uPack, 0).y - 1;
        ivec2 a = ivec2(at.x, clamp(at.y + int(f), 0, alto)), b = ivec2(at.x, clamp(at.y + int(f) + 1, 0, alto));
        w = mix(texelFetch(uPack, a, 0), texelFetch(uPack, b, 0), t);
        d = texelFetch(uPackNear, t < 0.5 ? a : b, 0).r;
    }
    w *= 1.0 - smoothstep(d - 0.014, d + 0.004, depth);
    return c * (1.0 - w.a) + w.rgb;
}

void tramar()
{
#ifdef SPATIALHUB_FLAT_PLAIN
    vec2 q = fuv;
    if (P.tun3.z == 1.0) q.y = 1.0 - q.y;
    o = vec4(toPanel(texture(uSrc, q).rgb), 1.0);
    return;
#endif
    vec2 px = gl_FragCoord.xy;                 /* in Vulkan (0,0) is at the top left too */
    float u = px.x / P.res.x;
    float v = px.y / P.res.y;

    /* bilinear interpolation of the four corners (exact: the field is affine) */
    vec2 w00 = vec2((1.0 - u) * (1.0 - v));
    vec2 w10 = vec2(u * (1.0 - v));
    vec2 w01 = vec2((1.0 - u) * v);
    vec2 w11 = vec2(u * v);
    vec2 v2 = P.v2c[0] * w00.x + P.v2c[1] * w10.x + P.v2c[2] * w01.x + P.v2c[3] * w11.x;
    vec2 v3 = P.v3c[0] * w00.x + P.v3c[1] * w10.x + P.v3c[2] * w01.x + P.v3c[3] * w11.x;
    vec3 v4 = P.v4c[0] * w00.y + P.v4c[1] * w10.y + P.v4c[2] * w01.y + P.v4c[3] * w11.y;

    /* pure copy pass (the converter uses it to feed itself): neither the lens's field nor weave, the image as it is. With
       the lens's field the weave's subpixel shifts become coloured bands and the network sees a false image. */
    if (DRAW_MODE == 1.0 || DRAW_MODE == 4.0) {
        vec2 qc = vec2(u, v);
        if (DRAW_MODE == 4.0) qc = P.tun7.xy + qc * P.tun7.zw;   /* (2.0) only that part of the image */
        if (P.tun3.z == 1.0)
            qc.y = 1.0 - qc.y;          /* the source may come with the first row at the bottom */
        o = vec4(fuente(qc), 1.0);     /* with tun10.x the network sees only the left image */
        return;
    }
    /* refining pass (v0.89, fine edges): the source's depth with the edge in its place, one value per pixel. It comes out
       split in two 8-bit channels (high and low) so as not to lose fineness: with 8 bits alone the shift would go in jumps
       of 0.18 pixels. */
    if (DRAW_MODE == 3.0) {
        // The window map is usually 1920 wide. A partially occupied cell can
        // include a whole extra row/column at 4K. Discard its depth AND its tilt.
        if (P.tun10.w == 5.0 && P.seeThrough.x > 0.0) {
            vec2 cell = deskCell(vec2(u, v));
            // Leave the current, smoothly filtered wallpaper relief alone away
            // from the frame. Its live depth may be newer than the coverage map.
            if (bareDesk(cell) && any(greaterThan(textureGather(uDepth, vec2(u, v), 0),
                                                  vec4(P.tun19.y > 0.0 || deskDepth(cell) > 0.0 ? 0.37 : 0.0)))) {
                o = vec4(deskDepth(cell), 0.0, 0.0, 0.0);
                return;
            }
        }
        vec2 af = afinar(vec2(u, v), P.tun7.x > 0.0 ? P.tun7.x : 1.0, P.tun7.y > 0.0 ? P.tun7.y : 1.0);
        float d = clamp(af.x, 0.0, 1.0);
        float alto = floor(d * 255.0);
        float own = 1.0;
        if (P.gazeFront.z > 0.0 && P.tun10.w == 5.0) {
            ivec2 size = textureSize(uDepth, 0);
            own = texelFetch(uDepth, clamp(ivec2(vec2(u, v) * vec2(size)), ivec2(0), size - 1), 0).g;
        }
        o = vec4(alto / 255.0, d * 255.0 - alto, af.y, own);
        return;
    }

    // A small map lets the main image stay in its current display mode.
    if (P.tun11.y == 2.0) {
        float scale = clamp(P.res.y / 1080.0, 0.65, 2.0);
        vec2 size = vec2(320.0, 180.0) * scale;
        vec2 corner = P.res.xy - size - vec2(24.0) * scale;
        vec2 local = gl_FragCoord.xy - corner;
        if (all(greaterThanEqual(local, vec2(0.0))) && all(lessThan(local, size))) {
            vec2 q = local / size;
            bool border = any(lessThan(local, vec2(2.0 * scale))) || any(greaterThan(local, size - vec2(2.0 * scale)));
            vec3 c = vec3(0.10, 0.12, 0.15);
            if (border) {
                c = vec3(0.36, 0.48, 0.61);
            } else if (P.tun4.x == 1.0) {
                float d = P.tun10.y == 1.0 ? profFuente(q, 1.0, 1.0) : texture(uDepth, q).r;
                c = vec3(d);
                if (WEAVE_ENABLED && !kScenes) {
                    float sal = texture(uSal, q).r;
                    c = mix(c, vec3(1.0, 0.45, 0.05) * (0.3 + 0.7 * d), 0.85 * smoothstep(0.15, 0.85, sal));
                    c = mix(c, vec3(0.0, 0.85, 1.0), 0.9 * (1.0 - smoothstep(0.008, 0.016, abs(d - P.tun4.z))));
                }
                if (P.tun11.z > 0.0) c = mix(c, fuente(q), clamp(P.tun11.z, 0.0, 1.0));
            }
            o = vec4(toPanel(c), 1.0);
            return;
        }
    }

    /* The rows where the player painted its bar across the window (the viewer finds them, see src/barra.h): there both eyes
       see the WHOLE frame, without splitting or shifting, so that the bar comes out in one piece and is where it is clicked
       with the mouse. It holds for the split video as it is and for the softened one. */
    bool franja = PLAYER_FEATURE((P.tun3.y == 0.0) && (fuv.y > 1.0 - P.tun3.x || fuv.y < P.tun9.w));
    /* How much of the strip this point is: 0 at its inner edge, 1 at 24 pixels (of 2160) further in. In that stretch each
       eye goes little by little from its 3D view to the strip, which is the same for both. It is short on purpose: it has
       to end before the first control, because in the fade the controls would be seen stretched too, which is how the 3D
       view brings them. MEASURED with the progress bar at 97 %: its two halves are equal, the detector does not see it and
       the strip starts only 27 pixels above it; with a fade of 48 the red button was seen twice. */
    float fundidoFranja = (!franja || P.tun11.x == 1.0) ? 0.0
        : smoothstep(0.0, 0.0111, fuv.y > 1.0 - P.tun3.x ? fuv.y - (1.0 - P.tun3.x) : P.tun9.w - fuv.y);

    /* 2D pass: without weaving (the lens and the scaler may still be active). The WHOLE image is sampled here: if srcHalf
       were used only half the screen enlarged to double would be seen, which is exactly the "it looks huge and cut" with a
       video that does not have two views. */
    if (!WEAVE_ENABLED) {
        if (P.tun11.y == 1.0 && P.tun4.x == 1.0) {
            /* Without weave only the effects read the map: grey (white = near), with the image over it as much as
               tun19.z says. There is no screen plane or saliency to show there */
            vec3 c = vec3(texture(uDepth, fuv).r);
            if (gl_FragCoord.x < P.tun11.z * P.res.x) c = depthComparisonSource(fuv);
            else if (P.tun19.z > 0.0) c = mix(c, depthComparisonSource(fuv), clamp(P.tun19.z, 0.0, 1.0));
            o = vec4(toPanel(c), 1.0);
            return;
        }
        vec2 q2 = fuv;
        if (P.tun3.z == 1.0)
            q2.y = 1.0 - q2.y;          /* the source may come with the first row at the bottom */
        /* with the softened split video, flat 2D is the left image alone (a real 2D, not the two halves); in the player
           bar's rows, the strip with its controls. (In the 2D of the split video as it is the whole frame is seen, and
           there the bar already comes out in one piece.) */
        vec3 plano = P.tun10.x == 1.0 ? fuente(q2) : withDesktop(texture(uSrc, q2).rgb, q2);
        if (franja && P.tun10.x == 1.0)
            plano = P.tun11.x == 1.0 ? cuadroEntero(fuv) : mix(plano, franjaBarra(fuv, fundidoFranja), fundidoFranja);
        if (P.tun10.x == 1.0 && enRecuadro(fuv)) plano = cuadroEntero(fuv);   /* (v1.18) the box, as it is and in its place */
        o = vec4(toPanel(plano), 1.0);
        return;
    }

    /* The coloured square of the top left corner was here (green with lens and scaler, orange or red if one was missing).
       It came out in v0.78: it covered a corner of the video. If the lens or the scaler do not answer, the line at the
       bottom left of the pill says so. */

    vec2 suv = vec2(u, v);
    float corrA = texture(uCorrA, suv).r * P.tun1.z;
    float corrB = texture(uCorrB, suv).r;
    float rsq = inversesqrt(1.0 + dot(v3, v3));
    float base = v2.x * rsq - 2.0 * v2.y * (corrB - 0.5) + corrA;

    /* Workshop probe (ODYSSEYVK_PRUEBA, slot tun6.w; 0 = normal, it changes nothing). It serves to see at which point of
       the computation an image with content becomes a sheet of a single colour: 1 the left eye's sample · 2 the right one's
       · 3 the same texture with the 2D pass's coordinate · 4 the filter's weight · 6 base phase · 7 v2 field and base · 8
       v4 ramp · 9 corrA, corrB and rsq. Each probe is looked at with the dump (--dump), without touching the panel. */
    if (P.tun6.w == 6.0) { o = vec4(fract(base), 0.0, 0.0, 1.0); return; }
    if (P.tun6.w == 7.0) { o = vec4(fract(v2.x), fract(v2.y), fract(base), 1.0); return; }
    if (P.tun6.w == 8.0) { o = vec4(fract(v4), 1.0); return; }
    if (P.tun6.w == 9.0) { o = vec4(corrA, corrB, rsq, 1.0); return; }
    if (P.tun6.w == 3.0) { o = vec4(texture(uSrc, vec2(u, v)).rgb, 1.0); return; }

    /* Depth debug view (v1.12, Ctrl+Shift+9): instead of the two views, the same image to both eyes (it is seen flat,
       without relief). Left of the line (tun11.z), the image as it arrives; right of it, the map. Grey = the depth the
       weave uses, already refined and with the signs rested (white = near); orange = where the saliency weighs, which is
       the one that chooses the plane in Auto (relative to that estimation's point that weighs most); cyan = what falls on
       the screen plane (tun4.z), what stays still and sharp. */
    if (P.tun11.y == 1.0 && P.tun4.x == 1.0) {
        if (gl_FragCoord.x < P.tun11.z * P.res.x) {
            o = vec4(toPanel(depthComparisonSource(fuv)), 1.0);
            return;
        }
        float d = P.tun10.y == 1.0 ? profFuente(fuv, 1.0, 1.0) : texture(uDepth, fuv).r;
        vec3 c = vec3(d);
        /* On the desktop there is no saliency (uSal carries its wallpaper video): orange is what stands ahead of the
           screen plane, a window brought forward or what comes out of a video */
        float relief = kScenes ? smoothstep(0.016, 0.040, d - P.tun4.z) : smoothstep(0.15, 0.85, texture(uSal, fuv).r);
        c = mix(c, vec3(1.0, 0.45, 0.05) * (0.3 + 0.7 * d), 0.85 * relief);   /* with its shadow */
        c = mix(c, vec3(0.0, 0.85, 1.0), 0.9 * (1.0 - smoothstep(0.008, 0.016, abs(d - P.tun4.z))));
        /* and the source's image on top, as much as tun19.z says (0 = only the map; 1 = only the image): half way one
           sees whether the map's edges fall on the image's edges */
        if (P.tun19.z > 0.0) c = mix(c, depthComparisonSource(fuv), clamp(P.tun19.z, 0.0, 1.0));
        o = vec4(toPanel(c), 1.0);
        return;
    }

    float lx = (P.tun2.w == 1.0) ? 0.0 : 0.5;   /* order of eyes validated in the Hub */
    float rx = (P.tun2.w == 1.0) ? 0.5 : 0.0;
    /* "3D Depth" separates the two views in opposite directions (more parallax);
       "3D Popout" shifts the whole pair (moves the convergence plane). */
    float dep = P.tun3.w;
    float cnv = P.tun1.w;
    vec2 head = vec2(P.tun9.x, P.tun18.w);
    if (kScenes) head = desktopHeadMotion(px, P.res.xy, head);
    vec2 leftView = head + vec2(-1.0, 0.0), rightView = head + vec2(1.0, 0.0);
    vec3 L, R;
    if (fundidoFranja >= 1.0 || (franja && P.tun11.x == 1.0)) {
        L = vec3(0.0);        /* fully in the strip: the 3D views are not needed, they are put below */
        R = L;
    } else if (USE_FINE_CONVERTER) {
        /* Normal video with fine edges (v0.89): each eye's view is searched over the source's depth (see buscaVista). The
           flat areas' jitter is added as before, except in the filled holes. */
        float gFn = P.tun7.x > 0.0 ? P.tun7.x : 1.0;
        float gNn = P.tun7.y > 0.0 ? P.tun7.y : 1.0;
        /* probe 15 (workshop): the source's refined depth, as it is */
        if (P.tun6.w == 15.0) {
            o = vec4(vec3(profFuente(fuv, gFn, gNn)), 1.0);
            return;
        }
        vec4 bI = buscaVista(fuv, leftView, gFn, gNn);
        vec4 bD = buscaVista(fuv, rightView, gFn, gNn);
        /* probe 14 (workshop): how much each eye shifts (0.5 = nothing; 1/80 per pixel) and the holes */
        if (P.tun6.w == 14.0) {
            o = vec4(0.5 + bI.x * P.res.x / 80.0, 0.5 + bD.x * P.res.x / 80.0, 0.25 * step(1e-7, bI.z) + 0.5 * step(1e-7, bD.z) + 0.2 * profFuente(fuv, gFn, gNn), 1.0);
            return;
        }
        // Sharpness and jitter can pull moving wallpaper color into a stationary border.
        bool guardBorder = kScenes && P.tun10.w == 5.0 &&
                           (P.seeThrough.x > 0.0 || (P.tun19.y > 0.0 && (P.tun5.x != 0.0 || P.tun9.z > 0.0)));
        bool leftBorder = guardBorder && videoWallpaperBorder(fuv, bI);
        bool rightBorder = guardBorder && videoWallpaperBorder(fuv, bD);
        if (P.tun5.x != 0.0) {
            float r = (fract(sin(dot(floor(px), vec2(12.9898, 78.233))) * 43758.5453) - 0.5) * P.tun5.x / P.res.x;
            bI.x += leftView.x * r * (bI.z > 0.0 || leftBorder ? 0.0 : 1.0);
            bD.x += rightView.x * r * (bD.z > 0.0 || rightBorder ? 0.0 : 1.0);
        }
        vec2 q6 = fuv;
        if (P.tun3.z == 1.0)
            q6.y = 1.0 - q6.y;
        /* WITHOUT the "convergence" (cnv). In the earlier path both eyes' colour was read shifted by cnv (15 pixels with
           "3D Output" at 50) and the map was not: map and image were 2.4 mm out of register at all the edges, and that is
           where the double strip next to each object came from (MEASURED with probe 14: the map's edge at x = 1400 and the
           colour's at x = 1385). Shifting both eyes the same does not change the relief: it only moves the image sideways,
           so here it is not done. */
        float sentidoY = P.tun3.z == 1.0 ? -1.0 : 1.0;   /* (2.4.1) the up and down, in the source's rows */
        vec2 qI = q6 + vec2(bI.x, sentidoY * bI.w);
        vec2 qD = q6 + vec2(bD.x, sentidoY * bD.w);
#ifdef SPATIALHUB_DESKTOP_WEAVE
        // Independent eyes on the native desktop. The title-only rows use
        // the general pipeline, so no per-fragment stack walk is compiled here.
        L = bI.z > 0.0 ? holeColour(fuv,bI,leftView,gFn,gNn)
                       : surfaceColour(qI,bI,leftBorder,leftView,gFn,gNn);
        R = bD.z > 0.0 ? holeColour(fuv,bD,rightView,gFn,gNn)
                       : surfaceColour(qD,bD,rightBorder,rightView,gFn,gNn);
        if (kScenes && P.tun10.w == 5.0 && HAS_REFINED_DEPTH) {
            L = windowShadow(L,bI,leftView,gFn,gNn);
            R = windowShadow(R,bD,rightView,gFn,gNn);
        }
#else
        // Keep one copy of the rear-window and compositing paths. Inlining
        // them twice can fail during shader execution on software Vulkan.
        L = R = vec3(0.0);
        for (int eye = 0; eye < 2; ++eye) {
            vec4 hit = eye == 0 ? bI : bD;
            vec2 ray = eye == 0 ? leftView : rightView;
            vec3 col = hit.z > 0.0 ? holeColour(fuv, hit, ray, gFn, gNn)
                : surfaceColour(eye == 0 ? qI : qD, hit, eye == 0 ? leftBorder : rightBorder, ray, gFn, gNn);
            if (kScenes && P.tun10.w == 5.0 && HAS_REFINED_DEPTH)
                col = windowShadow(col,hit,ray,gFn,gNn);
            if (eye == 0) L = col; else R = col;
        }
        if (kScenes && P.tun19.x > 0.0) {
            /* what each eye sees there; in an uncovered hole, the depth of what is behind, out of its shift */
            float dI = bI.z > 0.0 && P.tun4.y > 1e-6 ? bI.y / P.tun4.y + P.tun4.z : bI.y, dD = bD.z > 0.0 && P.tun4.y > 1e-6 ? bD.y / P.tun4.y + P.tun4.z : bD.y;
            L = scene(L, fuv, leftView, dI, gFn, gNn, 0.5);   /* which half of a video is whose, as in the side by side ones (lx, rx) */
            R = scene(R, fuv, rightView, dD, gFn, gNn, 0.0);
        }
#endif
        /* probes 16 and 17 (workshop, experimental branch): the whole view of the left or right eye, before weaving it; to
           look at the edges by eye */
        if (P.tun6.w == 16.0) { o = vec4(L, 1.0); return; }
        if (P.tun6.w == 17.0) { o = vec4(R, 1.0); return; }
        if (P.tun2.w == 1.0) { vec3 t = L; L = R; R = t; }
    } else if (P.tun4.x == 1.0) {
        /* Normal video (a single image): the depth map says how much each eye has to be shifted. What is on the reference
           plane (tun4.z) does not move; what is in front comes out of the screen and the background goes inwards. */
        float pendienteI, pendienteD;
        vec4 mp = mapaCubico(fuv);
        pendienteI = abs(mp.y);
        pendienteD = abs(mp.w);
        /* At the map's edges it comes out blurred: shifting too much there stretches the colour into a comb. Where the
           depth changes fast horizontally the shift is trimmed, so the edge stays in its place instead of smearing.
           CantoSuave is how much map change per point it takes not to prune anything: below that the trimming falls in
           proportion, and the limit of 0.10 is that an edge never keeps less than a tenth of the relief. It comes through
           tun5.w (ODYSSEYVK_CANTO); 0 means the default. Mind the pair: the hole filling (src/hoyos.cpp) makes the map
           sharper at the edge, and a sharper map makes this pruning cut more. Low CantoSuave = an edge with more relief;
           high = a stiller edge. */
        const float CantoSuave = P.tun5.w > 0.0 ? P.tun5.w : 0.004;
        float cantoI = clamp(CantoSuave / max(pendienteI, 0.00001), 0.10, 1.0);
        float cantoD = clamp(CantoSuave / max(pendienteD, 0.00001), 0.10, 1.0);
        /* `relI`/`relD`: how much of the shift is applied. With the cubic it is the edge trimming; with the guided
           upscaling the edge already falls in its place and there is no blurred strip to prune, so it goes whole.
           `cantoI`/`cantoD` still rule over the jitter (only on flat areas). */
        float relI = cantoI, relD = cantoD;
        /* Layers by depth: what is behind the rest plane and what is in front can be stretched separately (tun7.x and
           tun7.y; 0 in the slot = without scaling, which is how it came). The side is looked at on the map already sampled
           towards each eye, so an object that crosses the plane is stretched differently in each eye: it is the same
           criterion as the Windows converter's near/far bands (near_diff_scale / far_diff_scale), not a classification of
           objects. On the plane itself the shift is 0 from both sides, so the change is continuous: the only thing that
           breaks is the slope, which is exactly what one wants to control. */
        const float gFondo = P.tun7.x > 0.0 ? P.tun7.x : 1.0;
        const float gFrente = P.tun7.y > 0.0 ? P.tun7.y : 1.0;
        if (P.tun8.x == 1.0) {
            vec2 g = mapaGuiado(fuv, vec2(mp.x, mp.z), gFondo, gFrente);
            mp.x = g.x;
            mp.z = g.y;
            relI = 1.0;
            relD = 1.0;
        }
        float sI = (mp.x - P.tun4.z) * P.tun4.y * relI * (mp.x < P.tun4.z ? gFondo : gFrente);
        float sD = (mp.z - P.tun4.z) * P.tun4.y * relD * (mp.z < P.tun4.z ? gFondo : gFrente);
        /* Push per layer (tun7.z for what is behind, tun7.w for what is in front), in panel points: a FIXED shift added to
           the relief, to take a whole band to a given plane. It is scene_dspr's far_diff_popup and the depth_offset of
           degraph's overlay layer in the Windows config. The side is decided on the already computed shift and interpolated
           over a smooth zone of 1.5 points around the rest plane instead of switching at once, so that an object crossing
           the plane does not break: what changes is the plane each layer goes to, not the continuity. It goes BEFORE the
           limits per eye, which still rule. */
        if (P.tun7.z != 0.0 || P.tun7.w != 0.0) {
            const float Blando = 1.5;
            float bandaI = 0.5 + 0.5 * smoothstep(-Blando, Blando, sI * P.res.x);
            float bandaD = 0.5 + 0.5 * smoothstep(-Blando, Blando, sD * P.res.x);
            sI += mix(P.tun7.z, P.tun7.w, bandaI) / P.res.x;
            sD += mix(P.tun7.z, P.tun7.w, bandaD) / P.res.x;
        }
        /* Samsung's program moves the shift in jumps and on flat areas (wall, sky) bands are seen: that is why it adds a
           jitter of 0.25 to 0.4 px to the map. Here it is added the same way, but only where the map is flat (canto = 1),
           which is exactly where the band is seen and where the jitter goes unnoticed because the background colour is
           even. */
        if (P.tun5.x != 0.0) {
            float r = fract(sin(dot(floor(px), vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
            sI += r * (P.tun5.x / P.res.x) * cantoI;
            sD += r * (P.tun5.x / P.res.x) * cantoD;
        }
        /* Samsung's program's limits per eye: -9.98 px inwards and +12.67 px outwards (0 in tun5.y/z = no limit, which is
           how it had been working) */
        if (P.tun5.y > 0.0 || P.tun5.z > 0.0) {
            float arriba = P.tun5.y > 0.0 ? P.tun5.y / P.res.x : 1.0;
            float abajo = P.tun5.z > 0.0 ? P.tun5.z / P.res.x : 1.0;
            /* first the smooth compression (if it is on), and the clamp stays only as a safety net for what the fixed push
               per layer or the jitter add */
            float smaxF = max(0.0, 1.0 - P.tun4.z) * P.tun4.y * gFrente;
            float smaxB = max(0.0, P.tun4.z) * P.tun4.y * gFondo;
            sI = clamp(compSuave(sI, arriba, abajo, smaxF, smaxB), -abajo, arriba);
            sD = clamp(compSuave(sD, arriba, abajo, smaxF, smaxB), -abajo, arriba);
        }
        vec2 q4 = fuv;
        if (P.tun3.z == 1.0)
            q4.y = 1.0 - q4.y;                  /* the source may come with the first row at the bottom */
        /* what is in front of the reference plane goes out of the screen: in the left view the content shifts to the right
           and in the right one to the left (it is sampled the other way round from where it moves) */
        float sentidoV = (P.tun3.z == 1.0 ? -1.0 : 1.0) * vistaV(head.y);
        vec2 qI = q4 + vec2(leftView.x * sI + cnv, sentidoV * sI);
        vec2 qD = q4 + vec2(rightView.x * sD + cnv, sentidoV * sD);
        L = realceSujeto(fuente(qI), qI, mp.x);
        R = realceSujeto(fuente(qD), qD, mp.z);
        if (P.tun2.w == 1.0) { vec3 t = L; L = R; R = t; }
    } else if (DRAW_MODE == 2.0) {
        /* converter on but without a depth map yet: both eyes see the same, that is the normal flat image. It is what is
           seen for half a second on turning the converter on and if the network fails; if it fell to the side by side
           branch the screen would be seen split in two. */
        vec2 q3 = fuv;
        if (P.tun3.z == 1.0)
            q3.y = 1.0 - q3.y;
        L = fuente(q3 + vec2(cnv, 0.0));
        R = L;
    } else {
        L = srcHalf(fuv + vec2(cnv + dep, 0.0), lx);
        R = srcHalf(fuv + vec2(cnv - dep, 0.0), rx);
    }
    /* the player bar's rows: the strip (see franjaBarra), which each eye reaches fading from its 3D view */
    if (franja) {
        vec3 fb = franjaBarra(fuv, fundidoFranja);
        L = mix(L, fb, fundidoFranja);
        R = mix(R, fb, fundidoFranja);
    }
    if (franja && P.tun11.x == 1.0) {       /* the earlier strip: the whole frame, untouched */
        L = cuadroEntero(fuv);
        R = L;
    }
    /* (v1.18) the player's box (the thumbnail when hovering the time bar): as it is, in its place and the same for both
       eyes. It was already removed from the views above (srcHalf and fuente) */
    if (P.tun3.y == 0.0 && enRecuadro(fuv)) {
        L = cuadroEntero(fuv);
        R = L;
    }
    /* Single-eye pattern (key `b`, v0.59; 12 = white to the left view, 13 = to the right). The two views are overwritten
       AFTER choosing them and BEFORE the contrast, the crosstalk and the filter, so the weave that comes out is the usual
       one with the hardest possible content: one eye gets all white and the other all black. Looking with a single eye, any
       error of the written pitch against the physical lens is seen as diagonal black/white bands; when the pitch matches,
       the whole screen comes out in a single tone. `F` (swap) flips it here too. */
    if (P.tun6.w == 12.0 || P.tun6.w == 13.0) {
        bool blancoIzq = (P.tun6.w == 12.0) != (P.tun2.w == 1.0);
        L = vec3(blancoIzq ? 1.0 : 0.0);
        R = vec3(blancoIzq ? 0.0 : 1.0);
    }
    if (P.tun6.w == 1.0) { o = vec4(L, 1.0); return; }
    if (P.tun6.w == 2.0) { o = vec4(R, 1.0); return; }
    L = (L - 0.5) * P.tun1.y + 0.5;
    R = (R - 0.5) * P.tun1.y + 0.5;
    L = toPanel(L);
    R = toPanel(R);
    vec3 dRL = R - L;
    float xt = ((1.0 + dot(v3, v3)) * v2.y * v2.y) * P.tun1.x + P.res.w;
    /* Guard: the divisor vanishes if xt reaches 1 and that lets out an infinity that spreads to both eyes (a flat frame, no
       image). With the default numbers xt is around 0.013 and the crosstalk keys move it 0.002 at a time, so this limit is
       never touched. */
    xt = clamp(xt, -4.0, 0.90);
    xt = xt / (1.0 - xt);
    xt = clamp(xt, -12.0, 12.0);
    vec3 Lp = L - xt * dRL;
    vec3 Rp = R + xt * dRL;
    /* workshop probes: 5 = the crosstalk factor (with +1 to be able to see the sign) · 10 = the left view already corrected
       · 11 = the right one corrected */
    if (P.tun6.w == 5.0) { o = vec4(clamp(xt * 0.5 + 0.5, 0.0, 1.0), clamp(xt, 0.0, 1.0), clamp(-xt, 0.0, 1.0), 1.0); return; }
    if (P.tun6.w == 10.0) { o = vec4(Lp, 1.0); return; }
    if (P.tun6.w == 11.0) { o = vec4(Rp, 1.0); return; }

    vec3 outc;
    /* Jitter of the phase itself (ODYSSEYVK_FASE_TEMBLOR, in cycles; 0 = as before). With the default filter slope (10)
       going from one view to the other is almost a step, and its harmonics fall by aliasing at 4.34 · 8.17 · 10.73 panel
       px, that is 0.75 · 1.4 · 1.9 mm: very fine vertical bands all over the screen, seen even if there is no relief at
       all. Moving each point's phase by +-0.1 of a cycle those harmonics go down some five times and the fundamental (the
       one that makes the 3D) is hardly touched. The number is the same for the three channels, so that the jitter does not
       dirty the colour. */
    float jr = 0.0;
    if (P.tun6.x != 0.0)
        jr = (fract(sin(dot(floor(px), vec2(39.3467, 11.1355))) * 24634.6345) - 0.5) * P.tun6.x;
    /* Separate fine ramp (ODYSSEYVK_RAMPA_X / _Y, carrier cycles per panel pixel). Tightening or loosening the pitch of the
       written grid without touching the rest. The lens's ramp (v4) also has inside the offsets between the red, green and
       blue channels, and scaling it whole with "paso" shifts those offsets and loosens the slant a little. Measuring the
       written frame with FFT (tools/paso_rejilla.py, solid 3840x2160 frame):
         ramp 0           -> kx 0.4473  ky -0.1598  period 2.2358 px = 0.34744 mm
         ramp -0.00277    -> kx 0.4500  ky -0.1598  period 2.2224 px = 0.34536 mm
         paso 0.995       -> kx 0.4500  ky -0.1589  period 2.2224 px = 0.34536 mm
       Both get the pitch right (Windows's, measured on a photo, is 2.2217 px = 0.34530 mm) but the ramp leaves the slant
       exact and the pitch loosens it by 0.0009. The response is 1:1: each 0.001 of ramp moves the measured kx by 0.001.
       The number has the opposite sign to the adjustment sought in the measured period: the carrier that comes out of the
       screen is the mirror of the written one, so to SHORTEN the period (raise kx) ramp has to be SUBTRACTED in x. px.y
       goes downwards in Vulkan; the lab instrument's GL copy compensates for it so that the same number means the same. */
    float rampa = (P.tun6.y != 0.0 || P.tun6.z != 0.0)
                ? fract(P.tun6.y * px.x + P.tun6.z * px.y) : 0.0;
    /* workshop probe 18 (v1.63): thirteen columns, each with its phase, 0.04 cycles apart and the seventh as it is. It says which
       phase lets the least light into the other eye (spatialhub screentest phase) */
    float escalon = P.tun6.w == 18.0 || P.tun6.w == 20.0 ? (floor(u * 13.0) - 6.0) * 0.04 : 0.0;
    /* probe 19: the same ladder in each third of the width, to measure the phase place by place */
    if (P.tun6.w == 19.0) escalon = (floor(fract(u * 3.0) * 13.0) - 6.0) * 0.04;
    for (int c = 0; c < 3; c++) {
        float phase = fract(base + v4[c] * P.tun2.y + P.tun2.x - 0.25 + jr + rampa + escalon);
        float t = 2.0 * phase - 1.0;
        float w = clamp(-abs(t) * P.res.z + P.res.z * 0.5 + 0.5, 0.0, 1.0);
        if (P.tun6.w == 4.0) { outc[c] = w; continue; }
        outc[c] = mix(Rp[c], Lp[c], w);
    }
    /* probe 20 (v1.65): the ladder of 18 with one colour in each third of the height, red, green and blue, to see whether the three
       leak at the same phase (spatialhub screentest colours) */
    if (P.tun6.w == 20.0) outc *= v < 1.0 / 3.0 ? vec3(1.0, 0.0, 0.0) : v < 2.0 / 3.0 ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0);
    o = vec4(outc, 1.0);
}

/* ------------------------------------------------------------------------------------------------------------------
   (v1.18) ShaderBeam in the viewer. Rodolfo, pointing to https://github.com/mausimus/ShaderBeam: «create this one too».
   ShaderBeam (mausimus, MIT) runs over the Windows desktop the «Blur Busters CRT Beam Simulator» by Mark Rejhon
   (@BlurBusters) and Timothy Lottes (@NOTimothyLottes), MIT 2024: on each panel refresh only the strip a CRT's beam would
   go through is lit, and what does not fit in that strip (the light pixels) is spread over the following refreshes, like
   the phosphor that takes time to go out. The eye integrates the brightness of a whole CRT refresh and stops seeing the
   trail a sample-and-hold panel puts: less blur when moving, in exchange for brightness.
   Here it goes at the end of the weave (after weaving, per subpixel: each channel goes its own way, as in the original) and
   before the interface, which does not flicker. It is ShaderBeam's «frame-ahead» mode: the three frames the original looks
   at are the same one, the last; the viewer only changes frame at the start of each CRT refresh (vkview.cpp). The
   computations are the original's (ShaderBeam's CRTBeamSimulator.hlsl), untouched.
   ------------------------------------------------------------------------------------------------------------------ */
/* (v1.70) with the gamma negative, a plain power: it is how the desktop reads an sRGB window (and native_out.frag, the HDR10 one), so
   the light of the refreshes of a CRT refresh adds up to the usual one at every grey. With the original's curve (below), MEASURED
   with tools/prueba_haz.cpp, 27 % of the light of an 8/255 was lost and 44 % of a 4/255: the shadows of a film */
float hazALineal(float c, float g)
{
    if (g < 0.0) return pow(max(c, 0.0), -g);
    return c > 0.04045 ? pow(c * (1.0 / 1.055) + 0.055 / 1.055, g) : c * (1.0 / 12.92);
}
float hazASrgb(float c, float g)
{
    /* the original's clamp(j.x, c*j.y, ...), with min/max: in GLSL a clamp with the lower limit above the upper one is
       undefined, and in HLSL it gives this */
    if (g < 0.0) return pow(max(c, 0.0), -1.0 / g);
    return min(max(0.0031308 * 12.92, c * 12.92), pow(c, 1.0 / g) * 1.055 - 0.055);
}
/* where this pixel falls in the scan, from 0 to 1 */
float hazTubo()
{
    const int dir = int(P.tun13.y + 0.5);
    if (dir == 1) return fuv.y;                 /* fuv.y = 0 is the top */
    if (dir == 2) return 1.0 - fuv.y;
    if (dir == 3) return fuv.x;
    if (dir == 4) return 1.0 - fuv.x;
    return 0.0;
}
/* (v1.70) not even a white is lit here on this refresh: there is nothing to weave */
bool hazOscuro()
{
    if (P.tun12.x == 2.0) return P.tun13.z == 0.0;
    if (P.tun13.z < 0.0) return false;   /* simple BFI */
    const float N = P.tun12.y, L = N * P.tun12.w, t = hazTubo() * N, a = P.tun12.z * N, b = a + 1.0;
    for (int k = -1; k <= 1; k++) {
        const float ini = t + float(k) * N;
        if (min(ini + L, b) > max(ini, a)) return false;
    }
    return true;
}
vec3 haz(vec3 c)
{
    const float g = P.tun13.x;
    const float N = P.tun12.y;                  /* panel refreshes per CRT refresh */
    c = clamp(c, 0.0, 1.0);                     /* with a lot of ghost reduction it goes over: there is no more light than a white's */
    // One full scan per refresh: pow(pow(c, gamma) * gain, 1/gamma)
    // is c times one uniform. Preserve the clamp for overbright ghost correction.
    if (P.tun12.x < 0.0) return c * P.tun13.z;
    const vec3 L = vec3(hazALineal(c.r, g), hazALineal(c.g, g), hazALineal(c.b, g)) * (N * P.tun12.w);
    vec3 r = L;
    if (P.tun12.x > 0.0) {
        const float tuboCuadro = hazTubo() * N;
        const float fIni = P.tun12.z * N, fFin = fIni + 1.0;
        /* the three CRT refreshes from back to front (the one before the previous, the previous and the coming one), each with
           its budget of photons L since the beam goes by; what falls inside this panel refresh */
        r = vec3(0.0);
        for (int k = -1; k <= 1; k++) {
            const float ini = tuboCuadro + float(k) * N;
            r += max(vec3(0.0), min(vec3(ini) + L, vec3(fFin)) - max(vec3(ini), vec3(fIni)));
        }
        r = mix(r, vec3(0.0), lessThanEqual(L, vec3(0.0)));
        // Lost scan protection mixes with constant light before gamma.
        if (P.tun13.z < 0.0) r = mix(r, L / N, -P.tun13.z);
    }
    return clamp(vec3(hazASrgb(r.r, g), hazASrgb(r.g, g), hazASrgb(r.b, g)), 0.0, 1.0);
}

void main()
{
    // Use a single call so the driver does not have to inline the entire weave twice at pipeline creation.
    const bool offscreen = DRAW_MODE == 1.0 || DRAW_MODE == 3.0 || DRAW_MODE == 4.0;
    if (!offscreen && P.tun12.x > 0.0 && P.tun13.w < 1.0 && hazOscuro()) {
        o = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    tramar();
    if (offscreen) return;
    /* (v1.18) ShaderBeam's debug view (haz.h): without the beam to the left of the line and with it to the right, and
       across both a band of white bars that advance one step per CRT refresh. Followed with the eyes, on the left they come
       out smeared (sample and hold) and on the right thin: if they look the same, it is not working */
    /* (v1.25) the line is no longer fixed in the middle (it is dragged from the panel, tun15.x) and the band is thinner and
       goes at the bottom (tun15.y to tun15.z), with an edge above and below so that it does not look like a cut in the
       image */
    bool conHaz = true;
    const bool depura = P.tun13.w >= 1.0;
    if (depura) {
        if (fuv.y > P.tun15.y && fuv.y < P.tun15.z && fuv.x >= P.tun15.w) {
            const float u = fract((fuv.x - (P.tun13.w - 1.0)) * 8.0);
            const float filo = min(fuv.y - P.tun15.y, P.tun15.z - fuv.y);
            o.rgb = filo < 0.0012 ? vec3(0.16) : vec3(u < 0.10 ? 1.0 : 0.0);
        }
        conHaz = fuv.x >= P.tun15.x;
    }
    if (conHaz && P.tun12.x != 0.0) {
        if (P.tun12.x == 2.0) {
            if (P.tun13.z == 0.0) o.rgb = vec3(0.0);   /* simple BFI: one refresh lit and the rest black */
        } else {
            o.rgb = haz(o.rgb);
        }
    }
    if (depura && abs(fuv.x - P.tun15.x) < 0.0009) o.rgb = vec3(1.0, 0.55, 0.0);   /* the line between the two parts */
}
