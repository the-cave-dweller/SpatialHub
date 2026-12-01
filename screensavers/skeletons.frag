/* skeletons that dance in rows, and others that peek from behind the windows (penguins.h) */
vec3 ground() { return sky(vec3(0.020, 0.018, 0.045), vec3(0.090, 0.075, 0.130)); }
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
    bool top = (code & 4) != 0;
    int look = (code >> 3) & 7, gaze = code & 3;
    float hold = smoothstep(0.0, 0.22, e), head = smoothstep(0.12, 1.0, e), gx = gaze == 0 ? 0.0 : gaze == 1 ? -1.0 : 1.0;
    if ((code & 64) == 0) gx = -gx;                                  /* it is drawn mirrored */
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
    float t = P.res.w, many = P.how.x;
    int done = 0;
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0, d = layerAt(l, 3);
        for (; done < 24 && P.folk[done].z < (l == 4 ? 2.0 : max(d, 0.0)); done++)   /* those that peek, each one in its place (they come from far to near) */
            if (P.folk[done].z >= 0.0 && (P.how.z > 0.5 || P.folk[done].z < 0.5)) peek(done, int(floor(P.folk[done].w)), mix(0.050, 0.140, P.folk[done].z));
        if (d < 0.0) continue;
        vec2 q = at(d);                                        /* in rows, each one in its place, to the same music */
        float tall = mix(0.050, 0.150, near), floorY = P.res.z * mix(0.62, 0.958, near), gap = 1.05 / clamp(many, 0.3, 1.6);
        vec2 p = vec2(q.x, floorY - q.y) / tall;
        if (p.y < -0.05 || p.y > 1.2) continue;
        float x = p.x + 0.5 * mod(float(l), 2.0) * gap, id = floor(x / gap);
        vec2 r = sceneHash(vec2(id, float(l) * 5.0 + 9.0));
        if (r.y > 0.82 * many) continue;
        put(skeleton(vec2(x - (id + 0.5) * gap, p.y), r, t * 1.9, mod(id, 2.0), 1.0 / (tall * P.res.x)), d);
    }
}
