#version 450
/* (v1.66) the last step with the monitor in HDR: what was drawn, as the panel's own subpixels, said in the terms the HDR output
   understands (BT.2020, PQ), so that nobody mixes the three channels afterwards. See src/native_colour.h */
layout(set = 0, binding = 0) uniform sampler2D img;
layout(push_constant) uniform P { vec4 r, g, b; } k;   /* the rows of the matrix from the panel's primaries to BT.2020; r.w = nits of white / 10000, g.w = gamma, b.w = 1: the workshop's three parts */
layout(location = 0) out vec4 o;

void main()
{
    vec3 drive = pow(max(texelFetch(img, ivec2(gl_FragCoord.xy), 0).rgb, 0.0), vec3(k.g.w));
    vec3 l = vec3(dot(k.r.xyz, drive), dot(k.g.xyz, drive), dot(k.b.xyz, drive));
    if (k.b.w > 0.5) {
        float part = fract(gl_FragCoord.x * 5.0 / float(textureSize(img, 0).x)) * 3.0;
        if (part < 1.0) l = vec3(dot(vec3(0.6274, 0.3293, 0.0433), drive), dot(vec3(0.0691, 0.9195, 0.0114), drive), dot(vec3(0.0164, 0.0880, 0.8956), drive));
        else if (part > 2.0) l = drive;
    }
    l *= k.r.w;
    vec3 y = pow(max(l, 0.0), vec3(0.1593017578125));
    o = vec4(pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), vec3(78.84375)), 1.0);
}
