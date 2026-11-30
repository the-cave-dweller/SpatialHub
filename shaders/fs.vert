#version 450
/* Triangle covering the whole screen, with no vertices in memory.
   fuv: (0,0) top left, (1,1) bottom right (in Vulkan the screen's y grows downwards, so nothing has to be flipped). */
layout(location = 0) out vec2 fuv;

void main()
{
    vec2 p = vec2((gl_VertexIndex == 1) ? 3.0 : -1.0,
                  (gl_VertexIndex == 2) ? 3.0 : -1.0);
    fuv = (p + 1.0) * 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
