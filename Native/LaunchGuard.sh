# Compiled into KazeBar. The application path may be user-writable, even
# while the system password sheet is open. Only execute a privately staged
# copy that matches the signed binary pinned at build time.
set -eu
umask 077
[ "$#" -eq 5 ] && [ -f "$1" ] && [ ! -L "$1" ] || exit 64
box=$(/usr/bin/mktemp -d /tmp/KazeBar.guard.XXXXXXXXXXXX)
guard="$box/KazeGuard"
trap '/bin/rm -f "$guard"; /bin/rmdir "$box"' EXIT
/bin/cp -P "$1" "$guard"
[ -f "$guard" ] && [ ! -L "$guard" ] || exit 65
digest=$(/usr/bin/shasum -a 256 < "$guard")
[ "${digest%% *}" = "$5" ] || exit 66
/bin/chmod 700 "$guard"
"$guard" "$2" "$3" "$4"
