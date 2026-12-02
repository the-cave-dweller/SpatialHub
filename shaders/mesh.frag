#version 450
/* (2.0) see mesh.vert. Lit from above; what is far fades */
layout(set = 0, binding = 0, std140) uniform Pack {
    vec4 res, how, shift, limits, mode;
    vec4 folk[24];
    vec4 box[32];
    vec4 near[8];
} P;
layout(set = 0, binding = 1) uniform sampler2D uFirst;    /* what is reflected */
layout(set = 0, binding = 2) uniform sampler2D uSecond;   /* what goes over it */
layout(push_constant) uniform Draw {
    mat4 model;
    vec4 colour;
    vec4 shine;
} D;
layout(location = 0) in vec3 vPlace;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec3 vOwn;
layout(location = 3) in float vNear;
layout(location = 0) out vec4 oColour;
layout(location = 1) out vec4 oNear;

void main()
{
    bool covered = P.mode.y > 0.5;
    if (!covered) {                                                /* the windows hide it, without 3D; with it, the weave does it */
        if (P.how.z < 0.5 && vNear > 0.5) discard;
        vec2 q = vec2(gl_FragCoord.x / P.res.x, gl_FragCoord.y / P.res.y * P.res.z);
        float here = 0.0;
        for (int k = 0; k < int(P.mode.x + 0.5); k++) {
            vec4 b = P.box[k];
            if (q.x >= b.x && q.y >= b.y && q.x < b.x + b.z && q.y < b.y + b.w) here = P.near[k / 4][k % 4];
        }
        if (here > vNear) discard;
    }
    vec3 n = normalize(vNormal), eye = normalize(-vPlace);
    if (dot(n, eye) < 0.0) n = -n;
    vec3 light = normalize(vec3(-0.35, 0.75, 0.55));
    vec3 c = D.colour.rgb;
    if (D.colour.w > 1.5) c *= 1.25 * texture(uSecond, vec2(0.5 + vOwn.x, 0.5 - vOwn.y)).rgb;
    else if (D.colour.w > 0.5) {
        vec3 r = reflect(-eye, n);
        c *= texture(uFirst, r.xy / (2.0 * sqrt(r.x * r.x + r.y * r.y + (r.z + 1.0) * (r.z + 1.0)) + 1e-4) * vec2(1.0, -1.0) + 0.5).rgb;
    }
    c *= D.colour.w > 0.5 && D.colour.w < 1.5 ? 0.55 + 0.60 * max(0.0, dot(n, light)) : 0.28 + 0.85 * max(0.0, dot(n, light));
    c += 0.55 * D.shine.rgb * pow(max(0.0, dot(n, normalize(light + eye))), max(1.0, D.shine.w));
    float seen = P.how.y * (1.0 - smoothstep(110.0, 190.0, -vPlace.z));
    oColour = vec4(min(c, vec3(1.0)) * seen, seen);
    oNear = vec4(covered ? 1.0 : vNear);
}
