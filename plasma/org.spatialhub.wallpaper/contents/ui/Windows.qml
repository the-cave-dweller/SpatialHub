/* the windows of this screen, as the wallpaper's characters see them (Folk.qml, Peek.qml) */
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.taskmanager as TaskManager

Item {
    TaskManager.VirtualDesktopInfo { id: desktops }
    TaskManager.TasksModel {
        id: tasks
        groupMode: TaskManager.TasksModel.GroupDisabled
        screenGeometry: Plasmoid.containment ? Plasmoid.containment.screenGeometry : Qt.rect(0, 0, 0, 0)
        virtualDesktop: desktops.currentDesktop
        filterByScreen: true
        filterByVirtualDesktop: true
        filterMinimized: true
    }
    /* the windows, from the top of the pile to the bottom */
    function ledges() {
        const at = tasks.screenGeometry
        let all = []
        for (let i = 0; i < tasks.count; i++) {
            const index = tasks.index(i, 0), g = tasks.data(index, TaskManager.AbstractTasksModel.Geometry)
            if (!g || g.width <= 0 || tasks.data(index, TaskManager.AbstractTasksModel.IsFullScreen)) continue
            all.push({ id: String(tasks.data(index, TaskManager.AbstractTasksModel.WinIdList)), x: g.x - at.x, y: g.y - at.y, w: g.width, h: g.height,
                       z: Number(tasks.data(index, TaskManager.AbstractTasksModel.StackingOrder) || 0) })
        }
        all.sort((a, b) => b.z - a.z)
        return all
    }
    /* is that point seen, or does a window over the `k`-th cover it? */
    function seen(all, k, x, y) {
        for (let j = 0; j < k; j++)
            if (x >= all[j].x && x < all[j].x + all[j].w && y >= all[j].y && y < all[j].y + all[j].h) return false
        return true
    }
}
