"""A page comparing held-sector camps before and after the site features (features.json):
dplc_cli --camp with DPLC_NOFEAT=1 (as before) and without (the camp's back to a real wall,
off the streets, banners on real walls, a wreck's deck to stand on), framed on each camp.

usage:
  preview_camps.py <dplc_cli.exe> <data-dir> <out.html> <zone> [zone ...]
"""
import html
import os
import re
import subprocess
import sys


def run(cli, data, zone, old):
    env = dict(os.environ)
    if old:
        env['DPLC_NOFEAT'] = '1'
    else:
        env.pop('DPLC_NOFEAT', None)
    p = subprocess.run([cli, data, '--camp', zone, '9'], capture_output=True, text=True, env=env)
    svg = p.stdout
    m = re.search(r'core (-?\d+) (-?\d+)', p.stderr)
    c = re.search(r"viewBox='(-?\d+) (-?\d+) (\d+) (\d+)'", svg)
    if m and c:
        # frame on the camp: 2400 round its middle (the svg is centred on the sector's point)
        return svg, p.stderr.strip(), (int(m.group(1)), int(m.group(2)))
    return svg, p.stderr.strip(), None


def main():
    cli, data, out = sys.argv[1:4]
    zones = sys.argv[4:]
    rows = []
    for z in zones:
        cells = []
        for old in (True, False):
            svg, log, core = run(cli, data, z, old)
            svg = re.sub(r"width='900' height='900'", "width='520' height='520'", svg)
            cells.append((svg, log, core))
        # both framed on the new camp's middle relative to the sector's point
        rows.append(f"""<section><h2>{html.escape(z)}</h2>
<p class=m><b>Before:</b> {html.escape(cells[0][1])}<br><b>After:</b> {html.escape(cells[1][1])}</p>
<div class=pair><figure>{cells[0][0]}<figcaption>Before (no site features)</figcaption></figure>
<figure>{cells[1][0]}<figcaption>After: walls by material (brown wood/junk, red brick, grey concrete/metal), pale streets, cyan decks</figcaption></figure></div></section>""")
        print(z, cells[1][1][:120], file=sys.stderr)
    with open(out, 'w', encoding='utf-8') as f:
        f.write(f"""<!doctype html><meta charset=utf-8><title>Held camps: before vs after</title>
<style>body{{font:14px system-ui,sans-serif;background:#f4f2ec;color:#222;margin:24px;max-width:1120px}}
section{{margin:0 0 34px}}h2{{margin:0 0 4px;font-size:18px}}.m{{margin:0 0 8px;color:#444;font-size:12px}}
.pair{{display:flex;gap:16px;flex-wrap:wrap}}figure{{margin:0;width:520px}}figcaption{{font-size:12px;color:#666;margin-top:4px}}
svg{{border:1px solid #ccc;background:#fff;max-width:100%;height:auto}}</style>
<h1>Held camps: before vs after (site features)</h1>
<p>The whole sector round its point; the dashed circle is how far the camp may stand. Offline, nothing here is in game.</p>
{''.join(rows)}""")


if __name__ == '__main__':
    main()
