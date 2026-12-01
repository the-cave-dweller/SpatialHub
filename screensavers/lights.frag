/* lights out of focus that float */
vec3 ground() { return sky(vec3(0.040, 0.020, 0.075), vec3(0.220, 0.085, 0.190)); }
void draw()
{
    float t = P.res.w, many = P.how.x;
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0, d = layerAt(l, 2);
        if (d < 0.0) continue;
        vec2 q = at(d);
        float cell = mix(0.120, 0.260, near);
        vec2 g = (q + vec2(0.010 * t * mix(0.4, 1.0, near), 0.006 * sin(t * 0.2 + float(l)))) / cell + 41.1 * float(l);
        vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 13.7);
        if (r.x > 0.50 * many) continue;
        vec2 c = vec2(0.5) + 0.12 * vec2(sin(t * (0.2 + 0.3 * r.y) + 6.28 * r2.x), cos(t * (0.25 + 0.2 * r2.x) + 6.28 * r.y));
        float e = length(fract(g) - c) / (0.10 + 0.22 * r2.y);
        float disc = (1.0 - smoothstep(mix(0.90, 0.60, near), 1.0, e)) * (0.16 + 0.12 * e * e) + 0.10 * exp(-e * e * 2.2);
        glow((0.35 + 0.65 * sceneHue(0.08 + 0.55 * r2.x)) * disc * (0.70 + 0.30 * sin(t * (0.3 + 0.5 * r.y) + 6.28 * r2.y)), d);
    }
}
