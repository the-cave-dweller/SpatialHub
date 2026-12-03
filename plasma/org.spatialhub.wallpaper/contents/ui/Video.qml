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
        onMediaStatusChanged: Qt.callLater(root.syncPlayback)
        onPlaybackStateChanged: Qt.callLater(root.syncPlayback)
    }
    onStillChanged: Qt.callLater(root.syncPlayback)
    onLoopChanged: Qt.callLater(root.syncPlayback)
    function syncPlayback() {
        if (!file || player.error !== MediaPlayer.NoError) return
        if (still) {
            if (player.playbackState === MediaPlayer.PlayingState) player.pause()
            return
        }
        const status = player.mediaStatus
        if (status === MediaPlayer.EndOfMedia && !loop) return
        if (player.playbackState !== MediaPlayer.PlayingState &&
            (status === MediaPlayer.LoadedMedia || status === MediaPlayer.BufferedMedia ||
             status === MediaPlayer.EndOfMedia || player.playbackState === MediaPlayer.PausedState))
            player.play()
    }
    VideoOutput {
        id: output
        width: root.stereo ? root.width * 2 : root.width
        height: root.height
        fillMode: root.stereo ? VideoOutput.Stretch : VideoOutput.PreserveAspectCrop
        Component.onCompleted: if ("endOfStreamPolicy" in output) output.endOfStreamPolicy = VideoOutput.KeepLastFrame
    }
}
