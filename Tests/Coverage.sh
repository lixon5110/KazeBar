#!/bin/bash
# Linux / GCC. Share each instrumented object across test programs so gcov
# counts every line of production code once, regardless of the test count.
set -euo pipefail
cd "$(dirname "$0")/.."
export LC_ALL=C
mkdir -p .build
build=$(mktemp -d .build/coverage.XXXXXXXX)
objects=()
notes=()
for code in Core/*.c Native/GuardLock.c; do
    stem="$build/$(basename "$code" .c)"
    gcc -std=c11 -I Core -I Native -O0 --coverage -c "$code" -o "$stem.o"
    objects+=("$stem.o")
    notes+=("$stem.gcno")
done
for test in Fan Policy SMC Session Delayed Stress Feature Fault Lock; do
    gcc -std=c11 -I Core -I Native -O0 --coverage -pthread "Tests/${test}Tests.c" \
        "${objects[@]}" -o "$build/$test-test"
    "$build/$test-test"
done
gcov -bn "${notes[@]}"
gcov -bt "${notes[@]}" > "$build/details.txt"
awk '/^branch / { total++; if ($3=="taken" && $4!="0%") covered++ }
    END { if (!total) exit 1; printf "Branch outcomes taken: %d/%d (%.2f%%)\n", covered, total, covered*100/total }' "$build/details.txt"
printf 'Coverage details: %s/details.txt\n' "$build"
