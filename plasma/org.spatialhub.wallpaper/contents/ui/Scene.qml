/* the scenes: the same ones Full 3D mode floats over Plasma's wallpaper, here in a plane and over a colour of their own */
import QtQuick

Item {
    id: root
    property string mode: "bubbles"
    property bool still: false
    property bool empty: false   /* only what is behind: what floats is drawn in 3D over it */

    property string behind: ""   /* the picture of the wallpaper there was */
    readonly property int which: ["bubbles", "snow", "stars", "lights", "gnomes", "ships", "toast"].indexOf(root.mode) + 1

    Rectangle {
        anchors.fill: parent
        visible: root.which >= 5
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#12243f" }
            GradientStop { position: 1.0; color: "#3c6b86" }
        }
    }
    Image {
        anchors.fill: parent
        visible: root.which >= 5
        source: root.which >= 5 && root.behind !== "" ? "file://" + root.behind.split("/").map(encodeURIComponent).join("/") : ""
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
        asynchronous: true
        cache: false
    }
    ShaderEffect {
        id: effect
        anchors.fill: parent
        blending: true
        property real kind: root.which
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
                    effect.seconds = (effect.seconds + since) % 3600
                    since = 0
                }
            }
        }
    }
}
