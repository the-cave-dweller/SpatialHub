/* a video without sound, whole screen. `stereo`: two images side by side, of which a screen without 3D shows the left one */
import QtQuick
import QtMultimedia

Item {
    id: root
    property string file: ""
    property bool loop: true
    property bool stereo: false
    property bool still: false
    property bool key: false      /* without its black, over the picture of the wallpaper there was */
    property string behind: ""
    property bool empty: false    /* Full 3D mode draws it: only that picture */
    clip: true

    Image {
        anchors.fill: parent
        visible: root.key
        source: root.key && root.behind !== "" ? "file://" + root.behind.split("/").map(encodeURIComponent).join("/") : ""
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
        asynchronous: true
        cache: false
    }

    MediaPlayer {
        id: player
        source: root.file === "" ? "" : "file://" + root.file.split("/").map(encodeURIComponent).join("/")
        loops: root.loop ? MediaPlayer.Infinite : 1
        videoOutput: output
        onSourceChanged: if (source != "" && !root.still) play()
    }
    /* covered by a window, it waits; uncovered, it goes on (unless it already ended: without a loop its last picture stays) */
    onStillChanged: {
        if (still) player.pause()
        else if (player.mediaStatus !== MediaPlayer.EndOfMedia) player.play()
    }
    VideoOutput {
        id: output
        visible: !root.empty
        layer.enabled: root.key
        layer.effect: ShaderEffect {
            property size texel: Qt.size(1 / Math.max(1, output.width), 1 / Math.max(1, output.height))
            fragmentShader: "key.frag.qsb"
        }
        width: root.stereo ? root.width * 2 : root.width
        height: root.height
        fillMode: root.stereo ? VideoOutput.Stretch : VideoOutput.PreserveAspectCrop
        Component.onCompleted: if ("endOfStreamPolicy" in output) output.endOfStreamPolicy = VideoOutput.KeepLastFrame
    }
}
