/* Track fullscreen and maximized windows on this screen separately. */
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.taskmanager as TaskManager

Item {
    id: covered
    enum Coverage { Exposed, Maximized, Fullscreen }
    property int coverage: Covered.Exposed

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
        let next = Covered.Exposed
        for (let i = 0; i < tasks.count; i++) {
            const at = tasks.index(i, 0)
            if (tasks.data(at, TaskManager.AbstractTasksModel.IsFullScreen) === true) {
                next = Covered.Fullscreen
                break
            }
            if (next === Covered.Exposed && tasks.data(at, TaskManager.AbstractTasksModel.IsMaximized) === true)
                next = Covered.Maximized
        }
        coverage = next
    }
    Component.onCompleted: look()
}
