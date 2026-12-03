import QtQuick
import org.kde.plasma.workspace.dbus as DBus

Item {
    id: root
    visible: false
    signal activeChanged(bool active)
    signal ownerChanged(string owner)

    DBus.SignalWatcher {
        service: "org.freedesktop.ScreenSaver"
        path: "/ScreenSaver"
        iface: service
        function dbusActiveChanged(active) {
            root.activeChanged(active)
        }
    }
    DBus.SignalWatcher {
        service: "org.freedesktop.DBus"
        path: "/org/freedesktop/DBus"
        iface: service
        function dbusNameOwnerChanged(name, oldOwner, newOwner) {
            if (name === "org.freedesktop.ScreenSaver") root.ownerChanged(newOwner)
        }
    }
}
