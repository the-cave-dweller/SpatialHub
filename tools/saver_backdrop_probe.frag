/* (2.6.27) the probe of tools/test_saver_backdrop.cpp, compiled after screensavers/head.glsl like any drawing (tools/test_saver_backdrop.sh):
   a bar on each of the five layers, in a band across the middle of the screen. Each bar fades from its middle to its edges, so that the
   middle each eye sees is known to a fraction of a point */
vec3 ground() { return vec3(0.0, 0.0, 0.25); }
void draw()
{
    if (fuv.y < 0.40 || fuv.y > 0.60) return;
    for (int l = 0; l < 5; l++) {
        float d = layerAt(l, 0);
        put(vec4(1.0, 0.0, 1.0, clamp(1.0 - abs(at(d).x - (0.10 + 0.20 * float(l))) / 0.004, 0.0, 1.0)), d);
    }
}
