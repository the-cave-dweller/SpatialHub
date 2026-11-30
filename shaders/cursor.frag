#version 450
/* (v1.58) The hub's cursor, woven: each eye sees its own, so it comes out of the screen. Rodolfo: «can a bigger cursor be drawn with
   its color depending on the accent color of the hub?», «3d and elegant». The same jewel as cursor3d.h (the flat one, for the
   compositor), standing on its tip: the tip is on the screen's plane, where the buttons are, so that it points where it clicks, and
   the body rises towards the viewer; its shadow and the ring stay on the screen.
   It is painted after the interface, over what is there, so it has to weave itself: the lens's weight of each subpixel as in
   weave.frag (the same block and the same maps), and three draws, one per channel, because each channel of the same pixel may belong
   to a different eye and needs its own opacity. */
layout(set = 0, binding = 1) uniform sampler2D uCorrA;
layout(set = 0, binding = 2) uniform sampler2D uCorrB;
layout(set = 0, binding = 3) uniform WeaveParams {   /* the beginning of weave.frag's block */
    vec2 v2c[4];
    vec2 v3c[4];
    vec3 v4c[4];
    vec4 res, tun1, tun2, tun3, tun4, tun5, tun6;
} P;
layout(push_constant) uniform Cursor {
    vec4 at;       /* the tip, in pixels · how long it is, in pixels · 0..1 of the ring, < 0 without it */
    vec4 colour;   /* rgb · pixels each eye shifts at the end of the arrow */
    int channel;
} K;
layout(location = 0) out vec4 o;

/* distance to the arrow's outline (a length of 1, the tip at 0, 0), with its corners rounded */
float edge(vec2 q) {
    const vec2 p[4] = vec2[4](vec2(0.035, 0.035), vec2(0.30, 0.965), vec2(0.455, 0.455), vec2(0.965, 0.30));
    float d = 1e9;
    bool inside = false;
    for (int i = 0, j = 3; i < 4; j = i++) {
        vec2 e = p[j] - p[i], w = q - p[i];
        vec2 b = w - e * clamp(dot(w, e) / dot(e, e), 0.0, 1.0);
        d = min(d, dot(b, b));
        if ((p[i].y > q.y) != (p[j].y > q.y) && q.x < (p[j].x - p[i].x) * (q.y - p[i].y) / (p[j].y - p[i].y) + p[i].x) inside = !inside;
    }
    return (inside ? -1.0 : 1.0) * sqrt(d) - 0.035;
}
/* how high it is there, 0 (the tip, on the screen) to ~1.2 */
float height(vec2 q) {
    float along = clamp((q.x + q.y) * 0.7071, 0.0, 1.0), across = abs(q.x - q.y) * 0.7071;
    return along + 0.30 * (1.0 - min(1.0, across / 0.46)) * smoothstep(0.0, 0.35, along);
}
vec4 over(vec4 under, vec3 rgb, float k) {
    k = clamp(k, 0.0, 1.0);
    return vec4(rgb * k, k) + under * (1.0 - k);
}
/* the cursor as an eye sees it (premultiplied): side = -1 the left one, +1 the right one, 0 flat */
vec4 jewel(vec2 p, float side) {
    float s = K.at.z;
    vec3 tone = K.colour.rgb;
    vec2 flat_ = p / s;
    vec4 c = vec4(0.0);
    c = over(c, vec3(0.0), 0.46 * (1.0 - smoothstep(-0.06, 0.15, edge(flat_ - vec2(0.055, 0.10)))));
    if (K.at.w >= 0.0) {
        float t = 1.0 - K.at.w, open = 1.0 - t * t * t;
        float w = 0.030 + 0.05 * (1.0 - open), r = length(flat_) - (0.10 + open);
        c = over(c, min(vec3(1.0), tone * 0.8 + 0.3), 0.95 * exp(-r * r / (w * w)) * t);
    }
    vec2 q = flat_;
    for (int k = 0; k < 4; k++) q.x = flat_.x + side * height(q) * K.colour.w / s;
    float d = edge(q);
    c = over(c, tone, 0.34 * exp(-max(0.0, d) * max(0.0, d) / 0.0075));
    c = over(c, vec3(0.03, 0.035, 0.05), 0.94 * clamp(0.5 - (d - 0.030) * s, 0.0, 1.0));
    float body = clamp(0.5 - d * s, 0.0, 1.0);
    if (body > 0.0) {
        float across = (q.x - q.y) * 0.7071, along = (q.x + q.y) * 0.7071;
        bool lit = across > 0.0;
        float out_ = min(1.0, abs(across) / 0.46);
        float k = lit ? 1.30 - 0.42 * out_ : 0.80 - 0.40 * out_;
        k += 0.16 * (1.0 - min(1.0, along / 0.9));
        vec3 v = tone * k + max(0.0, k - 1.0) * 0.55 * (1.0 - tone);
        float g = (along - 0.36 - 0.35 * across) / 0.085;
        float gleam = lit ? 0.30 * exp(-g * g) : 0.0;
        float ridge = 0.85 * exp(-across * across / (0.016 * 0.016)) * (1.0 - smoothstep(0.35, 0.70, along));
        float rim = (lit ? 0.75 : 0.30) * (1.0 - smoothstep(0.010, 0.034, abs(d + 0.018)));
        float white = min(1.0, gleam + ridge + rim);
        c = over(c, clamp(v + (1.0 - v) * white, 0.0, 1.0), body);
    }
    return c;
}

