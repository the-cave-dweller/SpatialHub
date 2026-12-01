/* those that hide behind a window and peek: a skeleton, or the head of a kitten. The same as Hider in src/penguins.h; here, as everything is behind
   the windows, their fingers are not seen */
import QtQuick
import org.kde.plasma.plasmoid

Item {
    id: root
    property int kind: 0         /* 0 skeletons, 1 kittens */
    property int many: 100
    property bool still: false
    property bool empty: false   /* Full 3D mode draws them */
    readonly property real tall: (kind === 1 ? 0.030 : 0.110) * width
    readonly property real head: (kind === 1 ? 0.30 : 0.20) * tall
    property real time: 0
    property var two: [{ behind: "", rest: 1 }, { behind: "", rest: 3.3 }]
    clip: true

    Windows { id: windows }
    function ease(v) { return v <= 0 ? 0 : v >= 1 ? 1 : v * v * (3 - 2 * v) }
    function place(h, l) {
        h.x = h.side === 0 ? l.x + h.along * l.w : h.side > 0 ? l.x + l.w : l.x
        h.y = h.side === 0 ? l.y : l.y + h.along * l.h
    }
    function begin(h) { h.time = 0; h.reach = 0.55 + 0.45 * Math.random(); h.stay = 1.6 + 1.8 * Math.random() }
    function leave(h) { h.behind = ""; h.out = 0; h.again = false; h.rest = 1.5 + 3.5 * Math.random() }
    function step(h, other, dt, all) {
        h.time += dt
        let k = h.behind === "" ? -1 : all.findIndex(l => l.id === h.behind)
        if (k < 0) {
            if (h.behind !== "") leave(h)
            h.out = 0
            h.rest -= dt
            if (h.rest > 0 || !all.length) return
            h.rest = 0.4
            k = Math.min(all.length - 1, Math.floor(Math.random() * all.length))
            const o = all[k], r = Math.random()
            h.side = r < 0.34 ? -1 : r < 0.68 ? 1 : 0
            h.along = h.side === 0 ? 0.15 + 0.7 * Math.random() : 0.2 + 0.5 * Math.random()
            if ((other.behind !== "" && (other.behind === o.id || other.side === h.side)) || o.w < head * 2.5 || o.h < head * 2.5) return
            place(h, o)
            const ox = h.side * head, oy = h.side === 0 ? -head : 0
            for (const f of [1, 0.1, -0.3])
                if (!windows.seen(all, k, h.x + ox * f, h.y + oy * f) || h.x + ox * f < 0 || h.x + ox * f >= width || h.y + oy * f < 0 || h.y + oy * f >= height) return
            h.behind = o.id; h.look = Math.floor(Math.random() * 8); h.again = Math.random() < 0.6
            begin(h)
        }
        place(h, all[k])
        const inn = kind === 0 ? 0.9 : 1.2, t = h.time, s = t - inn
        h.out = t < inn ? ease(t / inn) * h.reach : t < inn + h.stay ? h.reach : h.reach * (1 - ease((t - inn - h.stay) / 0.16))
        h.gaze = s < 0.25 || s > h.stay - 0.2 ? 0 : (s < 0.25 + (h.stay - 0.45) / 2) === (h.side >= 0) ? 2 : 1
        if (t > inn + h.stay + 0.2) {
            if (t < inn + h.stay + 1.1 && h.again) return
            if (h.again) { h.again = false; begin(h); h.reach = 1 }
            else leave(h)
        }
    }
    function stepAll(dt) {
        const all = windows.ledges(), n = many < 60 ? 1 : 2
        for (let i = 0; i < 2; i++) {
            const h = two[i], it = shown.itemAt(i)
            if (i < n) step(h, n > 1 ? two[1 - i] : { behind: "" }, dt, all)
            else h.behind = ""
            if (!it) continue
            it.visible = h.behind !== "" && h.out > 0.001
            if (!it.visible) continue
            it.x = h.x - it.width / 2
            it.y = h.y - it.height / 2
            it.code = h.gaze + (h.side === 0 ? 4 : 0) + 8 * h.look + (h.side >= 0 ? 64 : 0) + (kind === 1 ? 256 : 0) + 512
            it.out_ = h.out
        }
    }
    Repeater {
        id: shown
        model: 2
        ShaderEffect {
            width: root.tall * 1.6
            height: width
            visible: false
            blending: true
            property real code: 0
            property real out_: 0
            property real across: width * Screen.devicePixelRatio
            fragmentShader: "peek.frag.qsb"
        }
    }
    FrameAnimation {
        running: !root.still && root.visible && !root.empty
        property real since: 0
        onTriggered: {
            since += Math.min(0.1, frameTime)
            if (since >= 1 / 41) {
                root.stepAll(Math.min(0.05, since))
                since = 0
            }
        }
    }
    onEmptyChanged: if (empty) for (let i = 0; i < 2; i++) { two[i].behind = ""; if (shown.itemAt(i)) shown.itemAt(i).visible = false }
}
