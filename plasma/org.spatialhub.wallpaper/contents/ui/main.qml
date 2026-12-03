/* (v1.96) The desktop's wallpaper of SpatialHub and ShaderHub: a video, with Plasma's icons and widgets on top. Which one is chosen in their settings
   (src/wallpaper.h) and arrives as this package's configuration. (2.0) What moves besides is a screen saver, which is not of the wallpaper */
import QtQuick
import QtQuick.Window
import org.kde.plasma.plasmoid

WallpaperItem {
    id: root

    // A maximized window can cover Plasma's desktop and still expose the video in a reprojected view.
    readonly property bool full3d: root.configuration.Full3D || root.configuration.Depth
    readonly property bool covered: covers.coverage === Covered.Fullscreen || (!full3d && covers.coverage === Covered.Maximized)
    readonly property bool still: covered && !(windowView.item && windowView.item.showingWindows)

    Loader {
        id: windowView
        active: root.covered && video.active
        source: "WindowView.qml"
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }
    Covered {
        id: covers
    }
    Loader {
        id: video
        anchors.fill: parent
        active: root.configuration.File !== "" && !(root.configuration.Depth && root.configuration.Stereo)
        source: active ? "Video.qml" : ""
        onLoaded: {
            item.still = Qt.binding(() => root.still)
            item.loop = Qt.binding(() => root.configuration.Loop)
            item.stereo = Qt.binding(() => root.configuration.Stereo)
            item.file = Qt.binding(() => root.configuration.File)
        }
    }
}
