import QtQuick
import QtMultimedia
import "." as VideoComponents

Item {
    id: root
    required property url mediaUrl
    required property bool running
    required property bool sound
    required property real gain
    readonly property bool wantsAudio: running && sound && gain > 0 && player.audioTracks.length > 0
    property bool ready: false

    function playbackChanged() {
        if (!ready)
            return;
        if (running)
            player.play();
        else
            player.stop();
    }

    function updateAudio() {
        if (ready)
            VideoComponents.LockAudio.request(player, wantsAudio, gain);
    }

    onRunningChanged: Qt.callLater(playbackChanged)
    onWantsAudioChanged: updateAudio()
    onGainChanged: updateAudio()
    Component.onCompleted: {
        ready = true;
        updateAudio();
        playbackChanged();
    }
    Component.onDestruction: VideoComponents.LockAudio.request(player, false, 0)

    MediaPlayer {
        id: player
        objectName: "SpatialHubLockVideoPlayer"
        source: root.running ? root.mediaUrl : ""
        videoOutput: picture
        activeAudioTrack: VideoComponents.LockAudio.owner === player ? 0 : -1
        loops: MediaPlayer.Infinite
        onErrorOccurred: (error, message) => console.warn("SpatialHub lock screen video:", message)
    }

    VideoOutput {
        id: picture
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectCrop
    }
}
