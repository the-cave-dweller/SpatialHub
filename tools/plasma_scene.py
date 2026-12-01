#!/usr/bin/env python3
"""plasma_scene.py -- writes the scenes of Plasma's wallpaper (plasma/org.spatialhub.wallpaper/contents/ui/scene.frag and its scene.frag.qsb) out of
those of Full 3D mode (scene() in shaders/weave.frag), which are the only ones that are edited by hand.

    python3 tools/plasma_scene.py        with qsb (qt6-shadertools) at hand
    python3 tools/plasma_scene.py -n     without compiling: only says whether scene.frag is as it should be
"""
import os
import subprocess
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
UI = os.path.join(ROOT, "plasma", "org.spatialhub.wallpaper", "contents", "ui")

HEAD = """#version 440
/* (v1.96) the scenes of the wallpaper, in a plane. WRITTEN BY tools/plasma_scene.py out of scene() of shaders/weave.frag: it is not edited here */
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float kind;      /* 1 bubbles, 2 snow, 3 stars, 4 lights, 11 balls; 5 gnomes, 6 ships, 7 toast, 12 skeletons, which have nothing behind */
    float seconds;
    float ratio;     /* the screen's height over its width */
    float across;    /* and its width, in points */
    float amount;    /* how much of what floats there is, from 0 to 1 */
    float many;      /* how many, 1 = as it comes */
} u;

"""
GROUND = """/* what is behind: a night, a dusk, a winter or a deep blue, according to the scene */
vec3 ground(vec2 uv)
{
    float k = u.kind;
    vec3 up = k == 1.0 ? vec3(0.035, 0.085, 0.190) : k == 2.0 ? vec3(0.060, 0.090, 0.160) : k == 3.0 ? vec3(0.010, 0.012, 0.040) : vec3(0.040, 0.020, 0.075);
    vec3 down = k == 1.0 ? vec3(0.070, 0.330, 0.440) : k == 2.0 ? vec3(0.400, 0.500, 0.620) : k == 3.0 ? vec3(0.070, 0.045, 0.140) : vec3(0.220, 0.085, 0.190);
    float v = clamp(uv.y + 0.10 * sin(uv.x * 3.1 + 0.6), 0.0, 1.0);
    vec3 c = mix(up, down, v * v * (3.0 - 2.0 * v));
    vec2 far = (uv - vec2(0.72, 0.25)) * vec2(1.0, u.ratio * 1.6);
    c += vec3(0.05, 0.06, 0.09) * exp(-dot(far, far) * 6.0);
    return c + (sceneHash(uv * 4096.0).x - 0.5) / 255.0;   /* without bands */
}

"""
MAIN = """void main()
{
    vec2 uv = qt_TexCoord0;
    float t = u.seconds, kind = u.kind;
    float many = u.many;
    if (kind >= 5.0 && kind != 11.0) {   /* over the wallpaper there was: only what is drawn */
        vec4 all = vec4(0.0);
        for (int l = 0; l < 5; l++) {
            vec4 w = walkers(int(kind), vec2(uv.x, uv.y * u.ratio), t, float(l) / 4.0, float(l), u.ratio, u.across, many);
            all = vec4(mix(all.rgb, w.rgb, w.a), all.a + (1.0 - all.a) * w.a);
        }
        fragColor = vec4(all.rgb, 1.0) * all.a * u.amount * u.qt_Opacity;
        return;
    }
    vec3 c = ground(uv);
    if (kind == 11.0) {
        int n = int(clamp(8.0 * many + 0.5, 1.0, 16.0));
        vec2 q = vec2(uv.x, uv.y * u.ratio);
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < n; k++) {
                vec4 b = ballAt(k, t, u.ratio);
                if (pass == 0) {
                    vec2 s = (q - vec2(b.x, u.ratio * mix(0.66, 0.955, b.z))) / (b.w * vec2(1.3, 0.34));
                    c *= 1.0 - 0.34 * exp(-dot(s, s) * 1.6);
                }
            }
        for (int step8 = 0; step8 < 8; step8++)      /* from the far ones to the near ones */
            for (int k = 0; k < n; k++) {
                vec4 b = ballAt(k, t, u.ratio);
                if (int(min(7.0, b.z * 8.0)) != step8) continue;
                vec2 p = (q - b.xy) / b.w;
                float e = length(p), edge = 1.5 / (b.w * u.across);
                if (e < 1.0) c = mix(c, gloss(p, 0.12 + 0.88 * sceneHue(0.13 * float(k) + 0.05), 0.0), 1.0 - smoothstep(1.0 - edge, 1.0, e));
            }
        fragColor = vec4(mix(ground(uv), c, u.amount), 1.0) * u.qt_Opacity;
        return;
    }
%s    fragColor = vec4(mix(ground(uv), c, u.amount), 1.0) * u.qt_Opacity;
}
"""


