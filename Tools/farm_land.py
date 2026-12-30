"""Shape of the land, in metres: +x is north (mountains), +y is east (cliff terraces). Pure Python, no Unreal needed."""
import math, random

HALF, CELL = 240, 2.0            # Detailed terrain covers -HALF..HALF
FARM = 2.0                       # Height of the flat farmyard
POND = (-20.0, 56.0, 20.0, 15.0)  # x, y, radius x, radius y
POND_LEVEL, POOL_LEVEL, LIP = 0.9, 4.2, 24.0
MILL, GATE, LOOKOUT, CLEARING, START = (75, -85), (10, 143), (106, 72), (-5, -100), (-110, 0)
YARD = (-35, 52, -50, 46)        # x0, x1, y0, y1 of the flat yard
PASTURE = (-35, -12, -45, -20)
FIELD = (15, 41, 12, 37)

# Winding dirt paths: x, y, half width
PATHS = [
    [(-125, 2), (-110, 0), (-96, -7), (-80, -4), (-62, 7), (-44, 2), (-28, -3), (-12, 3), (0, 4)],
    [(0, 4), (3, -6), (4, -18), (18, -29), (36, -50), (54, -58), (76, -50), (97, -64), (103, -88), (90, -106), (70, -104), (62, -90), (68, -82)],
    [(0, 4), (6, 18), (9, 34), (20, 42), (38, 42), (45, 45), (45, 57), (46, 62)],
    [(9, 34), (3, 44)],
    [(-23, -4), (-23, -20)],
    [(4, -18), (0, -40), (-8, -60), (-16, -78), (-8, -96)],
    [(-44, 2), (-54, 20), (-70, 32), (-84, 46)],
    [(46, 62), (28, 72), (10, 78), (0, 84)],
]
# Paths cut into the slope: x, y, z
TRAIL = [(46, 62, 3.2), (60, 80, 8), (72, 100, 14), (88, 108, 20), (98, 94, 26), (103, 81, 31), (106, 73, 34)]
RAMPS = [(0, 84, 2.6), (-9, 104, 7.4), (18, 107, 7.6), (34, 121, 14.2), (12, 123, 14.4), (2, 139, 21)]
STREAM = [(94, 30, 4.2), (84, 33, 3.9), (72, 40, 3.3), (58, 47, 2.4), (45, 51, 1.7), (25, 54, 1.4), (6, 57, 1.1), (-8, 57, .9)]
UPPER = [(124, 27, 24.3), (112, 32, 24.2), (100, 30, 24.1)]
PEAKS = [(172, -62, 60, 72), (200, -12, 92, 88), (168, 34, 62, 58), (206, 78, 100, 92), (172, 118, 60, 62), (205, -125, 74, 84),
         (235, 150, 74, 95), (215, -195, 60, 90), (300, -60, 130, 150), (320, 60, 150, 170), (290, 190, 110, 150), (290, -220, 100, 150), (420, 0, 170, 220)]

_r = random.Random(5)
_T = [[_r.random() for _ in range(64)] for _ in range(64)]


def smooth(a, b, v):
    t = min(1.0, max(0.0, (v - a) / (b - a)))
    return t * t * (3 - 2 * t)


def lerp(a, b, t): return a + (b - a) * t


def noise(x, y, size, seed=0):
    """Smooth value noise, -1..1."""
    x, y = x / size + seed * 7.31 + 640, y / size + seed * 3.17 + 640
    i, j = int(x), int(y)
    u, v = x - i, y - j
    u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
    a, b = _T[i & 63], _T[(i + 1) & 63]
    j0, j1 = j & 63, (j + 1) & 63
    return 2 * lerp(lerp(a[j0], b[j0], u), lerp(a[j1], b[j1], u), v) - 1


