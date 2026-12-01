/* Plasma's own page: what it shows is chosen elsewhere, where the videos and the rest are */
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

Kirigami.FormLayout {
    QQC2.Label {
        text: i18n("Chosen in SpatialHub or ShaderHub.")
    }
}
