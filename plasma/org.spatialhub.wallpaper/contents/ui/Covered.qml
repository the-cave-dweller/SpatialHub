/* whether a maximized or full screen window covers this screen: then nothing is played, that nobody sees */
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.taskmanager as TaskManager

Item {
    id: covered
    property bool busy: false

    TaskManager.VirtualDesktopInfo { id: desktops }
    TaskManager.ActivityInfo { id: activities }
    TaskManager.TasksModel {
        id: tasks
        groupMode: TaskManager.TasksModel.GroupDisabled
        screenGeometry: Plasmoid.containment ? Plasmoid.containment.screenGeometry : Qt.rect(0, 0, 0, 0)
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
        let any = false
        for (let i = 0; i < tasks.count && !any; i++) {
            const at = tasks.index(i, 0)
            any = tasks.data(at, TaskManager.AbstractTasksModel.IsFullScreen) === true || tasks.data(at, TaskManager.AbstractTasksModel.IsMaximized) === true
        }
        busy = any
    }
    Component.onCompleted: look()
}
