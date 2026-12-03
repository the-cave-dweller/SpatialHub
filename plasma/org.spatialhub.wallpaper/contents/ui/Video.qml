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
    // Pause while covered and retain the final frame of a non-looping video.
    onStillChanged: {
        if (player.mediaStatus === MediaPlayer.EndOfMedia) return
        if (still) player.pause()
        else player.play()
    }
    VideoOutput {
        id: output
        width: root.stereo ? root.width * 2 : root.width
        height: root.height
        fillMode: root.stereo ? VideoOutput.Stretch : VideoOutput.PreserveAspectCrop
        Component.onCompleted: if ("endOfStreamPolicy" in output) output.endOfStreamPolicy = VideoOutput.KeepLastFrame
    }
}
