#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
arch="${1:-$(uname -m)}"
case "$arch" in
    arm64) label='Apple-Silicon-arm64' ;;
    x86_64) label='Intel-x86_64' ;;
    *) echo "Expected arm64 or x86_64" >&2; exit 2 ;;
esac
language="${2:-en}"
case "$language" in
    en) edition='English' ;;
    zh-Hans) edition='Chinese' ;;
    *) echo "Expected en or zh-Hans" >&2; exit 2 ;;
esac
root="$PWD/.build/$arch/$language"
app="$root/KazeBar.app"
test "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleDevelopmentRegion' "$app/Contents/Info.plist")" = "$language"
version=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$app/Contents/Info.plist")
mkdir -p dist
dmg="$PWD/dist/KazeBar-$version-$edition-$label.dmg"
python3 -m dmgbuild -s Tools/dmg_settings.py -Dapp="$app" -Darch="$arch" -Dlanguage="$language" "KazeBar $edition $label" "$dmg"
hdiutil verify "$dmg"
mount=$(mktemp -d "$root/mounted.XXXXXXXX")
hdiutil attach "$dmg" -readonly -nobrowse -mountpoint "$mount"
trap 'hdiutil detach "$mount"' EXIT
test "$(readlink "$mount/Applications")" = '/Applications'
test -s "$mount/.DS_Store"
test -x "$mount/KazeBar.app/Contents/MacOS/KazeGuard"
codesign --verify --deep --strict --verbose=2 "$mount/KazeBar.app"
python3 Tests/BundleTests.py "$mount/KazeBar.app" "$language"
for exe in KazeBar KazeGuard; do
    file "$mount/KazeBar.app/Contents/MacOS/$exe"
    test "$(lipo -archs "$mount/KazeBar.app/Contents/MacOS/$exe")" = "$arch"
    cmp "$mount/KazeBar.app/Contents/MacOS/$exe" "$app/Contents/MacOS/$exe"
done
if [[ "${KAZE_LAUNCH_TEST:-0}" == 1 && "$arch" == "$(uname -m)" ]]; then
    # Run the actual mounted GUI without requesting control or touching fan keys.
    python3 - "$mount/KazeBar.app/Contents/MacOS/KazeBar" <<'PYLAUNCH'
import subprocess, sys
with subprocess.Popen([sys.argv[1]]) as app:
    try:
        code = app.wait(timeout=5)
        raise SystemExit(f"Mounted app exited during launch ({code})")
    except subprocess.TimeoutExpired:
        app.terminate()
        app.wait(timeout=10)
        print("PASS mounted KazeBar launch in monitoring mode")
PYLAUNCH
fi
shasum -a 256 "$dmg"
