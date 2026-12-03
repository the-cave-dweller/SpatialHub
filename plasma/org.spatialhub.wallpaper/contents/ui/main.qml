/* (v1.96) The desktop's wallpaper of SpatialHub and ShaderHub: a video, with Plasma's icons and widgets on top. Which one is chosen in their settings
   (src/wallpaper.h) and arrives as this package's configuration. (2.0) What moves besides is a screen saver, which is not of the wallpaper */
import QtQuick
import QtQuick.Window
import org.kde.plasma.plasmoid
import org.kde.plasma.workspace.dbus as DBus

WallpaperItem {
    id: root

    // A maximized window can cover Plasma's desktop and still expose the video in a reprojected view.
    readonly property bool full3d: root.configuration.Full3D || root.configuration.Depth
    readonly property bool covered: covers.coverage === Covered.Fullscreen || (!full3d && covers.coverage === Covered.Maximized)
    readonly property bool lockSuspended: screenLock.active && (!screenLock.item || screenLock.item.blocksPlayback)
    readonly property bool still: lockSuspended || game.registered || (covered && !(windowView.item && windowView.item.showingWindows))

    Loader {
        id: screenLock
        active: Qt.application.name !== "kscreenlocker_greet"
        source: "ScreenLock.qml"
    }

    function saverActivityName(connector: string): string {
        if (!connector) return ""
        // Percent escapes represent UTF-8 bytes. Unescaped characters are ASCII.
        const bytes = encodeURIComponent(connector).match(/%[0-9a-f]{2}|./gi)
        return "org.spatialhub.ScreenSaver.o" + bytes.map(b =>
            b[0] === "%" ? b.slice(1).toLowerCase() : b.charCodeAt(0).toString(16).padStart(2, "0")).join("")
    }
    DBus.DBusServiceWatcher {
        id: saver
        busType: DBus.BusType.Session
        watchedService: root.saverActivityName(root.Screen.name)
    }
    DBus.DBusServiceWatcher {
        id: game
        busType: DBus.BusType.Session
        watchedService: "org.spatialhub.GameActive"
    }

    Loader {
        id: windowView
        active: root.covered && video.active && !root.lockSuspended && !game.registered
        source: "WindowView.qml"
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }
    Covered {
        id: covers
        ignoreDesktopViewer: root.full3d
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
            item.sound = Qt.binding(() => root.configuration.Sound && !saver.registered)
            item.volume = Qt.binding(() => root.configuration.Volume)
            item.file = Qt.binding(() => root.configuration.File)
        }
    }
}