def along(line, x, y, reach=1e9):
    """Distance to a polyline and the interpolated third value there."""
    best, z = reach, 0
    for p, q in zip(line, line[1:]):
        if min(p[0], q[0]) - best > x or max(p[0], q[0]) + best < x or min(p[1], q[1]) - best > y or max(p[1], q[1]) + best < y: continue
        dx, dy = q[0] - p[0], q[1] - p[1]
        t = min(1, max(0, ((x - p[0]) * dx + (y - p[1]) * dy) / (dx * dx + dy * dy)))
        d = math.hypot(x - p[0] - dx * t, y - p[1] - dy * t)
        if d < best:
            best = d
            if len(p) > 2: z = lerp(p[2], q[2], t)
    return best, z


def curve(line, step=2.0):
    """Rounds the corners of a polyline (Catmull-Rom)."""
    out = []
    for i in range(len(line) - 1):
        p0, p1, p2, p3 = line[max(0, i - 1)], line[i], line[i + 1], line[min(len(line) - 1, i + 2)]
        n = max(1, int(math.dist(p1[:2], p2[:2]) / step))
        for k in range(n):
            t = k / n
            out.append(tuple(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3) for a, b, c, d in zip(p0, p1, p2, p3)))
    return out + [line[-1]]


PATHS = [curve(p) for p in PATHS]
TRAIL, RAMPS, STREAM = curve(TRAIL, 3), curve(RAMPS, 3), curve(STREAM, 3)


def inside(box, x, y, grow=0):
    """0 inside the box, growing to 1 at 'grow' metres outside."""
    d = math.hypot(max(box[0] - x, 0, x - box[1]), max(box[2] - y, 0, y - box[3]))
    return smooth(0, grow, d) if grow else (0 if d == 0 else 1)


def pond_at(x, y): return math.hypot((x - POND[0]) / POND[2], (y - POND[1]) / POND[3]) + .05 * noise(x, y, 9, 4)


def height(x, y):
    r = math.hypot(x, y)
    h = 2.6 + 1.5 * noise(x, y, 46) + .5 * noise(x, y, 17, 1) + 3 * smooth(50, 95, x)
    # Rolling meadow hills, higher towards the edge of the world
    h += 3.2 * smooth(50, 90, r) * max(0, noise(x, y, 38, 2))
    edge = smooth(150, 225, r + 9 * noise(x, y, 40, 3))
    h += edge * (20 + 9 * noise(x, y, 34, 6))
    # Windmill hill and the southern hill where the story starts
    d = math.hypot(x - MILL[0], y - MILL[1])
    h = lerp(h, 3 + 20 * smooth(56, 9, d), smooth(60, 48, d)) if d < 60 else h
    d = math.hypot((x - START[0]) * 1.15, y - START[1])
    if d < 52: h = lerp(h, 3 + 10 * smooth(48, 9, d), smooth(52, 40, d))
    # Mountains
    m = 0
    for px, py, ph, pr in PEAKS:
        d = math.hypot(x - px, y - py) / pr
        if d < 1: m = max(m, ph * (1 - d) ** 1.15)
    if m > 0: h += m * (1 + .22 * noise(x, y, 15, 8)) + min(m, 9) * noise(x, y, 11, 9)
    # Shelf the waterfall drops from
    w = smooth(99.4, 101, x) * (1 - smooth(15, 27, abs(y - 30))) * (1 - smooth(125, 150, x))
    if w: h = lerp(h, max(h, LIP + .22 * (x - 101)), w)
    # Terraces, three steps with a wobbly edge
    side = smooth(-72, -58, x) * (1 - smooth(48, 62, x))
    if side and y > 80:
        e = y + 3.5 * noise(x, y, 13, 10)
        step = sum(7 * smooth(a, a + 2.2, e) for a in (95, 113, 131))
        flat = smooth(84, 95, y) * (1 - smooth(150, 166, y))
        h = lerp(h, 2.6 + step + .4 * noise(x, y, 9, 12), side * flat)
    # Farmyard is perfectly level
    w = (1 - inside(YARD, x, y, 16)) * smooth(38, 60, math.hypot(x - MILL[0], y - MILL[1]))
    if w: h = lerp(h, FARM, w)
    # Lookout and forest clearing
    d = math.hypot(x - LOOKOUT[0], y - LOOKOUT[1])
    if d < 26: h = lerp(34, h, smooth(8.5, 26, d))
    d = math.hypot(x - CLEARING[0], y - CLEARING[1])
    if d < 24: h = lerp(3.0, h, smooth(11, 24, d))
    # Trails
    for line, flat, edge in ((TRAIL, 3.8, 9), (RAMPS, 2.3, 7.5)):  # The mountain trail is wide enough to run along
        d, z = along(line, x, y, edge)
        if d < edge: h = lerp(z, h, smooth(flat, edge, d))
    # Water
    d = math.hypot(x - 93, y - 30)
    if d < 11: h = lerp(3.2, max(h, 4.9), smooth(6, 10, d))
    if x > 98.5 and d < 14: h = max(h, lerp(3.2, LIP - .5, smooth(98.6, 100.4, x)))  # Sheer wall behind the falls
    d, z = along(STREAM, x, y, 7)
    if d < 7: h = lerp(z - .75, max(h, z + .5), smooth(1.4, 5.5, d))
    d, z = along(UPPER, x, y, 6)
    if d < 6 and x > 100: h = lerp(z - .7, max(h, z + .5), smooth(1.6, 4.5, d))
    d = pond_at(x, y)
    if d < 1.35: h = lerp(.3, max(h, 1.5), smooth(.8, 1.2, d))
    if d < 1.35:  # The stream cuts through the bank
        e, z = along(STREAM, x, y, 7)
        if e < 5.5: h = min(h, lerp(z - .75, h, smooth(1.4, 5.5, e)))
    d = math.hypot(x - POND[0] + 3, y - POND[1])  # Little island
    if d < 4.5: h = max(h, 1.35 - .11 * d * d + .2)
    return h


