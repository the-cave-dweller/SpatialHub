/* a video without sound, whole screen. `stereo`: two images side by side, of which a screen without 3D shows the left one */
import QtQuick
import QtMultimedia

Item {
    id: root
    property string file: ""
    property bool loop: true
    property bool stereo: false
    property bool still: false
    clip: true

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
        width: root.stereo ? root.width * 2 : root.width
        height: root.height
        fillMode: root.stereo ? VideoOutput.Stretch : VideoOutput.PreserveAspectCrop
        Component.onCompleted: if ("endOfStreamPolicy" in output) output.endOfStreamPolicy = VideoOutput.KeepLastFrame
    }
}
