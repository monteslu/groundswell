# The foliage's atlas (games/groundswell/assets/tex/leaf.png: colour and cut-out, 2048 square, four by four cells),
# composed from Poly Haven's photographed leaves (CC0; assets-src/CREDITS.md): sprays of leaves for the crowns of the
# trees, tufts of grass, ferns, and bark.   python3 assets-src/foliage.py <leaf sources dir> <texture sources dir> <out png>
#   row 0  oak, apple blossom, birch, hawthorn       row 1  spruce, spruce, pine, willow
#   row 2  grass, long grass, fern/weeds, wheat      row 3  bark of oak, birch, pine, (plain)
import sys, math, random
from PIL import Image, ImageEnhance, ImageFilter
import numpy as np
SRC, TEX, OUT = sys.argv[1:4]
R = random.Random(7)
C = 512
def load(stem, d='Diffuse', a='Alpha'):
    c = Image.open(f'{SRC}/{stem}__{d}.png').convert('RGB'); k = Image.open(f'{SRC}/{stem}__{a}.png').convert('L').resize(c.size)
    c.putalpha(k); return c.resize((2048, 2048), Image.LANCZOS)
def clean(x):  # the scan's white paper is no leaf
    n = np.asarray(x).copy(); n[(n[..., :3].min(-1) > 130), 3] = 0; return Image.fromarray(n)
def crop(im, box):  # in hundredths of the sheet
    s = im.size[0] / 100; x = im.crop([int(v * s) for v in box]); x = clean(x); b = x.getchannel('A').point(lambda v: 255 if v > 60 else 0).getbbox(); return x.crop(b) if b else x
def tint(im, rgb, br=1.0, sat=1.0):
    a = im.getchannel('A'); x = ImageEnhance.Color(im.convert('RGB')).enhance(sat)
    n = np.asarray(x).astype(np.float32) * np.array(rgb, np.float32) * br
    x = Image.fromarray(np.clip(n, 0, 255).astype(np.uint8)); x.putalpha(a); return x
def put(dst, im, x, y, scale, rot):
    w = max(2, int(im.size[0] * scale)); h = max(2, int(im.size[1] * scale))
    s = im.resize((w, h), Image.LANCZOS).rotate(rot, Image.BICUBIC, expand=True)
    dst.alpha_composite(s, (max(0, min(dst.size[0] - s.size[0], int(x - s.size[0] / 2))), max(0, min(dst.size[1] - s.size[1], int(y - s.size[1] / 2)))))
isl, small, fir = load('island_tree_01', 'leaves_diff', 'leaves_alpha'), load('tree_small_02', 'leaves_diff', 'leaves_alpha'), load('fir_tree_01', 'twig_diff', 'twig_alpha')
shrub, shrub4, weed, g1, g2 = load('shrub_01'), load('shrub_04'), load('weed_plant_02'), load('grass_bermuda_01'), None
OAK = [crop(isl, b) for b in ((1, 1, 16, 42), (17, 1, 34, 42), (36, 1, 50, 42), (51, 1, 66, 42), (68, 1, 84, 42), (1, 56, 20, 100), (20, 56, 36, 100), (41, 58, 58, 100))]
HAW = [crop(shrub, b) for b in ((6, 8, 22, 34), (44, 0, 70, 42), (74, 14, 88, 36), (20, 38, 48, 80), (70, 38, 96, 72))]
BIR = [crop(shrub4, b) for b in ((10, 8, 24, 34), (52, 6, 66, 42), (42, 38, 56, 64), (60, 36, 72, 62), (4, 70, 18, 96), (22, 64, 36, 94), (36, 68, 50, 96), (54, 66, 66, 94))]
TWIG = [crop(fir, b) for b in ((19, 4, 43, 34), (66, 4, 92, 38), (30, 38, 64, 78), (64, 46, 96, 82), (46, 4, 60, 30))]
def spray(leaves, n, size, rgb, spread=0.40, sat=0.9, droop=0):
    """leaves in a soft disc, the far ones darker, drawn first"""
    im = Image.new('RGBA', (C * 2, C * 2)); M = C
    for i in range(n):
        f = i / n; r = math.sqrt(R.random()) * spread * 2 * C * (1.05 - 0.25 * f); a = R.random() * 6.283
        x, y = M + math.cos(a) * r, M + math.sin(a) * r
        br = 0.50 + 0.55 * f + R.uniform(-0.10, 0.10)
        lf = R.choice(leaves); hue = [rgb[0] * R.uniform(0.85, 1.18), rgb[1] * R.uniform(0.92, 1.08), rgb[2] * R.uniform(0.8, 1.15)]
        s = size * 2 * C / max(lf.size) * R.uniform(0.75, 1.2)
        rot = math.degrees(-a) - 90 + R.uniform(-60, 60) if not droop else R.uniform(-25, 25) + 180
        put(im, tint(lf, hue, br, sat), x, y, s, rot)
    return im.resize((C, C), Image.LANCZOS)
