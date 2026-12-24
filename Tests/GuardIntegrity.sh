#!/bin/bash
# Run as the ordinary build user. Do not request admin rights or open IOKit.
set -euo pipefail
test "$(id -u)" != 0
testdir=$(/usr/bin/mktemp -d "$PWD/.build/guard-check.XXXXXXXX")
name="$testdir/风扇测试 'KazeBar'"
clean_guard_fixture() {
    /bin/rm -f "$name" "$testdir/ran" "$testdir/link"
    /bin/rmdir "$testdir"
}
trap clean_guard_fixture EXIT
cat > "$name" <<'PROBE'
#!/bin/sh
test "$2" = "some test data" && test "$3" = "123" || exit 1
echo "$0" > "$1"
PROBE
chmod 700 "$name"
pin=$(shasum -a 256 < "$name")
pin="${pin%% *}"
invoke() {
    /usr/bin/env -i PATH=/usr/bin:/bin:/usr/sbin:/sbin /bin/sh -c "$(cat Native/LaunchGuard.sh)" KazeBar "$1" "$testdir/ran" "some test data" 123 "$pin"
}
ln -s "$name" "$testdir/link"
if invoke "$testdir/link"; then exit 2; fi
test ! -f "$testdir/ran"
invoke "$name"
test -s "$testdir/ran"
test ! -d "$(dirname "$(cat "$testdir/ran")")"
: > "$testdir/ran"
printf '\n# altered\n' >> "$name"
if invoke "$name"; then exit 3; fi
test ! -s "$testdir/ran"
echo 'PASS integrity: verified original, rejected link and modified copy, removed staging directory'
