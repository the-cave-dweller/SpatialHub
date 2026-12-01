#!/usr/bin/env bash
# the name from before: tools/screentest.sh
exec bash "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/screentest.sh" "$@"
