# -*- coding: utf-8 -*-
"""Flat A: the small hero_props (cups, plates, toys, jars...) put on the tables, sills, shelves and the free floor of every room.
Called from build_lab.py after the flat's own sets: flat_props(F, mesh_bbox). Deterministic (fixed seed), so the table never churns.
Sizes: the kitchen's props are drawn about twice as big as real things, the V3 ones at true size - SCALE says how much to take."""
import math
import random

SEED = 2911

# scale by prefix, and exceptions (name -> scale)
PREFIX_SCALE = (('SM_V31_', 1.0), ('SM_V3_', 1.0), ('SM_L_', 0.8), ('SM_K_', 0.55))
SCALE = {
    'SM_L_Sock': 0.5, 'SM_L_Coin': 0.35, 'SM_L_SodaCan': 0.6, 'SM_L_ToyCar': 0.7, 'SM_L_ToyTrain': 0.8, 'SM_L_ToyMouse': 0.7,
    'SM_L_Charger': 0.6, 'SM_L_Controller': 0.6, 'SM_L_PowerStrip': 0.6, 'SM_L_Magazines': 0.8, 'SM_L_YarnBall': 0.5,
    'SM_K_TennisBall': 0.4, 'SM_K_CardboardBox': 0.55, 'SM_K_FlourSack': 0.6, 'SM_K_GroceryBag': 0.5, 'SM_K_Newspaper': 0.55,
    'SM_V3_DogFoodBag': 1.1, 'SM_V3_Balloon': 1.0,
}

# the surfaces: (id, x0, x1, y0, y1, z of the top, [models]) - metres of the flat, kept clear of what already stands there
SURFACES = [
    ('ktable', 1.86, 2.34, 1.06, 1.74, 0.76, ['SM_K_Plate', 'SM_K_Mug', 'SM_K_SugarBowl', 'SM_K_Shaker', 'SM_K_TeaBag']),
    # v15.10: what used to lie on the kitchen floor stands where people keep it
    ('ktable2', 1.43, 1.85, 1.04, 1.76, 0.76, ['SM_K_MilkCarton', 'SM_K_ButterTub', 'SM_K_FruitBowl']),
    ('kwtA', 0.05, 0.60, 1.71, 2.07, 0.855, ['SM_K_KnifeBlock', 'SM_K_CuttingBoard']),
    ('ftop', 0.06, 0.58, 0.50, 1.12, 1.86, ['SM_V3_CerealBox', 'SM_K_PastaBox', 'SM_K_CookieTin']),
    ('ksill', 0.90, 1.70, 0.04, 0.20, 0.88, ['SM_K_SpiceJar', 'SM_K_JarSugar', 'SM_K_Matchbox']),
    ('tvstand', 3.16, 3.54, 2.02, 2.54, 0.50, ['SM_L_Controller', 'SM_L_Charger']),
    ('ftable', 5.15, 6.45, 1.35, 2.25, 0.76, ['SM_L_BiscuitPlate', 'SM_L_SnackBowl', 'SM_L_SodaCan', 'SM_L_Magazines', 'SM_K_Newspaper']),
    ('lsill', 4.65, 5.45, 0.04, 0.20, 0.88, ['SM_V3_Glasses']),
    ('sofa', 7.58, 8.10, 0.95, 2.75, 0.46, ['SM_L_YarnBall', 'SM_V3_KnitNeedle', 'SM_L_Sock']),
    ('toybox', 5.78, 6.26, 3.96, 4.29, 0.41, ['SM_L_ToyMouse', 'SM_V31_BoardBooks', 'SM_K_TennisBall']),
    ('washer', 0.06, 0.54, 5.56, 6.04, 0.86, ['SM_K_Detergent', 'SM_K_Sponge']),
    ('gshelf', 8.04, 8.38, -1.36, -0.94, 1.21, ['SM_V3_PickleJar', 'SM_V3_JamJar', 'SM_K_JarJam']),
]

