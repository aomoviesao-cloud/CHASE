"""PLACEHOLDER War Map images, drawn by code (owner's OK, 2026-11-11), until the
artist's real ones arrive (docs/art/WAR_MAP_ART_BRIEF.md). Same file names and sizes
as the brief, so the artist's PNGs simply replace these files. Simple military-map
symbols, no text. The base map is the road network from data/DPLC/roads.json.

usage: python tools/art/placeholders.py   ->  art/placeholder/*.png
"""
import json, math, os, re, sys

from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'art', 'placeholder')

COL = {
    'minutemen': (52, 98, 178), 'gunners': (128, 122, 64), 'raiders': (156, 64, 40),
    'supermutants': (150, 168, 52), 'ghouls': (104, 124, 96), 'mirelurks': (40, 132, 132),
    'deathclaws': (52, 40, 32), 'forged': (222, 120, 30), 'brotherhood': (110, 116, 122),
    'institute': (210, 236, 240),
}
INK = (34, 30, 26, 255)
WHITE = (236, 236, 236, 255)
GREY = (176, 176, 176, 255)
RED = (190, 40, 30, 255)


def canvas(w, h=None):
    h = h or w
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    return img, ImageDraw.Draw(img)


def save(img, name):
    img.save(os.path.join(OUT, name))


def badge(name, inner):
    img, d = canvas(256)
    c = COL[name] + (255,)
    d.ellipse([26, 26, 230, 230], fill=c, outline=INK, width=8)
    inner(d)
    save(img, f'faction_{name}.png')


def star(d, cx, cy, r, fill, points=5):
    pts = []
    for i in range(points * 2):
        a = math.pi / points * i - math.pi / 2
        rr = r if i % 2 == 0 else r * 0.45
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    d.polygon(pts, fill=fill, outline=INK)


def factions():
    badge('minutemen', lambda d: star(d, 128, 132, 70, WHITE))
    badge('gunners', lambda d: d.polygon([(128, 60), (196, 186), (60, 186)], fill=WHITE, outline=INK))
    badge('raiders', lambda d: (d.line([(72, 72), (184, 184)], fill=WHITE, width=22),
                                d.line([(184, 72), (72, 184)], fill=WHITE, width=22)))
    badge('supermutants', lambda d: d.rectangle([78, 78, 178, 178], fill=WHITE, outline=INK, width=4))
    badge('ghouls', lambda d: (d.ellipse([82, 70, 174, 162], fill=WHITE),
                               d.rectangle([100, 150, 156, 186], fill=WHITE),
                               d.ellipse([98, 98, 120, 120], fill=INK), d.ellipse([136, 98, 158, 120], fill=INK)))
    badge('mirelurks', lambda d: [d.arc([56, 70 + k * 34, 200, 130 + k * 34], 200, 340, fill=WHITE, width=14)
                                  for k in range(3)])
    badge('deathclaws', lambda d: [d.line([(80 + k * 32, 70), (100 + k * 32, 190)], fill=WHITE, width=14)
                                   for k in range(3)])
    badge('forged', lambda d: d.polygon([(128, 54), (176, 140), (150, 196), (106, 196), (80, 140)],
                                        fill=WHITE, outline=INK))
    badge('brotherhood', lambda d: (d.ellipse([70, 70, 186, 186], outline=WHITE, width=18),
                                    d.line([(60, 128), (196, 128)], fill=WHITE, width=12)))
    badge('institute', lambda d: d.polygon([(128 + 64 * math.cos(math.pi / 3 * i + math.pi / 6),
                                             128 + 64 * math.sin(math.pi / 3 * i + math.pi / 6)) for i in range(6)],
                                           fill=WHITE, outline=INK))


