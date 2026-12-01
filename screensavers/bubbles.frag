/* bubbles that rise; the near ones, over the windows */
vec3 ground() { return sky(vec3(0.035, 0.085, 0.190), vec3(0.070, 0.330, 0.440)); }
void draw()
{
    float t = P.res.w, many = P.how.x;
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0, d = layerAt(l, 0);
        if (d < 0.0) continue;
        vec2 q = at(d);
        float cell = mix(0.085, 0.190, near);
        vec2 g = vec2(q.x, q.y + t * mix(0.010, 0.026, near)) / cell + 17.3 * float(l);
        vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 71.7);
        if (r.x > 0.46 * many) continue;
        vec2 c = vec2(0.5 + 0.16 * (r2.x - 0.5) + 0.07 * sin(t * (0.35 + 0.4 * r.y) + 6.28 * r2.y), 0.5 + 0.30 * (r.y - 0.5));
        float size = 0.14 + 0.16 * r2.y;
        vec2 p = (fract(g) - c) / size;
        float e = length(p), edge = 1.5 / (size * cell * P.res.x);
        float in1 = 1.0 - smoothstep(1.0 - edge, 1.0, e);
        if (in1 <= 0.0) continue;
        /* glass: what is behind it, bent, if it is known; the film's colours towards the edge; and two lights, the near one in front of it */
        vec3 film = sceneHue(0.75 * e + 0.25 * p.x + r.y * 2.0 + t * 0.03);
        float rim = pow(e, 4.0);
        vec2 lit = p - vec2(-0.36 - P.how.w * 0.10, -0.42), lit2 = p - vec2(0.40 + P.how.w * 0.05, 0.46);
        vec3 shine = vec3(0.85) * exp(-dot(lit, lit) * 22.0) + vec3(0.30) * exp(-dot(lit2, lit2) * 40.0) + 0.22 * smoothstep(0.86, 0.97, e) * film;
        if (covered() || P.mode.z > 0.5) {
            vec3 bent = behind(fuv + p * size * cell * 0.22 * e * e);
            if (covered()) bent = mix(bent, g_o.rgb, 0.5);
            put(vec4(min(mix(bent, bent * 0.72 + 0.46 * film, 0.18 + 0.62 * rim) + shine, vec3(1.0)), in1), d);
        } else {
            float a = min(1.0, 0.04 + 0.36 * rim);
            put(vec4(film, in1 * a), d);
            glow(shine * in1, d);
        }
    }
}