# v15.10: what stands inside (shelf heights measured in the game: heavy probe): the wall cabinets, the fridge, under the TV
K = lambda *n: ['SM_K_' + x for x in n]
V = lambda *n: ['SM_V3_' + x for x in n]
_N1, _N2, _W0, _W1, _W2 = (0.88, 1.40, 3.35, 3.56), (1.48, 2.00, 3.35, 3.56), (0.04, 0.26, 2.44, 2.96), (0.04, 0.26, 1.84, 2.36), (0.04, 0.26, 1.24, 1.76)
_FR = (0.08, 0.48, 0.52, 1.06)
INSIDE = []
for _id, _r, _z, _n in (
        ('n1a', _N1, 1.469, K('Mug', 'Mug', 'Mug', 'SugarBowl')), ('n1b', _N1, 1.685, V('TeaCup', 'TeaCup', 'TeaCup') + K('SpiceJar', 'SpiceJar')), ('n1c', _N1, 1.904, K('JarSugar', 'JarJam') + V('JamJar')),
        ('n2a', _N2, 1.469, K('SpiceJar', 'SpiceJar', 'SpiceJar', 'Shaker', 'Shaker', 'JarJam')), ('n2b', _N2, 1.685, K('TinCan', 'TinCan')), ('n2c', _N2, 1.904, V('PickleJar', 'JamJar') + K('JarSugar')),
        ('w0a', _W0, 1.469, K('Mug', 'Mug') + V('TeaCup')), ('w0b', _W0, 1.685, K('JarJam', 'JarJam', 'SpiceJar')), ('w0c', _W0, 1.904, V('PickleJar') + K('TinCan')),
        ('w1a', _W1, 1.469, K('JarSugar', 'SugarBowl')), ('w1b', _W1, 1.685, V('JamJar', 'JamJar') + K('SpiceJar')), ('w1c', _W1, 1.904, K('Matchbox', 'JarJam')),
        ('w2b', _W2, 1.685, K('Mug', 'Mug', 'Shaker')), ('w2c', _W2, 1.904, K('TinCan', 'JarSugar')),
        ('f1', _FR, 0.465, K('MilkCarton') + V('ColaBottle')), ('f2', _FR, 0.865, K('EggTray', 'ButterTub', 'CheeseWedge')), ('f3', _FR, 1.065, V('JamJar', 'PickleJar') + K('JarJam')), ('f4', _FR, 1.279, K('IceCreamTub')),
        ('tvlow', (3.18, 3.52, 1.10, 1.50), 0.268, ['SM_L_Magazines'])):
    INSIDE.append(('in_' + _id,) + _r + (_z, _n))
SURFACES += INSIDE

# what lies about on the floor, by room (the rest of the props not placed above)
FLOOR = {
    # v15.10 (the owner): a clean floor. Only what a tidy home keeps there, along the walls (WALL); one toy where a child plays.
    'kitchen': ['SM_K_PetBowl'],
    'living': ['SM_V3_GiftBox', 'SM_L_ToyCar'],
    'bedroom': ['SM_K_CarTrack', 'SM_V3_GiftBox', 'SM_V3_KidDrawing'],
    'hall': ['SM_K_Dustpan'],
    'loggia': ['SM_V3_DogFoodBag', 'SM_K_FlourSack', 'SM_K_CardboardBox'],
}
WALL = ('SM_K_PetBowl', 'SM_V3_GiftBox', 'SM_K_Dustpan', 'SM_K_GroceryBag')   # these stand against a wall in any room
SOLID = ('furn', 'top', 'climb', 'wall', 'shell', 'shell_in', 'glass')
# the doorways (their middle, metres): nothing is put on the floor within KEEP of one, so a person and a squad walk through
DOORS = [(2.5, 3.66), (3.9, 3.66), (1.2, 5.06), (2.36, 5.06), (3.73, 5.06), (4.54, 4.4), (2.4, -0.15), (6.4, -0.15), (3.65, 6.9), (0.3, 2.82)]
KEEP = 0.9
NARROW = ('corridor', 'hall', 'loggia')   # here the things lie along a wall, the middle stays free


def _scale(name):
    if name in SCALE:
        return SCALE[name]
    for p, s in PREFIX_SCALE:
        if name.startswith(p):
            return s
    return 0.8


