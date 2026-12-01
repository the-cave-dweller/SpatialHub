#version 440
/* a video without its black (Video.qml); the same as in kind 10 of scene(), in shaders/weave.frag. tools/plasma_scene.py compiles it */
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(binding = 1) uniform sampler2D source;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 texel;
} u;

void main()
{
    vec3 s = texture(source, qt_TexCoord0).rgb;
    float lit = max(s.r, max(s.g, s.b));
    for (int k = 0; k < 4; k++) {
        vec3 n = texture(source, qt_TexCoord0 + 1.5 * u.texel * vec2(k < 2 ? 1.0 : -1.0, (k & 1) == 0 ? 1.0 : -1.0)).rgb;
        lit = max(lit, max(n.r, max(n.g, n.b)));
    }
    float a = smoothstep(0.045, 0.11, lit);
    fragColor = vec4(s * a, a) * u.qt_Opacity;
}
