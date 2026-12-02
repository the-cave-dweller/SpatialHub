/* stars that drift */
vec3 ground() { return sky(vec3(0.010, 0.012, 0.040), vec3(0.070, 0.045, 0.140)); }
void draw()
{
    float t = P.res.w, many = P.how.x;
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0, d = layerAt(l, 2);
        if (d < 0.0) continue;
        vec2 q = at(d);
        float cell = mix(0.016, 0.050, near);
        vec2 g = vec2(q.x - t * mix(0.0006, 0.0022, near), q.y) / cell + 23.9 * float(l);
        vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 53.3);
        if (r.x > 0.40 * many) continue;
        vec2 p = fract(g) - vec2(0.5) - 0.50 * (vec2(r.y, r2.x) - 0.5);
        float e = length(p) / (0.030 + 0.075 * r2.y * r2.y);
        float beat = 0.65 + 0.35 * sin(t * (0.6 + 1.8 * r.y) + 6.28 * r2.x);
        float ray = 0.5 * exp(-abs(p.x) * 70.0) * exp(-abs(p.y) * 14.0) + 0.5 * exp(-abs(p.y) * 70.0) * exp(-abs(p.x) * 14.0);
        glow(mix(vec3(0.75, 0.86, 1.0), vec3(1.0, 0.88, 0.70), r2.x) * beat * (exp(-e * e) + ray * step(0.86, r2.y)), d);
    }
}
