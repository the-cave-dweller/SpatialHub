#version 440
/* (2.0) one penguin, or one rodent (Folk.qml). WRITTEN BY tools/plasma_scene.py out of shaders/weave.frag: it is not edited here */
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float kind;
    float doing;
    float look;
    float way;
    float turn;
    float across;
} u;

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

void main()
{
    vec2 p = vec2((qt_TexCoord0.x - 0.5) * 1.6 * u.way, 1.45 - qt_TexCoord0.y * 1.6);
    float px = 1.6 / u.across;
    vec4 w = u.kind > 1.5 ? kitten(p, int(u.doing + 0.5), u.turn, int(u.look + 0.5), px) : u.kind > 0.5 ? rodent(p, int(u.doing + 0.5), u.turn, int(u.look + 0.5), px) : penguin(p, int(u.doing + 0.5), u.turn, int(u.look + 0.5), px);
    fragColor = vec4(w.rgb, 1.0) * w.a * u.qt_Opacity;
}
