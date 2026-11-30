#version 450
/* Triangle covering the whole window, with no vertices in memory (dynamic rendering).
   In Vulkan the frame's Y grows downwards, so fuv=(0,0) is the top left corner: it matches Wayland's convention and ours. */
layout(location = 0) out vec2 fuv;

void main()
{
    vec2 p = vec2((gl_VertexIndex == 1) ? 3.0 : -1.0,
                  (gl_VertexIndex == 2) ? 3.0 : -1.0);
    fuv = (p + 1.0) * 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
