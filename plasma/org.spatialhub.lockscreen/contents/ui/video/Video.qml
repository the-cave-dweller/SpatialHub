import QtQuick
import QtMultimedia
import "." as VideoComponents

Item {
    id: root
    required property url mediaUrl
    required property bool running
    required property bool sound
    required property real gain
    property bool stereo: false
    clip: stereo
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
        // The flat greeter shows one eye. Half-width SBS needs horizontal expansion.
        readonly property real packedRatio: sourceRect.height > 0 ? sourceRect.width / sourceRect.height : 0
        readonly property real eyeRatio: packedRatio < 2.4 ? packedRatio : packedRatio / 2
        readonly property real eyeWidth: Math.max(root.width, root.height * eyeRatio)
        width: root.stereo ? 2 * eyeWidth : root.width
        height: root.stereo && eyeRatio > 0 ? eyeWidth / eyeRatio : root.height
        x: root.stereo ? (root.width - eyeWidth) / 2 : 0
        y: (root.height - height) / 2
        fillMode: root.stereo ? VideoOutput.Stretch : VideoOutput.PreserveAspectCrop
    }
}
