#!/usr/bin/env bash
# Steam's library as the hub lists it (src/game_library.h, tools/test_game_library.cpp), on tools/fixtures/steam_library.
#   tools/test_game_library.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/game-library-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra -Werror tools/test_game_library.cpp -o "$scratch/test"
"$scratch/test" tools/fixtures/steam_library
