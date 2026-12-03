#version 440
// Qt Quick adapter for the built-in scene bodies in screensavers/*.frag.
// The lock screen always uses the scene's own background and a single flat view.
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float sceneTime;
    vec2 resolution;
} qt;
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 colour;
#define fuv qt_TexCoord0

struct SceneParameters {
    vec4 res;
    vec4 how;
    vec4 mode;
};
SceneParameters P;
vec4 g_o;
const float g_here = 0.0;

// The shared scene bodies use the same hash and colour functions as the native shaders.
vec2 sceneHash(vec2 p)
{
    vec3 a = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    a += dot(a, a.yzx + 33.33);
    return fract((a.xx + a.yz) * a.zy);
}
vec3 sceneHue(float h) { return 0.5 + 0.5 * cos(6.2832 * (h + vec3(0.0, 0.33, 0.67))); }

bool covered() { return true; }
vec2 at(float depth) { return vec2(fuv.x, fuv.y * P.res.z); }
float layerAt(int layer, int style) { return mix(0.05, 0.90, float(layer) / 4.0); }
void put(vec4 pixel, float depth) { g_o.rgb = mix(g_o.rgb, pixel.rgb, pixel.a); }
void glow(vec3 light, float depth) { g_o.rgb = min(g_o.rgb + light, vec3(1.0)); }

vec3 sky(vec3 up, vec3 down)
{
    float v = clamp(fuv.y + 0.10 * sin(fuv.x * 3.1 + 0.6), 0.0, 1.0);
    vec3 c = mix(up, down, v * v * (3.0 - 2.0 * v));
    vec2 far = (fuv - vec2(0.72, 0.25)) * vec2(1.0, P.res.z * 1.6);
    c += vec3(0.05, 0.06, 0.09) * exp(-dot(far, far) * 6.0);
    return c + (sceneHash(gl_FragCoord.xy).x - 0.5) / 255.0;
}

vec3 ground();
vec3 behind(vec2 uv) { return ground(); }
void draw();

void main()
{
    P.res = vec4(qt.resolution, qt.resolution.y / max(qt.resolution.x, 1.0), qt.sceneTime);
    P.how = vec4(1.0, 1.0, 1.0, 0.0);
    P.mode = vec4(0.0, 1.0, 0.0, 0.0);
    g_o = vec4(ground(), 1.0);
    draw();
    colour = g_o * qt.qt_Opacity;
}
