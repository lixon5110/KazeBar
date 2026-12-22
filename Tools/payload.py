"""Embed the panel in the executable instead of loading a mutable web folder."""
from bundle import bundle
from pathlib import Path
import sys

data = bundle().encode("utf-8")
out = Path(sys.argv[1])
out.parent.mkdir(exist_ok=True, parents=True)
lines = [",".join(str(v) for v in data[i:i+24]) for i in range(0,len(data),24)]
out.write_text("static const unsigned char kz_panel[]={\n"+",\n".join(lines)+"\n};\n")
