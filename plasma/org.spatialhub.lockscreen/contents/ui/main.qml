import QtQuick
import org.kde.plasma.plasmoid

WallpaperItem {
    id: root

    readonly property var options: {
        try {
            return root.configuration ? JSON.parse(root.configuration.State) || {} : {};
        } catch (_) {
            return {};
        }
    }
    readonly property bool enabledHere: Qt.application.name === "kscreenlocker_greet" && options.enabled === true
    readonly property bool running: enabledHere && visible && width > 0 && height > 0
                                    && Window.window !== null && Window.window.visible
    readonly property string localVideo: typeof options.videoUrl === "string" && options.videoUrl.startsWith("file:///")
                                         ? options.videoUrl : ""
    readonly property real gain: Number.isFinite(options.volume) ? Math.max(0, Math.min(100, options.volume)) / 100 : 0.5

    Rectangle {
        anchors.fill: parent
        color: "#10131a"
    }

    Loader {
        id: background
        anchors.fill: parent
        asynchronous: true

        function loadChoice() {
            if (root.enabledHere && root.options.source === "screensaver" && typeof root.options.screensaver === "string") {
                const scene = root.options.screensaver;
                if (["bubbles", "snow", "stars", "lights", "ball"].includes(scene)) {
                    setSource("LockScene.qml", {scene: Qt.binding(() => root.options.screensaver),
                                                running: Qt.binding(() => root.running), fps: 30});
                    return;
                }
            } else if (root.enabledHere && root.options.source === "video" && root.localVideo !== "") {
                setSource("video/Video.qml", {mediaUrl: Qt.binding(() => root.localVideo), running: Qt.binding(() => root.running),
                                            sound: Qt.binding(() => root.options.sound === true), gain: Qt.binding(() => root.gain),
                                            stereo: Qt.binding(() => root.options.stereo === true)});
                return;
            }
            source = "";
        }

        Component.onCompleted: loadChoice()
        Connections {
            target: root
            function onOptionsChanged() { background.loadChoice(); }
            function onEnabledHereChanged() { background.loadChoice(); }
        }
    }
}
