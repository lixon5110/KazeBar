"""Rebuild the committed SVG-based ICNS and Finder backgrounds.
Requires CairoSVG and a CJK sans font. macOS builds use the committed files.
"""
from pathlib import Path
import struct
import cairosvg

root = Path(__file__).resolve().parents[1]
res = root / 'Resources'
def chunk(kind, data):
    return kind.encode('ascii') + struct.pack('>I',len(data)+8) + data

contents = b''
for name, size in [('icp4',16),('icp5',32),('icp6',64),('ic07',128),('ic08',256),
                   ('ic09',512),('ic10',1024),('ic11',32),('ic12',64),('ic13',256),('ic14',512)]:
    png = cairosvg.svg2png(url=str(res/'Icon.svg'),output_width=size,output_height=size)
    contents += chunk(name,png)
    if size == 256:
        (root/'docs/icon.png').write_bytes(png)
(res / 'KazeBar.icns').write_bytes(chunk('icns',contents))
for kind, version in [('arm64', 'Apple 芯片版'), ('x86_64', 'Intel 版'),
                      ('en-arm64', 'Apple silicon'), ('en-x86_64', 'Intel')]:
    english = kind.startswith('en-')
    title = 'Install KazeBar' if english else '安装 KazeBar'
    instruction = 'Drag KazeBar to the Applications folder.' if english else '把左侧的应用拖到右侧的“应用程序”文件夹'
    requirement = 'macOS 13 or later' if english else 'macOS 13 或更高版本'
    bg = f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 560 330">
    <rect width="560" height="330" fill="#F6F8F7"/>
    <g font-family="Noto Sans CJK SC, PingFang SC, sans-serif" text-anchor="middle">
    <text x="280" y="50" fill="#19231F" font-size="21" font-weight="bold">{title}</text>
    <text x="280" y="81" fill="#52615B" font-size="14">{instruction}</text>
    <path d="M246 174H314m-16-16 16 16-16 16" stroke="#14786A" stroke-width="3.5"
      fill="none" stroke-linecap="round" stroke-linejoin="round"/>
    <text x="280" y="297" font-size="13" fill="#52615B">{version} · {requirement}</text>
    </g></svg>"""
    for scale in (1,2):
        suffix='' if scale==1 else '@2x'
        (res/f'Install-{kind}{suffix}.png').write_bytes(cairosvg.svg2png(
            bytestring=bg.encode(),output_width=560*scale,output_height=330*scale))