N = int(2 * HALF / CELL)
_grid = [[height(i * CELL - HALF, j * CELL - HALF) for j in range(N + 1)] for i in range(N + 1)]


def flipped(i, j): return (i * 7 + j * 13 + (i * j) % 5) % 2 == 0


def ground(x, y):
    """Exact height of the terrain mesh."""
    fx, fy = (x + HALF) / CELL, (y + HALF) / CELL
    if not (0 <= fx < N and 0 <= fy < N): return height(x, y)
    i, j = int(fx), int(fy)
    u, v = fx - i, fy - j
    a, b, c, d = _grid[i][j], _grid[i + 1][j], _grid[i + 1][j + 1], _grid[i][j + 1]
    if flipped(i, j):  # Diagonal a-c
        return a + u * (b - a) + v * (c - b) if u > v else a + u * (c - d) + v * (d - a)
    return a + u * (b - a) + v * (d - a) if u + v < 1 else c + (1 - u) * (d - c) + (1 - v) * (b - c)


def slope(x, y): return math.hypot(ground(x + 1.5, y) - ground(x - 1.5, y), ground(x, y + 1.5) - ground(x, y - 1.5)) / 3


def path_distance(x, y, reach=12): return min([along(p, x, y, reach)[0] for p in PATHS] + [along(TRAIL, x, y, reach)[0], along(RAMPS, x, y, reach)[0]])


def wet(x, y): return pond_at(x, y) < 1.12 or along(STREAM, x, y, 5)[0] < 4.2 or (math.hypot(x - 93, y - 30) < 9)


if __name__ == '__main__':  # Quick look without Unreal: slopes along every path
    for name, p in [(f'path{i}', p) for i, p in enumerate(PATHS)] + [('trail', TRAIL), ('ramps', RAMPS)]:
        worst = max((abs(ground(*b[:2]) - ground(*a[:2])) / max(.1, math.dist(a[:2], b[:2])), a[:2]) for a, b in zip(p, p[1:]))
        print(name, 'length %.0f m, steepest %.0f deg at %s' % (sum(math.dist(a[:2], b[:2]) for a, b in zip(p, p[1:])), math.degrees(math.atan(worst[0])), [round(v) for v in worst[1]]))
