// Shared by depth refinement, both eyes and the desktop filter prepass.
// Only R (coverage) moves. G carries the relief and video flag at this screen pixel.
// Rectangles are half-open and may cross the output boundary.
// R codes ending in 4 carry only a low-frequency contribution, never sharp detail.
bool glassCode(float part) { return (int(round(part*255.0)) & 15) == 4; }
bool seeInside(ivec2 p, ivec4 box) {
    return all(greaterThanEqual(p, box.xy)) && all(lessThan(p, box.zw));
}
vec2 seeCellAt(vec2 uv, vec4 fromRect, vec4 toRect, int screenHeight) {
    ivec2 size = textureSize(uSeeThrough, 0);
    int localRows = size.y - screenHeight - 1; // last row is reserved for slit geometry
    bool independent = screenHeight > 0 && localRows >= 0;
    if (independent) size.y = screenHeight;
    ivec2 p = clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1);
    vec2 m = texelFetch(uSeeThrough, p, 0).rg;
    if (fromRect.z <= fromRect.x) return m;
    ivec4 src = ivec4(fromRect), dst = ivec4(toRect);
    bool was = seeInside(p, src);
    if (!seeInside(p, dst)) {
        // A previously occluded surface is unknown. Never mark it as exposed desktop.
        if (was && m.r >= 1.5 / 255.0) m.r = 1.0 / 255.0;
        return m;
    }
    // Accept a destination only over bare desktop or the same single window.
    // Keep panels, menus and newly overlapping windows out of both passes.
    if (m.r < 0.5 / 255.0 || (!was && m.r >= 1.5 / 255.0)) return vec2(0.0, m.g);
    ivec2 q = p - dst.xy + src.xy;
    // Never stretch a clipped texel into a band at the monitor boundary.
    float part = 2.0 / 255.0;
    if (independent) {
        ivec2 pos = p - dst.xy;
        if (seeInside(q, src) && all(lessThan(pos, size)) && pos.y < 2 * localRows) {
            int offset = pos.y * size.x + pos.x;
            int row = offset / (2 * size.x);
            int col = (offset / 2) % size.x;
            vec2 pair = texelFetch(uSeeThrough, ivec2(col, size.y + row), 0).rg;
            part = max(part, (offset & 1) == 0 ? pair.r : pair.g);
        }
    } else if (seeInside(q, src) && seeInside(q, ivec4(0, 0, size))) {
        part = max(part, texelFetch(uSeeThrough, q, 0).r);
    }
    return vec2(part, m.g);
}
