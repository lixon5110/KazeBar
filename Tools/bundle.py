"""Compile a self-contained panel and pin the localized script in its CSP."""
import argparse
import base64
import hashlib
import html
import json
import pathlib
import re

from localization import ROOT, LANGUAGES, catalog


def bundle(language='en'):
    strings = catalog(language)['panel']
    template = (ROOT / 'Panel/index.html').read_text(encoding='utf-8')
    template = template.replace('__LANG__', language)
    template = re.sub(r'\{\{(\w+)\}\}', lambda m: html.escape(strings[m[1]]), template)
    js = (ROOT / 'Panel/app.js').read_text(encoding='utf-8')
    for module in ('controls', 'curve', 'history', 'settings', 'preview'):
        js = js.replace('// @'+module, (ROOT / ('Panel/'+module+'.js')).read_text(encoding='utf-8'))
    keys = sorted(set(re.findall(r'\btxt\.(\w+)', js)))
    literals = json.dumps({name: strings[name] for name in keys}, ensure_ascii=False, separators=(',', ':'))
    # Keep translations as data, even if a label contains an HTML closing tag.
    js = js.replace('__STRINGS__', literals.replace('<', r'\u003c'))
    css = (ROOT / 'Panel/style.css').read_text(encoding='utf-8')
    mark = (ROOT / 'Resources/Mark.svg').read_text(encoding='utf-8').replace('#127769', 'currentColor')
    digest = base64.b64encode(hashlib.sha256(js.encode()).digest()).decode()
    return (template.replace('__STYLE__', css).replace('__HASH__', digest)
            .replace('__MARK__', mark).replace('__MARK_EMPTY__', mark.replace('fin','emptyFin'))
            .replace('__SCRIPT__', js))


if __name__ == '__main__':
    cli = argparse.ArgumentParser()
    cli.add_argument('out', type=pathlib.Path)
    cli.add_argument('language', nargs='?', choices=LANGUAGES, default='en')
    args = cli.parse_args()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(bundle(args.language), encoding='utf-8')
