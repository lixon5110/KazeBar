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
# Preserve diagnostics even if the executable exits before reporting fans.
initial=$("$binary" --diagnose) || {
    code=$?
    printf '%s\n' "$initial" >&2
    echo 'Could not start read-only diagnostics. No sampling was started.' >&2
    exit "$code"
}
# "inUse" can mask critical pressure. The recorder is passive, so retain
# valid samples during high-temperature boosts, including three-digit peaks.
valid_sample() {
    local pattern="^KazeBar (arm64|x86_64) [|] (ok|inUse) [|] fans $expected [|] peak ([1-9][0-9]{0,2}) C [|] thermal [012]$"
    local line
    while IFS= read -r line; do
        if [[ "$line" =~ $pattern ]]; then
            [[ "${BASH_REMATCH[3]}" -le 127 ]]
            return
        fi
    done <<< "$1"
    return 1
}
if [[ "$initial" != *"| ok | fans $expected |"* ]] || ! valid_sample "$initial"; then
    printf '%s\n' "$initial" >&2
    echo 'Start with the expected number of fans in system automatic mode with valid telemetry.' >&2
    exit 2
fi
printf 'Mac %s | macOS %s | arch %s | expected fans %s\n' \
    "$(sysctl -n hw.model)" "$(sw_vers -productVersion)" "$(uname -m)" "$expected"
printf 'Sampling for up to 120 seconds. Press Ctrl-C to stop recording.\n'
for ((sample=0; sample<120; sample++)); do
    printf '\n%s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')"
    if ! reading=$("$binary" --diagnose) || ! valid_sample "$reading"; then
        printf '%s\n' "$reading"
        echo 'Critical heat pressure, missing readings or changed fan count. Stop the test and return to system automatic mode.' >&2
        exit 1
    fi
    printf '%s\n' "$reading"
    sleep 1
done