def flat_props(F, mesh_bbox):
    rng = random.Random(SEED)
    cnt = {}
    placed = 0
    skipped = []
    UU = 1900.0

    def put(gid, name, cx, cy, ztop, yaw):
        nonlocal placed
        b0, b1 = mesh_bbox(name)
        s = _scale(name)
        c, sn = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        ox, oy = (b0[0] + b1[0]) / 2.0 * s, (b0[1] + b1[1]) / 2.0 * s
        px, py = cx - (ox * c - oy * sn), cy - (ox * sn + oy * c)
        z = ztop - b0[2] * s
        k = cnt.get(name, 0)
        cnt[name] = k + 1
        F.place(gid, name, (px, py, z), yaw=yaw, scale=s, index=k)
        placed += 1

    def foot(name, yaw):
        b0, b1 = mesh_bbox(name)
        s = _scale(name)
        w, d = (b1[0] - b0[0]) * s, (b1[1] - b0[1]) * s
        a = math.radians(yaw)
        return abs(w * math.cos(a)) + abs(d * math.sin(a)), abs(w * math.sin(a)) + abs(d * math.cos(a))

    # --- surfaces: a row by row packing inside the rectangle
    for sid, x0, x1, y0, y1, zt, names in SURFACES:
        x, y, rowh = x0 + 0.02, y0 + 0.02, 0.0
        for n in names:
            try:
                yaw = rng.choice([0, 30, 90, 150, 200, 270])
                w, d = foot(n, yaw)
            except KeyError:
                skipped.append(n)
                continue
            if x + w > x1:
                x, y, rowh = x0 + 0.02, y + rowh + 0.03, 0.0
            if x + w > x1 + 1e-6 or y + d > y1 + 1e-6:
                skipped.append(n + '@' + sid)
                continue
            put('p_' + sid + '_' + n[3:], n, x + w / 2.0, y + d / 2.0, zt, yaw)
            x += w + 0.03
            rowh = max(rowh, d)

    # --- floor: free spots by sampling, clear of every solid box, of the room edges and of each other
    solids = []
    for b in F.boxes:
        if b['kind'] in SOLID and not b.get('nocol'):
            c, s = b['c'], b['s']
            if c[2] - s[2] / 2.0 < 1.0:
                solids.append((c[0] - s[0] / 2.0, c[0] + s[0] / 2.0, c[1] - s[1] / 2.0, c[1] + s[1] / 2.0))
    taken = []
    for room in F.rooms:
        rid = room['id'] if isinstance(room, dict) else room[0]
        rect = room['rect'] if isinstance(room, dict) else room[1]
        names = FLOOR.get(rid)
        if not names:
            continue
        for n in names:
            m = 0.12 if rid in NARROW or n in WALL else 0.45
            rx0, ry0, rx1, ry1 = rect[0] + m, rect[1] + m, rect[2] - m, rect[3] - m
            try:
                yaw = rng.choice([0, 20, 45, 90, 135, 180, 250, 300])
                w, d = foot(n, yaw)
            except KeyError:
                skipped.append(n)
                continue
            ok = False
            for _ in range(400):
                cx, cy = rng.uniform(rx0 + w / 2, rx1 - w / 2), rng.uniform(ry0 + d / 2, ry1 - d / 2)
                if rid in NARROW:   # against the longer walls
                    if rect[2] - rect[0] > rect[3] - rect[1]: cy = rng.choice([ry0 + d / 2, ry1 - d / 2])
                    else: cx = rng.choice([rx0 + w / 2, rx1 - w / 2])
                elif n in WALL:
                    e = rng.randrange(4)
                    if e < 2: cy = (ry0 + d / 2, ry1 - d / 2)[e]
                    else: cx = (rx0 + w / 2, rx1 - w / 2)[e - 2]
                if any((cx - dx) ** 2 + (cy - dy) ** 2 < (KEEP + max(w, d) / 2) ** 2 for dx, dy in DOORS):
                    continue
                a0, a1, b0_, b1_ = cx - w / 2 - 0.12, cx + w / 2 + 0.12, cy - d / 2 - 0.12, cy + d / 2 + 0.12
                if any(a0 < sx1 and a1 > sx0 and b0_ < sy1 and b1_ > sy0 for sx0, sx1, sy0, sy1 in solids):
                    continue
                if any(a0 < tx1 and a1 > tx0 and b0_ < ty1 and b1_ > ty0 for tx0, tx1, ty0, ty1 in taken):
                    continue
                taken.append((cx - w / 2, cx + w / 2, cy - d / 2, cy + d / 2))
                put('p_' + rid + '_' + n[3:], n, cx, cy, 0.0, yaw)
                ok = True
                break
            if not ok:
                skipped.append(n + '@' + rid)
    print('flat_props: %d props placed%s' % (placed, ('; skipped: ' + ', '.join(skipped)) if skipped else ''))
