#!/usr/bin/env python3
"""Generate RetroDream "neon" (synthwave) skin assets with PIL.

usage: gen_neon.py <output_dir> <data/common/romfs/skin/splash.png>

neon_bg.png   : 320x240 pixel-art background (displayed 2x, point filtered)
neon_logo.png : 256x256 recolored retrodream logo with neon glow
"""
import math, random, sys
from PIL import Image, ImageDraw, ImageFilter

OUT = sys.argv[1]
SRC_LOGO = sys.argv[2]
W, H = 320, 240
random.seed(1986)

# screen (640x480) -> image coords; background texture covers rect (6, 6, 628, 468)
def sx(x): return (x - 6) * W / 628.0
def sy(y): return (y - 6) * H / 468.0

SUN_X, SUN_Y = sx(503), sy(150)        # behind the logo
HORIZON = int(sy(300))                 # below logo / preview
VP_X = SUN_X                           # grid vanishing point under the sun

BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]

def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

def gradient(stops, t):
    for i in range(len(stops) - 1):
        t0, c0 = stops[i]; t1, c1 = stops[i + 1]
        if t <= t1:
            return lerp(c0, c1, (t - t0) / (t1 - t0) if t1 > t0 else 0)
    return stops[-1][1]

def dither_band(stops, t, x, y, levels=10):
    """quantize the gradient position with ordered dithering (retro banding)"""
    q = t * levels + (BAYER[y & 3][x & 3] / 16.0 - 0.5)
    q = max(0.0, min(levels, round(q))) / levels
    return gradient(stops, q)

img = Image.new('RGB', (W, H))
px = img.load()

# --- sky
SKY = [(0.0, (8, 3, 24)), (0.45, (28, 10, 62)), (0.8, (86, 18, 96)), (1.0, (196, 40, 120))]
for y in range(HORIZON):
    for x in range(W):
        px[x, y] = dither_band(SKY, y / float(HORIZON - 1), x, y)

# --- stars (avoid sun area)
for _ in range(110):
    x, y = random.randrange(W), random.randrange(int(HORIZON * 0.75))
    if math.hypot(x - SUN_X, (y - SUN_Y) * 1.0) < 62:
        continue
    b = random.choice([110, 150, 200, 255])
    tint = random.choice([(1, 1, 1), (0.7, 0.9, 1), (1, 0.8, 1)])
    c = tuple(int(b * k) for k in tint)
    px[x, y] = c
    if b == 255 and random.random() < 0.35:  # little twinkle cross
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            if 0 <= x + dx < W and 0 <= y + dy < HORIZON:
                px[x + dx, y + dy] = lerp(px[x + dx, y + dy], c, 0.55)

# --- sun: vertical gradient, horizontal cut stripes on lower half, soft halo
R = 52
SUN = [(0.0, (255, 230, 90)), (0.45, (255, 150, 60)), (1.0, (255, 40, 130))]
for y in range(int(SUN_Y - R - 12), int(SUN_Y + R + 1)):
    for x in range(int(SUN_X - R - 12), int(SUN_X + R + 13)):
        if not (0 <= x < W and 0 <= y < HORIZON):
            continue
        d = math.hypot(x + 0.5 - SUN_X, y + 0.5 - SUN_Y)
        if d <= R:
            t = (y - (SUN_Y - R)) / (2.0 * R)
            # stripes: gaps get thicker toward the bottom
            if t > 0.5:
                k = (t - 0.5) / 0.5
                period = 9 - int(k * 3)
                gap = 1 + int(k * 3.2)
                if int(y - (SUN_Y)) % period < gap:
                    continue
            px[x, y] = dither_band(SUN, t, x, y, 12)
        elif d <= R + 12:  # halo
            a = (1 - (d - R) / 12.0) ** 2 * 0.45
            if BAYER[y & 3][x & 3] / 16.0 < a * 1.6:
                px[x, y] = lerp(px[x, y], (255, 70, 150), a + 0.2)

# --- mountains (wireframe silhouette on the horizon)
def ridge(x, seed, amp, base):
    r = random.Random(seed)
    v = 0.0
    for k in range(1, 5):
        ph = r.random() * 6.28
        v += math.sin(x / (38.0 / k) + ph) / k
    return base - abs(v) * amp

for layer, (seed, amp, base, fill, edge) in enumerate([
        (7, 14, HORIZON - 3, (30, 8, 58), (140, 50, 200)),
        (3, 10, HORIZON, (18, 4, 38), (255, 60, 170))]):
    prev = None
    for x in range(W):
        if abs(x - SUN_X) < 40 and layer == 1:
            top = HORIZON  # valley under the sun
        else:
            top = int(ridge(x, seed, amp, base))
            if abs(x - SUN_X) < 58 and layer == 1:
                top = max(top, HORIZON - int((58 - (58 - abs(x - SUN_X))) * 0.08))
        for y in range(max(0, top), HORIZON):
            px[x, y] = fill
        if top < HORIZON:
            px[x, top] = edge
            if prev is not None and abs(prev - top) > 1:
                for y in range(min(prev, top), max(prev, top)):
                    px[x, y] = edge
        prev = top if top < HORIZON else None

