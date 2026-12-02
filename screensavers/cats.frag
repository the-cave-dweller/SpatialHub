/* kittens that come down on the windows, and others that peek from behind them (penguins.h) */
vec3 ground() { return sky(vec3(0.045, 0.085, 0.160), vec3(0.180, 0.300, 0.390)); }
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
/* those that peek from behind a window: 0,0 is a point of its edge, and the outside is to the right, or upwards. `grip`, only what holds the edge, in
   front of the window; without it, the head, behind */
vec4 peeker(vec2 p, int code, float e, bool grip, float px)
{
    vec4 o = vec4(0.0);
    vec3 ink = vec3(0.07, 0.07, 0.09);
    bool top = (code & 4) != 0;
    int look = (code >> 3) & 7, gaze = code & 3;
    float hold = smoothstep(0.0, 0.22, e), head = smoothstep(0.12, 1.0, e), gx = gaze == 0 ? 0.0 : gaze == 1 ? -1.0 : 1.0;
    if ((code & 64) == 0) gx = -gx;                                  /* it is drawn mirrored */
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
/* one that peeks: its head, behind the window; its fingers, over the edge. As far as its window, so that it does not part from it */
void peek(int k, int code, float tall)
{
    float d = P.folk[k].z, px = 1.0 / (tall * P.res.x), s = fract(P.folk[k].w);
    vec2 p = (at(d + 0.020) - P.folk[k].xy) / tall;
    p.y = -p.y;
    if (abs(p.x) > 0.75 || abs(p.y) > 0.65) return;
    if ((code & 64) == 0) p.x = -p.x;
    put(peeker(p, code, s, false, px), d);
    put(peeker(p, code, s, true, px), d + 0.030);
}
void draw()
{
    for (int k = 0; k < 24; k++) {
        float d = P.folk[k].z;
        if (d < 0.0 || (P.how.z < 0.5 && !covered() && d > 0.5)) continue;
        int code = int(floor(P.folk[k].w));
        if ((code & 512) != 0) {
            peek(k, code, 0.030);
            continue;
        }
        vec2 p = (at(d) - P.folk[k].xy) / 0.030;
        p.y = -p.y;
        if (abs(p.x) > 0.75 || p.y < -0.15 || p.y > 1.45) continue;
        if ((code & 64) == 0) p.x = -p.x;
        put(kitten(p, code & 7, fract(P.folk[k].w), (code >> 3) & 7, 1.0 / (0.030 * P.res.x)), d);
    }
}
