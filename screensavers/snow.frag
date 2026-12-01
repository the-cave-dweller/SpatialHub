/* snow that falls */
vec3 ground() { return sky(vec3(0.060, 0.090, 0.160), vec3(0.400, 0.500, 0.620)); }
void draw()
{
    float t = P.res.w, many = P.how.x;
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0, d = layerAt(l, 1);
        if (d < 0.0) continue;
        vec2 q = at(d);
        float cell = mix(0.040, 0.085, near);
        vec2 g = vec2(q.x + 0.012 * sin(t * 0.5 + q.y * 9.0 + float(l)), q.y - t * mix(0.016, 0.045, near)) / cell + 9.7 * float(l);
        vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 31.1);
        if (r.x > 0.62 * many) continue;
        float e = length(fract(g) - vec2(0.5 + 0.40 * (r.y - 0.5), 0.5 + 0.40 * (r2.x - 0.5))) / (0.06 + 0.12 * r2.y);
        put(vec4(0.97, 0.98, 1.0, (1.0 - smoothstep(mix(0.25, 0.0, near), 1.0, e)) * mix(0.55, 0.92, near)), d);
    }
}
