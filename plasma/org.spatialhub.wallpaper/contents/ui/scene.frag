#version 440
/* (v1.96) the scenes of the wallpaper, in a plane. The same as scene() of shaders/weave.frag of Full 3D mode, over a colour of their own.
   Scene.qml takes it compiled: qsb --glsl "300 es,330" --hlsl 50 --msl 12 -o scene.frag.qsb scene.frag */
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float kind;      /* 1 bubbles, 2 snow, 3 stars, 4 lights */
    float seconds;
    float ratio;     /* the screen's height over its width */
    float across;    /* and its width, in points */
    float amount;    /* how much of what floats there is, from 0 to 1 */
} u;

vec2 sceneHash(vec2 p)
{
    vec3 a = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    a += dot(a, a.yzx + 33.33);
    return fract((a.xx + a.yz) * a.zy);
}
vec3 sceneHue(float h) { return 0.5 + 0.5 * cos(6.2832 * (h + vec3(0.0, 0.33, 0.67))); }

/* what is behind: a night, a dusk, a winter or a deep blue, according to the scene */
vec3 ground(vec2 uv)
{
    float k = u.kind;
    vec3 up = k == 1.0 ? vec3(0.035, 0.085, 0.190) : k == 2.0 ? vec3(0.060, 0.090, 0.160) : k == 3.0 ? vec3(0.010, 0.012, 0.040) : vec3(0.040, 0.020, 0.075);
    vec3 down = k == 1.0 ? vec3(0.070, 0.330, 0.440) : k == 2.0 ? vec3(0.400, 0.500, 0.620) : k == 3.0 ? vec3(0.070, 0.045, 0.140) : vec3(0.220, 0.085, 0.190);
    float v = clamp(uv.y + 0.10 * sin(uv.x * 3.1 + 0.6), 0.0, 1.0);
    vec3 c = mix(up, down, v * v * (3.0 - 2.0 * v));
    vec2 far = (uv - vec2(0.72, 0.25)) * vec2(1.0, u.ratio * 1.6);
    c += vec3(0.05, 0.06, 0.09) * exp(-dot(far, far) * 6.0);
    return c + (sceneHash(uv * 4096.0).x - 0.5) / 255.0;   /* without bands */
}

void main()
{
    vec2 uv = qt_TexCoord0;
    float t = u.seconds, kind = u.kind;
    vec3 c = ground(uv);
    for (int l = 0; l < 5; l++) {
        float near = float(l) / 4.0;
        vec2 q = vec2(uv.x, uv.y * u.ratio);
        if (kind == 1.0) {                                   /* bubbles, rising */
            float cell = mix(0.085, 0.190, near);
            vec2 g = vec2(q.x, q.y + t * mix(0.010, 0.026, near)) / cell + 17.3 * float(l);
            vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 71.7);
            if (r.x > 0.46) continue;
            vec2 at = vec2(0.5 + 0.16 * (r2.x - 0.5) + 0.07 * sin(t * (0.35 + 0.4 * r.y) + 6.28 * r2.y), 0.5 + 0.30 * (r.y - 0.5));
            float size = 0.14 + 0.16 * r2.y;
            vec2 p = (fract(g) - at) / size;
            float e = length(p), edge = 1.5 / (size * cell * u.across);
            float in1 = 1.0 - smoothstep(1.0 - edge, 1.0, e);
            if (in1 <= 0.0) continue;
            /* glass: what is behind it, bent; the film's colours towards the edge; and two lights, the near one in front of it */
            vec3 bent = ground(uv + p * size * cell * 0.22 * e * e);
            vec3 film = sceneHue(0.75 * e + 0.25 * p.x + r.y * 2.0 + t * 0.03);
            float rim = pow(e, 4.0);
            vec3 b = mix(bent, bent * 0.72 + 0.46 * film, 0.18 + 0.62 * rim);
            vec2 lit = p - vec2(-0.36, -0.42), lit2 = p - vec2(0.40, 0.46);
            b += vec3(0.85) * exp(-dot(lit, lit) * 22.0) + vec3(0.30) * exp(-dot(lit2, lit2) * 40.0) + 0.22 * smoothstep(0.86, 0.97, e) * film;
            c = mix(c, min(b, vec3(1.0)), in1);
        } else if (kind == 2.0) {                            /* snow, falling */
            float cell = mix(0.040, 0.085, near);
            vec2 g = vec2(q.x + 0.012 * sin(t * 0.5 + q.y * 9.0 + float(l)), q.y - t * mix(0.016, 0.045, near)) / cell + 9.7 * float(l);
            vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 31.1);
            if (r.x > 0.62) continue;
            vec2 at = vec2(0.5 + 0.40 * (r.y - 0.5), 0.5 + 0.40 * (r2.x - 0.5));
            float e = length(fract(g) - at) / (0.06 + 0.12 * r2.y);
            float a = (1.0 - smoothstep(mix(0.25, 0.0, near), 1.0, e)) * mix(0.55, 0.92, near);
            c = mix(c, vec3(0.97, 0.98, 1.0), a);
        } else if (kind == 3.0) {                            /* stars, drifting */
            float cell = mix(0.016, 0.050, near);
            vec2 g = vec2(q.x - t * mix(0.0006, 0.0022, near), q.y) / cell + 23.9 * float(l);
            vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 53.3);
            if (r.x > 0.40) continue;
            vec2 p = fract(g) - vec2(0.5) - 0.50 * (vec2(r.y, r2.x) - 0.5);
            float e = length(p) / (0.030 + 0.075 * r2.y * r2.y);
            float beat = 0.65 + 0.35 * sin(t * (0.6 + 1.8 * r.y) + 6.28 * r2.x);
            vec3 tint = mix(vec3(0.75, 0.86, 1.0), vec3(1.0, 0.88, 0.70), r2.x);
            float ray = 0.5 * exp(-abs(p.x) * 70.0) * exp(-abs(p.y) * 14.0) + 0.5 * exp(-abs(p.y) * 70.0) * exp(-abs(p.x) * 14.0);
            c = min(c + tint * beat * (exp(-e * e) + ray * step(0.86, r2.y)), vec3(1.0));
        } else {                                             /* lights, floating */
            float cell = mix(0.120, 0.260, near);
            vec2 g = (q + vec2(0.010 * t * mix(0.4, 1.0, near), 0.006 * sin(t * 0.2 + float(l)))) / cell + 41.1 * float(l);
            vec2 id = floor(g), r = sceneHash(id), r2 = sceneHash(id + 13.7);
            if (r.x > 0.50) continue;
            vec2 at = vec2(0.5) + 0.12 * vec2(sin(t * (0.2 + 0.3 * r.y) + 6.28 * r2.x), cos(t * (0.25 + 0.2 * r2.x) + 6.28 * r.y));
            float e = length(fract(g) - at) / (0.10 + 0.22 * r2.y);
            float disc = (1.0 - smoothstep(mix(0.90, 0.60, near), 1.0, e)) * (0.16 + 0.12 * e * e) + 0.10 * exp(-e * e * 2.2);
            float beat = 0.70 + 0.30 * sin(t * (0.3 + 0.5 * r.y) + 6.28 * r2.y);
            vec3 tint = 0.35 + 0.65 * sceneHue(0.08 + 0.55 * r2.x);
            c = min(c + tint * disc * beat, vec3(1.0));
        }
    }
    fragColor = vec4(mix(ground(uv), c, u.amount), 1.0) * u.qt_Opacity;
}
