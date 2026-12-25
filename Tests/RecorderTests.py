"""Check the optional hardware recorder with fake commands and zero SMC access."""
from pathlib import Path
import os
import subprocess
import tempfile

RECORDER = Path(__file__).resolve().parents[1] / 'Tools' / 'record-hardware.sh'


def executable(path, commands):
    path.write_text('#!/bin/sh\nset -eu\n' + commands + '\n')
    path.chmod(0o700)


def sample(arch='arm64', count=1, status='ok', temperature=50, thermal=0):
    return f'KazeBar {arch} | {status} | fans {count} | peak {temperature} C | thermal {thermal}'


def check(root):
    app = root / "User's test/KazeBar.app"
    executable(root / 'uname', 'if [ "$1" = -s ]; then echo Darwin; else echo arm64; fi')
    executable(root / 'sysctl', 'echo SimulatedMac')
    executable(root / 'sw_vers', 'echo 15.0')
    executable(root / 'date', 'echo 2026-01-01T00:00:00Z')
    executable(root / 'sleep', '[ "$1" = 1 ]')
    binary = app / 'Contents' / 'MacOS' / 'KazeBar'
    binary.parent.mkdir(parents=True)
    executable(binary, """
[ "$#" = 1 ] && [ "$1" = --diagnose ] || exit 99
if [ ! -f "$FLAG" ]; then
    echo started > "$FLAG"
    printf 'Bundled helper integrity OK\\n%s\\n' "$FIRST"
    exit "$CODE"
fi
printf 'Bundled helper integrity OK\\n%s\\n' "$NEXT"
exit "$NEXT_CODE"
""")

    def run(n, first, later='', code=0, later_code=0):
        flag = root / 'sampled'
        if flag.exists():
            flag.unlink()
        env = dict(os.environ, PATH=str(root) + os.pathsep + os.environ['PATH'],
                   FIRST=first, NEXT=later, FLAG=str(flag), CODE=str(code), NEXT_CODE=str(later_code))
        return subprocess.run(['bash', str(RECORDER), str(n), str(app)], env=env,
                              text=True, capture_output=True, timeout=35)

    for n, arch in ((1, 'arm64'), (2, 'x86_64')):
        auto = sample(arch, n)
        active = sample(arch, n, 'inUse', 84, 1)
        result = run(n, auto, active)
        assert result.returncode == 0 and result.stdout.count(active) == 120, result.stderr
        assert run(n, active).returncode == 2
        assert run(n, sample(arch, 3-n)).returncode == 2
        high = sample(arch, n, 'inUse', 101, 2)
        result = run(n, sample(arch, n, 'ok', 91, 1), high)
        assert result.returncode == 0 and result.stdout.count(high) == 120, result.stderr
        for bad in (sample(arch, n, 'inUse', 128), sample(arch, n, 'inUse', 0),
                    sample(arch, n, 'inUse', 50, 3), sample(arch, n, 'hot', 90),
                    sample(arch, n, 'sensor', -1), sample(arch, 3-n), 'broken sample'):
            result = run(n, auto, bad)
            assert result.returncode == 1 and bad in result.stdout and 'Stop' in result.stderr
    for code, problem in [(2, 'AppleSMC unavailable'), (3, 'Bundled helper integrity check failed')]:
        result = run(1, problem, code=code)
        assert result.returncode == code and problem in result.stderr
    assert run(1, sample(), 'offline', later_code=2).returncode == 1
    assert run(3, sample(count=3)).returncode == 2


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='KazeBarRecords.') as directory:
        check(Path(directory))
    print('PASS read-only recorder: 480 samples, 91-101 C boosts, busy, critical, changed hardware, malformed data and diagnostic failures')
