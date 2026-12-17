#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
source "$root/scripts/board.env"
export PATH="/usr/bin:/bin:$PATH"
exec "$root/tools/arduino-cli" --config-file "$root/arduino-cli.yaml" compile --fqbn "$FQBN" --libraries "$root/libraries" --build-path "$here/build" "$here"
