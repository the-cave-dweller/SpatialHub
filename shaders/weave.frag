#version 450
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
                      w = 1 the map brings in .gba the colour of the image that gave it · w = 2 (v1.45) and the depth is the
                      game's own, exact: where the colour cannot decide, the map does · w = 3 the game's, as before 1.43 · w = 4
                      (v1.47) the game's, with each point's colour read from the image of NOW */
    vec4 tun11;    /* x = 1: the player bar's rows are shown whole and as they are, as from v0.81 to v0.89
                      (`barra_2d = entera`), instead of the new strip (v0.90) ·
                      y = 1: the depth debug view (v1.12, see below) ·
                      w (v1.18): the side by side split video is "full" (each image at its size, with black
                      bars above and below): how much each view is enlarged vertically, from 1 to 2 (0 = half,
                      nothing); see aProporcion */
    vec4 tun12;    /* (v1.18) ShaderBeam, the simulator of a CRT's beam (see haz() at the end): x mode (0 off, 1 CRT
                      beam, 2 simple BFI) · y panel refreshes per CRT refresh (165/60 = 2.75; it may not be an
                      integer) · z where the beam is on this refresh, from 0 to 1 · w gain against blur (0.5 =
                      half the brightness and less trail) */
    vec4 tun13;    /* x panel gamma (2.2; (v1.70) negative = a plain power, see hazALineal) · y scan direction (0 none, 1 from top to bottom, 2 from bottom to top, 3
                      from left to right, 4 from right to left) · z = 1 in simple BFI: this refresh is lit · w the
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
    vec4 tun18;
    vec4 tun19;    /* (2.0) Full 3D mode's wallpaper (see scene): x which, 0 = only Plasma's · y the time, in seconds · z the screen's height over its
                      width · w how much of it there is, from 0 to 1 */
    vec4 tun20;    /* (2.0) of the wallpaper too: x how many, 1 = as it comes · y = 1: what floats in a screen saver goes in front too */
    vec4 folk[24]; /* (2.0) the penguins: xy their feet, in widths of the screen · z how near, -1 = none · w what it does + 8 its look + 64 if it looks to
                      the right + 128 if it is a rodent + 256 if a kitten + 512 if one that peeks (then: where it looks, + 4 over the top, and how much is out), and its step in the fraction */
} P;

layout(location = 0) in vec2 fuv;
layout(location = 0) out vec4 o;
/* (2.0) with Full 3D mode's scenes or without them: without, the compiler does not get to see them. They are long, and it is the same shader of every
   session: MEASURED on 1 Dec, without the driver's cache, 4.5 s to open without them and 7.2 with them */
layout(constant_id = 0) const bool kScenes = false;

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
    return P.tun14.z > P.tun14.x && w.x >= P.tun14.x && w.x <= P.tun14.z && w.y >= P.tun14.y && w.y <= P.tun14.w;
}

bool aProporcion(inout vec2 q)
{
    float s = P.tun11.w;
    if (s < 1.0) return true;
    q.y = 0.5 + (q.y - 0.5) / s;
    q.x = 0.5 + (q.x - 0.5) * (2.0 / s);
    return q.x >= 0.0 && q.x <= 1.0;
}

