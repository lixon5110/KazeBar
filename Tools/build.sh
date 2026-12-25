#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
arch="${1:-$(uname -m)}"
case "$arch" in
    arm64|x86_64) ;;
    *) echo "Expected arm64 or x86_64" >&2; exit 2 ;;
esac
language="${2:-en}"
case "$language" in
    en|zh-Hans) ;;
    *) echo "Expected en or zh-Hans" >&2; exit 2 ;;
esac
root="$PWD/.build/$arch/$language"
app="$root/KazeBar.app"
bin="$app/Contents/MacOS"
mkdir -p "$bin" "$app/Contents/Resources"
python3 Tools/localization.py "$language" "$root"
cp Resources/KazeBar.icns "$app/Contents/Resources/"
flags=(-arch "$arch" -mmacosx-version-min=13.0 -fobjc-arc -fblocks -std=gnu11 -O2
       -Wall -Wextra -Werror -Wno-deprecated-declarations '-Wl,-dead_strip' -I Core -I Native -I "$root")
common=(Native/Hardware.m Native/Channel.c Core/Fan.c Core/Session.c Core/Policy.c Core/SMC.c
        -framework IOKit -framework Foundation)
gui=(Native/App.m Native/Metrics.m Native/Preferences.m Native/Profiles.m Native/ProfileFiles.m Native/Shortcuts.m Core/Features.c -framework Carbon -framework ServiceManagement -framework Cocoa -framework QuartzCore -framework WebKit -framework UniformTypeIdentifiers)
xcrun clang "${flags[@]}" -DKAZE_GUARD Native/Guard.m Native/GuardLock.c "${common[@]}" -o "$bin/KazeGuard"
chmod 755 "$bin/KazeGuard"
codesign --force --sign - --timestamp=none --identifier io.github.lixon5110.KazeBar.guard "$bin/KazeGuard"
python3 Tools/payload.py "$root/PanelPayload.h" "$bin/KazeGuard" "$language"
xcrun clang "${flags[@]}" "${gui[@]}" "${common[@]}" -o "$bin/KazeBar"
chmod 755 "$bin/KazeBar"
codesign --force --sign - --timestamp=none "$app"
codesign --verify --deep --strict --verbose=2 "$app"
plutil -lint "$app/Contents/Info.plist"
for exe in "$bin/KazeBar" "$bin/KazeGuard"; do
    test "$(lipo -archs "$exe")" = "$arch"
    file "$exe"
done
if [[ "${KAZE_TEST_GUI:-0}" == 1 ]]; then
    test "$arch" = "$(uname -m)"
    mkdir -p "$root/screens" "$root/tests"
    bash Tests/GuardIntegrity.sh
    xcrun clang "${flags[@]}" Tests/FocusPeer.m -framework Cocoa -o "$root/FocusPeer"
    codesign --force --sign - --timestamp=none "$root/FocusPeer"
    # Run normal and 91 C sessions on each layout. No test helper links IOKit.
    for scenario in 1:0 2:0 1:1 2:1; do
        count="${scenario%:*}"
        hot="${scenario#*:}"
        echo "Testing $count simulated fans on $arch in $language (hot=$hot)"
        xcrun clang "${flags[@]}" -DKAZE_GUARD -DKAZE_TEST_FANS="$count" -DKAZE_TEST_HOT="$hot" Tests/MacGuard.c Native/Channel.c Core/Fan.c Core/Session.c Core/Policy.c -o "$root/Test Helper's Guard"
        codesign --force --sign - --timestamp=none "$root/Test Helper's Guard"
        python3 Tools/payload.py "$root/tests/PanelPayload.h" "$root/Test Helper's Guard" "$language"
        xcrun clang -I "$root/tests" "${flags[@]}" -DKAZE_SMOKE -DKAZE_TEST_FANS="$count" -DKAZE_TEST_HOT="$hot" "${gui[@]}" "${common[@]}" -o "$root/TestPanel"
        codesign --force --sign - --timestamp=none "$root/TestPanel"
        KAZE_SCREEN_DIR="$root/screens" python3 -c 'import subprocess,sys;subprocess.run([sys.argv[1]],timeout=120,check=True)' "$root/TestPanel"
        osacompile -o "$root/checked-$count-$hot.scpt" "$root/auth.applescript"
    done
    "$bin/KazeBar" --diagnose || test "$?" -eq 2
fi
printf 'Built %s\n' "$app"
