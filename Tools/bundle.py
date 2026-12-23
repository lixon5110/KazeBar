"""Compile the offline panel. Only the bundled script's SHA-256 is allowed by CSP."""
import base64
import hashlib
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]

def bundle():
    template = (ROOT / "Panel/index.html").read_text()
    js = (ROOT / "Panel/app.js").read_text()
    for module in ('controls','curve','history','settings','preview'):
        js = js.replace('// @'+module, (ROOT / ('Panel/'+module+'.js')).read_text())
    css = (ROOT / "Panel/style.css").read_text()
    mark = (ROOT / "Resources/Mark.svg").read_text().replace('#127769', 'currentColor')
    digest = base64.b64encode(hashlib.sha256(js.encode()).digest()).decode()
    return (template.replace('__SCRIPT__', js).replace('__STYLE__', css)
            .replace('__MARK__', mark).replace('__MARK_EMPTY__', mark.replace('fin','emptyFin'))
            .replace('__HASH__', digest))

if __name__ == "__main__":
    out = pathlib.Path(sys.argv[1])
    out.parent.mkdir(parents=True,exist_ok=True)
    out.write_text(bundle())
