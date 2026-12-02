/* balls that bounce, from the back to this side of the windows, each with its shadow */
vec3 ground() { return sky(vec3(0.050, 0.055, 0.075), vec3(0.200, 0.205, 0.235)); }
/* the balls of the bouncing one: where the k-th is at `t`, in widths of the screen with y downwards; z from 0 (far) to 1; w its size */
vec4 ballAt(int k, float t, float ratio)
{
    vec2 r = sceneHash(vec2(float(k) * 3.1, 11.0)), r2 = sceneHash(vec2(float(k) * 5.7, 29.0));
    float x = abs(fract(t * mix(0.035, 0.075, r.x) + r2.x) * 2.0 - 1.0), z = abs(fract(t * mix(0.030, 0.055, r2.y) + r.y) * 2.0 - 1.0);
    float size = mix(0.016, 0.062, z) * mix(0.75, 1.15, r.y);
    float period = mix(1.25, 1.75, r2.x), u = fract(t / period + r.x);
    float floorY = ratio * mix(0.66, 0.955, z), high = ratio * mix(0.30, 0.62, r2.y) * mix(0.62, 1.0, z);
    return vec4(mix(0.03, 0.97, x), floorY - size - high * 4.0 * u * (1.0 - u), z, size);
}
/* a glossy ball of that colour: `p` from its centre, 1 = its edge */
vec3 gloss(vec2 p, vec3 tint, float cam)
{
    float e = dot(p, p), n = sqrt(max(0.0, 1.0 - e));
    float light = max(0.0, dot(vec3(p.x, -p.y, n), normalize(vec3(-0.45, 0.65, 0.60))));
    vec2 lit = p - vec2(-0.34 - 0.06 * cam, -0.44);
    vec3 c = tint * (0.26 + 0.86 * light) + vec3(0.16, 0.20, 0.28) * pow(1.0 - n, 2.5);
    float band = abs(dot(vec3(p.x, -p.y, n), normalize(vec3(0.25, 0.9, 0.35))));
    c = mix(c, vec3(0.97) * (0.35 + 0.70 * light), 1.0 - smoothstep(0.10, 0.13, band));
    return min(c + vec3(0.90) * exp(-dot(lit, lit) * 26.0), vec3(1.0));
}
void draw()
{
    float t = P.res.w;
    int n = int(clamp(8.0 * P.how.x + 0.5, 1.0, 16.0));
    for (int k = 0; k < n && (covered() || g_here < 0.03); k++) {
        vec4 b = ballAt(k, t, P.res.z);
        vec2 s = (at(mix(0.06, 0.92, b.z)) - vec2(b.x, P.res.z * mix(0.66, 0.955, b.z))) / (b.w * vec2(1.3, 0.34));
        put(vec4(vec3(0.0), 0.34 * exp(-dot(s, s) * 1.6)), covered() ? 0.05 : 0.012);
    }
    for (int far = 0; far < 8; far++)                          /* from the far ones to the near ones */
        for (int k = 0; k < n; k++) {
            vec4 b = ballAt(k, t, P.res.z);
            if (int(min(7.0, b.z * 8.0)) != far) continue;
            float d = mix(0.06, 0.92, b.z);
            if (!covered() && P.how.z < 0.5 && d > 0.36) continue;
            vec2 p = (at(d) - b.xy) / b.w;
            float e = length(p), edge = 1.5 / (b.w * P.res.x);
            if (e < 1.0) put(vec4(gloss(p, 0.12 + 0.88 * sceneHue(0.13 * float(k) + 0.05), P.how.w), 1.0 - smoothstep(1.0 - edge, 1.0, e)), d);
        }
}
