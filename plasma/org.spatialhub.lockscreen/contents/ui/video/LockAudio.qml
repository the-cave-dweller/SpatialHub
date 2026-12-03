pragma Singleton

import QtQml
import QtMultimedia

QtObject {
    id: seat

    // KScreenLocker uses a single QML engine with a wallpaper instance per output.
    property var candidates: []
    property MediaPlayer owner: null
    property real gain: 0
    readonly property AudioOutput output: AudioOutput {
        volume: seat.gain
    }

    function request(player: MediaPlayer, wantsAudio: bool, volume: real) {
        const index = candidates.findIndex(candidate => candidate.player === player);
        if (wantsAudio) {
            if (index < 0)
                candidates.push({player: player, volume: volume});
            else
                candidates[index].volume = volume;
        } else if (index >= 0) {
            candidates.splice(index, 1);
        }

        const next = candidates.length > 0 ? candidates[0] : null;
        const nextOwner = next ? next.player : null;
        gain = next ? next.volume : 0;
        if (nextOwner === owner)
            return;
        if (owner)
            owner.audioOutput = null;
        owner = nextOwner;
        if (owner)
            owner.audioOutput = output;
    }
}
