/* gnomes that walk, all different */
vec3 ground() { return sky(vec3(0.045, 0.085, 0.160), vec3(0.180, 0.300, 0.390)); }
/* a gnome on its feet at 0,0, one unit tall, walking to the right; `s` is its step */
vec4 gnome(vec2 p, vec2 r, float s, float px)
{
    vec4 o = vec4(0.0);
    float lift = 0.018 * abs(sin(s));
    p.y -= lift;
    vec3 hat = pick(r.x), coat = pick(fract(r.x * 3.7 + r.y)), beard = r.y < 0.35 ? vec3(0.95) : r.y < 0.7 ? vec3(0.80, 0.78, 0.74) : vec3(0.85, 0.62, 0.34);
    vec3 skin = vec3(0.96, 0.78, 0.64), dark = vec3(0.17, 0.12, 0.10);
    float fat = 0.17 + 0.05 * r.y;
    for (int f = 0; f < 2; f++) {                                  /* boots */
        float q = s + 3.1416 * float(f);
        vec2 at = vec2(0.085 * sin(q), 0.045 + 0.05 * max(0.0, cos(q)) - lift);
        lay(o, dark, boxed(p - at - vec2(0.025, 0.0), vec2(0.075, 0.042), 0.035), px);
    }
    lay(o, coat, boxed(p - vec2(0.0, 0.24), vec2(fat, 0.175), 0.13), px);   /* the coat and its belt */
    lay(o, dark, boxed(p - vec2(0.0, 0.205), vec2(fat * 0.985, 0.024), 0.004), px);
    lay(o, vec3(0.93, 0.76, 0.24), boxed(p - vec2(fat * 0.35, 0.205), vec2(0.034, 0.032), 0.006), px);
    if (r.y > 0.55) {                                              /* a lantern, or a stick over the shoulder */
        lay(o, vec3(0.45, 0.30, 0.18), segment(p, vec2(0.10, 0.30), vec2(0.30, 0.34)) - 0.014, px);
        lay(o, vec3(1.0, 0.84, 0.36), boxed(p - vec2(0.31, 0.26), vec2(0.042, 0.055), 0.016), px);
    } else if (r.x > 0.5) {
        lay(o, vec3(0.45, 0.30, 0.18), segment(p, vec2(-0.30, 0.56), vec2(0.16, 0.26)) - 0.015, px);
        lay(o, pick(fract(r.y * 7.0)), length(p - vec2(-0.30, 0.50)) - 0.085, px);
    }
    lay(o, coat * 0.82, segment(p, vec2(-0.01, 0.34), vec2(0.11 + 0.05 * sin(s), 0.27)) - 0.048, px);   /* the near arm */
    lay(o, skin, length(p - vec2(0.125 + 0.05 * sin(s), 0.265)) - 0.042, px);
    lay(o, skin, length(p - vec2(0.03, 0.52)) - 0.115, px);        /* the face, the beard, the nose, the eye */
    vec2 b = p - vec2(0.065, 0.40);
    lay(o, beard, max(length(b * vec2(1.0, 0.72)) - 0.125, b.y - 0.085), px);
    lay(o, vec3(0.93, 0.62, 0.52), length(p - vec2(0.135, 0.515)) - 0.040, px);
    lay(o, dark, length(p - vec2(0.085, 0.555)) - 0.015, px);
    vec2 h = p - vec2(0.02, 0.585);                                /* the hat, which bends at the tip */
    float bend = h.y * h.y * (0.35 + 0.25 * sin(s * 0.5));
    float w = 0.165 * (1.0 - h.y / 0.44);
    lay(o, hat, max(max(abs(h.x + bend) - w, -h.y), h.y - 0.44) * 0.85, px);
    lay(o, hat * 0.78, boxed(h - vec2(0.0, 0.008), vec2(0.172, 0.030), 0.028), px);
    return o;
}
void draw()
{
    float t = P.res.w, many = P.how.x;
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0, d = layerAt(l, 3);
        if (d < 0.0) continue;
        vec2 q = at(d);
        float tall = mix(0.040, 0.115, near), floorY = P.res.z * mix(0.60, 0.955, near);
        vec2 p = vec2(q.x, floorY - q.y) / tall;
        if (p.y < -0.05 || p.y > 1.15) continue;
        float way = fract(float(l) * 0.5) < 0.25 ? 1.0 : -1.0, speed = mix(0.35, 0.55, sceneHash(vec2(float(l), 3.0)).x);
        float gap = 2.6, x = p.x - way * speed * t + float(l) * 11.0, id = floor(x / gap);
        vec2 r = sceneHash(vec2(id, float(l) * 5.0 + 2.0));
        if (r.x < 1.0 - 0.78 * min(many, 1.28)) continue;
        vec2 c = vec2((x - (id + 0.5) * gap - (r.y - 0.5) * 1.0) * way, p.y / (0.86 + 0.14 * r.y));
        put(gnome(c, vec2(fract(r.x * 5.0), r.y), t * speed * 9.0 + 6.28 * r.x, 1.0 / (tall * P.res.x)), d);
    }
}