def bough(n, size, rgb, tips=TWIG):
    """a spruce's bough: sprigs along a stem, drooping"""
    im = Image.new('RGBA', (C * 2, C * 2))
    for i in range(n):
        f = i / n; y = C * 2 * (0.10 + 0.80 * f); side = -1 if i % 2 else 1
        w = (0.10 + 0.34 * f) * C * 2 * R.uniform(0.5, 1.0)
        br = 0.6 + 0.5 * R.random()
        t = R.choice(tips); put(im, tint(t, rgb, br, 0.9), C + side * w * 0.5, y, size * 2 * C / max(t.size) * R.uniform(0.8, 1.15), -side * R.uniform(40, 85))
    return im.resize((C, C), Image.LANCZOS)
A = Image.new('RGBA', (C * 4, C * 4))
cell = lambda im, x, y: A.paste(im, (x * C, y * C))
cell(spray(OAK, 300, 0.10, (0.80, 1.0, 0.60)), 0, 0); bl = spray(HAW, 150, 0.10, (0.82, 1.0, 0.60), 0.40, 0.9).resize((C * 2, C * 2)) # an apple's bough in blossom
from PIL import ImageDraw
dr = ImageDraw.Draw(bl)
for i in range(330):
    r_, a_ = math.sqrt(R.random()) * 0.40 * 2 * C, R.random() * 6.283; x_, y_ = C + math.cos(a_) * r_, C + math.sin(a_) * r_; b_ = R.uniform(0.8, 1.0); pk = R.uniform(0.82, 0.97)
    for q in range(5):
        e = q * 1.2566 + i; dr.ellipse([x_ + math.cos(e) * 11 - 10, y_ + math.sin(e) * 11 - 10, x_ + math.cos(e) * 11 + 10, y_ + math.sin(e) * 11 + 10], (int(255 * b_), int(245 * b_ * pk), int(243 * b_ * pk), 255))
    dr.ellipse([x_ - 4, y_ - 4, x_ + 4, y_ + 4], (230, 190, 90, 255))
cell(bl.resize((C, C), Image.LANCZOS), 1, 0)
cell(spray(BIR, 300, 0.075, (1.05, 1.20, 0.55), 0.38, 1.0), 2, 0); cell(spray(HAW, 220, 0.10, (0.82, 1.0, 0.60), 0.40, 0.9), 3, 0)
cell(bough(60, 0.24, (0.72, 0.90, 0.72)), 0, 1); cell(bough(46, 0.28, (0.65, 0.85, 0.70)), 1, 1)
cell(spray(TWIG, 52, 0.22, (0.85, 1.0, 0.85), 0.34), 2, 1)
w = Image.new('RGBA', (C * 2, C * 2))
for k in range(15):  # willow: hanging strands
    x = C * 2 * (0.08 + 0.84 * (k + R.random() * 0.5) / 15); ln = R.uniform(0.6, 0.95)
    for i in range(34):
        f = i / 34; lf = R.choice(OAK); s = 0.055 * 2 * C / max(lf.size)
        lw = lf.resize((max(2, int(lf.size[0] * 0.5)), lf.size[1]))
        put(w, tint(lw, (0.95, 1.05, 0.62), 0.6 + 0.5 * R.random()), x + math.sin(f * 4 + k) * 14, C * 2 * (0.03 + ln * f), s, R.uniform(-28, 28) + 180)
