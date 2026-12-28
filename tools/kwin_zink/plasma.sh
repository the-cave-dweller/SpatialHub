#!/usr/bin/env bash
# Run the per-account selector. No system-wide settings, no service restart.
set -euo pipefail
ulimit -c 0
umask 077
exec /usr/bin/python3 -ISB "$(dirname -- "${BASH_SOURCE[0]}")/choice.py" "$@"
