"""Check what the user gets on the mounted image, including the exact GUI payload."""
import hashlib
import plistlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
from bundle import bundle  # noqa: E402
from localization import metadata, LANGUAGES, catalog  # noqa: E402

def require(ok, message):
    if not ok:
        raise SystemExit(message)

contents = Path(sys.argv[1]) / "Contents"
info = plistlib.loads((contents / 'Info.plist').read_bytes())
language = sys.argv[2]
require(info == metadata(language), 'Stale or mismatched bundle metadata')
require(info['LSUIElement'] is True, 'Accessory activation policy missing')
require(info['LSMinimumSystemVersion'] == '13.0', 'Unexpected minimum macOS release')
require(not any(key.endswith('UsageDescription') for key in info), 'Review the added permission')
exe = contents / 'MacOS'
require({p.name for p in exe.iterdir()} == {'KazeBar', 'KazeGuard'}, 'Unexpected executable')
gui = (exe / 'KazeBar').read_bytes()
guard = (exe / 'KazeGuard').read_bytes()
lock = b'/private/var/run/io.github.lixon5110.KazeBar.lock'
require(lock in guard and lock not in gui, 'Missing or misplaced exclusive guard lock')
require(hashlib.sha256(guard).digest() in gui, 'Helper digest mismatch')
require(bundle(language).encode('utf-8') in gui, 'Wrong panel')
for lang in LANGUAGES:
    native = catalog(lang)['native']
    for key in ('openPanel', 'restoreWarning', 'presetGaming', 'reportFan', 'replaceQuestion'):
        text = native[key]
        embedded = text.encode('utf-8') in gui or text.encode('utf-16le') in gui
        require(embedded == (lang == language), f'Unexpected native text {lang} {key}')
print('PASS fixed language:', language, 'metadata, embedded panel, menus, alerts, presets and report')
require((ROOT / 'Native/LaunchGuard.sh').read_bytes() in gui, 'Wrong helper launcher')
require(b'with administrator privileges' in gui, 'Missing system authorization')
require(b'KAZE_SCREEN_DIR' not in gui and b'Test Helper' not in gui, 'Found the smoke harness')
require((contents / 'Resources/KazeBar.icns').read_bytes() == (ROOT / 'Resources/KazeBar.icns').read_bytes(),
        'Wrong application icon')
print('PASS distribution: menu-only bundle, permissions, signed helper hash, real panel, launcher and icon')