# --- floor + perspective grid
FLOOR = [(0.0, (34, 6, 52)), (1.0, (10, 2, 20))]
for y in range(HORIZON, H):
    t = (y - HORIZON) / float(H - HORIZON)
    for x in range(W):
        px[x, y] = dither_band(FLOOR, t, x, y, 6)

GRID = (255, 40, 160)
GRID_FAR = (120, 30, 140)
# horizontal lines: perspective spacing z = 1/(i)
depth = H - HORIZON
ys = []
k = 2.0
while True:
    y = HORIZON + int(depth * 2.2 / k)
    k += 1.3
    if y <= HORIZON + 1:
        break
    ys.append(y)
# keep rows at least 3px apart (avoid a solid band near the horizon), always keep horizon+1
filtered, last = [], H + 10
for y in sorted(set(y for y in ys if y < H), reverse=True):
    if last - y >= 3:
        filtered.append(y)
        last = y
ys = sorted(filtered)
for y in ys:
    t = (y - HORIZON) / float(depth)
    c = lerp(GRID_FAR, GRID, min(1.0, t * 1.6))
    for x in range(W):
        px[x, y] = c
# vertical lines converging to the vanishing point
for i in range(-22, 23):
    bx = VP_X + i * 26.0  # x at bottom
    for y in range(HORIZON + 1, H):
        t = (y - HORIZON) / float(depth)
        x = VP_X + (bx - VP_X) * t
        xi = int(round(x))
        if 0 <= xi < W:
            px[xi, y] = lerp(GRID_FAR, GRID, min(1.0, t * 1.6))
# horizon glow line
for x in range(W):
    px[x, HORIZON] = (255, 120, 200)

img.save(OUT + '/neon_bg.png', optimize=True)

# ---------------------------------------------------------------- logo
logo = Image.open(SRC_LOGO).convert('RGBA')
lw, lh = logo.size
lp = logo.load()
out = Image.new('RGBA', (lw, lh), (0, 0, 0, 0))
op = out.load()

BLUE, RED, YEL = (49, 121, 159), (228, 81, 72), (240, 226, 107)
OUTLINE = (24, 6, 44)

def classify(r, g, b):
    """return (kind, t) where t = amount of base color vs black outline"""
    best = None
    for kind, base in (('spiral', BLUE), ('title', RED), ('credit', YEL)):
        # pixel ~ base * t
        t = (r * base[0] + g * base[1] + b * base[2]) / float(sum(c * c for c in base))
        t = max(0.0, min(1.0, t))
        err = sum((p - c * t) ** 2 for p, c in zip((r, g, b), base))
        if best is None or err < best[2]:
            best = (kind, t, err)
    return best[0], best[1]

# vertical extents of each part, for gradients
for y in range(lh):
    for x in range(lw):
        r, g, b, a = lp[x, y]
        if a == 0:
            continue
        kind, t = classify(r, g, b)
        if kind == 'spiral':
            # diagonal cyan -> violet -> magenta
            u = min(1.0, max(0.0, (x * 0.6 + y) / (lw * 0.6 + 195.0)))
            fill = gradient([(0, (0, 240, 255)), (0.55, (150, 90, 255)), (1, (255, 50, 190))], u)
        elif kind == 'title':
            # classic 80s chrome sunset text
            u = min(1.0, max(0.0, (y - 196) / 34.0))
            fill = gradient([(0, (255, 240, 120)), (0.45, (255, 150, 60)), (0.55, (255, 70, 120)),
                             (1, (220, 30, 160))], u)
        else:
            fill = (0, 240, 255)
        c = lerp(OUTLINE, fill, t)
        op[x, y] = c + (a,)

# neon glow: blurred alpha mask, tinted, behind the logo
mask = logo.split()[3]
glow_mask = mask.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(5))
glow = Image.new('RGBA', (lw, lh), (255, 60, 200, 0))
gp, mp = glow.load(), glow_mask.load()
for y in range(lh):
    for x in range(lw):
        u = y / float(lh)
        c = gradient([(0, (0, 220, 255)), (0.7, (190, 70, 255)), (1, (255, 50, 170))], u)
        gp[x, y] = c + (int(mp[x, y] * 0.75),)
final = Image.alpha_composite(glow, out)
final.save(OUT + '/neon_logo.png', optimize=True)

# preview (2x, nearest) for inspection
img.resize((640, 480), Image.NEAREST).save(OUT + '/preview_bg.png')
