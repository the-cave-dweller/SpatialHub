// Both effects show the live desktop even while a window keeps its fullscreen or maximized state.
import QtQuick
import org.kde.plasma.workspace.dbus as DBus

Item {
    readonly property bool showingWindows: {
        // The initial GetAll supplies the list directly. Get wraps it in one reply argument.
        const reply = kwin.properties.activeEffects || []
        const names = reply.length && typeof reply[0] !== "string" ? reply[0] : reply
        return !!names && (names.includes("overview") || names.includes("windowview"))
    }

    DBus.Properties {
        id: kwin
        busType: DBus.BusType.Session
        service: "org.kde.KWin"
        path: "/Effects"
        iface: "org.kde.kwin.Effects"
    }
    // KWin exposes activeEffects without a change signal. This item exists only while coverage matters.
    Timer {
        interval: 250
        repeat: true
        running: true
        onTriggered: kwin.update("activeEffects")
    }
}
