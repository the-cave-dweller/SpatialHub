#version 450
/* Test: sample the image imported from the compositor as it is.
   If this works, the DMA-BUF with NVIDIA's modifier can be read in Vulkan. */
layout(set = 0, binding = 0) uniform sampler2D srcImg;
layout(set = 0, binding = 1) uniform Info {
    vec2 res;
} u;

layout(location = 0) in vec2 fuv;
layout(location = 0) out vec4 outColor;

void main()
{
    vec4 c = texture(srcImg, fuv);
    /* mark in the top left corner: if it is visible, Vulkan drawing works. Its size comes from the resolution, so the
       uniform block is really used. */
    vec2 m = max(u.res * 0.02, vec2(24.0));
    if (gl_FragCoord.x < m.x && gl_FragCoord.y < m.y)
        c.rgb = mix(c.rgb, vec3(1.0, 0.0, 1.0), 0.5);
    outColor = vec4(c.rgb, 1.0);
}