vec3 fuente(vec2 q)
{
    if (P.tun10.x == 1.0) {
        if (!aProporcion(q)) return vec3(0.0);
        q.x = min(clamp(q.x, 0.0, 1.0) * 0.5, 0.5 - 0.5 / float(textureSize(uSrc, 0).x));
        /* (v1.18) where the player's box fell on the left image, what the right one shows */
        if (enRecuadro(vec2(q.x, P.tun3.z == 1.0 ? 1.0 - q.y : q.y))) q.x += 0.5;
    }
    return texture(uSrc, q).rgb;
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
    float H[16];
    float lo = 1e9, hi = -1e9, dlo = 1.0, dhi = 0.0;
    for (int i = 0; i < 16; i++) {
        H[i] = desplazTotal(D[i], gF, gN) * P.res.x;      /* in screen pixels */
        lo = min(lo, H[i]);
        hi = max(hi, H[i]);
        dlo = min(dlo, D[i]);
        dhi = max(dhi, D[i]);
    }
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
    if (P.tun10.z == 1.0) {
        ivec2 tam = textureSize(uFino, 0);
        vec2 e = texelFetch(uFino, clamp(ivec2(floor(uv * vec2(tam))), ivec2(0), tam - 1), 0).rg;
        return e.r + e.g / 255.0;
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

/* An eye's view at `uv`. `cam` is where that eye is (-1 the left one, +1 the right one, plus what the head has moved): a
   source point at x with shift s is seen at x - cam*s. Returns (how far one has to move in x to read the colour, the depth
   of what is seen, and 1 if it is a filled hole). */
vec3 buscaVista(vec2 uv, float cam, float gF, float gN) {
    if (abs(cam) < 0.01) {
        return vec3(0.0, profFuente(uv, gF, gN), 0.0);
    }
    float arriba = P.tun5.y > 0.0 ? P.tun5.y / P.res.x : 1.0;
    float abajo = P.tun5.z > 0.0 ? P.tun5.z / P.res.x : 1.0;
    float empuje = max(abs(P.tun7.z), abs(P.tun7.w)) / P.res.x;
    float sHi = min(arriba, max(0.0, 1.0 - P.tun4.z) * P.tun4.y * gN + empuje);
    float sLo = -min(abajo, max(0.0, P.tun4.z) * P.tun4.y * gF + empuje);
    float rango = max(sHi - sLo, 1e-6);
    /* one step every two screen pixels: no edge of more than two pixels is skipped */
    int n = int(clamp(ceil(abs(cam) * rango * P.res.x * 0.5), 2.0, 26.0));
    float paso = rango / float(n);
    float sA = sHi, hA = desplazTotal(profFuente(uv + vec2(cam * sA, 0.0), gF, gN), gF, gN);
    float sB = sA, hB = hA;
    bool dado = hA >= sA;
    for (int k = 1; k <= n && !dado; k++) {
        sB = sHi - float(k) * paso;
        hB = desplazTotal(profFuente(uv + vec2(cam * sB, 0.0), gF, gN), gF, gN);
        if (hB >= sB) {
            dado = true;
        } else {
            sA = sB;
            hA = hB;
        }
    }
    if (!dado) {
        return vec3(cam * hB, profFuente(uv + vec2(cam * hB, 0.0), gF, gN), 0.0);   /* it should not happen: the background always stops it */
    }
    for (int i = 0; i < 5; i++) {      /* refine between the last free point and the first covered one */
        float sM = 0.5 * (sA + sB);
        float hM = desplazTotal(profFuente(uv + vec2(cam * sM, 0.0), gF, gN), gF, gN);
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
        float anchoPx = abs(cam) * (hB - hA) * P.res.x;
        return vec3(cam * sA, hA, clamp((sB - hA) / (hB - hA), 1e-4, 1.0) + 4.0 * floor(anchoPx + 0.5));
    }
    /* a surface: the shift is exactly its height (on flat areas it comes out exact, without the small bias of the search's
       last stretch) */
    float s = clamp(hB, sB, sA);
    return vec3(cam * s, profFuente(uv + vec2(cam * s, 0.0), gF, gN), 0.0);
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
    return fuente(q + vec2((izq ? vistaIzq() : vistaDer()) * s + P.tun1.w, 0.0));
}
/* --- detail enhancement on the subject (v0.68, the Hub's inpaint.unsharp_mask) ----------------- Read from its NV
   assembly: detail = image - blurred image (mip level 2, 4 x 4 points); a noise gate smoothstep(t/2, t, |detail|) with t =
   0.05 (1 + luminance/2); it is added with strength 0.4; and all that only near the subject: it fades with smoothstep(0.2,
   0.3, distance to the focus). A subject sharper than the background stands out from it: it is one of the photographic
   depth cues (selective focus), not one of those of two eyes. Here there are no mips of the source: the blur is four
   bilinear reads at +-1.5 points, which together cover a 5 x 5 square without the centre's cross. `c` is the colour already
   read at `q` (THAT eye's coordinate) and `d` its depth in the map. */
vec3 realceSujeto(vec3 c, vec2 q, float d) {
    float fuerza = P.tun9.z;
    if (fuerza <= 0.0)
        return c;
    float suj = P.tun9.y >= 0.0 ? P.tun9.y : P.tun4.z;
    float lejos = smoothstep(0.2, 0.3, abs(d - suj));
    if (lejos >= 1.0)
        return c;                      /* outside the subject the four reads are not spent */
    vec2 t = 1.5 / vec2(textureSize(uSrc, 0));
    if (P.tun10.x == 1.0)
        t.x *= 2.0;                    /* the half image is stretched to double: its points measure double */
    vec3 borroso = 0.25 * (fuente(q + vec2(-t.x, -t.y)) + fuente(q + vec2(t.x, -t.y)) +
                           fuente(q + vec2(-t.x, t.y)) + fuente(q + vec2(t.x, t.y)));
    vec3 det = c - borroso;
    float umbral = 0.05 * (1.0 + dot(c, vec3(0.1495, 0.2935, 0.057)));
    float puerta = smoothstep(0.5 * umbral, umbral, length(det));
    vec3 realzado = clamp(c + det * puerta * fuerza, 0.0, 1.0);
    return mix(realzado, c, lejos);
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

/* The colour of an uncovered hole (see buscaVista). `uv` falls on the background pixel next to the cut, `lado` is which way
   the background goes on (+1 or -1), `parte` what fraction of the hole has been covered (0 next to the background, 1 next
   to the object) and `hFondo` that background's height.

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
vec3 rellenoHueco(vec2 uv, float lado, float parteYAncho, float hFondo, float gF, float gN) {
    vec2 pxl = 1.0 / P.res.xy;
    vec2 c = (floor(uv * P.res.xy) + 0.5) * pxl;                /* the centre of the background pixel next to the cut */
    /* buscaVista sends in the same number what part of the hole has been covered and its width in pixels */
    float anchoK = floor((parteYAncho - 1e-5) / 4.0);
    float parte = parteYAncho - 4.0 * anchoK;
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
        if (P.tun10.z == 1.0) {
            ivec2 tam = textureSize(uFino, 0);
            vec2 cl = c;
            for (int k = 0; k < 6; k++) {
                ivec2 p = clamp(ivec2(floor(cl * vec2(tam))), ivec2(0), tam - 1);
                if (texelFetch(uFino, p, 0).b < 0.06)
                    break;
                cl += vec2(lado * pxl.x, 0.0);
            }
            c = cl;
        }
    }
    vec3 cFondo = colorFuente(c);
    float borroso = 0.0;
    if (P.tun10.z == 1.0) {
        ivec2 tam = textureSize(uFino, 0);
        ivec2 p = clamp(ivec2(floor(uv * vec2(tam))), ivec2(0), tam - 1);
        ivec2 q = clamp(p - ivec2(int(lado), 0), ivec2(0), tam - 1);     /* the pixel on the other side of the cut */
        borroso = 1.0 - smoothstep(0.2, 0.45, abs(texelFetch(uFino, q, 0).b - texelFetch(uFino, p, 0).b));
    }
    /* sharp edge: the background next to the cut, averaged with its background neighbours */
    float ry = (1.0 + 2.0 * parte) * pxl.y;
    vec2 punto[3] = vec2[3](c + vec2(0.0, ry), c - vec2(0.0, ry), c + vec2(lado * 1.5 * pxl.x, 0.0));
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
    vec3 tendido = mix(cFondo, colorFuente(cCorte - vec2(lado * pxl.x, 0.0)), parte);
    return mix(nitido, tendido, borroso);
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

/* ---- (2.0) Full 3D mode: the wallpaper in 3D (tun19) ---- Rodolfo: «al full3d mode integra wallpapers en 3d, como de burbujas y cosas sencillas que
   se te ocurran, que conviva esto con plasma». Plasma's wallpaper stays, with its icons and widgets; in front of it, and behind every window, what
   floats: in five layers, each at its depth, drawn apart for each eye, and seen where nothing nearer is. Some of them are in front of the windows:
   «elementos de los wallpapers deben estar sobre las ventanas en algunos de ellos, como las burbujas, en otros pueden pasar frente o detras cuando los
   elementos son solidos» */
vec2 sceneHash(vec2 p)
{
    vec3 a = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    a += dot(a, a.yzx + 33.33);
    return fract((a.xx + a.yz) * a.zy);
}
vec3 sceneHue(float h) { return 0.5 + 0.5 * cos(6.2832 * (h + vec3(0.0, 0.33, 0.67))); }

/* ---- the other scenes, drawn with distances: gnomes, ships and toast. Their own drawing, after the idea of the old screen savers ---- */
float segment(vec2 p, vec2 a, vec2 b) { vec2 d = b - a; return length(p - a - d * clamp(dot(p - a, d) / dot(d, d), 0.0, 1.0)); }
float boxed(vec2 p, vec2 h, float r) { vec2 q = abs(p) - h + r; return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r; }
/* a drawing so far: its colour and how much it covers. `d` in the drawing's units, `px` what a point of the screen measures there */
void lay(inout vec4 o, vec3 c, float d, float px)
{
    float a = clamp(0.5 - d / px, 0.0, 1.0);
    o = vec4(mix(o.rgb, c, a), o.a + (1.0 - o.a) * a);
}
vec3 pick(float h)
{
    if (h < 0.2) return vec3(0.82, 0.16, 0.16);
    if (h < 0.4) return vec3(0.16, 0.42, 0.78);
    if (h < 0.6) return vec3(0.20, 0.58, 0.28);
    if (h < 0.8) return vec3(0.55, 0.25, 0.66);
    return vec3(0.90, 0.56, 0.12);
}
/* a gnome on its feet at 0,0, one unit tall, walking to the right; `s` is its step */
vec4 gnome(vec2 p, vec2 r, float s, float px)
{
    vec4 o = vec4(0.0);
    float lift = 0.018 * abs(sin(s));
    p.y -= lift;
    vec3 hat = pick(r.x), coat = pick(fract(r.x * 3.7 + r.y)), beard = r.y < 0.35 ? vec3(0.95) : r.y < 0.7 ? vec3(0.80, 0.78, 0.74) : vec3(0.85, 0.62, 0.34);
    vec3 skin = vec3(0.96, 0.78, 0.64), dark = vec3(0.17, 0.12, 0.10);
    float fat = 0.17 + 0.05 * r.y;
    for (int f = 0; f < 2; f++) {                                  /* boots */
        float q = s + 3.1416 * float(f);
        vec2 at = vec2(0.085 * sin(q), 0.045 + 0.05 * max(0.0, cos(q)) - lift);
        lay(o, dark, boxed(p - at - vec2(0.025, 0.0), vec2(0.075, 0.042), 0.035), px);
    }
    lay(o, coat, boxed(p - vec2(0.0, 0.24), vec2(fat, 0.175), 0.13), px);   /* the coat and its belt */
    lay(o, dark, boxed(p - vec2(0.0, 0.205), vec2(fat * 0.985, 0.024), 0.004), px);
    lay(o, vec3(0.93, 0.76, 0.24), boxed(p - vec2(fat * 0.35, 0.205), vec2(0.034, 0.032), 0.006), px);
    if (r.y > 0.55) {                                              /* a lantern, or a stick over the shoulder */
        lay(o, vec3(0.45, 0.30, 0.18), segment(p, vec2(0.10, 0.30), vec2(0.30, 0.34)) - 0.014, px);
        lay(o, vec3(1.0, 0.84, 0.36), boxed(p - vec2(0.31, 0.26), vec2(0.042, 0.055), 0.016), px);
    } else if (r.x > 0.5) {
        lay(o, vec3(0.45, 0.30, 0.18), segment(p, vec2(-0.30, 0.56), vec2(0.16, 0.26)) - 0.015, px);
        lay(o, pick(fract(r.y * 7.0)), length(p - vec2(-0.30, 0.50)) - 0.085, px);
    }
    lay(o, coat * 0.82, segment(p, vec2(-0.01, 0.34), vec2(0.11 + 0.05 * sin(s), 0.27)) - 0.048, px);   /* the near arm */
    lay(o, skin, length(p - vec2(0.125 + 0.05 * sin(s), 0.265)) - 0.042, px);
    lay(o, skin, length(p - vec2(0.03, 0.52)) - 0.115, px);        /* the face, the beard, the nose, the eye */
    vec2 b = p - vec2(0.065, 0.40);
    lay(o, beard, max(length(b * vec2(1.0, 0.72)) - 0.125, b.y - 0.085), px);
    lay(o, vec3(0.93, 0.62, 0.52), length(p - vec2(0.135, 0.515)) - 0.040, px);
    lay(o, dark, length(p - vec2(0.085, 0.555)) - 0.015, px);
    vec2 h = p - vec2(0.02, 0.585);                                /* the hat, which bends at the tip */
    float bend = h.y * h.y * (0.35 + 0.25 * sin(s * 0.5));
    float w = 0.165 * (1.0 - h.y / 0.44);
    lay(o, hat, max(max(abs(h.x + bend) - w, -h.y), h.y - 0.44) * 0.85, px);
    lay(o, hat * 0.78, boxed(h - vec2(0.0, 0.008), vec2(0.172, 0.030), 0.028), px);
    return o;
}
/* a ship that goes to the right, from -0.5 to 0.5 */
vec4 ship(vec2 p, vec2 r, float t, float px)
{
    vec4 o = vec4(0.0);
    vec3 hull = mix(vec3(0.74, 0.78, 0.84), pick(r.x), 0.30), trim = pick(fract(r.y * 5.3 + r.x));
    float flame = 0.16 + 0.05 * sin(t * 31.0 + r.x * 20.0) + 0.03 * sin(t * 53.0);
    if (r.y < 0.34) {                                              /* a rocket */
        vec2 q = p + vec2(0.36, 0.0);
        lay(o, vec3(1.0, 0.62, 0.16), max(abs(q.y) - 0.075 * (1.0 + q.x / flame), max(q.x, -q.x - flame)), px);
        lay(o, vec3(1.0, 0.93, 0.62), max(abs(q.y) - 0.040 * (1.0 + q.x / (flame * 0.6)), max(q.x, -q.x - flame * 0.6)), px);
        vec2 f = vec2(p.x + 0.24, abs(p.y));
        lay(o, trim, max(max(f.y - 0.23 + 1.1 * max(f.x, 0.0), -f.x - 0.13), 0.05 - f.y), px);
        float nose = 0.125 * (1.0 - smoothstep(0.10, 0.50, p.x) * smoothstep(0.10, 0.50, p.x));
        lay(o, hull, max(abs(p.y) - nose, max(p.x - 0.485, -p.x - 0.36)), px);
        lay(o, trim, max(max(abs(p.y) - nose, 0.27 - p.x), p.x - 0.485), px);
        for (int k = 0; k < 2; k++) {
            float e = length(p - vec2(0.12 - 0.20 * float(k), 0.0));
            lay(o, vec3(0.20, 0.24, 0.30), e - 0.066, px);
            lay(o, vec3(0.50, 0.86, 1.0), e - 0.046, px);
        }
    } else if (r.y < 0.67) {                                       /* a saucer */
        float e = length(p * vec2(1.0, 1.75) - vec2(0.0, 0.17)) - 0.21;
        lay(o, vec3(0.58, 0.90, 1.0), e, px);
        lay(o, vec3(0.86, 0.98, 1.0), length(p - vec2(-0.06, 0.14)) - 0.030, px);
        lay(o, hull, length(p * vec2(1.0, 3.6)) - 0.46, px);
        lay(o, hull * 0.66, max(length(p * vec2(1.0, 3.6)) - 0.46, p.y + 0.015), px);
        for (int k = 0; k < 5; k++) {
            float on = step(0.5, fract(t * 1.6 + float(k) * 0.2 + r.x));
            lay(o, mix(trim * 0.55, vec3(1.0, 0.95, 0.60), on), length(p - vec2(-0.32 + 0.16 * float(k), -0.012)) - 0.028, px);
        }
    } else {                                                       /* a fighter */
        vec2 q = p + vec2(0.30, 0.0);
        for (int k = -1; k <= 1; k += 2) {
            vec2 e = q - vec2(0.0, 0.085 * float(k));
            lay(o, vec3(0.36, 0.72, 1.0), max(abs(e.y) - 0.035 * (1.0 + e.x / flame), max(e.x, -e.x - flame)), px);
        }
        vec2 w = vec2(p.x + 0.14, abs(p.y));
        lay(o, hull * 0.72, max(max(w.y + 1.25 * w.x - 0.36, -w.x - 0.16), -w.y), px);
        lay(o, trim, max(max(w.y + 1.25 * w.x - 0.36, -w.x - 0.16), 0.25 - w.y), px);
        lay(o, hull, max(abs(p.y) - 0.115 * (0.48 - p.x), max(p.x - 0.48, -p.x - 0.32)), px);
        lay(o, vec3(0.30, 0.66, 0.95), length((p - vec2(0.10, 0.0)) * vec2(0.55, 1.6)) - 0.062, px);
    }
    return o;
}
/* a slice of toast with wings, that goes to the left and down */
vec4 toast(vec2 p, vec2 r, float t, float px)
{
    vec4 o = vec4(0.0);
    float beat = sin(t * (6.0 + 3.0 * r.x) + 6.28 * r.y);
    for (int k = 0; k < 2; k++) {                                  /* the far wing and, after the slice, the near one */
        if (k == 1) {
            float c = cos(0.22 + 0.10 * r.x), s = sin(0.22 + 0.10 * r.x);
            vec2 q = vec2(c * p.x - s * p.y, s * p.x + c * p.y);
            float loaf = min(boxed(q - vec2(0.0, -0.04), vec2(0.215, 0.215), 0.05), min(length(q - vec2(-0.095, 0.15)) - 0.145, length(q - vec2(0.095, 0.15)) - 0.145));
            lay(o, vec3(0.50, 0.29, 0.13), loaf, px);
            lay(o, mix(vec3(0.95, 0.80, 0.54), vec3(0.80, 0.54, 0.27), r.y), loaf + 0.034, px);
            for (int d = 0; d < 6; d++) {
                vec2 at = (sceneHash(vec2(float(d) * 7.3, r.x * 91.0)) - 0.5) * vec2(0.28, 0.32);
                lay(o, vec3(0.67, 0.43, 0.20), length(q - at) - 0.013, px);
            }
            if (r.x > 0.6) lay(o, vec3(1.0, 0.91, 0.42), boxed(q - vec2(0.02, 0.0), vec2(0.075, 0.060), 0.02), px);   /* some, with butter */
        }
        float side = k == 0 ? 0.07 : 0.0, up = 0.20 * beat * (k == 0 ? 0.8 : 1.0);
        vec2 root = vec2(0.10 + side, 0.10 - side * 0.4);
        for (int f = 0; f < 4; f++) {
            float n = float(f);
            vec2 tip = root + vec2(0.33 - 0.055 * n, 0.17 + up - 0.085 * n);
            lay(o, vec3(0.99, 0.99, 1.0) * (k == 0 ? 0.82 : 1.0 - 0.035 * n), segment(p, root, tip) - (0.062 - 0.008 * n), px);
        }
    }
    return o;
}
/* a penguin on its feet at 0,0, one unit tall, that looks to the right; `doing` as in penguins.h, `s` its step in turns */
vec4 penguin(vec2 p, int doing, float s, int look, float px)
{
    vec4 o = vec4(0.0);
    float a = 6.2832 * s, swing = sin(a);
    vec3 coat = vec3(0.10, 0.11, 0.14), white = vec3(0.97), orange = vec3(0.98, 0.62, 0.13);
    vec3 cloth = look % 4 == 0 ? vec3(0.82, 0.18, 0.18) : look % 4 == 1 ? vec3(0.18, 0.45, 0.80) : look % 4 == 2 ? vec3(0.22, 0.60, 0.32) : vec3(0.60, 0.28, 0.70);
    float tilt = doing == 0 ? 0.35 * swing : doing == 1 ? 0.10 * swing : doing == 4 ? 0.28 * swing : 0.0;
    float c = cos(tilt), n = sin(tilt);
    vec2 q = p - vec2(0.0, 0.05);
    q = vec2(c * q.x + n * q.y, -n * q.x + c * q.y) + vec2(0.0, 0.05);
    if (doing == 4) q.y -= 0.05 * abs(cos(a));
    for (int f = -1; f <= 1; f += 2) {                              /* the feet, on the ground */
        float step1 = doing == 1 ? sin(a + (f > 0 ? 0.0 : 3.1416)) : doing == 0 ? 0.6 * swing * float(f) : 0.0;
        vec2 at = vec2(0.09 * float(f) + 0.05 * step1, 0.030 + (doing == 1 ? 0.030 * max(0.0, cos(a + (f > 0 ? 0.0 : 3.1416))) : 0.0));
        lay(o, orange, boxed(p - at - vec2(0.02, 0.0), vec2(0.085, 0.030), 0.028), px);
    }
    float flap = doing == 0 ? 0.9 + 0.5 * swing : doing == 4 ? 0.7 + 0.6 * swing : doing == 3 ? 1.1 + 0.2 * swing : 0.12 + 0.10 * swing;
    vec2 far = vec2(-0.16, 0.52), near = vec2(0.14, 0.50);
    lay(o, coat * 0.8, segment(q, far, far + 0.26 * vec2(-sin(flap), -cos(flap))) - 0.048, px);
    lay(o, coat, length((q - vec2(0.0, 0.40)) * vec2(1.0, 0.68)) - 0.235, px);       /* the body, its front, the head */
    lay(o, white, length((q - vec2(0.045, 0.36)) * vec2(1.0, 0.66)) - 0.175, px);
    lay(o, coat, length(q - vec2(0.015, 0.765)) - 0.178, px);
    lay(o, white, length((q - vec2(0.075, 0.735)) * vec2(1.0, 0.92)) - 0.108, px);
    float blink = step(0.06, fract(s * 0.37 + float(look) * 0.13));
    for (int e = 0; e < 2; e++) {
        vec2 at = vec2(0.035 + 0.095 * float(e), 0.795);
        lay(o, white, length(q - at) - 0.046, px);
        lay(o, coat, max(length(q - at - vec2(0.012, 0.0)) - 0.024, abs(q.y - at.y) - 0.026 * blink), px);
    }
    lay(o, orange, max(abs(q.y - 0.705) - 0.050 * (1.0 - (q.x - 0.09) / 0.16), max(0.09 - q.x, q.x - 0.25)) * 0.9, px);   /* the beak */
    lay(o, coat, segment(q, near, near + 0.26 * vec2(sin(flap) * 0.75, -cos(flap))) - 0.046, px);
    if (look < 4) {                                                 /* a scarf, or a cap */
        lay(o, cloth, boxed(q - vec2(0.01, 0.600), vec2(0.175, 0.038), 0.034), px);
        lay(o, cloth * 0.85, boxed(q - vec2(-0.10, 0.515), vec2(0.034, 0.085), 0.014), px);
    } else if (look < 7) {
        lay(o, cloth, max(length((q - vec2(0.0, 0.865)) * vec2(1.0, 1.25)) - 0.150, 0.865 - q.y), px);
        lay(o, white, boxed(q - vec2(0.0, 0.872), vec2(0.165, 0.026), 0.024), px);
        lay(o, white, length(q - vec2(-0.02, 0.995)) - 0.040, px);
    }
    return o;
}
/* a rodent on its feet at 0,0, one unit tall, that looks to the right; in the air, under a leaf */
vec4 rodent(vec2 p, int doing, float s, int look, float px)
{
    vec4 o = vec4(0.0);
    float a = 6.2832 * s, swing = sin(a);
    vec3 fur = look % 4 == 0 ? vec3(0.62, 0.42, 0.24) : look % 4 == 1 ? vec3(0.78, 0.60, 0.38) : look % 4 == 2 ? vec3(0.46, 0.34, 0.27) : vec3(0.72, 0.70, 0.68);
    vec3 belly = mix(fur, vec3(0.99, 0.95, 0.88), 0.72), pink = vec3(0.95, 0.66, 0.64), dark = vec3(0.14, 0.10, 0.09);
    vec2 q = p - vec2(0.0, doing == 1 ? 0.025 * abs(cos(a)) : 0.0);
    if (doing == 0) {                                               /* the leaf and its stalk */
        vec2 l = q - vec2(0.02 + 0.03 * swing, 1.02);
        lay(o, vec3(0.45, 0.36, 0.16), segment(q, vec2(0.10, 0.45), l - l + vec2(0.02 + 0.03 * swing, 1.06)) - 0.014, px);
        lay(o, vec3(0.36, 0.64, 0.24), max(length(l * vec2(0.78, 1.35) - vec2(0.0, -0.05)) - 0.34, -l.y - 0.02 + 0.10 * abs(l.x)), px);
        lay(o, vec3(0.26, 0.50, 0.18), max(abs(l.x * 0.35 - l.y + 0.10) - 0.016, length(l * vec2(0.78, 1.35) - vec2(0.0, -0.05)) - 0.30), px);
    }
    lay(o, pink, segment(q, vec2(-0.16, 0.16), vec2(-0.34, 0.10 + 0.06 * swing)) - 0.022, px);
    for (int f = 0; f < 2; f++) {
        float g = a + 3.1416 * float(f);
        vec2 at = doing == 1 ? vec2(0.10 * sin(g) + 0.01, 0.035 + 0.04 * max(0.0, cos(g))) : vec2(0.10 * (float(f) * 2.0 - 1.0), 0.035);
        lay(o, pink, boxed(p - at, vec2(0.070, 0.034), 0.030), px);
    }
    lay(o, fur, length((q - vec2(-0.01, 0.30)) * vec2(1.0, 0.86)) - 0.225, px);
    lay(o, belly, length((q - vec2(0.065, 0.275)) * vec2(1.0, 0.80)) - 0.150, px);
    lay(o, fur * 0.85, length(q - vec2(-0.075, 0.760)) - 0.072, px);
    lay(o, fur, length((q - vec2(0.05, 0.600)) * vec2(0.92, 1.0)) - 0.195, px);
    lay(o, belly, length((q - vec2(0.145, 0.545)) * vec2(0.9, 1.1)) - 0.100, px);
    lay(o, fur, length(q - vec2(0.115, 0.775)) - 0.075, px);
    lay(o, pink, length(q - vec2(0.120, 0.775)) - 0.042, px);
    lay(o, dark, length(q - vec2(0.130, 0.640)) - 0.030, px);
    lay(o, vec3(1.0), length(q - vec2(0.138, 0.650)) - 0.010, px);
    lay(o, dark, length(q - vec2(0.262, 0.585)) - 0.030, px);
    lay(o, vec3(0.99), boxed(q - vec2(0.215, 0.470), vec2(0.026, 0.030), 0.006), px);   /* its teeth */
    float arm = doing == 0 ? 1.3 : 0.25 * swing;
    lay(o, fur * 0.90, segment(q, vec2(0.10, 0.36), vec2(0.10, 0.36) + 0.15 * vec2(sin(arm + 0.6), -cos(arm + 0.6))) - 0.040, px);
    if (look >= 4) lay(o, look % 2 == 0 ? vec3(0.85, 0.22, 0.20) : vec3(0.20, 0.46, 0.82), boxed(q - vec2(0.02, 0.425), vec2(0.165, 0.034), 0.030), px);
    return o;
}
/* how far from a triangle */
float triangle(vec2 p, vec2 a, vec2 b, vec2 c)
{
    vec2 ab = b - a, bc = c - b, ca = a - c;
    float turn = sign(ab.x * ca.y - ab.y * ca.x);
    float e = min(segment(p, a, b), min(segment(p, b, c), segment(p, c, a)));
    vec3 s = turn * vec3((p.x - a.x) * ab.y - (p.y - a.y) * ab.x, (p.x - b.x) * bc.y - (p.y - b.y) * bc.x, (p.x - c.x) * ca.y - (p.y - c.y) * ca.x);
    return all(greaterThan(s, vec3(0.0))) || all(lessThan(s, vec3(0.0))) ? -e : e;
}
/* a kitten on its feet at 0,0, one unit tall, that looks to the right */
vec4 kitten(vec2 p, int doing, float s, int look, float px)
{
    vec4 o = vec4(0.0);
    float a = 6.2832 * s, swing = sin(a);
    vec3 fur = look % 5 == 0 ? vec3(0.93, 0.58, 0.24) : look % 5 == 1 ? vec3(0.22, 0.22, 0.25) : look % 5 == 2 ? vec3(0.96, 0.95, 0.93) : look % 5 == 3 ? vec3(0.60, 0.60, 0.63) : vec3(0.62, 0.44, 0.30);
    vec3 dark = fur * 0.62, pink = vec3(0.96, 0.62, 0.62), ink = vec3(0.10, 0.09, 0.10);
    bool sits = doing == 3;
    vec2 q = p;
    if (doing == 2) q = vec2(p.y - 0.30, -p.x + 0.34);              /* up a wall */
    if (doing == 4) q.y -= 0.16 * abs(sin(a));
    vec2 hip = sits ? vec2(-0.16, 0.20) : vec2(-0.26, 0.34), chest = sits ? vec2(0.06, 0.42) : vec2(0.20, 0.38), head = chest + vec2(sits ? 0.06 : 0.20, 0.30);
    float lash = 0.16 * sin(a * (sits ? 1.0 : 0.5));
    lay(o, fur, min(segment(q, hip + vec2(-0.04, 0.02), hip + vec2(-0.26, 0.16 + lash)), segment(q, hip + vec2(-0.26, 0.16 + lash), hip + vec2(-0.24 + lash * 0.5, 0.42 + lash))) - 0.042, px);
    for (int f = 0; f < 4; f++) {                                   /* the far legs, then the near ones */
        bool front = (f & 1) == 1;
        float g = a + (front ? 3.1416 : 0.0) + (f > 1 ? 0.0 : 1.6);
        vec2 top = front ? chest + vec2(0.02, -0.08) : hip + vec2(0.02, -0.06);
        vec2 foot = vec2(top.x, 0.04);
        if (doing == 1 || doing == 2) foot += vec2(0.11 * sin(g), 0.06 * max(0.0, cos(g)));
        if (doing == 0 || doing == 4) foot += vec2(front ? 0.14 : -0.14, 0.12);
        if (sits && !front) foot = vec2(hip.x + 0.10, 0.05);
        lay(o, f > 1 ? fur : dark, segment(q, top, foot) - 0.058, px);
    }
    float body = min(segment(q, hip, chest) - 0.150, length(q - hip) - (sits ? 0.185 : 0.155));
    lay(o, fur, body, px);
    if (look % 2 == 0) for (int k = 0; k < 3; k++) lay(o, dark, max(abs(q.x - mix(hip.x, chest.x, 0.2 + 0.28 * float(k))) - 0.022, max(body + 0.010, 0.40 - q.y)), px);
    for (int e = -1; e <= 1; e += 2) {                              /* the ears */
        vec2 r = (q - head - vec2(0.105 * float(e) + 0.01, 0.095)) * vec2(float(e), 1.0);
        lay(o, e < 0 ? dark : fur, triangle(r, vec2(-0.066, 0.030), vec2(0.066, -0.020), vec2(0.036, 0.145)) - 0.016, px);
        lay(o, pink, triangle(r, vec2(-0.030, 0.052), vec2(0.048, 0.018), vec2(0.033, 0.118)) - 0.008, px);
    }
    lay(o, fur, length((q - head) * vec2(0.92, 1.05)) - 0.180, px);
    lay(o, mix(fur, vec3(1.0), 0.55), length((q - head - vec2(0.075, -0.065)) * vec2(0.9, 1.15)) - 0.082, px);
    float blink = step(0.07, fract(s * 0.31 + float(look) * 0.17));
    for (int e = 0; e < 2; e++) {
        vec2 at = head + vec2(0.005 + 0.130 * float(e), 0.030);
        lay(o, look % 3 == 0 ? vec3(0.40, 0.78, 0.36) : look % 3 == 1 ? vec3(0.95, 0.80, 0.25) : vec3(0.38, 0.68, 0.95), max(length(q - at) - 0.046, abs(q.y - at.y) - 0.050 * blink), px);
        lay(o, ink, max(length((q - at - vec2(0.008, 0.0)) * vec2(1.9, 1.0)) - 0.038, abs(q.y - at.y) - 0.042 * blink), px);
    }
    lay(o, pink, length((q - head - vec2(0.095, -0.045)) * vec2(0.8, 1.2)) - 0.020, px);
    for (int k = 0; k < 2; k++) lay(o, mix(fur, vec3(1.0), 0.8), segment(q, head + vec2(0.13, -0.062 - 0.02 * float(k)), head + vec2(0.27, -0.045 - 0.045 * float(k))) - 0.006, px);
    if (look > 4) {
        lay(o, look % 2 == 0 ? vec3(0.85, 0.20, 0.22) : vec3(0.20, 0.48, 0.84), boxed(q - chest - vec2(0.045, 0.135), vec2(0.115, 0.026), 0.022), px);
        lay(o, vec3(0.97, 0.82, 0.28), length(q - chest - vec2(0.085, 0.095)) - 0.032, px);
    }
    return o;
}
/* a skeleton that dances, its feet at 0,0, one unit tall; `s` the music, in beats; `role` its place in the row. The steps are those of a film of 1929
   (The Skeleton Dance): in a line with the hands on the hips and the knees outwards, strutting with the hands by the head, knock kneed, hopping, and
   one playing another's backbone. The drawing is of our own. With a dark line around, so that it is seen in front of a white window */
vec4 skeleton(vec2 p, vec2 r, float s, float role, float px)
{
    vec4 o = vec4(0.0);
    vec3 bone = vec3(0.97, 0.96, 0.91), ink = vec3(0.07, 0.07, 0.09);
    int kind = int(5.0 * sceneHash(vec2(floor(s / 8.0), 7.0)).x);          /* all of them do the same step for eight beats */
    float w = sin(3.1416 * s), up = abs(sin(3.1416 * s)), hop = kind == 3 ? 0.10 * up : 0.0;
    bool prone = kind == 4 && role < 0.5, plays = kind == 4 && role >= 0.5;
    vec2 hip = vec2(0.050 * w, 0.450 + 0.020 * up + hop), neck = vec2(-0.030 * w, 0.755 + 0.030 * up + hop);
    if (kind == 1) hip = vec2(0.0, 0.46 + 0.025 * up), neck = vec2(0.055, 0.760 + 0.030 * up);
    if (kind == 2) hip = vec2(0.0, 0.415 + 0.030 * up), neck = vec2(0.0, 0.705 + 0.030 * up);
    if (prone) hip = vec2(-0.36, 0.375), neck = vec2(0.10, 0.395 + 0.010 * w);
    if (plays) hip = vec2(-0.02, 0.44), neck = vec2(0.17, 0.700 + 0.015 * up);
    vec2 skull = neck + (prone ? vec2(0.135, 0.050 + 0.020 * w) : vec2(0.040 * w, 0.118));
    vec2 knee[2], foot[2], elbow[2], hand[2];
    for (int k = 0; k < 2; k++) {
        float f = k == 0 ? -1.0 : 1.0, turn = k == 0 ? w : -w;
        vec2 should = neck + (prone ? vec2(0.02 * f, -0.045) : vec2(0.105 * f, -0.045));
        foot[k] = vec2(0.115 * f, 0.022 + hop), knee[k] = mix(hip, foot[k], 0.5) + vec2(0.030 * f, 0.02);
        hand[k] = should + vec2(0.12 * f, -0.25), elbow[k] = should + vec2(0.11 * f, -0.12);
        if (kind == 0) {                                               /* hands on the hips, a knee out and then the other */
            knee[k] += vec2(0.095 * f * max(0.0, turn), 0.0);
            foot[k].x += 0.05 * f * max(0.0, turn);
            hand[k] = hip + vec2(0.085 * f, 0.005), elbow[k] = mix(should, hand[k], 0.5) + vec2(0.145 * f, 0.0);
        } else if (kind == 1) {                                        /* strutting */
            float lift = max(0.0, turn);
            knee[k] = hip + mix(vec2(0.045 * f, -0.20), vec2(0.150, -0.005), lift);
            foot[k] = mix(vec2(0.07 * f - 0.06, 0.022), knee[k] + vec2(0.000, -0.200), lift);
            hand[k] = skull + vec2(0.155 * f, 0.015 + 0.030 * turn), elbow[k] = should + vec2(0.150 * f, -0.015);
        } else if (kind == 2) {                                        /* knock kneed, the hands crossing over the knees */
            foot[k] = vec2(0.150 * f, 0.022), knee[k] = vec2(mix(0.045, 0.185, 0.5 + 0.5 * w) * f, 0.215);
            hand[k] = vec2(mix(-0.050, 0.180, 0.5 + 0.5 * w) * f, 0.255), elbow[k] = mix(should, hand[k], 0.5) + vec2(0.085 * f, 0.0);
        } else if (kind == 3) {                                        /* hopping, the arms up and the legs apart */
            foot[k] = vec2((0.085 + 0.130 * up) * f, 0.022 + hop * 0.9), knee[k] = mix(hip, foot[k], 0.5) + vec2(0.05 * f * up, 0.02);
            elbow[k] = should + vec2(0.130 * f, 0.055), hand[k] = elbow[k] + vec2(0.055 * f + 0.06 * w, 0.165);
        } else if (prone) {                                            /* on all fours */
            foot[k] = vec2(-0.52 + 0.07 * f, 0.025), knee[k] = vec2(-0.36 + 0.045 * f, 0.030);
            hand[k] = vec2(0.10 + 0.055 * f, 0.022), elbow[k] = mix(should, hand[k], 0.5) + vec2(0.02, 0.0);
        } else if (plays) {                                            /* with two bones for sticks */
            foot[k] = vec2(0.125 * f - 0.02, 0.022), knee[k] = mix(hip, foot[k], 0.5) + vec2(0.055, 0.0);
            elbow[k] = should + vec2(0.120, -0.060), hand[k] = vec2(0.36, 0.555 + 0.11 * max(0.0, turn)) + vec2(0.05 * f, 0.0);
        }
    }
    float b = segment(p, hip, neck) - 0.018;
    vec2 along = normalize(neck - hip), across = vec2(-along.y, along.x);
    for (int k = 0; k < 4; k++) {                                       /* the ribs */
        vec2 q = p - mix(neck, hip, 0.15 + 0.155 * float(k));
        q = vec2(dot(q, across), dot(q, along));
        b = min(b, max(abs(length(q * vec2(1.0, 1.9) + vec2(0.0, 0.055)) - (0.108 - 0.013 * float(k))) - 0.015, -q.y - 0.058));
    }
    b = min(b, max(abs(length((p - hip) * vec2(0.85, 1.2)) - 0.062) - 0.025, dot(p - hip, along) - 0.045));
    for (int k = 0; k < 2; k++) {
        float f = k == 0 ? -1.0 : 1.0;
        vec2 should = neck + (prone ? vec2(0.02 * f, -0.045) : vec2(0.105 * f, -0.045));
        b = min(b, min(segment(p, hip + (prone ? vec2(0.0) : vec2(0.050 * f, -0.02)), knee[k]), segment(p, knee[k], foot[k])) - 0.0165);
        b = min(b, min(length(p - knee[k]) - 0.028, boxed(p - foot[k] - vec2(0.030 * (kind == 1 || plays ? 1.0 : prone ? -0.6 : f), 0.0), vec2(0.056, 0.021), 0.019)));
        b = min(b, min(segment(p, should, elbow[k]), segment(p, elbow[k], hand[k])) - 0.0150);
        b = min(b, min(length(p - elbow[k]) - 0.024, length(p - hand[k]) - 0.032));
        if (plays) b = min(b, min(segment(p, hand[k], hand[k] + vec2(0.20, -0.075)) - 0.012, length(p - hand[k] - vec2(0.20, -0.075)) - 0.024));
    }
    b = min(b, segment(p, neck + vec2(-0.10, -0.045) * (prone ? 0.3 : 1.0), neck + vec2(0.10, -0.045) * (prone ? 0.3 : 1.0)) - 0.013);
    b = min(b, min(length((p - skull - vec2(0.0, 0.018)) * vec2(1.0, 1.02)) - 0.102, boxed(p - skull - vec2(0.0, -0.078 - 0.012 * up), vec2(0.058, 0.042), 0.02)));
    float hat = r.x > 0.72 ? min(boxed(p - skull - vec2(0.0, 0.088), vec2(0.128, 0.015), 0.013), boxed(p - skull - vec2(0.0, 0.155), vec2(0.072, 0.067), 0.012)) : 1.0;
    lay(o, ink, min(b, hat) - 0.020, px);
    lay(o, bone, b, px);
    for (int k = -1; k <= 1; k += 2) lay(o, ink, length((p - skull - vec2(0.041 * float(k), 0.010)) * vec2(1.0, 0.86)) - 0.028, px);
    lay(o, ink, max(abs(p.x - skull.x) * 1.6 + (p.y - skull.y + 0.020) - 0.013, -(p.y - skull.y + 0.048)), px);
    for (int k = -1; k <= 1; k++) lay(o, ink, boxed(p - skull - vec2(0.025 * float(k), -0.080), vec2(0.0045, 0.022), 0.003), px);
    if (r.x > 0.72) {                                                   /* some, with a hat */
        lay(o, vec3(0.16, 0.15, 0.20), hat, px);
        lay(o, pick(r.y), boxed(p - skull - vec2(0.0, 0.111), vec2(0.073, 0.013), 0.002), px);
    }
    return o;
}
/* those that peek from behind a window: 0,0 is a point of its edge, and the outside is to the right, or upwards. `grip`, only what holds the edge, in
   front of the window; without it, the head, behind */
vec4 peeker(vec2 p, int code, float e, bool grip, float px)
{
    vec4 o = vec4(0.0);
    vec3 ink = vec3(0.07, 0.07, 0.09);
    bool cat = (code & 256) != 0, top = (code & 4) != 0;
    int look = (code >> 3) & 7, gaze = code & 3;
    float hold = smoothstep(0.0, 0.22, e), head = smoothstep(0.12, 1.0, e), gx = gaze == 0 ? 0.0 : gaze == 1 ? -1.0 : 1.0;
    if ((code & 64) == 0) gx = -gx;                                  /* it is drawn mirrored */
    if (cat) {
        vec3 fur = look % 5 == 0 ? vec3(0.93, 0.58, 0.24) : look % 5 == 1 ? vec3(0.30, 0.30, 0.34) : look % 5 == 2 ? vec3(0.96, 0.95, 0.93) : look % 5 == 3 ? vec3(0.60, 0.60, 0.63) : vec3(0.62, 0.44, 0.30);
        vec3 dark = fur * 0.62, pink = vec3(0.96, 0.62, 0.62);
        if (grip) {                                                  /* the paws */
            float paw = 1.0;
            vec2 at[2] = vec2[2](top ? vec2(-0.215, 0.0) : vec2(0.0, -0.235), top ? vec2(0.215, 0.0) : vec2(0.0, -0.345));
            for (int k = 0; k < 2; k++) {
                vec2 q = p - at[k];
                if (!top) q = vec2(q.y, q.x);                        /* downwards = over the window */
                q.y += 0.030 + 0.09 * (1.0 - hold);
                float d = boxed(q, vec2(0.050, 0.052) * hold + 0.001, 0.046 * hold);
                lay(o, ink, d - 0.011, px);
                lay(o, mix(fur, vec3(1.0), look % 5 == 2 ? 0.0 : 0.45), d, px);
                for (int f = -1; f <= 1; f += 2) lay(o, ink, boxed(q - vec2(0.018 * float(f), -0.030), vec2(0.0035, 0.018) * hold, 0.003), px);
            }
            o.a *= step(0.01, hold);
            return o;
        }
        vec2 at = top ? vec2(0.0, mix(-0.36, 0.085, head)) : vec2(mix(-0.34, 0.115, head), 0.0);
        float tilt = top ? 0.10 * gx : mix(0.0, 0.30, head);
        vec2 q = p - at;
        q = vec2(cos(tilt) * q.x - sin(tilt) * q.y, sin(tilt) * q.x + cos(tilt) * q.y);
        float face = length(q * vec2(0.90, 1.06)) - 0.182, ear = 1.0, inner = 1.0;
        for (int f = -1; f <= 1; f += 2) {                           /* upright, a little open, and round at the tip */
            vec2 r = q - vec2(0.112 * float(f), 0.100);
            r.x *= float(f);
            ear = min(ear, triangle(r, vec2(-0.066, 0.030), vec2(0.066, -0.020), vec2(0.040, 0.150)) - 0.018);
            inner = min(inner, triangle(r, vec2(-0.030, 0.052), vec2(0.048, 0.018), vec2(0.036, 0.122)) - 0.010);
        }
        lay(o, ink, min(face, ear) - 0.013, px);
        lay(o, fur, ear, px);
        lay(o, pink, inner, px);
        lay(o, fur, face, px);
        if (look % 2 == 0) for (int k = -1; k <= 1; k++) lay(o, dark, max(boxed(q - vec2(0.052 * float(k), 0.140), vec2(0.011, 0.040 - 0.010 * abs(float(k))), 0.009), face + 0.008), px);
        lay(o, mix(fur, vec3(1.0), 0.6), min(length((q - vec2(-0.040, -0.085)) * vec2(0.95, 1.1)) - 0.060, length((q - vec2(0.040, -0.085)) * vec2(0.95, 1.1)) - 0.060), px);
        for (int f = -1; f <= 1; f += 2) {
            vec2 r = q - vec2(0.078 * float(f), 0.018);
            lay(o, ink, length(r * vec2(1.05, 0.92)) - 0.062, px);
            lay(o, look % 3 == 0 ? vec3(0.46, 0.82, 0.40) : look % 3 == 1 ? vec3(0.97, 0.82, 0.28) : vec3(0.42, 0.72, 0.97), length(r * vec2(1.05, 0.92)) - 0.052, px);
            vec2 g = r - vec2(0.021 * gx, 0.0);
            lay(o, ink, length(g * vec2(1.45, 0.95)) - 0.040, px);
            lay(o, vec3(1.0), length(g - vec2(-0.010, 0.018)) - 0.010, px);
        }
        lay(o, pink, max(abs(q.x) * 0.9 + (-q.y - 0.048) * 0.9 - 0.020, q.y + 0.036), px);
        for (int f = -1; f <= 1; f += 2) {
            lay(o, ink, max(abs(length(q - vec2(0.020 * float(f), -0.083)) - 0.020) - 0.004, q.y + 0.083), px);
            for (int k = 0; k < 2; k++) lay(o, mix(fur, vec3(1.0), 0.85), segment(q, vec2(0.085 * float(f), -0.080 - 0.022 * float(k)), vec2(0.250 * float(f), -0.062 - 0.055 * float(k))) - 0.0055, px);
        }
        return o;
    }
    vec3 bone = vec3(0.97, 0.96, 0.91);
    if (grip) {                                                      /* the fingers, over the edge */
        float b = 1.0;
        for (int h = 0; h < 2; h++) {
            if (!top && h == 1) break;
            float at = top ? (h == 0 ? -0.190 : 0.190) : -0.215;
            for (int f = 0; f < 4; f++) {
                float along = at + 0.030 * (float(f) - 1.5), len = (f == 0 || f == 3 ? 0.044 : 0.060) * hold;
                vec2 q = top ? vec2(p.x - along, p.y) : vec2(p.y - along, p.x);      /* y > 0 outside */
                b = min(b, segment(q, vec2(0.0, 0.016 * hold), vec2(0.0, -len)) - 0.0115);
                b = min(b, length(q - vec2(0.0, -len * 0.45)) - 0.0150);
                b = min(b, length(q - vec2(0.0, 0.010)) - 0.0165);
            }
        }
        lay(o, ink, b - 0.010, px);
        lay(o, bone, b, px);
        o.a *= step(0.01, hold);
        return o;
    }
    vec2 skull = top ? vec2(0.0, mix(-0.24, 0.060, head)) : vec2(mix(-0.22, 0.070, head), 0.0);
    float tilt = top ? 0.12 * gx : mix(0.0, 0.42, head);
    vec2 q = p - skull;
    q = vec2(cos(tilt) * q.x - sin(tilt) * q.y, sin(tilt) * q.x + cos(tilt) * q.y);
    vec2 neck = skull + (top ? vec2(0.0, -0.13) : vec2(-0.055, -0.125)), hip = neck + (top ? vec2(0.0, -0.30) : vec2(-0.12, -0.28));
    float b = segment(p, neck, hip) - 0.018;
    b = min(b, segment(p, neck, skull + (top ? vec2(0.0, -0.06) : vec2(-0.02, -0.07))) - 0.018);
    vec2 along = normalize(neck - hip), across = vec2(-along.y, along.x);
    for (int k = 0; k < 3; k++) {                                    /* what is seen of the ribs */
        vec2 r = p - mix(neck, hip, 0.20 + 0.18 * float(k));
        r = vec2(dot(r, across), dot(r, along));
        b = min(b, max(abs(length(r * vec2(1.0, 1.9) + vec2(0.0, 0.055)) - (0.108 - 0.010 * float(k))) - 0.015, -r.y - 0.058));
    }
    if (!top) {                                                      /* the arm that goes to the edge */
        vec2 should = neck + vec2(0.07, -0.050), elbow = mix(should, vec2(0.02, -0.215), 0.5) + vec2(0.055 * head, -0.045);
        b = min(b, min(segment(p, should, elbow), segment(p, elbow, vec2(0.008, -0.215))) - 0.015);
        b = min(b, min(length(p - elbow) - 0.024, segment(p, neck + vec2(-0.08, -0.030), should) - 0.013));
    }
    b = min(b, min(length((q - vec2(0.0, 0.018)) * vec2(1.0, 1.02)) - 0.102, boxed(q - vec2(0.0, -0.082 - 0.016 * (gaze == 0 ? 0.0 : 1.0)), vec2(0.058, 0.042), 0.02)));
    bool hatted = look % 2 == 1;
    float hat = hatted ? min(boxed(q - vec2(0.0, 0.088), vec2(0.128, 0.015), 0.013), boxed(q - vec2(0.0, 0.155), vec2(0.072, 0.067), 0.012)) : 1.0;
    lay(o, ink, min(b, hat) - 0.020, px);
    lay(o, bone, b, px);
    for (int k = -1; k <= 1; k += 2) {                               /* the eyes follow where it looks */
        vec2 r = q - vec2(0.041 * float(k), 0.012);
        lay(o, ink, length(r * vec2(1.0, 0.84)) - 0.031, px);
        lay(o, vec3(1.0), length(r - vec2(0.013 * gx, 0.002)) - 0.0115, px);
    }
    lay(o, ink, max(abs(q.x) * 1.6 + (q.y + 0.022) - 0.013, -(q.y + 0.050)), px);
    for (int k = -1; k <= 1; k++) lay(o, ink, boxed(q - vec2(0.025 * float(k), -0.084), vec2(0.0045, 0.022), 0.003), px);
    if (hatted) {
        lay(o, vec3(0.16, 0.15, 0.20), hat, px);
        lay(o, pick(0.13 * float(look)), boxed(q - vec2(0.0, 0.111), vec2(0.073, 0.013), 0.002), px);
    }
    return o;
}
/* the balls of the bouncing one: where the k-th is at `t`, in widths of the screen with y downwards; z from 0 (far) to 1; w its size */
vec4 ballAt(int k, float t, float ratio)
{
    vec2 r = sceneHash(vec2(float(k) * 3.1, 11.0)), r2 = sceneHash(vec2(float(k) * 5.7, 29.0));
    float x = abs(fract(t * mix(0.035, 0.075, r.x) + r2.x) * 2.0 - 1.0), z = abs(fract(t * mix(0.030, 0.055, r2.y) + r.y) * 2.0 - 1.0);
    float size = mix(0.016, 0.062, z) * mix(0.75, 1.15, r.y);
    float period = mix(1.25, 1.75, r2.x), u = fract(t / period + r.x);
    float floorY = ratio * mix(0.66, 0.955, z), high = ratio * mix(0.30, 0.62, r2.y) * mix(0.62, 1.0, z);
    return vec4(mix(0.03, 0.97, x), floorY - size - high * 4.0 * u * (1.0 - u), z, size);
}
/* a glossy ball of that colour: `p` from its centre, 1 = its edge */
vec3 gloss(vec2 p, vec3 tint, float cam)
{
    float e = dot(p, p), n = sqrt(max(0.0, 1.0 - e));
    float light = max(0.0, dot(vec3(p.x, -p.y, n), normalize(vec3(-0.45, 0.65, 0.60))));
    vec2 lit = p - vec2(-0.34 - 0.06 * cam, -0.44);
    vec3 c = tint * (0.26 + 0.86 * light) + vec3(0.16, 0.20, 0.28) * pow(1.0 - n, 2.5);
    float band = abs(dot(vec3(p.x, -p.y, n), normalize(vec3(0.25, 0.9, 0.35))));
    c = mix(c, vec3(0.97) * (0.35 + 0.70 * light), 1.0 - smoothstep(0.10, 0.13, band));
    return min(c + vec3(0.90) * exp(-dot(lit, lit) * 26.0), vec3(1.0));
}
/* one thing of each cell: where it is, as a drawing of one unit; `q`, in widths of the screen with y downwards */
vec4 walkers(int kind, vec2 q, float t, float near, float layer, float ratio, float across, float many)
{
    vec4 o = vec4(0.0);
    if (kind == 12) {                                              /* skeletons: in rows, each one in its place, to the same music */
        float tall = mix(0.050, 0.150, near), floorY = ratio * mix(0.62, 0.958, near), gap = 1.05 / clamp(many, 0.3, 1.6);
        vec2 p = vec2(q.x, floorY - q.y) / tall;
        if (p.y < -0.05 || p.y > 1.2) return o;
        float x = p.x + 0.5 * mod(layer, 2.0) * gap, id = floor(x / gap);
        vec2 r = sceneHash(vec2(id, layer * 5.0 + 9.0));
        if (r.y > 0.82 * many) return o;
        return skeleton(vec2(x - (id + 0.5) * gap, p.y), r, t * 1.9, mod(id, 2.0), 1.0 / (tall * across));
    }
    if (kind == 5) {                                               /* gnomes: in rows, the near ones lower and larger */
        float tall = mix(0.040, 0.115, near), floorY = ratio * mix(0.60, 0.955, near);
        vec2 p = vec2(q.x, floorY - q.y) / tall;
        if (p.y < -0.05 || p.y > 1.15) return o;
        float way = fract(layer * 0.5) < 0.25 ? 1.0 : -1.0, speed = mix(0.35, 0.55, sceneHash(vec2(layer, 3.0)).x);
        float gap = 2.6, x = p.x - way * speed * t + layer * 11.0, id = floor(x / gap);
        vec2 r = sceneHash(vec2(id, layer * 5.0 + 2.0));
        if (r.x < 1.0 - 0.78 * min(many, 1.28)) return o;
        vec2 at = vec2((x - (id + 0.5) * gap - (r.y - 0.5) * 1.0) * way, p.y / (0.86 + 0.14 * r.y));
        return gnome(at, vec2(fract(r.x * 5.0), r.y), t * speed * 9.0 + 6.28 * r.x, 1.0 / (tall * across));
    }
    float size = kind == 6 ? mix(0.045, 0.130, near) : mix(0.055, 0.125, near);
    vec2 gap = kind == 6 ? vec2(3.1, 2.3) : vec2(2.3, 2.1);
    vec2 drift = kind == 6 ? vec2(-1.0, 0.0) * mix(0.35, 1.1, near) : vec2(0.80, -0.50) * mix(0.35, 0.80, near);
    vec2 g = (q / size + drift * t + layer * vec2(5.7, 9.1)) / gap, id = floor(g);
    vec2 r = sceneHash(id + layer * 17.0), r2 = sceneHash(id + 5.0 + layer * 3.0);
    if (r.x > 0.42 * many) return o;
    vec2 p = (fract(g) - 0.5 - (r2 - 0.5) * vec2(0.45, 0.40)) * gap;
    p.y = -p.y + (kind == 6 ? 0.05 * sin(t * 0.8 + 6.28 * r2.x) : 0.0);
    float px = 1.0 / (size * across);
    return kind == 6 ? ship(p, vec2(fract(r.x * 7.0), r2.y), t, px) : toast(p, vec2(fract(r.x * 7.0), r2.y), t, px);
}

/* how near each layer is; -1 = it does not come out. Behind the windows, up to 0.36; the one in use is at 0.78 and those behind it from 0.44 to 0.60 */
float sceneDepth(float kind, int l, bool over)
{
    float back = mix(0.05, 0.36, float(l) / 4.0);
    if (l < 3 || kind == 3.0 || kind == 4.0) return back;            /* stars and lights are always behind */
    if (kind >= 5.0) return l == 3 ? 0.68 : over ? 0.86 : -1.0;       /* solid: between the windows, and in front of all of them */
    if (kind == 2.0) return l == 3 ? back : over ? 0.88 : -1.0;       /* some of the snow falls on this side */
    return over ? (l == 3 ? 0.84 : 0.93) : -1.0;                      /* the near bubbles, over the windows */
}

/* `c`, the colour that eye sees; `depth`, of what it sees there */
vec3 scene(vec3 c, vec2 uv, float cam, float depth, float gF, float gN, float part)
{
    float t = P.tun19.y, kind = floor(P.tun19.x);
    float many = P.tun20.x;
    bool over = fract(P.tun19.x) < 0.1;   /* with something at full screen, nothing goes in front of it */
    if (kind == 8.0 || kind == 12.0) {                       /* penguins and the like, each one where it is, the far ones first; and those that peek */
        for (int k = 0; k < 24; k++) {
            float d = P.folk[k].z;
            int code = int(floor(P.folk[k].w));
            if (d < 0.0 || (!over && d > 0.5)) continue;
            bool peeks = (code & 512) != 0;
            if (depth > d + (peeks ? 0.030 : 0.004)) continue;
            float tall = !peeks || (code & 256) != 0 ? 0.030 : mix(0.050, 0.140, d), px = 1.0 / (tall * P.res.x);
            float at = peeks ? d + 0.020 : d;                /* as far as its window, so that it does not part from the edge */
            vec2 p = (vec2(uv.x + cam * desplazTotal(at, gF, gN), uv.y * P.tun19.z) - P.folk[k].xy) / tall;
            p.y = -p.y;
            if (abs(p.x) > 0.75 || p.y < (peeks ? -0.60 : -0.15) || p.y > 1.45) continue;
            if ((code & 64) == 0) p.x = -p.x;
            float s = fract(P.folk[k].w);
            if (peeks) {                                     /* its head, behind the window; its fingers, over the edge */
                if (depth <= d + 0.004) {
                    vec4 w = peeker(p, code, s, false, px);
                    c = mix(c, w.rgb, w.a * P.tun19.w);
                }
                vec4 w = peeker(p, code, s, true, px);
                c = mix(c, w.rgb, w.a * P.tun19.w);
                continue;
            }
            vec4 w = (code & 256) != 0 ? kitten(p, code & 7, s, (code >> 3) & 7, px) : (code & 128) != 0 ? rodent(p, code & 7, s, (code >> 3) & 7, px) : penguin(p, code & 7, s, (code >> 3) & 7, px);
            c = mix(c, w.rgb, w.a * P.tun19.w);
        }
        if (kind == 8.0) return c;
    }
    if (kind == 11.0) {                                      /* balls that bounce, from the back to this side of the windows; each with its shadow */
        int n = int(clamp(8.0 * many + 0.5, 1.0, 16.0));
        for (int k = 0; k < n; k++) {
            vec4 b = ballAt(k, t, P.tun19.z);
            float d = mix(0.06, 0.92, b.z);
            if (!over && d > 0.36) continue;
            vec2 q = vec2(uv.x + cam * desplazTotal(d, gF, gN), uv.y * P.tun19.z);
            if (depth < 0.03) {
                vec2 s = (q - vec2(b.x, P.tun19.z * mix(0.66, 0.955, b.z))) / (b.w * vec2(1.3, 0.34));
                c *= 1.0 - 0.34 * exp(-dot(s, s) * 1.6) * P.tun19.w;
            }
            vec2 p = (q - b.xy) / b.w;
            float e = length(p), edge = 1.5 / (b.w * P.res.x);
            if (e > 1.0) continue;
            float there = (1.0 - smoothstep(d - 0.014, d + 0.004, depth)) * P.tun19.w * (1.0 - smoothstep(1.0 - edge, 1.0, e));
            c = mix(c, gloss(p, 0.12 + 0.88 * sceneHue(0.13 * float(k) + 0.05), cam), there);
        }
        return c;
    }
    if (kind == 9.0) {                                       /* a video of two images, behind everything. Plasma leaves black where there is neither an icon nor a widget */
        float there = (1.0 - smoothstep(0.012, 0.030, depth)) * P.tun19.w;
        if (there <= 0.0) return c;
        float own = max(c.r, max(c.g, c.b));
        for (int k = 0; k < 8; k++) {
            vec3 n = fuente(uv + cam * vec2(desplazTotal(0.0, gF, gN), 0.0) + vec2(cos(0.785 * float(k)), sin(0.785 * float(k))) * 3.0 / P.res.xy);
            own = max(own, max(n.r, max(n.g, n.b)));
        }
        float x = clamp(uv.x + cam * desplazTotal(0.16, gF, gN), 0.0005, 0.9995);
        return mix(c, texture(uSal, vec2(part + 0.5 * x, uv.y)).rgb, (1.0 - smoothstep(0.02, 0.10, own)) * there);
    }
    if (kind == 10.0) {                                      /* a screen saver without its black: far, and near and larger */
        for (int l = 0; l < 2; l++) {
            float d = l == 0 ? 0.24 : 0.86;
            if (l == 1 && (!over || P.tun20.y < 0.5)) continue;
            float there = (1.0 - smoothstep(d - 0.014, d + 0.004, depth)) * P.tun19.w;
            if (there <= 0.0) continue;
            vec2 q = vec2(uv.x + cam * desplazTotal(d, gF, gN), uv.y);
            if (l == 1) q = vec2(0.5, 0.5) + (q - 0.5) * 0.62 + vec2(0.11, -0.08);
            vec3 s = texture(uSal, q).rgb;
            float lit = max(s.r, max(s.g, s.b));
            vec2 e = 1.5 / vec2(textureSize(uSal, 0));
            for (int k = 0; k < 4; k++) {
                vec3 n = texture(uSal, q + e * vec2(k < 2 ? 1.0 : -1.0, (k & 1) == 0 ? 1.0 : -1.0)).rgb;
                lit = max(lit, max(n.r, max(n.g, n.b)));
            }
            c = mix(c, s, smoothstep(0.045, 0.11, lit) * there);
        }
        return c;
    }
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0;
        float d = sceneDepth(kind, l, over), there = d < 0.0 ? 0.0 : (1.0 - smoothstep(d - 0.014, d + 0.004, depth)) * P.tun19.w; if (there <= 0.0) continue;
        vec2 q = vec2(uv.x + cam * desplazTotal(d, gF, gN), uv.y * P.tun19.z);
        if (kind >= 5.0) {                                   /* gnomes, ships, toast */
            vec4 w = walkers(int(kind), q, t, near, float(l), P.tun19.z, P.res.x, many);
            c = mix(c, w.rgb, w.a * there);
        } else if (kind == 1.0) {                            /* bubbles, rising */
            float cell = mix(0.085, 0.190, near);
            vec2 g = vec2(q.x, q.y + t * mix(0.010, 0.026, near)) / cell + 17.3 * float(l);
            vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 71.7);
            if (r.x > 0.46 * many) continue;
            vec2 at = vec2(0.5 + 0.16 * (r2.x - 0.5) + 0.07 * sin(t * (0.35 + 0.4 * r.y) + 6.28 * r2.y), 0.5 + 0.30 * (r.y - 0.5));
            float size = 0.14 + 0.16 * r2.y;
            vec2 p = (fract(g) - at) / size;
            float e = length(p), edge = 1.5 / (size * cell * P.res.x);
            float in1 = 1.0 - smoothstep(1.0 - edge, 1.0, e);
            if (in1 <= 0.0) continue;
            /* glass: what is behind it, bent; the film's colours towards the edge; and two lights, the near one in front of it */
            vec3 bent = fuente(uv + p * size * cell * 0.22 * e * e);
            vec3 film = sceneHue(0.75 * e + 0.25 * p.x + r.y * 2.0 + t * 0.03);
            float rim = pow(e, 4.0);
            vec3 b = mix(bent, bent * 0.72 + 0.46 * film, 0.18 + 0.62 * rim);
            vec2 lit = p - vec2(-0.36 - cam * 0.10, -0.42), lit2 = p - vec2(0.40 + cam * 0.05, 0.46);
            b += vec3(0.85) * exp(-dot(lit, lit) * 22.0) + vec3(0.30) * exp(-dot(lit2, lit2) * 40.0) + 0.22 * smoothstep(0.86, 0.97, e) * film;
            c = mix(c, min(b, vec3(1.0)), in1 * there);
        } else if (kind == 2.0) {                            /* snow, falling */
            float cell = mix(0.040, 0.085, near);
            vec2 g = vec2(q.x + 0.012 * sin(t * 0.5 + q.y * 9.0 + float(l)), q.y - t * mix(0.016, 0.045, near)) / cell + 9.7 * float(l);
            vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 31.1);
            if (r.x > 0.62 * many) continue;
            vec2 at = vec2(0.5 + 0.40 * (r.y - 0.5), 0.5 + 0.40 * (r2.x - 0.5));
            float e = length(fract(g) - at) / (0.06 + 0.12 * r2.y);
            float a = (1.0 - smoothstep(mix(0.25, 0.0, near), 1.0, e)) * mix(0.55, 0.92, near);
            c = mix(c, vec3(0.97, 0.98, 1.0), a * there);
        } else if (kind == 3.0) {                            /* stars, drifting */
            float cell = mix(0.016, 0.050, near);
            vec2 g = vec2(q.x - t * mix(0.0006, 0.0022, near), q.y) / cell + 23.9 * float(l);
            vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 53.3);
            if (r.x > 0.40 * many) continue;
            vec2 p = fract(g) - vec2(0.5) - 0.50 * (vec2(r.y, r2.x) - 0.5);
            float e = length(p) / (0.030 + 0.075 * r2.y * r2.y);
            float beat = 0.65 + 0.35 * sin(t * (0.6 + 1.8 * r.y) + 6.28 * r2.x);
            vec3 tint = mix(vec3(0.75, 0.86, 1.0), vec3(1.0, 0.88, 0.70), r2.x);
            float ray = 0.5 * exp(-abs(p.x) * 70.0) * exp(-abs(p.y) * 14.0) + 0.5 * exp(-abs(p.y) * 70.0) * exp(-abs(p.x) * 14.0);
            c = min(c + tint * beat * (exp(-e * e) + ray * step(0.86, r2.y)) * there, vec3(1.0));
        } else {                                             /* lights, floating */
            float cell = mix(0.120, 0.260, near);
            vec2 g = (q + vec2(0.010 * t * mix(0.4, 1.0, near), 0.006 * sin(t * 0.2 + float(l)))) / cell + 41.1 * float(l);
            vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 13.7);
            if (r.x > 0.50 * many) continue;
            vec2 at = vec2(0.5) + 0.12 * vec2(sin(t * (0.2 + 0.3 * r.y) + 6.28 * r2.x), cos(t * (0.25 + 0.2 * r2.x) + 6.28 * r.y));
            float e = length(fract(g) - at) / (0.10 + 0.22 * r2.y);
            float disc = (1.0 - smoothstep(mix(0.90, 0.60, near), 1.0, e)) * (0.16 + 0.12 * e * e) + 0.10 * exp(-e * e * 2.2);
            float beat = 0.70 + 0.30 * sin(t * (0.3 + 0.5 * r.y) + 6.28 * r2.y);
            vec3 tint = 0.35 + 0.65 * sceneHue(0.08 + 0.55 * r2.x);
            c = min(c + tint * disc * beat * there, vec3(1.0));
        }
    }
    return c;
}

