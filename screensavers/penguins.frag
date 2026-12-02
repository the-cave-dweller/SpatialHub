/* penguins that go about on the windows (penguins.h) */
vec3 ground() { return sky(vec3(0.045, 0.085, 0.160), vec3(0.180, 0.300, 0.390)); }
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
void draw()
{
    for (int k = 0; k < 24; k++) {
        float d = P.folk[k].z;
        if (d < 0.0 || (P.how.z < 0.5 && !covered() && d > 0.5)) continue;
        int code = int(floor(P.folk[k].w));
        vec2 p = (at(d) - P.folk[k].xy) / 0.030;
        p.y = -p.y;
        if (abs(p.x) > 0.75 || p.y < -0.15 || p.y > 1.45) continue;
        if ((code & 64) == 0) p.x = -p.x;
        put(penguin(p, code & 7, fract(P.folk[k].w), (code >> 3) & 7, 1.0 / (0.030 * P.res.x)), d);
    }
}
