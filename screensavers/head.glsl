#version 450
/* what every screen saver's drawing has before its own (tools/screensavers.py puts it). It draws what one eye sees, or the flat image, premultiplied;
   and, in the second output, how near what is seen there is, so that the weave hides it behind the windows that are nearer (weave.frag, packed).
   This block and these functions are what a downloaded one counts on (screensavers::kAbi): they do not change without changing that number */
layout(set = 0, binding = 0, std140) uniform Pack {
    vec4 res;        /* x, y points of the screen · z its height over its width · w the time, in seconds */
    vec4 how;        /* x how many, 1 = as it comes · y how much of it there is, from 0 to 1 · z 1 = it may pass in front of the windows · w the eye: 0 without 3D */
    vec4 shift;      /* 3D: x how much each eye shifts · y the plane of the screen · z, w the scale of what is behind it and in front */
    vec4 limits;     /* 3D: x, y limits per eye, in points · z, w fixed shift of each band, in points */
    vec4 mode;       /* x how many windows there are in `box` (without 3D, they hide things here); -1 and -2 = 3D, the left and the right eye · y 0 = the
                        windows are in sight, 1 = covered, with a ground of its own, 2 = covered, with the picture of `uVideo`, 2.25 = that picture is a
                        video with its relief, whose map is in `uBack` (deepBack, below), 3 = covered, in black · z 1 = `uBack` is there ·
                        w 1 = smooth limits */
    vec4 folk[24];   /* those that go about on the windows (penguins.h) */
    vec4 box[32];    /* the windows, from the bottom to the top: x, y, width and height, in widths of the screen */
    vec4 near[8];    /* and how near each one is */
} P;
layout(set = 0, binding = 1) uniform sampler2D uBack;    /* what is behind: the desktop */
layout(set = 0, binding = 2) uniform sampler2D uVideo;   /* a video, or the picture that covers the windows */
layout(location = 0) in vec2 fuv;
layout(location = 0) out vec4 oColour;
layout(location = 1) out vec4 oNear;

vec4 g_o = vec4(0.0);      /* what there is so far */
float g_near = 0.0, g_here = 0.0;
float g_shift = -1.0;      /* (2.6.17) how near it is for the head's up and down parallax, if not g_near's (second output, g) */
bool covered() { return P.mode.y > 0.5; }

vec2 sceneHash(vec2 p)
{
    vec3 a = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    a += dot(a, a.yzx + 33.33);
    return fract((a.xx + a.yz) * a.zy);
}
vec3 sceneHue(float h) { return 0.5 + 0.5 * cos(6.2832 * (h + vec3(0.0, 0.33, 0.67))); }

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
/* ---- (2.6.27) a video behind the scene, with its relief: `mode.y` 2.25, and its map (0 far, 1 near) in `uBack`, which a scene that covers the
   screen does not show. Rodolfo: «si puede mantener el relieve sin que choque el salvapantallas, mejor». The video keeps the band of depth
   the wallpaper has on the desktop, from the farthest to kBackdropNear, and what the scene draws goes from kFigureFar on instead of from the
   farthest: nothing of the video comes nearer than a figure. The same numbers are in src/saver_media.h and in shaders/mesh.vert and
   card.vert, for the solids. A drawing compiled before this takes 2.25 for 2: the same video, flat and behind everything ---- */
const float kBackdropNear = 0.36, kFigureFar = 0.40;
bool deepBack() { return P.mode.y > 2.1 && P.mode.y < 2.5 && P.how.w != 0.0; }
/* ---- 3D: how much what is that near shifts; the same as the weave's desplazTotal ---- */
float shiftAt(float d)
{
    if (P.how.w == 0.0) return 0.0;
    float s = (d - P.shift.y) * P.shift.x * (d < P.shift.y ? P.shift.z : P.shift.w);
    if (P.limits.z != 0.0 || P.limits.w != 0.0)
        s += mix(P.limits.z, P.limits.w, 0.5 + 0.5 * smoothstep(-1.5, 1.5, s * P.res.x)) / P.res.x;
    if (P.limits.x > 0.0 || P.limits.y > 0.0) {
        float up = P.limits.x > 0.0 ? P.limits.x / P.res.x : 1.0, down = P.limits.y > 0.0 ? P.limits.y / P.res.x : 1.0;
        float mostF = max(0.0, 1.0 - P.shift.y) * P.shift.x * P.shift.w, mostB = max(0.0, P.shift.y) * P.shift.x * P.shift.z;
        if (P.mode.w > 0.5) {
            if (s > 0.0) s = s / (1.0 + s * (mostF > up ? 1.0 / up - 1.0 / mostF : 0.0));
            else s = s / (1.0 - s * (mostB > down ? 1.0 / down - 1.0 / mostB : 0.0));
        }
        s = clamp(s, -down, up);
    }
    return s;
}
/* what the scene draws that near: with a video's relief behind it, from kFigureFar on */
float shiftOf(float d) { return shiftAt(deepBack() ? mix(kFigureFar, 1.0, d) : d); }
/* this point, in widths of the screen and y downwards, for what is that near */
vec2 at(float d) { return vec2(fuv.x + P.how.w * shiftOf(d), fuv.y * P.res.z); }
/* how much of what is that near is seen here: without 3D, what the windows let; with it, the weave does it */
float seen(float d) { return covered() ? 1.0 : 1.0 - smoothstep(d - 0.014, d + 0.004, g_here); }
void put(vec4 w, float d)
{
    w.a *= seen(d);
    g_o = vec4(mix(g_o.rgb, w.rgb, w.a), w.a + g_o.a * (1.0 - w.a));
    if (w.a > 0.02) g_near = d;
}
/* a light, which adds */
void glow(vec3 c, float d)
{
    g_o.rgb = min(g_o.rgb + c * seen(d), vec3(1.0));
    if (max(c.r, max(c.g, c.b)) > 0.02) g_near = d;
}
/* where each of the five layers is; < 0: it does not come out. Behind the windows, up to 0.36; the one in use is at 0.78 and those behind it from 0.44
   to 0.60. `style`: 0 light things, some over the windows · 1 snow · 2 always behind · 3 solid, between the windows and in front of them */
