#version 440
/* (2.0) one that peeks from behind a window (Peek.qml). WRITTEN BY tools/plasma_scene.py out of shaders/weave.frag: it is not edited here */
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float code;
    float out_;
    float across;
} u;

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
/* how far from a triangle */
float triangle(vec2 p, vec2 a, vec2 b, vec2 c)
{
    vec2 ab = b - a, bc = c - b, ca = a - c;
    float turn = sign(ab.x * ca.y - ab.y * ca.x);
    float e = min(segment(p, a, b), min(segment(p, b, c), segment(p, c, a)));
    vec3 s = turn * vec3((p.x - a.x) * ab.y - (p.y - a.y) * ab.x, (p.x - b.x) * bc.y - (p.y - b.y) * bc.x, (p.x - c.x) * ca.y - (p.y - c.y) * ca.x);
    return all(greaterThan(s, vec3(0.0))) || all(lessThan(s, vec3(0.0))) ? -e : e;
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

void main()
{
    int code = int(u.code + 0.5);
    vec2 p = vec2((qt_TexCoord0.x - 0.5) * 1.6, 0.8 - qt_TexCoord0.y * 1.6);
    if ((code & 64) == 0) p.x = -p.x;
    vec4 w = peeker(p, code, u.out_, false, 1.6 / u.across);
    fragColor = vec4(w.rgb, 1.0) * w.a * u.qt_Opacity;
}
