#version 450
/* (1.98) see card.vert: the picture, with its corners rounded */
layout(set = 0, binding = 0, std140) uniform Pack {
    vec4 res, how, shift, limits, mode;
    vec4 folk[24];
    vec4 box[32];
    vec4 near[8];
} P;
layout(set = 0, binding = 1) uniform sampler2D uPicture;
layout(push_constant) uniform Card {
    vec4 rect;
    vec4 place;
    vec4 size;
} C;
layout(location = 0) in vec2 vUv;
layout(location = 1) in float vNear;
layout(location = 0) out vec4 oColour;
layout(location = 1) out vec4 oNear;

void main()
{
    vec2 p = vUv * C.size.xy, h = C.size.xy * 0.5;
    vec2 q = abs(p - h) - h + 8.0;
    float e = length(max(q, 0.0)) - 8.0;
    float a = clamp(0.5 - e, 0.0, 1.0) * C.place.w * P.how.y;
    if (a <= 0.0) discard;
    oColour = vec4(texture(uPicture, vUv).rgb * a, a);
    oNear = vec4(P.mode.y > 0.5 ? 1.0 : vNear);
}
