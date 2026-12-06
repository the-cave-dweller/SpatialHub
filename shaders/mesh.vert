#version 450
/* (2.0) the solids of a screen saver (scene_pass.h, meshes.h): each part, where it goes, seen by one eye. The block is that of screensavers/head.glsl */
layout(set = 0, binding = 0, std140) uniform Pack {
    vec4 res, how, shift, limits, mode;
    vec4 folk[24];
    vec4 box[32];
    vec4 near[8];
} P;
layout(push_constant) uniform Draw {
    mat4 model;
    vec4 colour;
    vec4 shine;
} D;
layout(location = 0) in vec3 place;
layout(location = 1) in vec3 normal;
layout(location = 0) out vec3 vPlace;    /* as the eye sees it */
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec3 vOwn;      /* on the part */
layout(location = 3) out float vNear;

/* how much what is that near shifts: the same as shiftOf in head.glsl */
float shiftOf(float d)
{
    if (P.how.w == 0.0) return 0.0;
    float s = (d - P.shift.y) * P.shift.x * (d < P.shift.y ? P.shift.z : P.shift.w);
    if (P.limits.z != 0.0 || P.limits.w != 0.0)
        s += mix(P.limits.z, P.limits.w, 0.5 + 0.5 * smoothstep(-1.5, 1.5, s * P.res.x)) / P.res.x;
    if (P.limits.x > 0.0 || P.limits.y > 0.0) {
        float up = P.limits.x > 0.0 ? P.limits.x / P.res.x : 1.0, down = P.limits.y > 0.0 ? P.limits.y / P.res.x : 1.0;
        float mostF = max(0.0, 1.0 - P.shift.y) * P.shift.x * P.shift.w, mostB = max(0.0, P.shift.y) * P.shift.x * P.shift.z;
        if (P.mode.w > 0.5) {
            if (s > 0.0) s = s / (1.0 + s * (mostF > up ? 1.0 / up - 1.0 / mostF : 0.0));
            else s = s / (1.0 - s * (mostB > down ? 1.0 / down - 1.0 / mostB : 0.0));
        }
        s = clamp(s, -down, up);
    }
    return s;
}
void main()
{
    vec4 at = D.model * vec4(place, 1.0);
    float far = max(-at.z, 1.0);
    vPlace = at.xyz;
    vNormal = transpose(inverse(mat3(D.model))) * normal;
    vOwn = place;
    /* as near as it would be: what is twice as far, half as much */
    vNear = 0.05 + 0.88 * clamp((1.0 / far - 1.0 / 140.0) / (1.0 / 14.0 - 1.0 / 140.0), 0.0, 1.0);
    const float kTall = 2.7474774;   /* 40 degrees */
    gl_Position = vec4(at.x * kTall * P.res.z, -at.y * kTall, (-at.z * 250.0 - 250.0) / 249.0, -at.z);
    /* (2.6.27) with a video's relief behind the scene (`mode.y` 2.25, screensavers/head.glsl) what is drawn over it goes from kFigureFar on */
    float drawn = P.mode.y > 2.1 && P.mode.y < 2.5 ? mix(0.40, 1.0, vNear) : vNear;
    gl_Position.x -= 2.0 * P.how.w * shiftOf(drawn) * gl_Position.w;
}
