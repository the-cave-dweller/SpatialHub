/* the scenes: the same ones Full 3D mode floats over Plasma's wallpaper, here in a plane and over a colour of their own */
import QtQuick

Item {
    id: root
    property string mode: "bubbles"
    property bool still: false
    property bool empty: false   /* only what is behind: what floats is drawn in 3D over it */

    property string behind: ""   /* the picture of the wallpaper there was */
    property int many: 100
    property int speed: 100
    /* the number scene.frag knows each one by */
    readonly property int which: ({ bubbles: 1, snow: 2, stars: 3, lights: 4, gnomes: 5, ships: 6, toast: 7, ball: 11, skeletons: 12 })[root.mode] || 0
    readonly property bool over: which >= 5 && which !== 11   /* over the wallpaper there was */

    Rectangle {
        anchors.fill: parent
        visible: root.over
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#12243f" }
            GradientStop { position: 1.0; color: "#3c6b86" }
        }
    }
    Image {
        anchors.fill: parent
        visible: root.over
        source: root.over && root.behind !== "" ? "file://" + root.behind.split("/").map(encodeURIComponent).join("/") : ""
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
        property real many: root.many / 100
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
                    effect.seconds = (effect.seconds + since * root.speed / 100) % 3600
                    since = 0
                }
            }
        }
    }
}
