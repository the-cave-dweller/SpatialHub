/* toasters with wings, and the toast they make. Their own drawing, after the idea of the old screen savers */
vec3 ground() { return sky(vec3(0.045, 0.085, 0.160), vec3(0.180, 0.300, 0.390)); }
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
/* a wing from its root, with four feathers */
void wing(inout vec4 o, vec2 p, vec2 root, float beat, float long1, float shade, float px)
{
    for (int f = 0; f < 4; f++) {
        float n = float(f);
        vec2 tip = root + vec2(0.34 - 0.055 * n, 0.15 + 0.22 * beat - 0.085 * n) * long1;
        lay(o, vec3(0.99, 0.99, 1.0) * (shade - 0.04 * n), segment(p, root, tip) - (0.066 - 0.008 * n) * long1, px);
    }
}
/* a toaster of the old ones, enamelled, that goes to the left and down; what it toasts looks out of it and goes back in */
vec4 toaster(vec2 p, vec2 r, float t, float px)
{
    vec4 o = vec4(0.0);
    float beat = sin(t * (5.0 + 2.0 * r.x) + 6.28 * r.y), up = 0.5 + 0.5 * sin(t * 1.1 + 6.28 * r.x), a = 0.10 * beat - 0.06;
    vec2 q = vec2(cos(a) * p.x - sin(a) * p.y, sin(a) * p.x + cos(a) * p.y);
    q.y += 0.02 * beat;
    vec3 enamel = r.x < 0.25 ? vec3(0.80, 0.16, 0.17) : r.x < 0.5 ? vec3(0.45, 0.78, 0.72) : r.x < 0.75 ? vec3(0.95, 0.90, 0.78) : vec3(0.30, 0.46, 0.72);
    vec3 chrome = vec3(0.86, 0.88, 0.92), dark = vec3(0.13, 0.12, 0.14);
    wing(o, q, vec2(0.12, 0.05), -beat * 0.9, 1.0, 0.80, px);
    for (int k = 0; k < 2; k++) {                                  /* the slices, behind the edge of their slots */
        vec2 s = q - vec2(-0.085 + 0.15 * float(k), 0.13 + 0.13 * (k == 0 ? up : 1.0 - up) - 0.05);
        float loaf = min(boxed(s, vec2(0.066, 0.085), 0.02), length((s - vec2(0.0, 0.062)) * vec2(1.0, 1.25)) - 0.078);
        lay(o, vec3(0.50, 0.29, 0.13), loaf, px);
        lay(o, vec3(0.90, 0.70, 0.42), loaf + 0.018, px);
    }
    for (int k = 0; k < 2; k++) lay(o, dark, boxed(q - vec2(-0.19 + 0.38 * float(k), -0.235), vec2(0.048, 0.030), 0.014), px);   /* its feet */
    float body = boxed(q - vec2(0.0, -0.045), vec2(0.285, 0.185), 0.105);
    lay(o, dark, body - 0.012, px);
    lay(o, enamel, body, px);
    lay(o, enamel * 1.16, max(boxed(q - vec2(0.0, -0.045), vec2(0.260, 0.160), 0.09), 0.055 - q.y), px);                          /* its light */
    lay(o, chrome, boxed(q - vec2(0.0, 0.125), vec2(0.215, 0.020), 0.018), px);
    for (int k = 0; k < 2; k++) lay(o, dark, boxed(q - vec2(-0.085 + 0.15 * float(k), 0.127), vec2(0.075, 0.009), 0.008), px);
    lay(o, chrome, max(body, abs(q.y + 0.150) - 0.020), px);
    lay(o, mix(chrome, vec3(1.0), 0.6), max(body + 0.02, abs(q.y + 0.144) - 0.005), px);
    lay(o, dark, boxed(q - vec2(-0.297, -0.02 - 0.06 * up), vec2(0.028, 0.020), 0.012), px);                                         /* the lever, and the knob */
    lay(o, chrome, length(q - vec2(-0.195, -0.075)) - 0.036, px);
    lay(o, dark, segment(q, vec2(-0.195, -0.075), vec2(-0.195, -0.075) + 0.024 * vec2(sin(2.0 * up), cos(2.0 * up))) - 0.006, px);
    for (int k = 0; k < 3; k++) lay(o, enamel * 0.72, boxed(q - vec2(0.045 + 0.055 * float(k), -0.055), vec2(0.010, 0.052), 0.009), px);
    wing(o, q, vec2(0.05, 0.02), beat, 1.15, 1.0, px);
    return o;
}
void draw()
{
    float t = P.res.w, many = P.how.x;
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0, d = layerAt(l, 3);
        if (d < 0.0) continue;
        vec2 q = at(d);
        float size = mix(0.055, 0.125, near);
        vec2 gap = vec2(2.3, 2.1), drift = vec2(0.80, -0.50) * mix(0.35, 0.80, near);
        vec2 g = (q / size + drift * t + float(l) * vec2(5.7, 9.1)) / gap, id = floor(g);
        vec2 r = sceneHash(id + float(l) * 17.0), r2 = sceneHash(id + 5.0 + float(l) * 3.0);
        if (r.x > 0.46 * many) continue;
        vec2 p = (fract(g) - 0.5 - (r2 - 0.5) * vec2(0.45, 0.40)) * gap;
        p.y = -p.y;
        vec2 own = vec2(fract(r.x * 7.0), r2.y);
        float px = 1.0 / (size * P.res.x);
        put(fract(r.y * 5.0 + r2.x) < 0.55 ? toaster(p, own, t, px) : toast(p, own, t, px), d);
    }
}