float layerAt(int l, int style)
{
    if (covered()) return mix(0.05, 0.90, float(l) / 4.0);
    float back = mix(0.05, 0.36, float(l) / 4.0);
    bool over = P.how.z > 0.5;
    if (l < 3 || style == 2) return back;
    if (style == 3) return l == 3 ? 0.68 : over ? 0.86 : -1.0;
    if (style == 1) return l == 3 ? back : over ? 0.88 : -1.0;
    return over ? (l == 3 ? 0.84 : 0.93) : -1.0;
}
/* a night sky, from one colour to the other, without bands: the ground of those that cover the screen */
vec3 sky(vec3 up, vec3 down)
{
    vec2 uv = vec2(fuv.x + P.how.w * shiftOf(0.0), fuv.y);
    float v = clamp(uv.y + 0.10 * sin(uv.x * 3.1 + 0.6), 0.0, 1.0);
    vec3 c = mix(up, down, v * v * (3.0 - 2.0 * v));
    vec2 far = (uv - vec2(0.72, 0.25)) * vec2(1.0, P.res.z * 1.6);
    c += vec3(0.05, 0.06, 0.09) * exp(-dot(far, far) * 6.0);
    return c + (sceneHash(gl_FragCoord.xy).x - 0.5) / 255.0;
}
/* a picture that fills the screen, with its proportion */
vec2 filling(vec2 uv, vec2 size)
{
    float k = size.y / max(size.x, 1.0) / P.res.z;
    return k > 1.0 ? vec2(uv.x, 0.5 + (uv.y - 0.5) / k) : vec2(0.5 + (uv.x - 0.5) * k, uv.y);
}
vec3 ground();
/* what is seen behind everything at that point */
vec3 behind(vec2 uv)
{
    if (!covered()) return texture(uBack, uv).rgb;
    return P.mode.y > 2.5 ? vec3(0.0) : P.mode.y > 1.5 ? texture(uVideo, filling(uv, vec2(textureSize(uVideo, 0)))).rgb : ground();
}
void draw();
void main()
{
    for (int k = 0; k < int(P.mode.x + 0.5); k++) {
        vec4 b = P.box[k];
        vec2 q = vec2(fuv.x, fuv.y * P.res.z);
        if (q.x >= b.x && q.y >= b.y && q.x < b.x + b.z && q.y < b.y + b.w) g_here = P.near[k / 4][k % 4];
    }
    if (covered()) {
        vec2 uv = vec2(fuv.x + P.how.w * shiftOf(0.0), fuv.y);
        if (deepBack()) {   /* each eye looks for what is at this point, as recorded.frag does for a video alone; the head's parallax comes in the eye */
            vec2 size = vec2(textureSize(uVideo, 0));
            float x = fuv.x;
            for (int k = 0; k < 4; k++)
                x = fuv.x + P.how.w * shiftAt(kBackdropNear * texture(uBack, filling(vec2(clamp(x, 0.0, 1.0), fuv.y), size)).r);
            uv = vec2(clamp(x, 0.0005, 0.9995), fuv.y);
        }
        g_o = vec4(behind(uv), 1.0);
    }
    draw();
    oColour = g_o * P.how.y;
    float n = covered() ? 1.0 : g_near;
    oNear = vec4(n, g_shift >= 0.0 ? g_shift : n, n, n);
}

