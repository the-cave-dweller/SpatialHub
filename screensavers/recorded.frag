/* a video that covers the screen (x of `how`: 2 = it brings two images side by side, 3 = one with its depth in uBack), or a recorded one, without its black: far, and near and larger */
vec3 ground() { return vec3(0.0); }
void draw()
{
    vec2 size = vec2(textureSize(uVideo, 0));
    if (covered()) {
        bool two = P.how.x > 1.5;
        vec2 q = filling(fuv, size);
        /* without 3D, its left image; with it, each eye its own, the same halves as the weave's side by side ones */
        if (two) q.x = clamp(q.x, 0.0005, 0.9995) * 0.5 + (P.mode.x == -1.0 ? 0.5 : 0.0);
        /* (2.6.17) 3: a mono video with its depth (the network's map, in uBack): each eye looks for what is at this point, as the windows do, and
           the head's parallax comes in the eye (how.w) and, up and down, in the weave by g_shift */
        if (P.how.x > 2.5 && P.how.w != 0.0) {
            float x = fuv.x, d = 0.5;
            for (int k = 0; k < 4; k++) {
                d = mix(0.20, 0.85, texture(uBack, filling(vec2(clamp(x, 0.0, 1.0), fuv.y), size)).r);
                x = fuv.x + P.how.w * shiftOf(d);
            }
            q = filling(vec2(clamp(x, 0.0005, 0.9995), fuv.y), size);
            g_shift = d;
        }
        g_o = vec4(texture(uVideo, q).rgb, 1.0);
        return;
    }
    for (int l = 0; l < 2; l++) {
        float d = l == 0 ? 0.24 : 0.86;
        if (l == 1 && P.how.z < 1.5) continue;                 /* 2: solid things on their own, which may also pass in front */
        vec2 q = vec2(fuv.x + P.how.w * shiftOf(d), fuv.y);
        if (l == 1) q = vec2(0.5, 0.5) + (q - 0.5) * 0.62 + vec2(0.11, -0.08);
        vec3 s = texture(uVideo, q).rgb;
        float lit = max(s.r, max(s.g, s.b));
        vec2 e = 1.5 / size;
        for (int k = 0; k < 4; k++) {
            vec3 n = texture(uVideo, q + e * vec2(k < 2 ? 1.0 : -1.0, (k & 1) == 0 ? 1.0 : -1.0)).rgb;
            lit = max(lit, max(n.r, max(n.g, n.b)));
        }
        put(vec4(s, smoothstep(0.045, 0.11, lit)), d);
    }
}