void main() {
    vec2 px = gl_FragCoord.xy, p = px - K.at.xy;
    if (P.tun2.z == 0.0) {   /* without weave: flat */
        vec4 c = jewel(p, 0.0);
        o = vec4(vec3(c[K.channel]), c.a);
        return;
    }
    float u = px.x / P.res.x, v = px.y / P.res.y;
    vec2 w00 = vec2((1.0 - u) * (1.0 - v)), w10 = vec2(u * (1.0 - v)), w01 = vec2((1.0 - u) * v), w11 = vec2(u * v);
    vec2 v2 = P.v2c[0] * w00.x + P.v2c[1] * w10.x + P.v2c[2] * w01.x + P.v2c[3] * w11.x;
    vec2 v3 = P.v3c[0] * w00.x + P.v3c[1] * w10.x + P.v3c[2] * w01.x + P.v3c[3] * w11.x;
    vec3 v4 = P.v4c[0] * w00.y + P.v4c[1] * w10.y + P.v4c[2] * w01.y + P.v4c[3] * w11.y;
    float corrA = texture(uCorrA, vec2(u, v)).r * P.tun1.z, corrB = texture(uCorrB, vec2(u, v)).r;
    float base = v2.x * inversesqrt(1.0 + dot(v3, v3)) - 2.0 * v2.y * (corrB - 0.5) + corrA;

    vec4 L = jewel(p, -1.0), R = jewel(p, 1.0);
    if (P.tun6.w == 16.0 || P.tun6.w == 17.0) {   /* the workshop's probes: one whole eye, before weaving it */
        vec4 e = P.tun6.w == 16.0 ? L : R;
        o = vec4(vec3(e[K.channel]), e.a);
        return;
    }
    if (P.tun2.w == 1.0) { vec4 t = L; L = R; R = t; }
    float xt = clamp(((1.0 + dot(v3, v3)) * v2.y * v2.y) * P.tun1.x + P.res.w, -4.0, 0.90);
    xt = clamp(xt / (1.0 - xt), -12.0, 12.0);
    vec4 dRL = R - L;
    vec4 Lp = clamp(L - xt * dRL, 0.0, 1.0), Rp = clamp(R + xt * dRL, 0.0, 1.0);
    float ramp = (P.tun6.y != 0.0 || P.tun6.z != 0.0) ? fract(P.tun6.y * px.x + P.tun6.z * px.y) : 0.0;
    float phase = fract(base + v4[K.channel] * P.tun2.y + P.tun2.x - 0.25 + ramp);
    float w = clamp(-abs(2.0 * phase - 1.0) * P.res.z + P.res.z * 0.5 + 0.5, 0.0, 1.0);
    vec4 c = mix(Rp, Lp, w);
    o = vec4(vec3(c[K.channel]), c.a);
}
