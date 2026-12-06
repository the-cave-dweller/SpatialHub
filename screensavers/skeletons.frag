/* skeletons that dance in rows, others that peek from behind the windows (penguins.h) and from the edges of the screen, one that now and then comes
   up on a window to dance there, notes in every plane, and the owl of the film on its tree, against the moon. (2.2) Rodolfo: «arregla este gráfico
   de no tiene sentido», «puedes ver el video para pasos», «hacen mas bailes que el que hiciste», «que se asomen esqueletos un poco más grandes o
   bastante más grandes en los bordes de la pantalla», «que de repente aparezca un esqueleto bailando encima de las ventanas», «music notes
   floating around the top of the screen too», «que las notas pasen por los distintos planos claro, y tengan tamaños», «y un buho en un arbol en el
   borde izquierdo como ese se ve bien, igual animado parpadeando». The steps are those of the film of 1929 (The Skeleton Dance, in the public domain);
   the drawings are of our own. With a dark line around, so that they are seen in front of a white window */
vec3 ground() { return sky(vec3(0.020, 0.018, 0.045), vec3(0.090, 0.075, 0.130)); }

const vec3 kBone = vec3(0.97, 0.96, 0.91), kInk = vec3(0.07, 0.07, 0.09);
float smin(float a, float b, float k) { float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0); return mix(b, a, h) - k * h * (1.0 - h); }
/* what is drawn so far, with another drawing over it */
vec4 over(vec4 o, vec4 t) { return vec4(mix(o.rgb, t.rgb, t.a), t.a + o.a * (1.0 - t.a)); }
/* the elbow or the knee between a and b, two bones of `l` each: of the two ways it can bend, the lower one (`low` > 0) or the one more to the left */
vec2 bend(vec2 a, vec2 b, float l, float low)
{
    vec2 d = b - a;
    float h = sqrt(max(0.0, l * l - 0.25 * dot(d, d)));
    vec2 n = normalize(vec2(-d.y, d.x) + vec2(0.00001, 0.0)), e1 = a + 0.5 * d + h * n, e2 = a + 0.5 * d - h * n;
    return (low > 0.0 ? e1.y < e2.y : e1.x < e2.x) ? e1 : e2;
}
/* as far as two bones of `l` reach from a towards b */
vec2 reach(vec2 a, vec2 b, float l)
{
    vec2 d = b - a;
    float n = length(d);
    return n > 2.0 * l ? a + d * (2.0 * l / n) : b;
}
/* a note: its head at 0,0, one unit up to the top of its stem; `two`, two of them joined */
float noteOf(vec2 p, bool two)
{
    vec2 h = vec2(0.94 * p.x + 0.34 * p.y, -0.34 * p.x + 0.94 * p.y);
    float d = (length(h / vec2(0.30, 0.21)) - 1.0) * 0.21;
    d = min(d, segment(p, vec2(0.27, 0.05), vec2(0.27, 1.0)) - 0.045);
    if (two) {
        vec2 q = p - vec2(0.72, 0.12), g = vec2(0.94 * q.x + 0.34 * q.y, -0.34 * q.x + 0.94 * q.y);
        d = min(d, (length(g / vec2(0.30, 0.21)) - 1.0) * 0.21);
        d = min(d, segment(p, vec2(0.99, 0.17), vec2(0.99, 1.12)) - 0.045);
        d = min(d, segment(p, vec2(0.27, 0.97), vec2(0.99, 1.09)) - 0.075);
    } else {
        d = min(d, segment(p, vec2(0.27, 1.0), vec2(0.55, 0.72)) - 0.05);
        d = min(d, segment(p, vec2(0.55, 0.72), vec2(0.52, 0.55)) - 0.04);
    }
    return d;
}

