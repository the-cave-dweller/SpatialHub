#version 450
/* Quads of the interface (the hub's pill, the cursors, the text).
   inPos is in pixels with (0,0) at the top left; in Vulkan the frame's Y also grows downwards, so nothing has to be
   flipped. */
layout(location = 0) in vec2 inPos;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inCol;

layout(push_constant) uniform Push {
    vec2 res;
    float hdr;     /* (v1.66) how much of the colour is converted, as weave.frag's toPanel does with each eye's, and with what matrix */
    vec4 r, g, b;
} push;

layout(location = 0) out vec2 fuv;
layout(location = 1) out vec4 fcol;

void main()
{
    fuv = inUv;
    fcol = inCol;
    if (push.hdr > 0.0) {
        vec3 l = pow(max(inCol.rgb, 0.0), vec3(2.2));
        vec3 m = vec3(dot(push.r.xyz, l), dot(push.g.xyz, l), dot(push.b.xyz, l));
        fcol.rgb = pow(max(mix(l, m, push.hdr), 0.0), vec3(1.0 / 2.2));
    }
    gl_Position = vec4(inPos.x / push.res.x * 2.0 - 1.0,
                       inPos.y / push.res.y * 2.0 - 1.0,
                       0.0, 1.0);
}
