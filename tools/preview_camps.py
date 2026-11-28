"""A page comparing held-sector camps before and after the camp's brief (camp_mind.hpp):
dplc_cli --camp with DPLC_NOMIND=1 (as before: beds in a ring facing the fire) and without
(the place read first: its lore, the walls round it, the war; Bethesda's own camp numbers
from camp_style.json). Each row shows the brief's reasons.

usage:
  preview_camps.py <dplc_cli.exe> <data-dir> <out.html> <zone[:men]> [zone[:men] ...]
"""
import html
import os
import re
import subprocess
import sys


def run(cli, data, zone, men, old):
    env = dict(os.environ)
    env['DPLC_ZOOM'] = '1'  # framed on the camp's middle
    if old:
        env['DPLC_NOMIND'] = '1'
    else:
        env.pop('DPLC_NOMIND', None)
    p = subprocess.run([cli, data, '--camp', zone, str(men)], capture_output=True, text=True, env=env)
    return p.stdout, p.stderr.strip()


def main():
    cli, data, out = sys.argv[1:4]
    rows = []
    for arg in sys.argv[4:]:
        zone, _, men = arg.partition(':')
        men = int(men) if men else 9
        cells = []
        for old in (True, False):
            svg, log = run(cli, data, zone, men, old)
            svg = re.sub(r"width='900' height='900'", "width='540' height='540'", svg)
            cells.append((svg, log))
        brief = [l for l in cells[1][1].splitlines() if not l.startswith(zone + ':')]
        rows.append(f"""<section><h2>{html.escape(zone)} ({men} men)</h2>
<pre>{html.escape(chr(10).join(brief))}</pre>
<div class=pair><figure>{cells[0][0]}<figcaption>Before: {html.escape(cells[0][1].splitlines()[-1] if cells[0][1] else '')}</figcaption></figure>
<figure>{cells[1][0]}<figcaption>After: {html.escape(cells[1][1].splitlines()[-1] if cells[1][1] else '')}</figcaption></figure></div></section>""")
        print(zone, (brief[0] if brief else '(no brief: a hero layout)'), file=sys.stderr)
    with open(out, 'w', encoding='utf-8') as f:
        f.write(f"""<!doctype html><meta charset=utf-8><title>Camps: before vs the camp's brief</title>
<style>body{{font:14px system-ui,sans-serif;background:#f4f2ec;color:#222;margin:24px;max-width:1160px}}
section{{margin:0 0 34px}}h2{{margin:0 0 4px;font-size:18px}}pre{{margin:0 0 8px;color:#333;font-size:12px;white-space:pre-wrap;background:#fff;padding:8px;border:1px solid #ddd}}
.pair{{display:flex;gap:16px;flex-wrap:wrap}}figure{{margin:0;width:540px}}figcaption{{font-size:12px;color:#666;margin-top:4px}}
svg{{border:1px solid #ccc;background:#fff;max-width:100%;height:auto}}</style>
<h1>Camps: before vs the camp's brief</h1>
<p>Offline (dplc_cli, world.bin), nothing here is in game. Left: as before. Right: the place read first
(its lore, the walls round the camp's middle, the war), beds and fire laid the way Bethesda's own camps are
(camp_style.json from Fallout4.esm). In the offline tool every sector has a front and nothing is held long,
so most read "dug in"; in game a safe or long-held place reads "settled".</p>
{''.join(rows)}""")


if __name__ == '__main__':
    main()
