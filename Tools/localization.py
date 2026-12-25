"""Build exactly one language into the app, independent of macOS preferences."""
import argparse
from pathlib import Path
import json
import plistlib
import re

ROOT = Path(__file__).resolve().parents[1]
LANGUAGES = ('en', 'zh-Hans')


def _unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate localization key {key}")
        result[key] = value
    return result


def catalog(language):
    if language not in LANGUAGES:
        raise ValueError(f"Unsupported language {language}")
    path = ROOT / "Resources/Localizations" / (language + ".json")
    data = json.loads(path.read_text(encoding='utf-8'), object_pairs_hook=_unique)
    if set(data) != {'panel', 'native'}:
        raise ValueError(f"Invalid language file {path}")
    for table in data.values():
        for key, value in table.items():
            if (not re.fullmatch('[a-z][a-zA-Z0-9]*', key) or
                    not isinstance(value, str) or not value.strip() or '\0' in value):
                raise ValueError(f"Invalid translation {path.name} {key}")
    return data


def metadata(language):
    if language not in LANGUAGES:
        raise ValueError(f"Unsupported language {language}")
    info = plistlib.loads((ROOT / 'Resources/Info.plist').read_bytes())
    info['CFBundleDevelopmentRegion'] = language
    info['CFBundleLocalizations'] = [language]
    return info


def native_header(language):
    # Literal NSStrings let Clang check all format specifiers. Do not look up
    # translations at runtime or use localized labels as protocol values.
    lines = ['#pragma once', '#define KZL(key) KZ_TEXT_##key',
             f'#define KAZE_ENGLISH {int(language == "en")}']
    for key, value in catalog(language)['native'].items():
        literal = json.dumps(value, ensure_ascii=False)
        lines.append(f'#define KZ_TEXT_{key} @{literal}')
    return '\n'.join(lines) + '\n'


if __name__ == '__main__':
    cli = argparse.ArgumentParser()
    cli.add_argument('language', choices=LANGUAGES)
    cli.add_argument('build', type=Path)
    args = cli.parse_args()
    (args.build / 'KazeStrings.h').write_text(native_header(args.language), encoding='utf-8')
    (args.build / 'KazeBar.app/Contents/Info.plist').write_bytes(plistlib.dumps(metadata(args.language)))
