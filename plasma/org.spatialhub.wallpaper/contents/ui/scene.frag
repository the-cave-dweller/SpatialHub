#version 440
/* (v1.96) the scenes of the wallpaper, in a plane. WRITTEN BY tools/plasma_scene.py out of scene() of shaders/weave.frag: it is not edited here */
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float kind;      /* 1 bubbles, 2 snow, 3 stars, 4 lights, 11 balls; 5 gnomes, 6 ships, 7 toast, 12 skeletons, which have nothing behind */
    float seconds;
    float ratio;     /* the screen's height over its width */
    float across;    /* and its width, in points */
    float amount;    /* how much of what floats there is, from 0 to 1 */
    float many;      /* how many, 1 = as it comes */
} u;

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

/* what is behind: a night, a dusk, a winter or a deep blue, according to the scene */
vec3 ground(vec2 uv)
{
    float k = u.kind;
    vec3 up = k == 1.0 ? vec3(0.035, 0.085, 0.190) : k == 2.0 ? vec3(0.060, 0.090, 0.160) : k == 3.0 ? vec3(0.010, 0.012, 0.040) : vec3(0.040, 0.020, 0.075);
    vec3 down = k == 1.0 ? vec3(0.070, 0.330, 0.440) : k == 2.0 ? vec3(0.400, 0.500, 0.620) : k == 3.0 ? vec3(0.070, 0.045, 0.140) : vec3(0.220, 0.085, 0.190);
    float v = clamp(uv.y + 0.10 * sin(uv.x * 3.1 + 0.6), 0.0, 1.0);
    vec3 c = mix(up, down, v * v * (3.0 - 2.0 * v));
    vec2 far = (uv - vec2(0.72, 0.25)) * vec2(1.0, u.ratio * 1.6);
    c += vec3(0.05, 0.06, 0.09) * exp(-dot(far, far) * 6.0);
    return c + (sceneHash(uv * 4096.0).x - 0.5) / 255.0;   /* without bands */
}

void main()
{
    vec2 uv = qt_TexCoord0;
    float t = u.seconds, kind = u.kind;
    float many = u.many;
    if (kind >= 5.0 && kind != 11.0) {   /* over the wallpaper there was: only what is drawn */
        vec4 all = vec4(0.0);
        for (int l = 0; l < 5; l++) {
            vec4 w = walkers(int(kind), vec2(uv.x, uv.y * u.ratio), t, float(l) / 4.0, float(l), u.ratio, u.across, many);
            all = vec4(mix(all.rgb, w.rgb, w.a), all.a + (1.0 - all.a) * w.a);
        }
        fragColor = vec4(all.rgb, 1.0) * all.a * u.amount * u.qt_Opacity;
        return;
    }
    vec3 c = ground(uv);
    if (kind == 11.0) {
        int n = int(clamp(8.0 * many + 0.5, 1.0, 16.0));
        vec2 q = vec2(uv.x, uv.y * u.ratio);
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < n; k++) {
                vec4 b = ballAt(k, t, u.ratio);
                if (pass == 0) {
                    vec2 s = (q - vec2(b.x, u.ratio * mix(0.66, 0.955, b.z))) / (b.w * vec2(1.3, 0.34));
                    c *= 1.0 - 0.34 * exp(-dot(s, s) * 1.6);
                }
            }
        for (int step8 = 0; step8 < 8; step8++)      /* from the far ones to the near ones */
            for (int k = 0; k < n; k++) {
                vec4 b = ballAt(k, t, u.ratio);
                if (int(min(7.0, b.z * 8.0)) != step8) continue;
                vec2 p = (q - b.xy) / b.w;
                float e = length(p), edge = 1.5 / (b.w * u.across);
                if (e < 1.0) c = mix(c, gloss(p, 0.12 + 0.88 * sceneHue(0.13 * float(k) + 0.05), 0.0), 1.0 - smoothstep(1.0 - edge, 1.0, e));
            }
        fragColor = vec4(mix(ground(uv), c, u.amount), 1.0) * u.qt_Opacity;
        return;
    }
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0;
        vec2 q = vec2(uv.x, uv.y * u.ratio);
        if (kind == 1.0) {                            /* bubbles, rising */
            float cell = mix(0.085, 0.190, near);
            vec2 g = vec2(q.x, q.y + t * mix(0.010, 0.026, near)) / cell + 17.3 * float(l);
            vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 71.7);
            if (r.x > 0.46 * many) continue;
            vec2 at = vec2(0.5 + 0.16 * (r2.x - 0.5) + 0.07 * sin(t * (0.35 + 0.4 * r.y) + 6.28 * r2.y), 0.5 + 0.30 * (r.y - 0.5));
            float size = 0.14 + 0.16 * r2.y;
            vec2 p = (fract(g) - at) / size;
            float e = length(p), edge = 1.5 / (size * cell * u.across);
            float in1 = 1.0 - smoothstep(1.0 - edge, 1.0, e);
            if (in1 <= 0.0) continue;
            /* glass: what is behind it, bent; the film's colours towards the edge; and two lights, the near one in front of it */
            vec3 bent = ground(uv + p * size * cell * 0.22 * e * e);
            vec3 film = sceneHue(0.75 * e + 0.25 * p.x + r.y * 2.0 + t * 0.03);
            float rim = pow(e, 4.0);
            vec3 b = mix(bent, bent * 0.72 + 0.46 * film, 0.18 + 0.62 * rim);
            vec2 lit = p - vec2(-0.36, -0.42), lit2 = p - vec2(0.40, 0.46);
            b += vec3(0.85) * exp(-dot(lit, lit) * 22.0) + vec3(0.30) * exp(-dot(lit2, lit2) * 40.0) + 0.22 * smoothstep(0.86, 0.97, e) * film;
            c = mix(c, min(b, vec3(1.0)), in1);
        } else if (kind == 2.0) {                            /* snow, falling */
            float cell = mix(0.040, 0.085, near);
            vec2 g = vec2(q.x + 0.012 * sin(t * 0.5 + q.y * 9.0 + float(l)), q.y - t * mix(0.016, 0.045, near)) / cell + 9.7 * float(l);
            vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 31.1);
            if (r.x > 0.62 * many) continue;
            vec2 at = vec2(0.5 + 0.40 * (r.y - 0.5), 0.5 + 0.40 * (r2.x - 0.5));
            float e = length(fract(g) - at) / (0.06 + 0.12 * r2.y);
            float a = (1.0 - smoothstep(mix(0.25, 0.0, near), 1.0, e)) * mix(0.55, 0.92, near);
            c = mix(c, vec3(0.97, 0.98, 1.0), a);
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
            c = min(c + tint * beat * (exp(-e * e) + ray * step(0.86, r2.y)), vec3(1.0));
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
            c = min(c + tint * disc * beat, vec3(1.0));
        }
    }
    fragColor = vec4(mix(ground(uv), c, u.amount), 1.0) * u.qt_Opacity;
}