def tileable_noise(size, seed):
    import random
    rnd = random.Random(seed)
    small = Image.new('L', (size // 16, size // 16))
    small.putdata([rnd.randint(150, 255) for _ in range(small.width * small.height)])
    # tile 3x3 before blurring so the edges wrap
    big = Image.new('L', (small.width * 3, small.height * 3))
    for i in range(3):
        for j in range(3):
            big.paste(small, (i * small.width, j * small.height))
    big = big.resize((size * 3, size * 3), Image.BICUBIC).filter(ImageFilter.GaussianBlur(6))
    return big.crop((size, size, size * 2, size * 2))


def territory():
    noise = tileable_noise(512, 7)
    img = Image.merge('RGBA', (noise, noise, noise, Image.new('L', (512, 512), 110)))
    save(img, 'territory_texture.png')
    img, d = canvas(512)
    step = 32
    for k in range(-512, 1024, step):  # 45-degree lines; 512 / 32 = 16, so it wraps
        d.line([(k, 0), (k + 512, 512)], fill=WHITE, width=6)
    save(img, 'territory_hatch.png')
    img, d = canvas(512, 32)
    pts = [(x, 16 + 3 * math.sin(2 * math.pi * x / 128)) for x in range(0, 513, 4)]
    d.line(pts, fill=WHITE, width=5)
    save(img, 'border_segment.png')
    img, d = canvas(512, 64)
    d.line([(0, 40), (512, 40)], fill=WHITE, width=8)
    for x in range(0, 512, 32):
        d.polygon([(x + 4, 36), (x + 16, 14), (x + 28, 36)], fill=WHITE)
    save(img, 'frontline_segment.png')
    img, d = canvas(256)
    d.rectangle([28, 106, 170, 150], fill=WHITE)
    d.polygon([(160, 70), (232, 128), (160, 186)], fill=WHITE)
    save(img, 'arrow_attack.png')
    img, d = canvas(256)
    for x in range(28, 160, 36):
        d.rectangle([x, 112, x + 22, 144], fill=WHITE)
    d.polygon([(160, 80), (226, 128), (160, 176)], outline=WHITE, width=8)
    save(img, 'arrow_retreat.png')


def unit(name, fill, extra=None, diamond=False):
    img, d = canvas(128)
    if diamond:  # NATO-style hostile frame
        d.polygon([(64, 14), (114, 64), (64, 114), (14, 64)], fill=fill, outline=INK, width=5)
        d.line([(39, 39), (89, 89)], fill=INK, width=5)
        d.line([(89, 39), (39, 89)], fill=INK, width=5)
    else:  # NATO-style friendly infantry frame
        d.rectangle([16, 34, 112, 94], fill=fill, outline=INK, width=5)
        d.line([(16, 34), (112, 94)], fill=INK, width=5)
        d.line([(112, 34), (16, 94)], fill=INK, width=5)
    if extra:
        extra(d)
    save(img, name)


def units():
    blue = COL['minutemen'] + (255,)
    unit('army_ours.png', blue)
    unit('army_enemy.png', WHITE, diamond=True)

    def caravan(d, alarm=False):
        d.rectangle([20, 40, 108, 84], fill=(196, 170, 120, 255), outline=INK, width=5)
        d.ellipse([28, 80, 50, 102], fill=INK)
        d.ellipse([78, 80, 100, 102], fill=INK)
        if alarm:
            d.polygon([(64, 6), (90, 46), (38, 46)], fill=RED, outline=INK)
    for name, alarm in (('convoy.png', False), ('convoy_sos.png', True)):
        img, d = canvas(128)
        caravan(d, alarm)
        save(img, name)
    img, d = canvas(128)
    d.line([(24, 24), (104, 104)], fill=INK, width=12)
    d.line([(104, 24), (24, 104)], fill=INK, width=12)
    d.ellipse([48, 48, 80, 80], fill=RED)
    save(img, 'battle.png')
    for name, broken in (('battle_won.png', False), ('battle_lost.png', True)):
        img, d = canvas(128)
        if broken:
            d.line([(40, 112), (52, 64)], fill=INK, width=8)
            d.line([(58, 56), (70, 18)], fill=INK, width=8)
            d.polygon([(70, 18), (104, 30), (66, 44)], fill=GREY, outline=INK)
        else:
            d.line([(44, 112), (44, 16)], fill=INK, width=8)
            d.polygon([(48, 16), (104, 32), (48, 50)], fill=blue, outline=INK)
        save(img, name)


def house(d, fill):
    d.polygon([(64, 14), (112, 56), (16, 56)], fill=fill, outline=INK)
    d.rectangle([28, 56, 100, 106], fill=fill, outline=INK, width=5)


def places():
    blue = COL['minutemen'] + (255,)
    img, d = canvas(128)
    house(d, blue)
    save(img, 'settlement_ours.png')
    img, d = canvas(128)
    house(d, blue)
    d.ellipse([4, 4, 124, 124], outline=RED, width=8)
    save(img, 'settlement_under_attack.png')
    img, d = canvas(128)
    house(d, GREY)
    for x in (44, 64, 84):
        d.line([(x, 60), (x, 104)], fill=INK, width=6)
    save(img, 'settlement_occupied.png')
    img, d = canvas(128)
    d.rectangle([40, 30, 88, 110], fill=WHITE, outline=INK, width=5)
    for x in (40, 58, 76):
        d.rectangle([x, 18, x + 12, 30], fill=WHITE, outline=INK, width=3)
    save(img, 'enemy_base.png')
    img, d = canvas(128)
    star(d, 64, 66, 54, WHITE)
    save(img, 'enemy_hq.png')
    img, d = canvas(128)
    for cx, cy, r in ((44, 52, 20), (82, 46, 16), (64, 84, 24), (96, 86, 12)):
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(120, 140, 110, 255), outline=INK, width=3)
    save(img, 'nest.png')
    img, d = canvas(128)
    d.rectangle([16, 48, 112, 108], fill=blue, outline=INK, width=5)
    for x in range(16, 112, 24):
        d.rectangle([x, 34, x + 12, 48], fill=blue, outline=INK, width=3)
    d.ellipse([52, 64, 76, 96], fill=INK)
    save(img, 'castle_arsenal.png')
    img, d = canvas(128)
    d.ellipse([28, 66, 68, 106], fill=GREY, outline=INK, width=5)
    d.line([(52, 80), (112, 28)], fill=INK, width=14)
    save(img, 'artillery_battery.png')


def checkpoints():
    blue = COL['minutemen'] + (255,)
    for name, n in (('checkpoint_small.png', 1), ('checkpoint_fortified.png', 2), ('checkpoint_bunker.png', 3)):
        img, d = canvas(128)
        for k in range(n):
            y = 92 - k * 24
            d.rectangle([20 + k * 8, y, 108 - k * 8, y + 20], fill=blue, outline=INK, width=4)
        d.line([(64, 92 - n * 24), (64, 92 - n * 24 - 24)], fill=INK, width=5)
        d.polygon([(66, 92 - n * 24 - 24), (90, 92 - n * 24 - 16), (66, 92 - n * 24 - 8)], fill=blue, outline=INK)
        save(img, name)
    img, d = canvas(128)
    for x in range(20, 108, 16):
        d.rectangle([x, 80, x + 8, 100], fill=blue, outline=INK, width=2)
    d.line([(24, 76), (104, 36)], fill=INK, width=6)
    d.line([(24, 36), (104, 76)], fill=INK, width=6)
    save(img, 'checkpoint_building.png')
    img, d = canvas(128)
    d.rectangle([20, 70, 108, 100], fill=GREY, outline=INK, width=4)
    d.line([(20, 100), (108, 70)], fill=INK, width=6)
    save(img, 'checkpoint_quiet.png')
    img, d = canvas(128)
    d.polygon([(64, 18), (112, 104), (16, 104)], fill=WHITE, outline=INK)
    d.rectangle([40, 70, 88, 96], fill=GREY, outline=INK, width=3)
    save(img, 'checkpoint_enemy.png')
    img, d = canvas(128)
    d.ellipse([34, 50, 94, 78], fill=blue, outline=INK, width=4)
    d.line([(10, 46), (118, 46)], fill=INK, width=6)
    d.line([(94, 64), (120, 64)], fill=INK, width=6)
    save(img, 'vertibird.png')
    img, d = canvas(128)
    pts = [(8 + i * 14, 54 if i % 2 == 0 else 78) for i in range(9)]
    d.line(pts, fill=INK, width=8)
    save(img, 'trench.png')


def base_map():
    """The road network on plain paper (placeholder for map_base.png)."""
    text = open(os.path.join(ROOT, 'data', 'DPLC', 'roads.json'), encoding='utf-8').read()
    text = re.sub(r'^\s*//.*$', '', text, flags=re.M)
    roads = json.loads(text)
    pos = {n['id']: n['pos'] for n in roads['nodes']}
    xs = [p[0] for p in pos.values()]
    ys = [p[1] for p in pos.values()]
    half = max(max(xs) - min(xs), max(ys) - min(ys)) / 2 * 1.1
    cx, cy = (max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2
    size = 2048

    def px(p):
        return ((p[0] - cx) / half * 0.5 + 0.5) * size, (0.5 - (p[1] - cy) / half * 0.5) * size

    img = Image.new('RGBA', (size, size), (226, 214, 184, 255))
    d = ImageDraw.Draw(img)
    width = {'highway': 10, 'street': 6, 'dirt': 4, 'rubble': 4}
    for e in roads['edges']:
        if e['a'] in pos and e['b'] in pos:
            d.line([px(pos[e['a']]), px(pos[e['b']])], fill=(120, 96, 70, 255), width=width.get(e.get('road'), 5))
    for n in roads['nodes']:
        x, y = px(n['pos'])
        r = 9 if n.get('kind') == 'settlement' else 6
        d.ellipse([x - r, y - r, x + r, y + r], fill=(70, 56, 40, 255))
    save(img, 'map_base.png')
    img, d = canvas(2048)
    d.rectangle([0, 0, 2047, 2047], outline=(70, 56, 40, 255), width=48)
    d.rectangle([60, 60, 1987, 1987], outline=(70, 56, 40, 255), width=6)
    star(d, 1880, 170, 80, (226, 214, 184, 255), points=4)
    save(img, 'map_frame.png')
    save(Image.new('RGBA', (512, 1024), (232, 222, 196, 255)), 'paper_panel.png')


def main():
    os.makedirs(OUT, exist_ok=True)
    factions()
    territory()
    units()
    places()
    checkpoints()
    base_map()
    print(len([f for f in os.listdir(OUT) if f.endswith('.png')]), 'placeholder images in', OUT)


if __name__ == '__main__':
    sys.exit(main())