/* ---- a skeleton: where its joints are, and how it is drawn ---- */
struct Pose {
    vec2 hip, neck, skull;
    vec2 knee[2], foot[2], elbow[2], hand[2];
    float jaw;     /* how open its mouth is */
    float feet;    /* where its feet point: 1 right, -1 left, 0 each one to its side */
    bool level;    /* on all fours, seen from the side: the ribs hang from the backbone, and the vertebrae stand on it */
    int struck;    /* level: the vertebra that is being struck (the xylophone), or -1 */
    float dip;     /* and how much it gives */
};
float skullOf(vec2 p, vec2 c, float jaw) { return min(length((p - c - vec2(0.0, 0.018)) * vec2(1.0, 1.02)) - 0.102, boxed(p - c - vec2(0.0, -0.078 - jaw), vec2(0.058, 0.042), 0.02)); }
float hatOf(vec2 p, vec2 c) { return min(boxed(p - c - vec2(0.0, 0.088), vec2(0.128, 0.015), 0.013), boxed(p - c - vec2(0.0, 0.155), vec2(0.072, 0.067), 0.012)); }
/* the vertebra k of the eight of one on all fours: half its height (they are the bars of the xylophone: longer by the hip) */
float barHalf(int k) { return mix(0.034, 0.020, float(k) / 7.0); }
float bodyOf(vec2 p, Pose s)
{
    float b = segment(p, s.hip, s.neck) - (s.level ? 0.013 : 0.018);
    vec2 along = normalize(s.neck - s.hip), across = vec2(-along.y, along.x);
    if (s.level) {
        vec2 up = across.y < 0.0 ? -across : across;
        for (int k = 0; k < 8; k++) {
            vec2 c = mix(s.hip, s.neck, (float(k) + 0.5) / 8.0) - (k == s.struck ? up * s.dip : vec2(0.0));
            vec2 q = vec2(dot(p - c, along), dot(p - c, up));
            b = min(b, boxed(q - vec2(0.0, 0.012 + barHalf(k)), vec2(0.016, barHalf(k)), 0.008));
        }
        for (int k = 0; k < 4; k++) {                                   /* the ribs, hanging under the chest */
            vec2 c = mix(s.neck, s.hip, 0.16 + 0.14 * float(k)), q = vec2(dot(p - c, along), dot(p - c, up));
            float rx = 0.050, ry = 0.125 - 0.016 * float(k);
            b = min(b, max(abs((length(q / vec2(rx, ry)) - 1.0) * rx) - 0.011, q.y));
        }
    } else {
        for (int k = 0; k < 4; k++) {                                   /* the ribs */
            vec2 q = p - mix(s.neck, s.hip, 0.15 + 0.155 * float(k));
            q = vec2(dot(q, across), dot(q, along));
            b = min(b, max(abs(length(q * vec2(1.0, 1.9) + vec2(0.0, 0.055)) - (0.108 - 0.013 * float(k))) - 0.015, -q.y - 0.058));
        }
    }
    b = min(b, max(abs(length((p - s.hip) * vec2(0.85, 1.2)) - 0.062) - 0.025, dot(p - s.hip, along) - 0.045));
    for (int k = 0; k < 2; k++) {
        float f = k == 0 ? -1.0 : 1.0, toe = s.feet != 0.0 ? s.feet : f;
        vec2 hip = s.level ? s.hip : s.hip + vec2(0.050 * f, -0.02), should = s.level ? s.neck : s.neck + vec2(0.105 * f, -0.045);
        b = min(b, min(segment(p, hip, s.knee[k]), segment(p, s.knee[k], s.foot[k])) - 0.0165);
        b = min(b, min(length(p - s.knee[k]) - 0.028, boxed(p - s.foot[k] - vec2(0.030 * toe, 0.0), vec2(0.056, 0.021), 0.019)));
        b = min(b, min(segment(p, should, s.elbow[k]), segment(p, s.elbow[k], s.hand[k])) - 0.0150);
        b = min(b, min(length(p - s.elbow[k]) - 0.024, length(p - s.hand[k]) - 0.032));
    }
    if (!s.level) b = min(b, segment(p, s.neck + vec2(-0.10, -0.045), s.neck + vec2(0.10, -0.045)) - 0.013);
    else b = min(b, segment(p, s.neck, s.skull + 0.6 * (s.neck - s.skull) * 0.5) - 0.016);
    return min(b, skullOf(p, s.skull, s.jaw));
}
/* its eyes, nose and teeth, and the band of its hat */
void faceOf(inout vec4 o, vec2 p, vec2 c, float hat, vec3 band, float px)
{
    for (int k = -1; k <= 1; k += 2) lay(o, kInk, length((p - c - vec2(0.041 * float(k), 0.010)) * vec2(1.0, 0.86)) - 0.028, px);
    lay(o, kInk, max(abs(p.x - c.x) * 1.6 + (p.y - c.y + 0.020) - 0.013, -(p.y - c.y + 0.048)), px);
    for (int k = -1; k <= 1; k++) lay(o, kInk, boxed(p - c - vec2(0.025 * float(k), -0.080), vec2(0.0045, 0.022), 0.003), px);
    if (hat < 0.9) {
        lay(o, vec3(0.16, 0.15, 0.20), hat, px);
        lay(o, band, boxed(p - c - vec2(0.0, 0.111), vec2(0.073, 0.013), 0.002), px);
    }
}
/* `r`: some have a hat, of a colour */
vec4 drawn(vec2 p, Pose s, vec2 r, float px)
{
    vec4 o = vec4(0.0);
    float b = bodyOf(p, s), hat = r.x > 0.72 ? hatOf(p, s.skull) : 1.0;
    lay(o, kInk, min(b, hat) - 0.020, px);
    lay(o, kBone, b, px);
    faceOf(o, p, s.skull, r.x > 0.72 ? hat : 1.0, pick(r.y), px);
    return o;
}

/* ---- the steps ---- */
/* the same for all of them, eight beats each: 0 hands on the hips and the knees out · 1 strutting · 2 knock kneed · 3 hopping · 4 the xylophone ·
   5 a line that kicks · 6 down on the heels, a leg out and then the other · 7 in twos, hand in hand, round and round · 8 on all fours, in a line */
int stepOf(float s) { return min(8, int(9.0 * sceneHash(vec2(floor(s / 8.0), 7.0)).x)); }
/* (2.2) not all of them at once: Rodolfo, «que no todos hagan lo mismo a la vez, el de la ventana y unos pocos abajo que hagan otro paso».
   A step one does alone, other than `kind`, by `h` */
