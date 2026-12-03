import QtQuick
import QtQuick.Window

Item {
    id: root

    property string scene: "bubbles"
    property bool running: visible
    property int fps: 30

    readonly property url sceneShader: {
        switch (scene) {
        case "bubbles": return "shaders/bubbles.frag.qsb"
        case "snow": return "shaders/snow.frag.qsb"
        case "stars": return "shaders/stars.frag.qsb"
        case "lights": return "shaders/lights.frag.qsb"
        case "ball": return "shaders/ball.frag.qsb"
        default: return ""
        }
    }
    readonly property bool graphicsReady: GraphicsInfo.api !== GraphicsInfo.Unknown
                                          && GraphicsInfo.api !== GraphicsInfo.Software
                                          && GraphicsInfo.api !== GraphicsInfo.Null
    readonly property bool sceneAvailable: graphicsReady && sceneShader.toString() !== ""
                                           && effect.status !== ShaderEffect.Error
    readonly property bool animating: running && visible && sceneAvailable && width > 0 && height > 0
                                      && Window.window !== null && Window.visibility !== Window.Hidden
                                      && Window.visibility !== Window.Minimized
    readonly property real deviceScale: Math.max(1, Screen.devicePixelRatio)
    // Keep shader work bounded on large and high-DPI outputs, while preserving aspect ratio.
    readonly property real renderScale: width > 0 && height > 0
                                        ? Math.min(1, 1920 / (Math.max(width, height) * deviceScale),
                                                   1200 / (Math.min(width, height) * deviceScale)) : 1

    function scheduleFrame() {
        if (animating && !nextFrame.running)
            nextFrame.start()
    }

    onAnimatingChanged: {
        if (animating) {
            scheduleFrame()
        } else {
            nextFrame.stop()
            nextFrame.lastTick = 0
        }
    }
    Component.onCompleted: scheduleFrame()

    Rectangle {
        anchors.fill: parent
        color: "#080d19"
    }

    ShaderEffect {
        id: effect
        anchors.fill: parent
        visible: root.sceneAvailable
        fragmentShader: root.sceneShader
        property real sceneTime: 0
        property size resolution: Qt.size(Math.max(1, Math.round(width * root.deviceScale * root.renderScale)),
                                          Math.max(1, Math.round(height * root.deviceScale * root.renderScale)))
        layer.enabled: visible && root.renderScale < 1
        layer.textureSize: resolution
        layer.smooth: true
    }

    // Each swap permits one more update. An output that stops swapping cannot accumulate animation work.
    Connections {
        target: root.animating ? root.Window.window : null
        function onFrameSwapped() { root.scheduleFrame() }
    }

    Timer {
        id: nextFrame
        property real lastTick: 0
        interval: Math.ceil(1000 / Math.max(1, Math.min(30, root.fps)))
        onTriggered: {
            const now = Date.now()
            const elapsed = lastTick === 0 ? interval : Math.max(1, Math.min(Math.max(100, interval), now - lastTick))
            lastTick = now
            effect.sceneTime += elapsed / 1000
        }
    }
}