cell(w.resize((C, C), Image.LANCZOS), 3, 1)
GT = [crop(g1, b) for b in ((4, 16, 32, 30), (34, 2, 46, 32), (4, 38, 24, 56), (30, 38, 48, 56), (52, 34, 72, 56), (8, 68, 24, 100), (26, 64, 42, 100), (44, 70, 62, 100), (70, 68, 88, 100))]
def tuft(n, size, rgb, tall=1.0):
    im = Image.new('RGBA', (C * 2, C * 2))
    for i in range(n):
        f = i / n; t = R.choice(GT); s = size * 2 * C / max(t.size) * R.uniform(0.7, 1.2); x = C + R.gauss(0, 0.17) * 2 * C
        t2 = t.resize((t.size[0], int(t.size[1] * tall))); h = t2.size[1] * s
        put(im, tint(t2, rgb, 0.6 + 0.55 * f, 0.95), x, C * 2 - h / 2 - 4, s, R.uniform(-14, 14))
    return im.resize((C, C), Image.LANCZOS)
cell(tuft(60, 0.30, (1.0, 1.0, 0.8)), 0, 2); cell(tuft(70, 0.46, (1.35, 1.1, 0.8), 1.3), 1, 2)
f = Image.new('RGBA', (C * 2, C * 2)); WL = [crop(weed, b) for b in ((24, 0, 72, 30), (28, 30, 74, 46), (14, 48, 66, 78), (34, 74, 92, 100))]
for i in range(26):
    a = R.uniform(-80, 80); l = R.choice(WL); s = 0.42 * 2 * C / max(l.size) * R.uniform(0.7, 1.1); r = s * max(l.size) * 0.45
    put(f, tint(l, (0.85, 1.05, 0.65), 0.55 + 0.5 * i / 26), C + math.sin(math.radians(a)) * r, C * 2 - 30 - math.cos(math.radians(a)) * r, s, 90 - a)
cell(f.resize((C, C), Image.LANCZOS), 2, 2)
wh = Image.new('RGBA', (C * 2, C * 2)); dw = ImageDraw.Draw(wh)
for i in range(120): # wheat: straight stalks, a heavy ear on each, bowed a little
    x0 = C * 2 * R.uniform(0.04, 0.96); top = C * 2 * R.uniform(0.06, 0.34); lean = R.uniform(-60, 60); br = 0.45 + 0.6 * i / 120
    g_ = lambda k: (int(min(255, 205 * br * k)), int(min(255, 160 * br * k)), int(min(255, 72 * br * k)), 255)
    pts = [(x0 + lean * t * t, C * 2 - (C * 2 - top) * t) for t in [q / 8 for q in range(9)]]
    dw.line(pts, fill=g_(0.8), width=7)
    ex, ey = pts[-1]
    for q in range(9):
        yy = ey - 44 + q * 17; xx = ex + lean * 0.05 * (4 - q)
        for sd in (-1, 1): dw.ellipse([xx + sd * 8 - 9, yy - 14, xx + sd * 8 + 9, yy + 14], fill=g_(1.0 + 0.2 * R.random()))
        if q < 5: dw.line([(xx, yy), (xx + R.choice((-1, 1)) * R.uniform(10, 26), yy - 60)], fill=g_(1.15), width=3)
cell(wh.resize((C, C), Image.LANCZOS), 3, 2)
for i, (b, m) in enumerate((('bark_brown_02', (0.95, 0.85, 0.72)), ('bark_brown_02', (1.75, 1.7, 1.62)), ('bark_brown_02', (1.15, 0.80, 0.60)))):
    t = Image.open(f'{TEX}/{b}_d.jpg').convert('RGBA').resize((C, C), Image.LANCZOS); cell(tint(t, m, 1.0, 0.55), i, 3)
cell(Image.new('RGBA', (C, C), (255, 255, 255, 255)), 3, 3)
# the colour runs out past the cut edge, so no dark fringe shows when the picture is shrunk
n = np.asarray(A).astype(np.float32); rgb, al = n[..., :3], n[..., 3:] / 255
blur = Image.fromarray(np.clip(rgb * al, 0, 255).astype(np.uint8)); ab = Image.fromarray((al[..., 0] * 255).astype(np.uint8))
acc = None
for rad in (2, 5, 12, 30, 70):
    b = np.asarray(blur.filter(ImageFilter.GaussianBlur(rad))).astype(np.float32); w_ = np.asarray(ab.filter(ImageFilter.GaussianBlur(rad))).astype(np.float32)[..., None] / 255
    e = b / np.maximum(w_, 1 / 255)
    acc = e if acc is None else np.where(have > 0.02, acc, e)
    have = w_ if rad == 2 else np.maximum(have, w_)
out = np.where(al > 0.5, rgb, acc)
Image.fromarray(np.concatenate([np.clip(out, 0, 255), n[..., 3:]], -1).astype(np.uint8)).save(OUT)
