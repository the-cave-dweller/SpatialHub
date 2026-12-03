/* Fullscreen video. A 2D display shows the left eye of a stereo source. */
import QtQuick
import QtMultimedia

Item {
    id: root
    property string file: ""
    property bool loop: true
    property bool stereo: false
    property bool still: false
    property bool sound: false
    property int volume: 50
    readonly property bool audible: sound && volume > 0 && !still
    property int resumeTrack: 0
    clip: true

    MediaPlayer {
        id: player
        source: root.file === "" ? "" : "file://" + root.file.split("/").map(encodeURIComponent).join("/")
        loops: root.loop ? MediaPlayer.Infinite : 1
        videoOutput: output
        audioOutput: root.audible ? speaker : null
        onTracksChanged: Qt.callLater(root.syncAudioTrack)
        onActiveTracksChanged: Qt.callLater(root.syncAudioTrack)
        onMediaStatusChanged: Qt.callLater(root.syncPlayback)
        onPlaybackStateChanged: Qt.callLater(root.syncPlayback)
    }
    AudioOutput {
        id: speaker
        muted: !root.audible
        volume: Math.max(0, Math.min(100, root.volume)) / 100
    }
    onAudibleChanged: Qt.callLater(syncAudioTrack)
    function syncAudioTrack() {
        if (!player.audioTracks.length) return
        if (!audible && player.activeAudioTrack >= 0) {
            resumeTrack = player.activeAudioTrack
            player.activeAudioTrack = -1
        } else if (audible && player.activeAudioTrack < 0) {
            player.activeAudioTrack = Math.min(resumeTrack, player.audioTracks.length - 1)
        }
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
