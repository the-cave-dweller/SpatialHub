import QtQuick
import org.kde.plasma.workspace.dbus as DBus

Item {
    id: root
    visible: false
    property bool blocksPlayback: true
    property bool sawLocker: false
    property int revision: 0
    property bool pending: false

    function setActive(locked) {
        revision++
        pending = false
        sawLocker = true
        blocksPlayback = locked
    }

    function query(owner) {
        const version = ++revision
        pending = true
        const reply = DBus.SessionBus.asyncCall({
            service: owner || "org.freedesktop.ScreenSaver",
            path: "/ScreenSaver",
            iface: "org.freedesktop.ScreenSaver",
            member: "GetActive"
        })
        function finish() {
            if (version === root.revision) {
                root.pending = false
                if (reply.isValid && typeof reply.value === "boolean") {
                    root.setActive(reply.value)
                } else if (!root.sawLocker && (reply.error.name === "org.freedesktop.DBus.Error.ServiceUnknown" ||
                                               reply.error.name === "org.freedesktop.DBus.Error.NameHasNoOwner")) {
                    root.blocksPlayback = false
                }
            }
            reply.destroy()
        }
        if (reply.isFinished) finish()
        else reply.finished.connect(finish)
    }

    Loader {
        id: signals
        source: "ScreenLockSignals.qml"
        onLoaded: {
            item.activeChanged.connect(root.setActive)
            item.ownerChanged.connect(function(owner) {
                root.blocksPlayback = true
                root.query(owner)
            })
            root.query("")
        }
        onStatusChanged: if (status === Loader.Error) root.query("")
    }

    // Plasma versions with SessionBus but without SignalWatcher still check the actual lock.
    Timer {
        interval: 1000
        repeat: true
        running: signals.status === Loader.Error
        onTriggered: if (!root.pending) root.query("")
    }
}
