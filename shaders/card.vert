#version 450
/* (1.98) a window's picture in a screen saver (dodge.h), at its place and as far as `D.place.z` from the eye; the same depth as the solids
   (mesh.vert), so that they pass in front of it or behind */
layout(set = 0, binding = 0, std140) uniform Pack {
    vec4 res, how, shift, limits, mode;
    vec4 folk[24];
    vec4 box[32];
    vec4 near[8];
} P;
layout(push_constant) uniform Card {
    vec4 rect;    /* x, y, width and height, from 0 to 1 of the screen */
    vec4 place;   /* z as far from the eye; w how much of it there is */
    vec4 size;    /* its points: x, y */
} C;
layout(location = 0) out vec2 vUv;
layout(location = 1) out float vNear;

float shiftOf(float d)
{
    if (P.how.w == 0.0) return 0.0;
    float s = (d - P.shift.y) * P.shift.x * (d < P.shift.y ? P.shift.z : P.shift.w);
    if (P.limits.z != 0.0 || P.limits.w != 0.0)
        s += mix(P.limits.z, P.limits.w, 0.5 + 0.5 * smoothstep(-1.5, 1.5, s * P.res.x)) / P.res.x;
    if (P.limits.x > 0.0 || P.limits.y > 0.0) {
        float up = P.limits.x > 0.0 ? P.limits.x / P.res.x : 1.0, down = P.limits.y > 0.0 ? P.limits.y / P.res.x : 1.0;
        s = clamp(s, -down, up);
    }
    return s;
}
void main()
{
    const vec2 corner[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(1, 0), vec2(1, 1), vec2(0, 1));
    vec2 c = corner[gl_VertexIndex];
    vUv = c;
    float far = C.place.z;
    vNear = 0.05 + 0.88 * clamp((1.0 / far - 1.0 / 140.0) / (1.0 / 14.0 - 1.0 / 140.0), 0.0, 1.0);
    vec2 at = (C.rect.xy + c * C.rect.zw) * 2.0 - 1.0;
    gl_Position = vec4(at.x * far, at.y * far, (far * 250.0 - 250.0) / 249.0, far);
    /* (2.6.27) with a video's relief behind the scene (`mode.y` 2.25, screensavers/head.glsl) what is drawn over it goes from kFigureFar on */
    float drawn = P.mode.y > 2.1 && P.mode.y < 2.5 ? mix(0.40, 1.0, vNear) : vNear;
    gl_Position.x -= 2.0 * P.how.w * shiftOf(drawn) * far;
}
