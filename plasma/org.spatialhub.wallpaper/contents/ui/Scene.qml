/* the scenes: the same ones Full 3D mode floats over Plasma's wallpaper, here in a plane and over a colour of their own */
import QtQuick

Item {
    id: root
    property string mode: "bubbles"
    property bool still: false
    property bool empty: false   /* only what is behind: what floats is drawn in 3D over it */

    ShaderEffect {
        anchors.fill: parent
        property real kind: ["bubbles", "snow", "stars", "lights"].indexOf(root.mode) + 1
        property real seconds: 0
        property real ratio: height / Math.max(1, width)
        property real across: width * Screen.devicePixelRatio
        property real amount: root.empty ? 0 : 1
        Behavior on amount { NumberAnimation { duration: 600 } }
        fragmentShader: "scene.frag.qsb"
        FrameAnimation {
            running: !root.still && root.visible && !root.empty
            /* thirty times per second is enough for what floats */
            property real since: 0
            onTriggered: {
                since += frameTime
                if (since >= 1 / 31) {
                    parent.seconds = (parent.seconds + since) % 3600
                    since = 0
                }
            }
        }
    }
}
