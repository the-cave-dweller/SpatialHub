#version 450
/* (2.7.5) the preview's colour, as the weave gives it (Rodolfo: «Sí, igualarla»). The previews (effects, neural, upscaling) are copied
   flat onto the screen, without the weave; the weave puts its own colour terms on every picture it draws, and without them the preview's
   right side and the normal playback differed by a slight tint. Here the same terms, in the same order, on the flat picture: the
   contrast (tun1.y, only where the weave weaves) and toPanel (weave.frag: each eye's colour to the panel's in HDR10, k = tun16.w, with
   its workshop parts in tun17.w). No interleave: the preview stays flat.
   (3.1.2) And ShaderBeam's light last, as haz() puts it on the weave's output: clamped to a white and its average over a CRT cycle
   (src/haz.h, factorPlano), already in the panel's values. Without it a beam at gamma 3 darkened the game and neither side of the
   preview */
layout(set = 0, binding = 0) uniform sampler2D img;
layout(push_constant) uniform P {
    vec4 r0;   /* xyz the matrix's first row · w k (0: no conversion) */
    vec4 r1;   /* xyz the second · w the parts (tun17.w) */
    vec4 r2;   /* xyz the third · w the contrast (1: none) */
    vec4 r3;   /* x the beam's factor · y 1 with the beam (its clamp) · zw unused */
} k;
layout(location = 0) out vec4 o;

vec3 toPanel(vec3 c)
{
    float m = k.r0.w;
    float width = float(textureSize(img, 0).x);
    if (k.r1.w == 1.0) {
        float part = fract(gl_FragCoord.x * 5.0 / width) * 3.0;
        m = part >= 1.0 && part < 2.0 ? m : 0.0;
    } else if (k.r1.w > 1.0 && gl_FragCoord.x < (k.r1.w - 1.0) * width) {
        m = 0.0;
    }
    if (m == 0.0) return c;
    vec3 l = pow(max(c, 0.0), vec3(2.2));
    vec3 t = vec3(dot(k.r0.xyz, l), dot(k.r1.xyz, l), dot(k.r2.xyz, l));
    return pow(max(mix(l, t, m), 0.0), vec3(1.0 / 2.2));
}

void main()
{
    vec3 c = texelFetch(img, ivec2(gl_FragCoord.xy), 0).rgb;
    if (k.r2.w != 1.0) c = (c - 0.5) * k.r2.w + 0.5;
    c = toPanel(c);
    if (k.r3.y != 0.0) c = clamp(c, 0.0, 1.0) * k.r3.x;
    o = vec4(c, 1.0);
}
