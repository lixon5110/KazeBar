"""Verify both editions without relying on macOS, a browser or a network."""
import base64
import hashlib
from html.parser import HTMLParser
from pathlib import Path
import re
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'Tools'))
from bundle import bundle  # noqa: E402
from localization import LANGUAGES, catalog, metadata, native_header  # noqa: E402


class Controls(HTMLParser):
    """The two panels must expose exactly the same commands and values."""

    def __init__(self, html):
        super().__init__()
        self.items = []
        self.feed(html)
        self.close()

    def handle_starttag(self, tag, attrs):
        controls = [(key, value) for key, value in attrs
                    if key in ('id', 'role', 'name', 'type', 'value', 'for', 'hidden', 'disabled')
                    or key.startswith('data-')]
        self.items.append((tag, controls))


def fields(value):
    return sorted(re.findall(r'\{\d+\}', value))


def specs(value):
    return re.findall(r'%(?:%|[0-9]*l?[du@])', value)


def check_keys():
    template = (ROOT / 'Panel/index.html').read_text(encoding='utf-8')
    js = '\n'.join(p.read_text(encoding='utf-8') for p in (ROOT / 'Panel').glob('*.js'))
    objc = '\n'.join(p.read_text(encoding='utf-8') for p in (ROOT / 'Native').glob('*.m'))
    keys = {
        'panel': set(re.findall(r'\{\{(\w+)\}\}', template)) | set(re.findall(r'\btxt\.(\w+)', js)),
        'native': set(re.findall(r'\bKZL\((\w+)\)', objc))
    }
    en, zh = catalog('en'), catalog('zh-Hans')
    for group, expected in keys.items():
        for lang, data in [('en', en), ('zh-Hans', zh)]:
            assert set(data[group]) == expected, (lang, group, expected ^ set(data[group]))
        for key in expected:
            a, b = en[group][key], zh[group][key]
            assert not re.search(r'[\u3400-\u9fff]', a), (group, key)
            if group == 'panel':
                # Numbered panel arguments can be reordered by the translator.
                assert fields(a) == fields(b), (key, a, b)
            else:
                assert specs(a) == specs(b) and len(specs(a)) == a.count('%') == b.count('%'), (key, a, b)
    print('PASS translations:', len(keys['panel']), 'panel keys,', len(keys['native']),
          'native keys, exact coverage and matching arguments')


def check_edition(language):
    html = bundle(language)
    assert f'<html lang="{language}">' in html
    assert not re.search(r'__[A-Z_]+__|\{\{\w+\}\}', html)
    assert bool(re.search(r'[\u3400-\u9fff]', html)) == (language == 'zh-Hans')
    assert html.count('<script') == html.count('</script>') == 1
    script = html.split('<script>')[1].split('</script>')[0]
    digest = base64.b64encode(hashlib.sha256(script.encode('utf-8')).digest()).decode('ascii')
    assert f"default-src 'none'; style-src 'unsafe-inline'; script-src 'sha256-{digest}';" in html
    assert html == bundle(language)
    header = native_header(language)
    assert header.count('#define KZ_TEXT_') == len(catalog(language)['native'])
    assert f'#define KAZE_ENGLISH {int(language == "en")}\n' in header
    info = metadata(language)
    assert info.pop('CFBundleDevelopmentRegion') == language
    assert info.pop('CFBundleLocalizations') == [language]
    assert info['CFBundleIdentifier'] == 'io.github.lixon5110.KazeBar'
    assert info['LSUIElement'] and not any(k.endswith('UsageDescription') for k in info)
    prefix = 'Install-en-' if language == 'en' else 'Install-'
    for arch in ('arm64', 'x86_64'):
        for scale, suffix in [(1, ''), (2, '@2x')]:
            png = (ROOT / 'Resources' / f'{prefix}{arch}{suffix}.png').read_bytes()
            assert png[:8] == b'\x89PNG\r\n\x1a\n'
            assert struct.unpack('>II', png[16:24]) == (560 * scale, 330 * scale)
    print('PASS', language, 'fixed language, script hash, metadata and Finder backgrounds')
    return Controls(html).items, info


if __name__ == '__main__':
    check_keys()
    assert LANGUAGES == ('en', 'zh-Hans')
    assert check_edition('en') == check_edition('zh-Hans')
    assert bundle() == bundle('en')
    for loader in (catalog, metadata, bundle, native_header):
        try:
            loader('unsupported')
        except ValueError:
            continue
        raise AssertionError('Unexpected language fallback')
    print('PASS matching controls, values, identity and permissions, no silent locale fallback')