const int kSingles[6] = int[6](0, 1, 2, 3, 5, 6);
int otherStep(int kind, float h)
{
    int i = min(5, int(6.0 * h));
    return kSingles[i] == kind ? kSingles[(i + 1) % 6] : kSingles[i];
}
/* one standing, feet at 0,0 and one unit tall; `s` the music, in beats */
Pose dance(float s, int kind)
{
    Pose o;
    float w = sin(3.1416 * s), up = abs(w), hop = kind == 3 ? 0.10 * up : 0.0, lift = sin(3.1416 * fract(s));
    int kick = int(mod(floor(s), 2.0));                               /* the leg that goes out this beat */
    o.hip = vec2(0.050 * w, 0.450 + 0.020 * up + hop), o.neck = vec2(-0.030 * w, 0.755 + 0.030 * up + hop);
    if (kind == 1) o.hip = vec2(0.0, 0.46 + 0.025 * up), o.neck = vec2(0.055, 0.760 + 0.030 * up);
    if (kind == 2) o.hip = vec2(0.0, 0.415 + 0.030 * up), o.neck = vec2(0.0, 0.705 + 0.030 * up);
    if (kind == 5) o.hip = vec2(-0.03 * w, 0.46 + 0.02 * up), o.neck = vec2(0.0, 0.765 + 0.02 * up);
    if (kind == 6) o.hip = vec2(0.0, 0.245 + 0.035 * up), o.neck = vec2(0.0, 0.540 + 0.035 * up);
    o.skull = o.neck + vec2(0.040 * w, 0.118);
    o.jaw = 0.012 * up, o.feet = kind == 1 ? 1.0 : 0.0, o.level = false, o.struck = -1, o.dip = 0.0;
    for (int k = 0; k < 2; k++) {
        float f = k == 0 ? -1.0 : 1.0, turn = k == 0 ? w : -w, out1 = k == kick ? lift : 0.0;
        vec2 should = o.neck + vec2(0.105 * f, -0.045), hip = o.hip + vec2(0.050 * f, -0.02);
        o.foot[k] = vec2(0.115 * f, 0.022 + hop), o.knee[k] = mix(o.hip, o.foot[k], 0.5) + vec2(0.030 * f, 0.02);
        o.hand[k] = should + vec2(0.12 * f, -0.25), o.elbow[k] = should + vec2(0.11 * f, -0.12);
        if (kind == 0) {                                               /* hands on the hips, a knee out and then the other */
            o.knee[k] += vec2(0.095 * f * max(0.0, turn), 0.0);
            o.foot[k].x += 0.05 * f * max(0.0, turn);
            o.hand[k] = o.hip + vec2(0.085 * f, 0.005), o.elbow[k] = mix(should, o.hand[k], 0.5) + vec2(0.145 * f, 0.0);
        } else if (kind == 1) {                                        /* strutting */
            float l = max(0.0, turn);
            o.knee[k] = o.hip + mix(vec2(0.045 * f, -0.20), vec2(0.150, -0.005), l);
            o.foot[k] = mix(vec2(0.07 * f - 0.06, 0.022), o.knee[k] + vec2(0.000, -0.200), l);
            o.hand[k] = o.skull + vec2(0.155 * f, 0.015 + 0.030 * turn), o.elbow[k] = should + vec2(0.150 * f, -0.015);
        } else if (kind == 2) {                                        /* knock kneed, the hands crossing over the knees */
            o.foot[k] = vec2(0.150 * f, 0.022), o.knee[k] = vec2(mix(0.045, 0.185, 0.5 + 0.5 * w) * f, 0.215);
            o.hand[k] = vec2(mix(-0.050, 0.180, 0.5 + 0.5 * w) * f, 0.255), o.elbow[k] = mix(should, o.hand[k], 0.5) + vec2(0.085 * f, 0.0);
        } else if (kind == 3) {                                        /* hopping, the arms up and the legs apart */
            o.foot[k] = vec2((0.085 + 0.130 * up) * f, 0.022 + hop * 0.9), o.knee[k] = mix(o.hip, o.foot[k], 0.5) + vec2(0.05 * f * up, 0.02);
            o.elbow[k] = should + vec2(0.130 * f, 0.055), o.hand[k] = o.elbow[k] + vec2(0.055 * f + 0.06 * w, 0.165);
        } else if (kind == 5) {                                        /* a kick high to its side, the arms out to the others' shoulders */
            o.foot[k] = mix(vec2(0.10 * f, 0.022), vec2(0.42 * f, 0.58), out1);
            o.knee[k] = mix(hip, o.foot[k], 0.5) + vec2(0.025 * f * (1.0 - out1), 0.01 * (1.0 - out1));
            o.elbow[k] = should + vec2(0.15 * f, 0.01), o.hand[k] = should + vec2(0.30 * f, -0.005);
        } else if (kind == 6) {                                        /* down on its heels, the hands on the knees; one leg out */
            o.foot[k] = mix(vec2(0.14 * f, 0.022), vec2(0.44 * f, 0.09), out1);
            o.knee[k] = mix(vec2(0.23 * f, 0.25), mix(hip, o.foot[k], 0.5) + vec2(0.0, 0.03), out1);
            o.hand[k] = mix(o.knee[k] + vec2(-0.01 * f, 0.045), should + vec2(0.24 * f, 0.06), out1);
            o.elbow[k] = mix(should, o.hand[k], 0.5) + vec2(0.07 * f, 0.025);
        }
    }
    return o;
}
/* 8: on all fours, one behind another, walking to the left */
Pose crawl(float s)
{
    Pose o;
    float ph = 3.1416 * s;
    o.hip = vec2(0.27, 0.40 + 0.012 * sin(2.0 * ph)), o.neck = vec2(-0.22, 0.41), o.skull = o.neck + vec2(-0.11, 0.035);
    o.jaw = 0.010 * abs(sin(ph)), o.feet = -1.0, o.level = true, o.struck = -1, o.dip = 0.0;
    for (int k = 0; k < 2; k++) {                                      /* knees towards the head, elbows towards the tail */
        float ph2 = ph + 3.1416 * float(k);
        o.foot[k] = vec2(0.30 - 0.03 * float(k) + 0.08 * cos(ph2), 0.022 + 0.035 * max(0.0, sin(ph2)));
        o.hand[k] = vec2(-0.25 - 0.03 * float(k) + 0.08 * cos(ph2 + 1.5708), 0.035 + 0.035 * max(0.0, sin(ph2 + 1.5708)));
        vec2 a = bend(o.hip, o.foot[k], 0.215, 0.0), b = o.hip + o.foot[k] - a;
        o.knee[k] = a.x < b.x ? a : b;
        vec2 c = bend(o.neck, o.hand[k], 0.19, 0.0), d = o.neck + o.hand[k] - c;
        o.elbow[k] = c.x > d.x ? c : d;
    }
    return o;
}

