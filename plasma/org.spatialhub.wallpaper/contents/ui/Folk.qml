/* penguins, rodents or kittens that come down from the top and go about on the windows: the same as src/penguins.h does for Full 3D mode, here behind the
   windows, as a wallpaper is: they are seen where nothing covers them */
import QtQuick
import org.kde.plasma.plasmoid

Item {
    id: root
    property int kind: 0         /* 0 penguins, 1 rodents, 2 kittens */
    readonly property bool rodents: kind === 1
    readonly property bool visits: kind === 2   /* they come and go */
    property int many: 100
    property int speed: 100
    property bool still: false
    property bool empty: false   /* Full 3D mode draws them */
    property string behind: ""
    readonly property real tall: 0.030 * width
    property real time: 0
    clip: true

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#12243f" }
            GradientStop { position: 1.0; color: "#3c6b86" }
        }
    }
    Image {
        anchors.fill: parent
        source: root.behind !== "" ? "file://" + root.behind.split("/").map(encodeURIComponent).join("/") : ""
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
        asynchronous: true
        cache: false
    }

    Windows { id: windows }
    function ledges() { return windows.ledges() }
    function seen(all, k, x) { return windows.seen(all, k, x, all[k].y - 2) }
    readonly property real floorY: {
        const free = Plasmoid.containment && Plasmoid.containment.availableScreenRect ? Plasmoid.containment.availableScreenRect : Qt.rect(0, 0, width, height)
        return Math.min(height, free.y + free.height)
    }
    property var folk: []
    property real next: 0
    property real gateX: -1
    property real gateUntil: 0
    property int gateWay: 1
    readonly property real pace: 62

    function drop(p, all) {
        p.x = (0.05 + 0.9 * Math.random()) * width
        if (all.length && Math.random() < 0.7) {
            const l = all[Math.floor(Math.random() * all.length)]
            p.x = Math.max(0, Math.min(width, l.x + (0.1 + 0.8 * Math.random()) * l.w))
        }
        p.way = Math.random() < 0.5 ? -1 : 1
        p.y = -tall * (0.2 + Math.random())
        if (rodents) {
            if (time > gateUntil || gateX < 0) { gateX = p.x; gateWay = p.way; gateUntil = time + 25 }
            p.x = gateX; p.way = gateWay; p.y = -tall
        }
        p.vx = 0; p.vy = 0; p.doing = 0; p.on = ""; p.floor = false
        p.home = time + 16 + 30 * Math.random(); p.leaving = false; p.through = false
        if (visits && Math.random() < 0.25) {   // walking, from a side
            p.x = p.way > 0 ? -tall / 2 : width + tall / 2; p.y = floorY; p.floor = true
            set(p, 1, 3 + 4 * Math.random())
        }
    }
    function leap(p, up) {
        p.doing = 0; p.vy = -up; p.on = ""; p.floor = false
        p.vx = p.way * pace * (rodents ? 0.5 : 1.1 + 0.8 * Math.random())
    }
    function set(p, doing, seconds) { p.doing = doing; p.until = time + seconds }

    function step(dt) {
        time += dt
        const all = ledges()
        if (folk.length < Math.max(1, Math.min(24, Math.round(many * 12 / 100))) && time >= next) {
            const p = { phase: 0, look: Math.floor(Math.random() * 8), until: 0 }
            drop(p, all)
            folk.push(p)
            next = time + (rodents ? 0.9 : visits ? 1 + 4 * Math.random() : 0.5 + 1.2 * Math.random())
        }
        for (const p of folk) {
            p.phase += dt
            if (visits && !p.leaving && p.doing !== 0 && time >= p.home) {   // off it goes
                p.leaving = true; p.through = !p.floor && Math.random() < 0.55
                p.way = p.x < width / 2 ? -1 : 1
                if (p.doing !== 2) set(p, 1, 99)
            }
            if (p.leaving && (p.x < -tall || p.x > width + tall || p.y > height + tall * 1.5)) { p.gone = true; continue }
            if (p.doing === 0) {
                p.vy = Math.min(rodents ? 120 : 520, p.vy + (rodents ? 375 : 1500) * dt)
                const was = p.y
                p.x += p.vx * dt; p.y += p.vy * dt
                if (p.leaving && p.through) continue
                if (p.x < 0 && !p.leaving) { p.x = 0; p.way = 1; p.vx = Math.abs(p.vx) }
                if (p.x > width && !p.leaving) { p.x = width; p.way = -1; p.vx = -Math.abs(p.vx) }
                if (p.vy > 0 && !p.leaving)
                    for (let k = 0; k < all.length; k++) {
                        const l = all[k]
                        if (p.x < l.x || p.x > l.x + l.w || was > l.y + 1 || p.y < l.y || l.y < tall * 0.7 || !seen(all, k, p.x)) continue
                        p.on = l.id; p.y = l.y; p.vx = 0; p.vy = 0
                        set(p, 1, 2 + 5 * Math.random())
                        break
                    }
                if (p.doing === 0 && p.y >= floorY) {
                    p.y = floorY; p.vx = 0; p.vy = 0; p.floor = true; p.on = ""
                    set(p, 1, 2 + 5 * Math.random())
                }
                continue
            }
            const k = p.floor ? -1 : all.findIndex(l => l.id === p.on)
            if (!p.floor && k < 0) { leap(p, 0); continue }
            const l = k >= 0 ? all[k] : null
            if (l) {
                if (p.doing !== 2 && (Math.abs(l.y - p.y) > 90 || p.x < l.x - 60 || p.x > l.x + l.w + 60)) { leap(p, 0); continue }
                if (p.doing !== 2) p.y = l.y
            } else {
                p.y = floorY
            }
            if (p.doing === 2) {
                p.x = p.way > 0 ? l.x : l.x + l.w
                p.y -= 48 * dt
                if (p.y <= l.y) {
                    p.y = l.y; p.x += p.way * 4
                    set(p, 1, 2 + 4 * Math.random())
                    if (!seen(all, k, p.x)) leap(p, 120)
                }
            } else if (p.doing === 1) {
                const before = p.x
                p.x += p.way * pace * dt
                if (l) {
                    const off = p.x < l.x || p.x > l.x + l.w, hidden = !off && !seen(all, k, p.x + p.way * 6)
                    if (p.leaving) {
                        if (off || hidden) leap(p, Math.random() < 0.5 ? 0 : 200)
                    } else if (off || p.x < 0 || p.x > width) {
                        if (!off || (!rodents && Math.random() < 0.35)) { p.x = before; p.way = -p.way }
                        else leap(p, rodents || (visits && Math.random() < 0.5) ? 0 : 180 + 160 * Math.random())
                    } else if (hidden) {
                        p.x = before
                        if (rodents || Math.random() < 0.5) p.way = -p.way
                        else leap(p, 420)
                    }
                } else {
                    if (p.leaving) {
                    } else if (visits && (p.x < 0 || p.x > width)) {
                        if (p.way < 0 ? p.x < 0 : p.x > width) p.way = -p.way
                    } else if (p.x < 0 || p.x > width) {
                        if (rodents || Math.random() < 0.75) { drop(p, all); continue }
                        p.x = before; p.way = -p.way
                    }
                    for (const o of all) {
                        if (p.leaving) break
                        const side = p.way > 0 ? o.x : o.x + o.w
                        if ((before - side) * (p.x - side) > 0 || o.y > p.y - tall || o.y + o.h < p.y - tall * 0.5 || o.y < tall * 0.7) continue
                        if (!rodents && Math.random() < 0.55) { p.on = o.id; p.floor = false; set(p, 2, 99) }
                        else if (rodents || Math.random() < 0.5) p.way = -p.way
                        break
                    }
                }
                if (p.doing === 1 && time >= p.until && !rodents && !p.leaving) {
                    const r = Math.random()
                    if (r < 0.45) set(p, 3, 0.8 + 1.6 * Math.random())
                    else if (r < 0.6) set(p, 4, 1.5 + 2 * Math.random())
                    else if (r < 0.9 || p.floor) { p.way = -p.way; p.until = time + 4 + 6 * Math.random() }
                    else leap(p, 260 + 160 * Math.random())
                }
            } else if (time >= p.until) {
                if (Math.random() < 0.4) p.way = -p.way
                set(p, 1, 2 + 5 * Math.random())
            }
        }
        if (folk.some(p => p.gone)) folk = folk.filter(p => !p.gone)
        shown.model = folk.length
        for (let i = 0; i < folk.length; i++) {
            const it = shown.itemAt(i), p = folk[i]
            if (!it) continue
            it.x = p.x - it.width / 2
            it.y = p.y - it.height * 1.45 / 1.6
            it.doing = p.doing
            it.look = p.look
            it.way = p.way
            const turns = p.phase * (p.doing === 0 ? (rodents ? 0.7 : 2.2) : p.doing === 4 ? 1.6 : p.doing === 3 ? 0.5 : 2) + p.look * 0.37
            it.turn = turns - Math.floor(turns)
        }
    }
    onKindChanged: { folk = []; shown.model = 0 }
    onManyChanged: if (folk.length > Math.round(many * 12 / 100)) folk = folk.slice(0, Math.max(1, Math.round(many * 12 / 100)))

    Repeater {
        id: shown
        ShaderEffect {
            width: root.tall * 1.6
            height: root.tall * 1.6
            visible: !root.empty
            blending: true
            property real kind: root.kind
            property real doing: 0
            property real look: 0
            property real way: 1
            property real turn: 0
            property real across: width * Screen.devicePixelRatio
            fragmentShader: "folk.frag.qsb"
        }
    }
    FrameAnimation {
        running: !root.still && root.visible && !root.empty
        property real since: 0
        onTriggered: {
            since += Math.min(0.1, frameTime)
            if (since >= 1 / 41) {
                root.step(Math.min(0.05, since * root.speed / 100))
                since = 0
            }
        }
    }
}
