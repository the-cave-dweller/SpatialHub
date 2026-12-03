/* Track fullscreen and maximized windows on this screen separately. */
import QtQuick
import org.kde.taskmanager as TaskManager

Item {
    id: covered
    enum Coverage { Exposed, Maximized, Fullscreen }
    property int coverage: Covered.Exposed
    property bool ignoreDesktopViewer: false

    TaskManager.VirtualDesktopInfo { id: desktops }
    TaskManager.ActivityInfo { id: activities }
    TaskManager.TasksModel {
        id: tasks
        groupMode: TaskManager.TasksModel.GroupDisabled
        screenGeometry: Qt.rect(covered.Screen.virtualX, covered.Screen.virtualY, covered.Screen.width, covered.Screen.height)
        virtualDesktop: desktops.currentDesktop
        activity: activities.currentActivity
        filterByScreen: true
        filterByVirtualDesktop: true
        filterByActivity: true
        filterMinimized: true
        onDataChanged: covered.look()
        onCountChanged: covered.look()
        onModelReset: covered.look()
    }
    function look() {
        let next = Covered.Exposed
        for (let i = 0; i < tasks.count; i++) {
            const at = tasks.index(i, 0)
            if (ignoreDesktopViewer) {
                const appId = String(tasks.data(at, TaskManager.AbstractTasksModel.AppId) || "").replace(/\.desktop$/, "")
                if (appId === "spatialhub" || appId === "odysseyvk") continue
            }
            if (tasks.data(at, TaskManager.AbstractTasksModel.IsFullScreen) === true) {
                next = Covered.Fullscreen
                break
            }
            if (next === Covered.Exposed && tasks.data(at, TaskManager.AbstractTasksModel.IsMaximized) === true)
                next = Covered.Maximized
        }
        coverage = next
    }
    onIgnoreDesktopViewerChanged: look()
    Component.onCompleted: look()
}