/* 4: the xylophone, as in the film: one is on all fours, its head down on the right, and the other, behind it, plays its backbone with two bones.
   `p` from the middle of the two; one unit tall */
const vec2 kXyHip = vec2(-0.12, 0.33), kXyNeck = vec2(0.30, 0.345), kXySkull = vec2(0.42, 0.255);
vec2 barTop(int k)
{
    vec2 a = normalize(kXyNeck - kXyHip), up = vec2(-a.y, a.x);
    return mix(kXyHip, kXyNeck, (float(k) + 0.5) / 8.0) + up * (0.012 + 2.0 * barHalf(k));
}
int tuneAt(float n) { return int(abs(mod(n, 14.0) - 7.0)); }   /* each blow: up the backbone, the head, and back */
vec2 hitAt(float n)
{
    int k = tuneAt(n);
    return k < 7 ? barTop(k) + vec2(0.0, 0.013) : kXySkull + vec2(0.0, 0.115);
}
float playerAt(float n) { return clamp(hitAt(n).x - 0.41, -0.50, -0.22); }
float leanAt(float n) { return clamp((hitAt(n).x - 0.05) / 0.37, 0.0, 1.0); }
/* a bone for a stick, with two knobs at each end */
float stickOf(vec2 p, vec2 a, vec2 b)
{
    vec2 d = normalize(b - a), n = vec2(-d.y, d.x);
    float k = segment(p, a, b) - 0.011;
    k = min(k, min(length(p - a - n * 0.011), length(p - a + n * 0.011)) - 0.016);
    return min(k, min(length(p - b - n * 0.011), length(p - b + n * 0.011)) - 0.016);
}
vec4 xylophone(vec2 p, vec2 r0, vec2 r1, float s, float px)
{
    vec4 o = vec4(0.0);
    const float kHit = 0.15;                                           /* when, in each blow, the stick strikes */
    float n = floor(s * 2.0), f = fract(s * 2.0), w = sin(3.1416 * s), up = abs(w), struck = step(kHit, f) * (1.0 - smoothstep(kHit, 0.55, f));
    float lift = f < kHit ? 1.0 - f / kHit : smoothstep(kHit, 0.75, f), glide = smoothstep(0.35, 0.95, f);
    /* the one that is played */
    Pose a;
    a.hip = kXyHip + vec2(0.0, 0.006 * w), a.neck = kXyNeck, a.skull = kXySkull;
    a.jaw = tuneAt(n) == 7 ? 0.035 * struck : 0.010 * struck, a.feet = -1.0, a.level = true;
    a.struck = tuneAt(n) < 7 ? tuneAt(n) : -1, a.dip = 0.012 * struck;
    for (int k = 0; k < 2; k++) {
        a.foot[k] = vec2(-0.17 + 0.06 * float(k), 0.022);
        vec2 k1 = bend(a.hip, a.foot[k], 0.215, 0.0), k2 = a.hip + a.foot[k] - k1;
        a.knee[k] = k1.x > k2.x ? k1 : k2;                             /* the knees towards the head */
        a.hand[k] = vec2(0.33 + 0.06 * float(k), 0.035);
        vec2 e1 = bend(a.neck, a.hand[k], 0.17, 0.0), e2 = a.neck + a.hand[k] - e1;
        a.elbow[k] = e1.x < e2.x ? e1 : e2;
    }
    /* the one that plays: it walks along, and bends to reach the head */
    float cx = mix(playerAt(n), playerAt(n + 1.0), glide), lean = mix(leanAt(n), leanAt(n + 1.0), glide);
    Pose b;
    b.hip = vec2(cx, 0.44 + 0.012 * up), b.neck = b.hip + mix(vec2(0.085, 0.27), vec2(0.20, 0.19), lean), b.skull = b.neck + mix(vec2(0.05, 0.11), vec2(0.10, 0.065), lean);
    b.jaw = 0.012 * up, b.feet = 1.0, b.level = false, b.struck = -1, b.dip = 0.0;
    vec2 dirS = normalize(vec2(-0.70, 0.71)), raise = vec2(-0.03, 0.10);
    vec2 aim = hitAt(n) + dirS * 0.21 + raise * lift, aimO = mix(hitAt(n - 1.0), hitAt(n + 1.0), smoothstep(0.0, 0.7, f)) + dirS * 0.21 + raise;
    int striker = int(mod(n, 2.0));
    for (int k = 0; k < 2; k++) {
        float f2 = k == 0 ? -1.0 : 1.0;
        b.foot[k] = vec2(cx + 0.10 * f2 - 0.01, 0.022), b.knee[k] = mix(b.hip + vec2(0.05 * f2, -0.02), b.foot[k], 0.5) + vec2(0.035, 0.02);
        vec2 should = b.neck + vec2(0.105 * f2, -0.045);
        b.hand[k] = reach(should, k == striker ? aim : aimO, 0.135);
        b.elbow[k] = bend(should, b.hand[k], 0.135, 1.0);
    }
    vec2 tip0 = b.hand[0] - dirS * 0.21 + vec2(0.0, 0.05) * (striker == 0 ? lift : 1.0);
    vec2 tip1 = b.hand[1] - dirS * 0.21 + vec2(0.0, 0.05) * (striker == 1 ? lift : 1.0);
    float bb = bodyOf(p, b), hb = r1.x > 0.72 ? hatOf(p, b.skull) : 1.0;
    lay(o, kInk, min(bb, hb) - 0.020, px);
    lay(o, kBone, bb, px);
    faceOf(o, p, b.skull, r1.x > 0.72 ? hb : 1.0, pick(r1.y), px);
    o = over(o, drawn(p, a, r0, px));
    float st = min(stickOf(p, b.hand[0], tip0), stickOf(p, b.hand[1], tip1));
    st = min(st, min(length(p - b.hand[0]), length(p - b.hand[1])) - 0.032);
    lay(o, kInk, st - 0.018, px);
    lay(o, kBone, st, px);
    if (f > kHit && f < kHit + 0.28) {                                 /* the ring of the blow */
        vec2 c = hitAt(n) - vec2(0.0, 0.015);
        float k = (f - kHit) / 0.28, sp = 1.0;
        for (int j = 0; j < 3; j++) {
            float ang = 0.6 + 0.95 * float(j);
            vec2 d = vec2(cos(ang), sin(ang));
            sp = min(sp, segment(p, c + d * (0.045 + 0.04 * k), c + d * (0.075 + 0.05 * k)) - 0.007);
        }
        lay(o, vec3(1.0, 0.95, 0.70) * (1.0 - k) + kBone * k, sp, px);
    }
    for (int j = 0; j < 3 && p.y > 0.35 && p.x > -0.35; j++) {       /* and its note, going up */
        float age = f - kHit + float(j);
        if (age < 0.0) continue;
        vec2 c = hitAt(n - float(j)) + vec2(0.05 * age, 0.09 + 0.13 * age);
        float size = 0.085, fade = 1.0 - age / 3.0;
        float d = noteOf((p - c) / size, mod(n - float(j), 3.0) < 0.5) * size;
        vec4 t = vec4(0.0);
        lay(t, kInk, d - 0.012, px);
        lay(t, mix(pick(fract((n - float(j)) * 0.37)), vec3(1.0), 0.3), d, px);
        t.a *= fade;
        o = over(o, t);
    }
    return o;
}
/* 7: in twos, hand in hand, round and round: `p` from the middle of the two */
vec4 swing(vec2 p, vec2 r0, vec2 r1, float s, float px)
{
    vec4 o = vec4(0.0);
    float th = 3.1416 * s / 2.0, w = sin(3.1416 * s), up = abs(w);
    for (int j = 0; j < 2; j++) {
        int one = (sin(th) > 0.0) == (j == 0) ? 1 : 0;                 /* the one behind first */
        float side = one == 0 ? 1.0 : -1.0, x = side * 0.30 * cos(th), away = x >= 0.0 ? 1.0 : -1.0;
        Pose a;
        a.hip = vec2(x + 0.03 * away, 0.45 + 0.03 * up), a.neck = vec2(x + 0.10 * away, 0.735 + 0.03 * up), a.skull = a.neck + vec2(0.035 * away, 0.115);
        a.jaw = 0.015 * up, a.feet = -away, a.level = false, a.struck = -1, a.dip = 0.0;
        vec2 hands = vec2(0.0, 0.56 + 0.02 * up);
        for (int k = 0; k < 2; k++) {
            float f = k == 0 ? -1.0 : 1.0, step1 = max(0.0, sin(3.1416 * s + 3.1416 * float(k) + side));
            a.foot[k] = vec2(x + 0.04 * away + 0.10 * f, 0.022 + 0.07 * step1), a.knee[k] = mix(a.hip + vec2(0.05 * f, -0.02), a.foot[k], 0.5) + vec2(0.04 * away, 0.02);
            vec2 should = a.neck + vec2(0.105 * f, -0.045);
            a.hand[k] = reach(should, hands + vec2(0.0, 0.02 * f), 0.135);
            a.elbow[k] = bend(should, a.hand[k], 0.135, 1.0);
        }
        o = over(o, drawn(p, a, one == 0 ? r0 : r1, px));
    }
    return o;
}

