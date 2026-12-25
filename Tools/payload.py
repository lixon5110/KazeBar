"""Embed the fixed local panel, helper launcher and expected helper hash."""
from bundle import bundle, ROOT
from pathlib import Path
import hashlib
import plistlib
import sys

def byte_array(name, data):
    lines = [",".join(str(v) for v in data[i:i+24]) for i in range(0, len(data), 24)]
    return "static const unsigned char " + name + "[]={\n" + ",\n".join(lines) + "\n};\n"

out = Path(sys.argv[1])
out.parent.mkdir(exist_ok=True, parents=True)
guard = Path(sys.argv[2]).read_bytes()
version = plistlib.loads((ROOT / 'Resources/Info.plist').read_bytes())['CFBundleShortVersionString']
out.write_text(byte_array('kz_panel', bundle(sys.argv[3]).encode('utf-8')) +
               byte_array('kz_launch', (ROOT / 'Native/LaunchGuard.sh').read_bytes()) +
               byte_array('kz_guard_digest', hashlib.sha256(guard).digest()) +
               '#define KZ_VERSION @"' + version + '"\n')
