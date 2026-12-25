#!/bin/bash
# About five minutes with a real monotonic clock. No hardware access.
set -euo pipefail
test "$#" -eq 1 && test -x "$1"
pids=()
for mode in 0 1 2 3 4 5 6; do
    for apple in 0 1; do
        for fans in 1 2; do
            "$1" "$apple" "$fans" "$mode" &
            pids+=("$!")
        done
    done
done
failed=0
for pid in "${pids[@]}"; do
    if ! wait "$pid"; then failed=1; fi
done
exit "$failed"