/* ---- those that peek: from behind a window (0,0 is a point of its edge, and the outside is to the right, or upwards), or from an edge of the
   screen (code & 128: then the fingers hold the screen's edge, inside it). `grip`, only what holds the edge, in front; without it, the head ---- */
vec4 peeker(vec2 p, int code, float e, bool grip, float px)
{
    vec4 o = vec4(0.0);
    bool top = (code & 4) != 0;
    int look = (code >> 3) & 7, gaze = code & 3;
    float hold = smoothstep(0.0, 0.22, e), head = smoothstep(0.12, 1.0, e), gx = gaze == 0 ? 0.0 : gaze == 1 ? -1.0 : 1.0;
    if ((code & 64) == 0) gx = -gx;                                  /* it is drawn mirrored */
    if (grip) {                                                      /* the fingers, over the edge */
        float b = 1.0;
        for (int h = 0; h < 2; h++) {
            if (!top && h == 1) break;
            float at = top ? (h == 0 ? -0.190 : 0.190) : -0.215;
            for (int f = 0; f < 4; f++) {
                float along = at + 0.030 * (float(f) - 1.5), len = (f == 0 || f == 3 ? 0.044 : 0.060) * hold;
                vec2 q = top ? vec2(p.x - along, p.y) : vec2(p.y - along, p.x);      /* y > 0 outside */
                if ((code & 128) != 0) q.y = -q.y;
                b = min(b, segment(q, vec2(0.0, 0.016 * hold), vec2(0.0, -len)) - 0.0115);
                b = min(b, length(q - vec2(0.0, -len * 0.45)) - 0.0150);
                b = min(b, length(q - vec2(0.0, 0.010)) - 0.0165);
            }
        }
        lay(o, kInk, b - 0.010, px);
        lay(o, kBone, b, px);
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
    lay(o, kInk, min(b, hat) - 0.020, px);
    lay(o, kBone, b, px);
    for (int k = -1; k <= 1; k += 2) {                               /* the eyes follow where it looks */
        vec2 r = q - vec2(0.041 * float(k), 0.012);
        lay(o, kInk, length(r * vec2(1.0, 0.84)) - 0.031, px);
        lay(o, vec3(1.0), length(r - vec2(0.013 * gx, 0.002)) - 0.0115, px);
    }
    lay(o, kInk, max(abs(q.x) * 1.6 + (q.y + 0.022) - 0.013, -(q.y + 0.050)), px);
    for (int k = -1; k <= 1; k++) lay(o, kInk, boxed(q - vec2(0.025 * float(k), -0.084), vec2(0.0045, 0.022), 0.003), px);
    if (hatted) {
        lay(o, vec3(0.16, 0.15, 0.20), hat, px);
        lay(o, pick(0.13 * float(look)), boxed(q - vec2(0.0, 0.111), vec2(0.073, 0.013), 0.002), px);
    }
    return o;
}
/* one that peeks: its head, behind the window; its fingers, over the edge. As far as its window, so that it does not part from it.
   (2.6.27) Its height comes with it (penguins.h, addHider): bits 10 to 14 are its scale in 32nds beside a window, so that it fits it, or, at
   an edge of the screen (128), its height in 0.02 of the screen's width. Those at the edges came from here before (edgePeek), as big as a
   third of the screen and in the middle of its bottom; now penguins.h places them and keeps them to the edges */
float peekTall(int k, int code)
{
    float n = float((code >> 10) & 31);
    if ((code & 128) != 0) return n > 0.0 ? 0.02 * n : 0.30;
    float t = mix(0.050, 0.140, P.folk[k].z);
    return n > 0.0 ? t * n / 32.0 : t;
}
void peek(int k, int code)
{
    bool edge = (code & 128) != 0;
    float tall = peekTall(k, code), d = P.folk[k].z, px = 1.0 / (tall * P.res.x), s = fract(P.folk[k].w);
    /* (2.6.27) one at an edge of the screen holds that edge, which is on the plane of the screen: in 3D it does not shift away from it
       (nor go up and down with the head), or it would peek from the air beside the edge */
    vec2 p = ((edge ? at(P.shift.y) : at(d + 0.020)) - P.folk[k].xy) / tall;
    p.y = -p.y;
    if (abs(p.x) > 0.75 || abs(p.y) > 0.65) return;
    if ((code & 64) == 0) p.x = -p.x;
    if (edge && ((code & 4) != 0 ? p.y : p.x) < -0.05) return;   /* past the edge of the screen there is nothing */
    vec4 body = peeker(p, code, s, false, px), grip = peeker(p, code, s, true, px);
    /* (2.6.29) drawn after every other figure (draw), so it is in front of them; where it covers one, the depth the weave gets stays a little
       nearer than that figure's, so that in 3D it is not hidden behind it. Where it is drawn its place is still its window's (d): it does not
       part from it */
    float was = g_near;
    g_near = -1.0;
    put(body, d);
    put(grip, d + 0.030);
    g_near = g_near < 0.0 ? was : was > g_near ? min(1.0, was + 0.005) : g_near;
    if (edge && P.how.w != 0.0 && max(body.a, grip.a) > 0.02) g_shift = P.shift.y;
}
/* (2.2) now and then, one that comes up from behind the top of a window and dances on it; -1 if there is none now, or how near */
const float kOnCycle = 11.0;
int onWindowIs(float t)
{
    int n = int(P.mode.x + 0.5);
    float c = floor(t / kOnCycle);
    if (covered() || n < 1 || P.how.z < 0.5 || t - c * kOnCycle > 7.0) return -1;
    int k = min(n - 1, int(sceneHash(vec2(c, 71.0)).x * float(n)));
    vec4 b = P.box[k];
    return b.z < 0.12 || b.y < 0.13 ? -1 : k;
}
void onWindow(float t, float s, int kind, int k)
{
    float c = floor(t / kOnCycle), ph = t - c * kOnCycle, tall = 0.11, d = P.near[k / 4][k % 4] + 0.012;
    vec2 h = sceneHash(vec2(c, 73.0));
    vec4 b = P.box[k];
    vec2 q = at(d), p = vec2(q.x - (b.x + b.z * mix(0.2, 0.8, h.y)), b.y - q.y) / tall;
    if (p.y < 0.0 || p.y > 1.3 || abs(p.x) > 0.6) return;            /* under its top it is behind the window */
    float rise = smoothstep(0.0, 0.7, ph) * (1.0 - smoothstep(6.2, 7.0, ph));
    p.y += (1.0 - rise) * 1.3;
    put(drawn(p, dance(s, otherStep(kind, h.x)), sceneHash(vec2(c, 79.0)), 1.0 / (tall * P.res.x)), d);
}
/* (2.2) notes floating along the top of the screen, in every plane: the nearer, the bigger and faster */
void notes(int l, float d, float t)
{
    vec2 q = at(d);
    float near = float(l) / 4.0, band = 0.16;
    if (q.y > band + 0.07) return;
    float cell = mix(0.07, 0.16, near), run = t * mix(0.008, 0.030, near), x = q.x + run, id = floor(x / cell);
    vec2 r = sceneHash(vec2(id, 41.0 + 7.0 * float(l))), g = sceneHash(vec2(id, 43.0 + 7.0 * float(l)));
    if (r.x > 0.30 + 0.25 * clamp(P.how.x, 0.0, 1.6)) return;
    float size = mix(0.013, 0.040, near) * mix(0.7, 1.35, g.x);
    vec2 c = vec2((id + 0.2 + 0.3 * r.y) * cell - run, mix(0.05, band, g.y) + mix(0.004, 0.014, near) * sin(t * (1.2 + r.x) + 6.2832 * g.x));
    vec2 p = vec2(q.x - c.x, c.y - q.y) / size;
    float a = 0.30 * sin(t * 0.9 + 6.2832 * r.y);
    p = vec2(cos(a) * p.x + sin(a) * p.y, -sin(a) * p.x + cos(a) * p.y);
    if (p.x < -0.6 || p.x > 1.5 || p.y < -0.5 || p.y > 1.4) return;
    float n = noteOf(p, g.y > 0.55), px = 1.0 / (size * P.res.x);
    vec4 o = vec4(0.0);
    lay(o, kInk, n - 0.08, px);
    lay(o, mix(pick(fract(r.y * 3.7)), vec3(1.0), 0.3), n, px);
    put(o, d);
}
/* (2.2) the owl of the film's beginning: on a branch of a tree at the left edge, against the moon. It blinks, and now and then looks about */
float owlAt() { return min(0.17, 0.30 * P.res.z); }                  /* its branch, from the top, in widths of the screen */
void moon()
{
    float d = layerAt(0, 2);
    vec2 q = at(d), c = vec2(0.135, owlAt() - 0.085);
    float r = length(q - c);
    if (r > 0.30) return;
    glow(vec3(0.16, 0.15, 0.11) * exp(-max(r - 0.075, 0.0) * 14.0) * (r > 0.075 ? 1.0 : 0.0), d);
    vec4 o = vec4(0.0);
    vec3 face = vec3(0.93, 0.91, 0.80);
    face -= 0.06 * (1.0 - smoothstep(0.0, 0.004, length(q - c - vec2(0.022, -0.018)) - 0.014));
    face -= 0.05 * (1.0 - smoothstep(0.0, 0.004, length(q - c - vec2(-0.028, 0.025)) - 0.010));
    lay(o, face, r - 0.075, 1.0 / P.res.x);
    put(o, d);
}
void owl(float t)
{
    float d = 0.93, yb = owlAt(), px = 1.0 / P.res.x;
    vec2 q = at(d);
    if (q.x > 0.25 || q.y > yb + 0.17) return;
    vec3 dark = vec3(0.075, 0.065, 0.075), rim = vec3(0.50, 0.48, 0.42);
    /* the tree: its trunk comes in from the edge and goes out of it again; the branch, with a curl at its end */
    float tree = segment(q, vec2(-0.03, -0.02), vec2(0.020, yb + 0.012)) - 0.018 - 0.003 * sin(q.y * 95.0);
    tree = min(tree, segment(q, vec2(0.020, yb + 0.012), vec2(-0.03, yb + 0.16)) - 0.026 - 0.004 * sin(q.y * 70.0 + 1.0));
    tree = min(tree, segment(q, vec2(0.02, yb + 0.006), vec2(0.09, yb + 0.001)) - 0.0105);
    tree = min(tree, segment(q, vec2(0.09, yb + 0.001), vec2(0.165, yb + 0.008)) - 0.008);
    tree = min(tree, segment(q, vec2(0.165, yb + 0.008), vec2(0.205, yb - 0.006)) - 0.006);
    tree = min(tree, segment(q, vec2(0.150, yb + 0.006), vec2(0.172, yb + 0.034)) - 0.004);
    tree = min(tree, max(abs(length(q - vec2(0.212, yb - 0.017)) - 0.012) - 0.0035, q.x - 0.214));
    vec4 o = vec4(0.0);
    lay(o, rim, tree - 0.0022, px);
    lay(o, dark, tree, px);
    /* the owl, its feet on the branch; `u` its height */
    float u = 0.085;
    vec2 p = vec2(q.x - 0.125, yb - q.y) / u;
    vec2 g = sceneHash(vec2(floor(t / 2.7), 5.0));
    float look = g.x < 0.55 ? 0.0 : g.y < 0.5 ? -1.0 : 1.0;
    vec2 hc = vec2(0.025 * look, 0.80);
    float body = (length((p - vec2(0.0, 0.40)) / vec2(0.31, 0.40)) - 1.0) * 0.31;
    float b = smin(body, length(p - hc) - 0.27, 0.08);
    for (int k = -1; k <= 1; k += 2) {
        b = min(b, segment(p, hc + vec2(0.15 * float(k), 0.17), hc + vec2(0.22 * float(k), 0.33)) - 0.035);   /* its tufts */
        b = min(b, segment(p, vec2(0.08 * float(k), 0.06), vec2(0.10 * float(k), -0.03)) - 0.032);           /* its feet */
    }
    lay(o, rim, b * u - 0.0022, px);
    lay(o, dark, b * u, px);
    lay(o, rim * 0.45, max(abs((length((p - vec2(0.13, 0.36)) / vec2(0.15, 0.27)) - 1.0) * 0.15) - 0.012, -(p.x - 0.13)) * u, px);   /* a wing */
    float cyc = floor(t / 3.7), bt = t - cyc * 3.7, twice = sceneHash(vec2(cyc, 9.0)).x;
    float shut = max(smoothstep(0.0, 0.05, bt) * (1.0 - smoothstep(0.10, 0.17, bt)), twice > 0.6 ? smoothstep(0.24, 0.29, bt) * (1.0 - smoothstep(0.34, 0.41, bt)) : 0.0);
    for (int k = -1; k <= 1; k += 2) {
        vec2 e = hc + vec2(0.115 * float(k), 0.03);
        lay(o, vec3(0.98, 0.92, 0.60), (length(p - e) - 0.10) * u, px);
        lay(o, dark, (length(p - e - vec2(0.040 * look, -0.012)) - 0.048) * u, px);
        lay(o, dark, max(length(p - e) - 0.106, e.y + 0.106 - 0.215 * shut - p.y) * u, px);   /* its lid */
    }
    lay(o, vec3(0.80, 0.58, 0.25), (abs(p.x - hc.x) * 1.5 + abs(p.y - hc.y + 0.07) - 0.055) * u, px);   /* its beak */
    put(o, d);
}

/* the rows: each one in its place, to the same music. Those that go in twos, by pairs of places */
void row(int l, float d, float near, float s, int kind, float many)
{
    vec2 q = at(d);
    float tall = mix(0.050, 0.150, near), floorY = P.res.z * mix(0.62, 0.958, near), gap = 1.05 / clamp(many, 0.3, 1.6);
    vec2 p = vec2(q.x, floorY - q.y) / tall;
    if (p.y < -0.05 || p.y > 1.2) return;
    float px = 1.0 / (tall * P.res.x);
    float x = p.x + 0.5 * mod(float(l), 2.0) * gap + (kind == 8 ? gap * fract(s / 8.0) : 0.0), id = floor(x / gap);
    bool two = kind == 4 || kind == 7;
    vec2 v = sceneHash(vec2(two ? id - mod(id, 2.0) : id, floor(s / 8.0) + 13.0 * float(l)));
    bool apart = kind != 8 && v.x < 0.16;                              /* a few, another step (not those in a line on all fours) */
    if (two && !apart) {
        float base = id - mod(id, 2.0), k = min(1.0, gap / 0.68);
        vec2 r0 = sceneHash(vec2(base, float(l) * 5.0 + 9.0)), r1 = sceneHash(vec2(base + 1.0, float(l) * 5.0 + 9.0));
        if (r0.y > 0.82 * many) return;
        vec2 pp = vec2(x - (base + 1.0) * gap, p.y) / k;
        put(kind == 4 ? xylophone(pp, r0, r1, s, px / k) : swing(pp, r0, r1, s, px / k), d);
        return;
    }
    vec2 r = sceneHash(vec2(id, float(l) * 5.0 + 9.0));
    if (r.y > 0.82 * many) return;
    vec2 pp = vec2(x - (id + 0.5) * gap, p.y);
    put(drawn(pp, kind == 8 ? crawl(s) : dance(s, apart ? otherStep(kind, v.y) : kind), r, px), d);
}
void draw()
{
    float t = P.res.w, many = P.how.x, s = t * 1.9;
    int kind = stepOf(s), dancer = onWindowIs(t);
    float dancerAt = dancer >= 0 ? P.near[dancer / 4][dancer % 4] + 0.012 : 9.0;
    moon();
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0, d = layerAt(l, 3);
        if (dancer >= 0 && (l == 4 || d > dancerAt)) onWindow(t, s, kind, dancer), dancer = -1;
        if (d < 0.0) continue;
        notes(l, d, t);
        row(l, d, near, s, kind, many);
    }
    if (dancer >= 0) onWindow(t, s, kind, dancer);
    owl(t);
    /* those that peek, last: (2.6.29) Rodolfo: «que los esqueletos que se asoman siempre vayan frente a los otros». Before, each one was drawn
       in the layer of its window's depth, and the rows nearer than it danced over it. Their windows still hide them (seen, in put); among
       them, from far to near. (2.6.27) With a window on the whole screen, none beside the windows, but those at the screen's edges (128)
       still peek in (penguins.h, peekDrawn) */
    for (int k = 0; k < 24; k++) {
        int code = int(floor(P.folk[k].w));
        if (P.folk[k].z >= 0.0 && ((code & 128) != 0 || P.how.z > 0.5)) peek(k, code);
    }
}