def built():
    src = open(os.path.join(ROOT, "shaders", "weave.frag"), encoding="utf-8").read()
    start, sig = src.index("vec2 sceneHash(vec2 p)"), src.index("/* how near each layer is")
    sig2 = src.index("vec3 scene(vec3 c", sig)
    body = src[src.index("    for (int l = 0; l < 5; l++) {", sig2):src.index("    return c;\n}", sig)]
    drop = "        if (kind >= 5.0) {"
    first = "        } else if (kind == 1.0) {"
    body = body[:body.index(drop)] + "        if (kind == 1.0) {" + body[body.index(first) + len(first):]
    for old, new in (("vec2 q = vec2(uv.x + cam * desplazTotal(d, gF, gN), uv.y * P.tun19.z);", "vec2 q = vec2(uv.x, uv.y * u.ratio);"),
                     ("        float d = sceneDepth(kind, l, over), there = d < 0.0 ? 0.0 : (1.0 - smoothstep(d - 0.014, d + 0.004, depth)) * P.tun19.w; if (there <= 0.0) continue;\n", ""),
                     ("fuente(uv + p * size * cell * 0.22 * e * e)", "ground(uv + p * size * cell * 0.22 * e * e)"),
                     ("P.res.x", "u.across"), (" - cam * 0.10", ""), (" + cam * 0.05", ""), (" * there", "")):
        assert old in body, old
        body = body.replace(old, new)
    return HEAD + src[start:sig].rstrip() + "\n\n" + GROUND + MAIN % body


FOLK = """#version 440
/* (2.0) one penguin, or one rodent (Folk.qml). WRITTEN BY tools/plasma_scene.py out of shaders/weave.frag: it is not edited here */
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float kind;
    float doing;
    float look;
    float way;
    float turn;
    float across;
} u;

%s
void main()
{
    vec2 p = vec2((qt_TexCoord0.x - 0.5) * 1.6 * u.way, 1.45 - qt_TexCoord0.y * 1.6);
    float px = 1.6 / u.across;
    vec4 w = u.kind > 1.5 ? kitten(p, int(u.doing + 0.5), u.turn, int(u.look + 0.5), px) : u.kind > 0.5 ? rodent(p, int(u.doing + 0.5), u.turn, int(u.look + 0.5), px) : penguin(p, int(u.doing + 0.5), u.turn, int(u.look + 0.5), px);
    fragColor = vec4(w.rgb, 1.0) * w.a * u.qt_Opacity;
}
"""


def folk():
    src = open(os.path.join(ROOT, "shaders", "weave.frag"), encoding="utf-8").read()
    tools = src[src.index("float segment(vec2 p"):src.index("vec3 pick(float h)")]
    hashes = src[src.index("vec2 sceneHash(vec2 p)"):src.index("/* ---- the other scenes")]
    return FOLK % (hashes + tools + src[src.index("/* a penguin on its feet"):src.index("/* a skeleton that dances")])


PEEK = """#version 440
/* (2.0) one that peeks from behind a window (Peek.qml). WRITTEN BY tools/plasma_scene.py out of shaders/weave.frag: it is not edited here */
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float code;
    float out_;
    float across;
} u;

%s
void main()
{
    int code = int(u.code + 0.5);
    vec2 p = vec2((qt_TexCoord0.x - 0.5) * 1.6, 0.8 - qt_TexCoord0.y * 1.6);
    if ((code & 64) == 0) p.x = -p.x;
    vec4 w = peeker(p, code, u.out_, false, 1.6 / u.across);
    fragColor = vec4(w.rgb, 1.0) * w.a * u.qt_Opacity;
}
"""


def peek():
    src = open(os.path.join(ROOT, "shaders", "weave.frag"), encoding="utf-8").read()
    tools = src[src.index("float segment(vec2 p"):src.index("vec3 pick(float h)")]
    pick = src[src.index("vec3 pick(float h)"):]
    pick = pick[:pick.index("\n}\n") + 3]
    far = src[src.index("/* how far from a triangle */"):src.index("/* a kitten on its feet")]
    return PEEK % (tools + pick + far + src[src.index("/* those that peek from behind a window:"):src.index("/* the balls of the bouncing one")])


WRITTEN = (("scene.frag", built), ("folk.frag", folk), ("peek.frag", peek))


def main():
    if "-n" in sys.argv:
        same = True
        for name, make in WRITTEN:
            path = os.path.join(UI, name)
            same = same and os.path.exists(path) and open(path, encoding="utf-8").read() == make()
        print("the scenes are as they should be" if same else "the scenes have to be written again: python3 tools/plasma_scene.py")
        return 0 if same else 1
    for name, make in WRITTEN:
        open(os.path.join(UI, name), "w", encoding="utf-8").write(make())
    qsb = next((q for q in ("/usr/lib/qt6/bin/qsb", "/usr/lib64/qt6/bin/qsb", "/usr/bin/qsb", "/usr/bin/qsb6") if os.path.exists(q)), "qsb")
    for name in [name for name, _ in WRITTEN] + ["key.frag"]:
        if subprocess.call([qsb, "--glsl", "300 es,330", "--hlsl", "50", "--msl", "12", "-o", os.path.join(UI, name + ".qsb"), os.path.join(UI, name)]):
            return 1
    return 0


sys.exit(main())
