#!/bin/bash
# Record tachometer and target readings without opening a privileged session.
set -euo pipefail
if [[ "$(uname -s)" != Darwin || $# -lt 1 || $# -gt 2 || ! "${1:-}" =~ ^[12]$ ]]; then
    echo 'Usage on a Mac: bash Tools/record-hardware.sh 1|2 [/path/to/KazeBar.app]' >&2
    exit 2
fi
expected=$1
app="${2:-/Applications/KazeBar.app}"
binary="$app/Contents/MacOS/KazeBar"
if [[ ! -x "$binary" ]]; then
    echo 'Installed KazeBar executable not found.' >&2
    exit 2
fi
initial=$("$binary" --diagnose)
if [[ "$initial" != *"| ok | fans $expected |"* ]]; then
    printf '%s\n' "$initial" >&2
    echo 'Start with the expected number of fans in system automatic mode, under light load.' >&2
    exit 2
fi
printf 'Mac %s | macOS %s | arch %s | expected fans %s\n' \
    "$(sysctl -n hw.model)" "$(sw_vers -productVersion)" "$(uname -m)" "$expected"
printf 'Sampling for up to 120 seconds. Press Ctrl-C to stop recording.\n'
for ((sample=0; sample<120; sample++)); do
    printf '\n%s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')"
    if ! "$binary" --diagnose; then
        echo 'Could not read the fan controller. Stop the test and return to system automatic mode.' >&2
        exit 1
    fi
    sleep 1
done
