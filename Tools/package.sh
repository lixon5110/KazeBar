#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
arch="${1:-$(uname -m)}"
case "$arch" in
    arm64) label='Apple-Silicon-arm64' ;;
    x86_64) label='Intel-x86_64' ;;
    *) echo "Expected arm64 or x86_64" >&2; exit 2 ;;
esac
app="$PWD/.build/$arch/KazeBar.app"
version=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$app/Contents/Info.plist")
mkdir -p dist
dmg="$PWD/dist/KazeBar-$version-$label.dmg"
python3 -m dmgbuild -s Tools/dmg_settings.py -Dapp="$app" -Darch="$arch" "KazeBar $label" "$dmg"
hdiutil verify "$dmg"
mount=$(mktemp -d "$PWD/.build/$arch/mounted.XXXXXXXX")
hdiutil attach "$dmg" -readonly -nobrowse -mountpoint "$mount"
trap 'hdiutil detach "$mount"' EXIT
test "$(readlink "$mount/Applications")" = '/Applications'
test -s "$mount/.DS_Store"
test -x "$mount/KazeBar.app/Contents/MacOS/KazeGuard"
codesign --verify --deep --strict --verbose=2 "$mount/KazeBar.app"
for exe in KazeBar KazeGuard; do
    file "$mount/KazeBar.app/Contents/MacOS/$exe"
    test "$(lipo -archs "$mount/KazeBar.app/Contents/MacOS/$exe")" = "$arch"
    cmp "$mount/KazeBar.app/Contents/MacOS/$exe" "$app/Contents/MacOS/$exe"
done
shasum -a 256 "$dmg"
