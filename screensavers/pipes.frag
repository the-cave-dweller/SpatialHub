/* pipes that grow in five planes, one behind the other, and go from one to another. `uVideo` is what there is in each cell (pipes.h), one plane under
   another: where it comes in + 8 * where it goes out (7 = nothing) · its colour + 8 with a ball · how much of it is there */
const ivec2 kCells = ivec2(32, 20);
vec3 ground() { return sky(vec3(0.012, 0.014, 0.020), vec3(0.030, 0.034, 0.048)); }
vec3 pipeColour(int c)
{
    return c == 0 ? vec3(0.86, 0.20, 0.18) : c == 1 ? vec3(0.18, 0.52, 0.90) : c == 2 ? vec3(0.22, 0.70, 0.34) : c == 3 ? vec3(0.95, 0.74, 0.18)
         : c == 4 ? vec3(0.70, 0.34, 0.86) : c == 5 ? vec3(0.16, 0.74, 0.76) : c == 6 ? vec3(0.94, 0.48, 0.16) : vec3(0.80, 0.82, 0.86);
}
/* how large a cell is at that depth among the planes, from 0 (the far one) to 4 */
float cellAt(float l) { return mix(0.034, 0.086, l / 4.0); }
vec2 sideOf(int s) { return s == 0 ? vec2(0.5, 0.0) : s == 1 ? vec2(-0.5, 0.0) : s == 2 ? vec2(0.0, 0.5) : s == 3 ? vec2(0.0, -0.5) : vec2(0.0); }
const float kThick = 0.185, kBall = 0.275;
/* a round surface: `n`, where of it, from its axis, 1 = its edge */
vec3 round1(vec3 c, vec2 n, float far)
{
    vec3 v = vec3(n.x, -n.y, sqrt(max(0.0, 1.0 - dot(n, n))));
    float light = max(0.0, dot(v, normalize(vec3(-0.42, 0.62, 0.66)))), shine = pow(max(0.0, dot(v, normalize(vec3(-0.30, 0.48, 0.82)))), 34.0);
    float back = max(0.0, dot(v, normalize(vec3(0.6, -0.5, 0.35))));
    return min((c * (0.20 + 0.84 * light) + c * 0.18 * back + vec3(0.62) * shine) * far, vec3(1.0));
}
void round2(inout vec4 o, vec3 c, vec2 n, float far, float px)
{
    float e = length(n), a = clamp((1.0 - e) / px + 0.5, 0.0, 1.0);
    if (a > 0.0) o = vec4(mix(o.rgb, round1(c, n / max(1.0, e), far), a), o.a + (1.0 - o.a) * a);
}
/* what there is in a cell; `p` from its middle, 1 = the whole cell */
vec4 cell(vec4 t, vec2 p, float far, float px)
{
    vec4 o = vec4(0.0);
    int code = int(t.r * 255.0 + 0.5), in1 = code & 7, out1 = code >> 3, look = int(t.g * 255.0 + 0.5);
    float done = t.b;
    vec3 c = pipeColour(look & 7);
    float thin = px / kThick;
    vec2 a = sideOf(in1), b = sideOf(out1);
    bool flatIn = in1 < 4, flatOut = out1 < 4;
    vec2 tip = vec2(0.0);
    if (flatIn && flatOut && dot(a, b) == 0.0 && (look & 8) == 0) {      /* an elbow: a quarter of a ring around the corner */
        vec2 k = p - a - b, ua = -b * 2.0, ub = -a * 2.0;                 /* from the side it comes in to the one it goes out */
        float ang = atan(max(dot(k, ub), 0.0), dot(k, ua)) / 1.5708, r = length(k);
        if (dot(k, ua) > -0.02 && dot(k, ub) > -0.02 && ang <= done + 0.02) round2(o, c, k / max(r, 1e-4) * (r - 0.5) / kThick, far, thin);
        float t1 = clamp(done, 0.0, 1.0) * 1.5708;
        tip = a + b + 0.5 * (ua * cos(t1) + ub * sin(t1));
    } else {
        float first = min(done, 0.5) * 2.0, second = max(done - 0.5, 0.0) * 2.0;
        if (flatIn && first > 0.0) {
            vec2 u = -a * 2.0, q = p - a;
            float s = dot(q, u);
            if (s >= 0.0 && s <= 0.5 * first) round2(o, c, (q - u * s) / kThick, far, thin);
        }
        if (flatOut && second > 0.0) {
            vec2 u = b * 2.0;
            float s = dot(p, u);
            if (s >= 0.0 && s <= 0.5 * second) round2(o, c, (p - u * s) / kThick, far, thin);
        }
        tip = done < 0.5 ? (flatIn ? a * (1.0 - first) : vec2(0.0)) : flatOut ? b * second : vec2(0.0);
        if (done >= 0.5 || !flatIn) {
            if ((look & 8) != 0) round2(o, c, p / kBall, far, px / kBall);
            else if (flatIn || flatOut) {                                /* where it bends towards another plane, or ends; one that goes straight through shows nothing */
                if (!flatIn || !flatOut) round2(o, c, p / kThick, far, thin);
            }
        }
    }
    if (done < 0.999 && flatIn) round2(o, c, (p - tip) / kThick, far, thin);   /* its end, round */
    return o;
}
void draw()
{
    vec2 middle = vec2(0.5, 0.5 * P.res.z);
    for (int l = 0; l < 5; l++) {
        float d = layerAt(l, 3), up = layerAt(min(l + 1, 4), 3), far = mix(0.42, 1.0, float(l) / 4.0);
        if (d < 0.0) continue;
        float size = cellAt(float(l));
        vec2 g = (at(d) - middle) / size + 0.5 * vec2(kCells);
        ivec2 i = ivec2(floor(g));
        if (all(greaterThanEqual(i, ivec2(0))) && all(lessThan(i, kCells))) {
            vec4 t = texelFetch(uVideo, ivec2(i.x, i.y + l * kCells.y), 0);
            if (int(t.r * 255.0 + 0.5) != 7) put(cell(t, fract(g) - 0.5, far, 1.0 / (size * P.res.x)), d);
        }
        if (l == 4 || up < 0.0) continue;
        ivec2 was = ivec2(-1);
        for (int m = 0; m <= 8; m++) {                               /* what goes from this plane to the next one: the cells it could be of */
            float f = float(m) / 8.0;
            ivec2 c = ivec2(floor((at(mix(d, up, f)) - middle) / cellAt(float(l) + f) + 0.5 * vec2(kCells)));
            if (c == was || any(lessThan(c, ivec2(0))) || any(greaterThanEqual(c, kCells))) continue;
            was = c;
            vec4 t = texelFetch(uVideo, ivec2(c.x, c.y + l * kCells.y), 0);
            int code = int(t.r * 255.0 + 0.5);
            if (code == 7 || ((code >> 3) != 4 && (code & 7) != 4)) continue;
            float to = (code >> 3) == 4 ? clamp(t.b * 2.0 - 1.0, 0.0, 1.0) : 1.0;   /* how much of it there is: it may come from the other end, and then it is whole */
            if ((code & 7) == 4 && t.b <= 0.0) continue;
            if (to <= 0.0) continue;
            float sa = cellAt(float(l)), sb = cellAt(float(l) + 1.0);
            vec2 k = vec2(c) + 0.5 - 0.5 * vec2(kCells), q = vec2(fuv.x, fuv.y * P.res.z);
            vec2 A = middle + k * sa - vec2(P.how.w * shiftOf(d), 0.0), B = middle + k * sb - vec2(P.how.w * shiftOf(up), 0.0);
            vec2 w = B - A;
            float long1 = dot(w, w), s = long1 > 1e-9 ? clamp(dot(q - A, w) / long1, 0.0, to) : to;
            float r = mix(sa, sb, s) * kThick, far1 = mix(far, mix(0.42, 1.0, float(l + 1) / 4.0), s);
            vec2 n = (q - A - w * s) / r;
            vec4 o = vec4(0.0);
            round2(o, pipeColour(int(t.g * 255.0 + 0.5) & 7), n, far1 * 0.92, 1.0 / (r * P.res.x));
            put(o, mix(d, up, s));
        }
    }
}
