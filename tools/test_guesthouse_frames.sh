#!/usr/bin/env bash
# The messages of Guesthouse's frame socket, the mirror's reader, how a machine's mirror is found from its screen window, and
# the viewer's link with a stand-in card (tools/test_guesthouse_frames.cpp): no Vulkan, no VM.
# Also compiles src/guesthouse_mirror_vk.h, the viewer's copier, and tools/probe_guesthouse_udmabuf.cpp, which need a card to
# run (tools/probe_guesthouse_udmabuf.sh runs the probe).
#   tools/test_guesthouse_frames.sh
#   tools/test_guesthouse_frames.sh --live SOCKET [FRAMES]   # a running daemon's mirror.sock, as Guesthouse's fake_frames serves
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/guesthouse-frames-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra -Wno-missing-field-initializers tools/test_guesthouse_frames.cpp src/json_mini.cpp -o "$scratch/test"
printf '#include "%s/src/guesthouse_mirror_vk.h"\n' "$PWD" > "$scratch/vk.cpp"
c++ -std=c++17 -Wall -Wextra -Wno-missing-field-initializers -fsyntax-only "$scratch/vk.cpp"   # as the viewer is built
c++ -std=c++17 -Wall -Wextra -Wno-missing-field-initializers -fsyntax-only tools/probe_guesthouse_udmabuf.cpp   # runs on a card
"$scratch/test" "$@"