void tramar()
{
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
    if (P.tun4.w == 1.0 || P.tun4.w == 4.0) {
        vec2 qc = vec2(u, v);
        if (P.tun4.w == 4.0) qc = P.tun7.xy + qc * P.tun7.zw;   /* (2.0) only that part of the image */
        if (P.tun3.z == 1.0)
            qc.y = 1.0 - qc.y;          /* the source may come with the first row at the bottom */
        o = vec4(fuente(qc), 1.0);     /* with tun10.x the network sees only the left image */
        return;
    }
    /* refining pass (v0.89, fine edges): the source's depth with the edge in its place, one value per pixel. It comes out
       split in two 8-bit channels (high and low) so as not to lose fineness: with 8 bits alone the shift would go in jumps
       of 0.18 pixels. */
    if (P.tun4.w == 3.0) {
        vec2 af = afinar(vec2(u, v), P.tun7.x > 0.0 ? P.tun7.x : 1.0, P.tun7.y > 0.0 ? P.tun7.y : 1.0);
        float d = clamp(af.x, 0.0, 1.0);
        float alto = floor(d * 255.0);
        o = vec4(alto / 255.0, d * 255.0 - alto, af.y, 1.0);    /* .b = how much object the pixel has */
        return;
    }

    /* The rows where the player painted its bar across the window (the viewer finds them, see src/barra.h): there both eyes
       see the WHOLE frame, without splitting or shifting, so that the bar comes out in one piece and is where it is clicked
       with the mouse. It holds for the split video as it is and for the softened one. */
    bool franja = (P.tun3.y == 0.0) && (fuv.y > 1.0 - P.tun3.x || fuv.y < P.tun9.w);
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
    if (P.tun2.z == 0.0) {
        /* (v1.18) the depth view without weave too: in ShaderHub (a display without 3D) the map is only read by the effects
           and there was nowhere to see it (Rodolfo: «que en la solapa de efectos en el modo shaderhub haya tambien un
           previewer de profundidad»). Only the map, in grey (white = near): there is no screen plane or saliency to show
           there */
        if (P.tun11.y == 1.0 && P.tun4.x == 1.0) {
            float d2 = texture(uDepth, fuv).r;
            vec3 c2 = vec3(d2);
            if (P.tun11.z > 0.0) {
                vec2 qf = fuv;
                if (P.tun3.z == 1.0) qf.y = 1.0 - qf.y;
                c2 = mix(c2, texture(uSrc, qf).rgb, clamp(P.tun11.z, 0.0, 1.0));
            }
            o = vec4(toPanel(c2), 1.0);
            return;
        }
        vec2 q2 = fuv;
        if (P.tun3.z == 1.0)
            q2.y = 1.0 - q2.y;          /* the source may come with the first row at the bottom */
        /* with the softened split video, flat 2D is the left image alone (a real 2D, not the two halves); in the player
           bar's rows, the strip with its controls. (In the 2D of the split video as it is the whole frame is seen, and
           there the bar already comes out in one piece.) */
        vec3 plano = P.tun10.x == 1.0 ? fuente(q2) : texture(uSrc, q2).rgb;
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
       without relief). Grey = the depth the weave uses, already refined and with the signs rested (white = near); orange =
       where the saliency weighs, which is the one that chooses the plane in Auto (relative to that estimation's point that
       weighs most); cyan = what falls on the screen plane (tun4.z), what stays still and sharp. */
    if (P.tun11.y == 1.0 && P.tun4.x == 1.0) {
        float d = P.tun10.y == 1.0 ? profFuente(fuv, 1.0, 1.0) : texture(uDepth, fuv).r;
        vec3 c = vec3(d);
        float sal = texture(uSal, fuv).r;
        c = mix(c, vec3(1.0, 0.45, 0.05) * (0.3 + 0.7 * d), 0.85 * smoothstep(0.15, 0.85, sal));   /* with its shadow */
        c = mix(c, vec3(0.0, 0.85, 1.0), 0.9 * (1.0 - smoothstep(0.008, 0.016, abs(d - P.tun4.z))));
        /* (v1.18) and the source's image on top, as much as tun11.z says (0 = only the map, as always; 1 = only the image):
           half way one sees whether the map's edges fall on the image's edges */
        if (P.tun11.z > 0.0) c = mix(c, fuente(fuv), clamp(P.tun11.z, 0.0, 1.0));
        o = vec4(toPanel(c), 1.0);
        return;
    }

    float lx = (P.tun2.w == 1.0) ? 0.0 : 0.5;   /* order of eyes validated in the Hub */
    float rx = (P.tun2.w == 1.0) ? 0.5 : 0.0;
    /* "3D Depth" separates the two views in opposite directions (more parallax);
       "3D Popout" shifts the whole pair (moves the convergence plane). */
    float dep = P.tun3.w;
    float cnv = P.tun1.w;
    vec3 L, R;
    if (fundidoFranja >= 1.0 || (franja && P.tun11.x == 1.0)) {
        L = vec3(0.0);        /* fully in the strip: the 3D views are not needed, they are put below */
        R = L;
    } else if (P.tun4.x == 1.0 && P.tun10.y == 1.0) {
        /* Normal video with fine edges (v0.89): each eye's view is searched over the source's depth (see buscaVista). The
           flat areas' jitter is added as before, except in the filled holes. */
        float gFn = P.tun7.x > 0.0 ? P.tun7.x : 1.0;
        float gNn = P.tun7.y > 0.0 ? P.tun7.y : 1.0;
        /* probe 15 (workshop): the source's refined depth, as it is */
        if (P.tun6.w == 15.0) {
            o = vec4(vec3(profFuente(fuv, gFn, gNn)), 1.0);
            return;
        }
        vec3 bI = buscaVista(fuv, vistaIzq(), gFn, gNn);
        vec3 bD = buscaVista(fuv, vistaDer(), gFn, gNn);
        /* probe 14 (workshop): how much each eye shifts (0.5 = nothing; 1/80 per pixel) and the holes */
        if (P.tun6.w == 14.0) {
            o = vec4(0.5 + bI.x * P.res.x / 80.0, 0.5 + bD.x * P.res.x / 80.0, 0.25 * step(1e-7, bI.z) + 0.5 * step(1e-7, bD.z) + 0.2 * profFuente(fuv, gFn, gNn), 1.0);
            return;
        }
        if (P.tun5.x != 0.0) {
            float r = (fract(sin(dot(floor(px), vec2(12.9898, 78.233))) * 43758.5453) - 0.5) * P.tun5.x / P.res.x;
            bI.x += vistaIzq() * r * (bI.z > 0.0 ? 0.0 : 1.0);
            bD.x += vistaDer() * r * (bD.z > 0.0 ? 0.0 : 1.0);
        }
        vec2 q6 = fuv;
        if (P.tun3.z == 1.0)
            q6.y = 1.0 - q6.y;
        /* WITHOUT the "convergence" (cnv). In the earlier path both eyes' colour was read shifted by cnv (15 pixels with
           "3D Output" at 50) and the map was not: map and image were 2.4 mm out of register at all the edges, and that is
           where the double strip next to each object came from (MEASURED with probe 14: the map's edge at x = 1400 and the
           colour's at x = 1385). Shifting both eyes the same does not change the relief: it only moves the image sideways,
           so here it is not done. */
        vec2 qI = q6 + vec2(bI.x, 0.0);
        vec2 qD = q6 + vec2(bD.x, 0.0);
        L = bI.z > 0.0 ? rellenoHueco(fuv + vec2(bI.x, 0.0), sign(vistaIzq()), bI.z, bI.y, gFn, gNn)
                       : realceSujeto(fuente(qI), qI, bI.y);
        R = bD.z > 0.0 ? rellenoHueco(fuv + vec2(bD.x, 0.0), sign(vistaDer()), bD.z, bD.y, gFn, gNn)
                       : realceSujeto(fuente(qD), qD, bD.y);
        if (kScenes && P.tun19.x > 0.0) {
            /* what each eye sees there; in an uncovered hole, the depth of what is behind, out of its shift */
            float dI = bI.z > 0.0 && P.tun4.y > 1e-6 ? bI.y / P.tun4.y + P.tun4.z : bI.y, dD = bD.z > 0.0 && P.tun4.y > 1e-6 ? bD.y / P.tun4.y + P.tun4.z : bD.y;
            L = scene(L, fuv, vistaIzq(), dI, gFn, gNn, 0.5);   /* which half of a video is whose, as in the side by side ones (lx, rx) */
            R = scene(R, fuv, vistaDer(), dD, gFn, gNn, 0.0);
        }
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
        vec2 qI = q4 + vec2(vistaIzq() * sI + cnv, 0.0);
        vec2 qD = q4 + vec2(vistaDer() * sD + cnv, 0.0);
        L = realceSujeto(fuente(qI), qI, mp.x);
        R = realceSujeto(fuente(qD), qD, mp.z);
        if (P.tun2.w == 1.0) { vec3 t = L; L = R; R = t; }
    } else if (P.tun4.w == 2.0) {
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
       phase lets the least light into the other eye (odysseyvk screentest phase) */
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
       leak at the same phase (odysseyvk screentest colours) */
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
    if (P.tun12.x == 2.0) return P.tun13.z == 0.0;   /* simple BFI */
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
    const float tubo = hazTubo();
    c = clamp(c, 0.0, 1.0);                     /* with a lot of ghost reduction it goes over: there is no more light than a white's */
    const vec3 L = vec3(hazALineal(c.r, g), hazALineal(c.g, g), hazALineal(c.b, g)) * (N * P.tun12.w);
    const float tuboCuadro = tubo * N;
    const float fIni = P.tun12.z * N, fFin = fIni + 1.0;
    /* the three CRT refreshes from back to front (the one before the previous, the previous and the coming one), each with
       its budget of photons L since the beam goes by; what falls inside this panel refresh */
    vec3 r = vec3(0.0);
    for (int k = -1; k <= 1; k++) {
        const float ini = tuboCuadro + float(k) * N;
        r += max(vec3(0.0), min(vec3(ini) + L, vec3(fFin)) - max(vec3(ini), vec3(fIni)));
    }
    r = mix(r, vec3(0.0), lessThanEqual(L, vec3(0.0)));
    return clamp(vec3(hazASrgb(r.r, g), hazASrgb(r.g, g), hazASrgb(r.b, g)), 0.0, 1.0);
}

void main()
{
    if (P.tun4.w == 1.0 || P.tun4.w == 3.0 || P.tun4.w == 4.0) {   /* (v1.70) the copies for the network and the refining are not for the panel: without the beam */
        tramar();
        return;
    }
    if (P.tun12.x != 0.0 && P.tun13.w < 1.0 && hazOscuro()) {
        o = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    tramar();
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
    if (conHaz) {
        if (P.tun12.x == 1.0) o.rgb = haz(o.rgb);
        else if (P.tun12.x == 2.0 && P.tun13.z == 0.0) o.rgb = vec3(0.0);   /* simple BFI: one refresh lit and the rest black */
    }
    if (depura && abs(fuv.x - P.tun15.x) < 0.0009) o.rgb = vec3(1.0, 0.55, 0.0);   /* the line between the two parts */
}
