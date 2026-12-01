/* (v1.96) The desktop's wallpaper of SpatialHub and ShaderHub: a video or a simple scene, with Plasma's icons and widgets on top. What it shows is
   chosen in their settings (src/wallpaper.h) and arrives as this package's configuration. */
import QtQuick
import QtQuick.Window
import org.kde.plasma.plasmoid

WallpaperItem {
    id: root

    readonly property string mode: root.configuration.Mode
    readonly property bool still: covers.busy

    Rectangle {
        anchors.fill: parent
        color: "black"
    }
    Covered {
        id: covers
    }
    Loader {
        anchors.fill: parent
        active: root.mode === "video" && root.configuration.File !== "" && !(root.configuration.Depth && root.configuration.Stereo)
        source: active ? "Video.qml" : ""
        onLoaded: {
            item.file = Qt.binding(() => root.configuration.File)
            item.loop = Qt.binding(() => root.configuration.Loop)
            item.stereo = Qt.binding(() => root.configuration.Stereo)
            item.key = Qt.binding(() => root.configuration.Key)
            item.behind = Qt.binding(() => root.configuration.Behind)
            item.empty = Qt.binding(() => root.configuration.Depth && root.configuration.Key)
            item.still = Qt.binding(() => root.still)
        }
    }
    Loader {
        anchors.fill: parent
        active: ["penguins", "rodents", "cats"].indexOf(root.mode) >= 0
        source: active ? "Folk.qml" : ""
        onLoaded: {
            item.kind = Qt.binding(() => ["penguins", "rodents", "cats"].indexOf(root.mode))
            item.many = Qt.binding(() => root.configuration.Many)
            item.speed = Qt.binding(() => root.configuration.Speed)
            item.behind = Qt.binding(() => root.configuration.Behind)
            item.empty = Qt.binding(() => root.configuration.Depth)
            item.still = Qt.binding(() => root.still)
        }
    }
    Loader {
        anchors.fill: parent
        active: ["bubbles", "snow", "stars", "lights", "ball", "gnomes", "skeletons", "ships", "toast"].indexOf(root.mode) >= 0
        source: active ? "Scene.qml" : ""
        onLoaded: {
            item.mode = Qt.binding(() => root.mode)
            item.many = Qt.binding(() => root.configuration.Many)
            item.speed = Qt.binding(() => root.configuration.Speed)
            item.behind = Qt.binding(() => root.configuration.Behind)
            item.empty = Qt.binding(() => root.configuration.Depth)
            item.still = Qt.binding(() => root.still)
        }
    }
    Loader {   /* those that peek from behind the windows */
        anchors.fill: parent
        active: root.mode === "skeletons" || root.mode === "cats"
        source: active ? "Peek.qml" : ""
        onLoaded: {
            item.kind = Qt.binding(() => root.mode === "cats" ? 1 : 0)
            item.many = Qt.binding(() => root.configuration.Many)
            item.empty = Qt.binding(() => root.configuration.Depth)
            item.still = Qt.binding(() => root.still)
        }
    }
}
