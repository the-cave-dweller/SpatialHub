/* space ships that come from far away and pass by */
vec3 ground() { return sky(vec3(0.008, 0.010, 0.034), vec3(0.030, 0.036, 0.085)); }
/* one seen from the front, from -0.5 to 0.5 */
vec4 ship(vec2 p, vec2 r, float t, float px)
{
    vec4 o = vec4(0.0);
    vec3 hull = mix(vec3(0.74, 0.78, 0.84), pick(r.x), 0.28), trim = pick(fract(r.y * 5.3 + r.x)), dark = vec3(0.10, 0.12, 0.17), glass = vec3(0.45, 0.82, 1.0);
    float a = 0.16 * sin(t * 0.7 + 6.28 * r.x);
    p = vec2(cos(a) * p.x - sin(a) * p.y, sin(a) * p.x + cos(a) * p.y);
    vec2 m = vec2(abs(p.x), p.y);
    float blink = step(0.5, fract(t * 1.4 + r.x * 3.0));
    if (r.y < 0.30) {                                              /* a scout: a wing in one piece, a fin and its two engines */
        vec2 w = vec2(m.x, p.y + 0.035 - 0.16 * m.x * m.x);
        lay(o, dark, max(abs(w.y) - 0.058 * (1.0 - m.x / 0.62), m.x - 0.478), px);
        lay(o, hull * 0.80, max(abs(w.y) - 0.047 * (1.0 - m.x / 0.66), m.x - 0.466), px);
        lay(o, trim, max(max(abs(w.y) - 0.047 * (1.0 - m.x / 0.66), m.x - 0.466), 0.33 - m.x), px);
        lay(o, dark, max(m.x * 2.6 + p.y - 0.305, 0.02 - p.y), px);
        lay(o, trim, max(m.x * 2.6 + p.y - 0.285, 0.03 - p.y), px);
        for (int k = 0; k < 2; k++) {
            lay(o, dark, length(m - vec2(0.205, -0.045)) - 0.072, px);
            lay(o, hull, length(m - vec2(0.205, -0.045)) - 0.061, px);
            lay(o, dark, length(m - vec2(0.205, -0.045)) - 0.040, px);
            lay(o, vec3(1.0, 0.66, 0.30) * 0.75, length(m - vec2(0.205, -0.045)) - 0.016, px);
        }
        lay(o, dark, length(p * vec2(0.92, 1.25)) - 0.132, px);
        lay(o, hull, length(p * vec2(0.92, 1.25)) - 0.120, px);
        lay(o, hull * 0.70, max(length(p * vec2(0.92, 1.25)) - 0.120, p.y + 0.018), px);
        lay(o, dark, max(length((p - vec2(0.0, 0.026)) * vec2(0.92, 1.35)) - 0.086, 0.004 - p.y), px);
        lay(o, glass, max(length((p - vec2(0.0, 0.026)) * vec2(0.92, 1.35)) - 0.074, 0.012 - p.y), px);
        lay(o, vec3(0.92, 0.98, 1.0), length(p - vec2(-0.030, 0.054)) - 0.014, px);
        lay(o, mix(vec3(0.9, 0.25, 0.2), vec3(1.0, 0.8, 0.6), blink), length(m - vec2(0.462, 0.002)) - 0.015, px);
    } else if (r.y < 0.62) {                                       /* a saucer, from a little below */
        lay(o, glass * 0.9, length(p * vec2(1.0, 1.35) - vec2(0.0, 0.14)) - 0.185, px);
        lay(o, vec3(0.90, 0.98, 1.0), length(p - vec2(-0.06, 0.155)) - 0.028, px);
        lay(o, vec3(0.35, 0.80, 0.42), length(p * vec2(1.0, 0.85) - vec2(0.0, 0.07)) - 0.062, px);       /* who drives it */
        for (int k = -1; k <= 1; k += 2) lay(o, dark, length((p - vec2(0.026 * float(k), 0.092)) * vec2(1.0, 0.75)) - 0.016, px);
        lay(o, dark, length(p * vec2(1.0, 2.7)) - 0.480, px);
        lay(o, hull, length(p * vec2(1.0, 2.7)) - 0.466, px);
        lay(o, hull * 0.60, max(length(p * vec2(1.0, 2.7)) - 0.466, p.y + 0.030), px);
        lay(o, dark, length((p - vec2(0.0, -0.105)) * vec2(1.0, 3.0)) - 0.200, px);
        lay(o, mix(vec3(1.0, 0.86, 0.45), vec3(1.0, 0.97, 0.80), 0.5 + 0.5 * sin(t * 5.0 + 6.28 * r.x)), length((p - vec2(0.0, -0.107)) * vec2(1.0, 3.2)) - 0.170, px);
        for (int k = 0; k < 7; k++) {
            float x = -0.39 + 0.13 * float(k), on = step(0.5, fract(t * 1.6 + float(k) * 0.143 + r.x));
            lay(o, mix(trim * 0.5, vec3(1.0, 0.95, 0.60), on), length(p - vec2(x, -0.012 - 0.20 * (0.15 - x * x * 0.8) * 0.2)) - 0.026, px);
        }
    } else {                                                       /* a freighter: its nose, its windows and its engines */
        lay(o, dark, boxed(p - vec2(0.0, -0.02), vec2(0.472, 0.112), 0.030), px);
        lay(o, hull * 0.62, boxed(p - vec2(0.0, -0.02), vec2(0.460, 0.100), 0.026), px);
        for (int k = 0; k < 2; k++) {
            lay(o, dark, boxed(m - vec2(0.335, -0.02 + 0.0 * float(k)), vec2(0.095, 0.165), 0.040), px);
            lay(o, hull * 0.85, boxed(m - vec2(0.335, -0.02), vec2(0.083, 0.153), 0.034), px);
        }
        lay(o, trim, boxed(m - vec2(0.335, 0.075), vec2(0.083, 0.022), 0.004), px);
        for (int k = 0; k < 4; k++) lay(o, mix(vec3(1.0, 0.84, 0.45), vec3(0.25), step(0.72, sceneHash(vec2(float(k), r.x * 31.0)).x)), boxed(m - vec2(0.300 + 0.048 * float(k % 2), -0.045 - 0.055 * float(k / 2)), vec2(0.014, 0.016), 0.004), px);
        lay(o, dark, max(m.x * 0.62 + abs(p.y) - 0.205, abs(p.y) - 0.165), px);
        lay(o, hull, max(m.x * 0.62 + abs(p.y) - 0.190, abs(p.y) - 0.150), px);
        lay(o, hull * 0.70, max(max(m.x * 0.62 + abs(p.y) - 0.190, abs(p.y) - 0.150), p.y + 0.030), px);
        lay(o, dark, boxed(p - vec2(0.0, 0.058), vec2(0.145, 0.034), 0.020), px);
        lay(o, glass, boxed(p - vec2(0.0, 0.058), vec2(0.134, 0.024), 0.016), px);
        for (int k = -1; k <= 1; k++) lay(o, dark, boxed(p - vec2(0.068 * float(k), 0.058), vec2(0.005, 0.026), 0.002), px);
        lay(o, mix(vec3(0.9, 0.2, 0.2), vec3(1.0, 0.75, 0.6), blink), length(m - vec2(0.225, -0.075)) - 0.015, px);
    }
    return o;
}
void draw()
{
    float t = P.res.w, many = P.how.x;
    bool over = P.how.z > 0.5 || covered();
    vec2 centre = vec2(0.5, 0.46 * P.res.z);
    if (covered())                                                 /* the stars that go by */
        for (int l = 0; l < 4; l++) {
            float z = fract(t * 0.045 + float(l) * 0.25), fade = smoothstep(0.0, 0.25, z) * (1.0 - smoothstep(0.80, 1.0, z));
            vec2 g = (at(mix(0.03, 0.30, z)) - centre) * mix(34.0, 7.0, z) + 7.3 * float(l), id = floor(g), r = sceneHash(id + float(l) * 31.0);
            if (r.x > 0.30) continue;
            float e = length(fract(g) - 0.5 - 0.6 * (sceneHash(id + 9.0) - 0.5)) / (0.030 + 0.035 * r.y);
            glow(mix(vec3(0.75, 0.86, 1.0), vec3(1.0, 0.90, 0.74), r.y) * exp(-e * e) * fade, 0.03);
        }
    int n = int(clamp(13.0 * many + 0.5, 1.0, 26.0));
    float turn = t * 0.060;
    int first = int(floor(fract(turn) * float(n)));
    for (int j = 0; j < n; j++) {                                  /* from the one that is farthest */
        int k = (j - first + 2 * n) % n;
        float s = turn + float(k) / float(n), z = fract(s), lap = floor(s);
        vec2 r = sceneHash(vec2(float(k) * 3.7 + 1.0, lap * 5.1 + 2.0)), r2 = sceneHash(vec2(float(k) * 7.1 + 4.0, lap * 2.3 + 8.0));
        float far = mix(8.0, 0.55, pow(z, 0.72)), d = mix(0.05, 0.93, smoothstep(0.10, 1.0, z));
        if (!over && d > 0.36) continue;
        float there = smoothstep(0.0, 0.10, z) * (1.0 - smoothstep(0.93, 1.0, z));
        float a = 6.2832 * r.x, size = 0.165 / far * mix(0.8, 1.3, r2.x);
        vec2 c = centre + vec2(cos(a), sin(a) * 0.62) * mix(0.10, 0.44, r.y) / far + 0.012 * vec2(sin(t * 0.8 + 6.28 * r2.y), cos(t * 0.6 + 6.28 * r2.x)) / far;
        vec2 p = (at(d) - c) / size;
        p.y = -p.y;
        if (abs(p.x) > 0.62 || abs(p.y) > 0.62) continue;
        vec4 w = ship(p, vec2(fract(r2.x * 7.0 + r.y), r2.y), t, 1.0 / (size * P.res.x));
        w.a *= there;
        put(w, d);
    }
}
