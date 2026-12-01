#version 450
/* (v1.66) the last step with the window in HDR10: what was drawn, channel by channel, to PQ. Each subpixel is written by itself: the
   G90XF in HDR drives each one with the BT.2020 channel of its name, or near enough, and any matrix here would light one eye's
   subpixels with the other's light. Measured by eye on 1 December 2026 with only blue lit for the other eye: the desktop's matrix of an
   sRGB window gives pink; the panel's primaries from its EDID, red; no matrix at all, blue */
layout(set = 0, binding = 0) uniform sampler2D img;
layout(push_constant) uniform P { float nits, gamma, thirds; } k;   /* nits of white / 10000; thirds = 1: the workshop's three parts; over 1: the
                                                                         test's two sides (hdr_eyes.h), the first one up to thirds - 1 of the width */
layout(location = 0) out vec4 o;

void main()
{
    vec3 l = pow(max(texelFetch(img, ivec2(gl_FragCoord.xy), 0).rgb, 0.0), vec3(k.gamma));
    float at = gl_FragCoord.x / float(textureSize(img, 0).x);
    if (k.thirds > 1.0 ? at < k.thirds - 1.0 : k.thirds > 0.5 && fract(at * 5.0) * 3.0 < 1.0)
        l = vec3(dot(vec3(0.6274, 0.3293, 0.0433), l), dot(vec3(0.0691, 0.9195, 0.0114), l), dot(vec3(0.0164, 0.0880, 0.8956), l));
    vec3 y = pow(l * k.nits, vec3(0.1593017578125));
    o = vec4(pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), vec3(78.84375)), 1.0);
}
