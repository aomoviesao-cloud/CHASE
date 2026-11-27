"""A page comparing the two checkpoint planners side by side: the classic one
(dplc_cli --set) and the search on the navmesh's cuts (dplc_cli --set2), for many nodes and
tiers, in the same frame.

usage:
  preview_posts.py <dplc_cli.exe> <data-dir> <out.html> [tiers=0,1,2] [node ...]
  (no nodes: every road node in chokes.json)
"""
import html
import json
import re
import subprocess
import sys


def run(cli, data, mode, node, tier):
    p = subprocess.run([cli, data, mode, node, str(tier)], capture_output=True, text=True)
    svg = re.sub(r"width='800' height='800'", "width='520' height='520'", p.stdout)
    svg = re.sub(r"<text[^>]*>.*?</text>", "", svg)
    return svg, p.stderr.strip()


def main():
    cli, data, out = sys.argv[1:4]
    tiers = [int(t) for t in (sys.argv[4] if len(sys.argv) > 4 else '0,1,2').split(',')]
    nodes = sys.argv[5:]
    if not nodes:
        text = open(f'{data}/chokes.json', encoding='utf-8').read()
        nodes = list(json.loads(text)['nodes'].keys())
    rows = []
    for node in nodes:
        for tier in tiers:
            old, old_log = run(cli, data, '--set', node, tier)
            new, new_log = run(cli, data, '--set2', node, tier)
            first = old_log.splitlines()[0] if old_log else ''
            summary = next((l.strip() for l in new_log.splitlines() if l.strip().startswith('new:')), '')
            rows.append(f"""<section><h2>{html.escape(node)} <small>tier {tier}</small></h2>
<p class=m><b>Classic:</b> {html.escape(first)}<br><b>Search:</b> {html.escape(summary)}</p>
<div class=pair><figure>{old}<figcaption>Classic (dplc_cli --set {node} {tier})</figcaption></figure>
<figure>{new}<figcaption>Search (dplc_cli --set2 {node} {tier}): red = the line closed, green ring = the gate</figcaption></figure></div></section>""")
            print(node, tier, summary[:100], file=sys.stderr)
    legend = ("grey = asphalt; green boxes = what stands there (world.bin); pink dashed = other people's yards; "
              "dark grey = block pieces (jersey), light grey = sandbags/barriers, red = watch posts, orange = fire, tan = tents, "
              "blue = bedrolls, yellow = flag; blue dots = men, brown dot = the Brahmin, black ring = the node's marker")
    with open(out, 'w', encoding='utf-8') as f:
        f.write(f"""<!doctype html><meta charset=utf-8><title>Checkpoints: classic vs search</title>
<style>body{{font:14px system-ui,sans-serif;background:#f4f2ec;color:#222;margin:24px;max-width:1120px}}
section{{margin:0 0 34px}}h2{{margin:0 0 4px;font-size:18px}}h2 small{{color:#777;font-weight:normal}}
.m{{margin:0 0 8px;color:#444;font-size:12px;line-height:1.5}}.pair{{display:flex;gap:16px;flex-wrap:wrap}}
figure{{margin:0;width:520px}}figcaption{{font-size:12px;color:#666;margin-top:4px}}
svg{{border:1px solid #ccc;background:#fff;max-width:100%;height:auto}}</style>
<h1>Checkpoints: classic planner vs search on the navmesh's cuts</h1>
<p>Same frame (3200 x 3200 game units round the post's road spot). Offline: Fallout4.esm via world.bin, chokes.json, style.json. Nothing here is in game.</p>
<p class=m>{html.escape(legend)}</p>
{''.join(rows)}""")


if __name__ == '__main__':
    main()
