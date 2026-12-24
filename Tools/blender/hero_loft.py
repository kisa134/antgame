# -*- coding: utf-8 -*-
# v15.0, the loft (Tools/levellab/variant_loft.py): its own big things, SM_B2_*. Executed by hero_flat.py after hero_flat_more.py
# (shares their names). Same frame: X right, Z up, metres, and flat_y = -y (yaw 0): fy() below turns a flat offset into the model's.
#   blender --background --factory-startup --python hero_flat.py -- loft all
if ROOM == "loft": HL.LIMIT = 42000; HL.budget.__defaults__ = (42000,)      # (big things: a window of 12 m2, a staircase)
DK, DKB = 2.55, 2.40          # the mezzanine's floor and its underside

def BSTEEL(): return M("BlackSteel", lambda n: H.metal(n, (0.055, 0.056, 0.062), 0.42))
def GALV():   return M("CableSteel", lambda n: H.metal(n, (0.60, 0.61, 0.63), 0.30))
def bx(name, x0, x1, f0, f1, z0, z1, m, bev=0.004, seg=2, **k):
    """a box given in the flat's offsets (f = flat y)"""
    return box(name, x0, x1, -max(f0, f1), -min(f0, f1), z0, z1, m, bev, seg, **k)
def fp(pts): return [(x, -f, z) for x, f, z in pts]
def bolts(parts, pts, axis, part, r=0.012, h=0.008):
    for x, f, z in pts:
        parts.append((cyl("BoltHead", r, h, (x, -f, z), GALV(), axis, 6), part))

def build_mezz_rail():
    """the edge of the mezzanine: rolled steel channel round the deck, the column under its corner, posts, an oak handrail and five
    steel cables with turnbuckles (origin: the floor under the corner of the deck)"""
    hs = Hulls(); parts = []; bs = BSTEEL(); oakx, oaky = W_OAK("X"), W_OAK("Y"); gv = GALV()
    LX, LY = -3.6, 3.8
    # channel: web and two flanges
    for nm, a in (("WebS", (LX, 0.022, -0.012, 0.0, DKB - 0.02, DK + 0.004)), ("FlT", (LX, 0.022, -0.045, 0.0, DK - 0.008, DK + 0.004)), ("FlB", (LX, 0.022, -0.045, 0.0, DKB - 0.02, DKB - 0.008)),
                  ("WebE", (0.0, 0.012, 0.0, LY, DKB - 0.02, DK + 0.004)), ("FlTE", (0.0, 0.038, 0.0, LY, DK - 0.008, DK + 0.004)), ("FlBE", (0.0, 0.038, 0.0, LY, DKB - 0.02, DKB - 0.008))):
        o = bx(nm, *a, bs, 0.002, 2); parts.append((o, 0)); hs.add(o)
    bolts(parts, [(x, -0.016, 2.475) for x in (-3.4, -2.6, -1.8, -1.0, -0.2)], "Y", 0); bolts(parts, [(0.016, y, 2.475) for y in (0.3, 1.1, 1.9, 2.7, 3.5)], "X", 0)
    # the column: an H profile on a base plate
    cx, cy = -0.07, 0.07
    for a in ((cx - 0.05, cx + 0.05, cy - 0.05, cy - 0.041, 0.012, DKB), (cx - 0.05, cx + 0.05, cy + 0.041, cy + 0.05, 0.012, DKB), (cx - 0.004, cx + 0.004, cy - 0.041, cy + 0.041, 0.012, DKB)):
        parts.append((bx("Col", *a, bs, 0.0015, 1), 1))
    parts.append((bx("Base", cx - 0.09, cx + 0.09, cy - 0.09, cy + 0.09, 0.0, 0.012, bs, 0.003), 1)); hs.box(cx - 0.05, cx + 0.05, -cy - 0.05, -cy + 0.05, 0, DKB)
    bolts(parts, [(cx + sx * 0.07, cy + sy * 0.07, 0.017) for sx in (-1, 1) for sy in (-1, 1)], "Z", 1, 0.01, 0.01)
    # posts, handrail, cables
    zt = DK + 0.90
    sp = [(x, 0.012) for x in (LX + 0.03, -2.7, -1.8, -0.9)]; ep = [(-0.012, y) for y in (0.97, 1.95, 2.90)]
    for i, (x, y) in enumerate(sp + [(-0.012, 0.012)] + ep):
        ns = i < 4
        a = (x - 0.005, x + 0.005, y - 0.022, y + 0.022) if ns else (x - 0.022, x + 0.022, y - 0.005, y + 0.005) if i > 4 else (x - 0.016, x + 0.016, y - 0.016, y + 0.016)
        o = bx("Post", *a, DK, zt - 0.03, bs, 0.0015, 1); parts.append((o, 2)); hs.add(o)
        parts.append((bx("PostFoot", x - 0.032, x + 0.032, y - 0.0 if not ns and i > 4 else y - 0.012, y + 0.045, DK, DK + 0.008, bs, 0.002), 2))
    o = bx("HandrailS", LX, 0.018, -0.018, 0.042, zt - 0.03, zt, oakx, 0.008, 3); parts.append((o, 3)); hs.add(o)
    o = bx("HandrailE", -0.042, 0.018, 0.042, 2.93, zt - 0.03, zt, oaky, 0.008, 3); parts.append((o, 4)); hs.add(o)
    for z in (0.14, 0.29, 0.44, 0.59, 0.74):
        parts.append((pipe("Cable", [fp([(LX, 0.012, DK + z), (-0.012, 0.012, DK + z)]), fp([(-0.012, 0.012, DK + z), (-0.012, 2.90, DK + z)])], 0.0042, gv), 2))
        for a, b in (((-0.22, 0.012), "X"), ((-0.012, 0.22), "Y")):
            parts.append((cyl("Turnbuckle", 0.010, 0.09, (a[0], -a[1], DK + z), gv, b, 10), 2))
    return parts, hs

def build_stairs():
    """the steep loft stairs: eleven oak treads with worn noses between two steel stringers, a pipe handrail (origin: the floor under the front of the first tread)"""
    hs = Hulls(); parts = []; bs = BSTEEL(); oak = W_OAK("X"); n = 11; rise = DK / (n + 1)
    R = random.Random(15)
    for k in range(n):
        y0, z = k * 0.22, rise * (k + 1)
        o = bx("Tread", -0.335, 0.335, y0, y0 + 0.25, z - 0.04, z, oak, 0.007, 3); parts.append((o, 1 + k % 5)); hs.add(o)
        parts.append((bx("Nose", -0.30, 0.30, y0 + 0.012, y0 + 0.034, z - 0.001, z + 0.0022, M("GripTape", H.rubber, (0.05, 0.05, 0.05), 0.9), 0.0008, 1), 1 + k % 5))
        for s in (-1, 1):
            parts.append((bx("Bracket", s * 0.335, s * 0.29, y0 + 0.05, y0 + 0.20, z - 0.046, z - 0.040, bs, 0.001, 1), 0))
            bolts(parts, [(s * 0.312, y0 + 0.125, z - 0.05)], "Z", 0, 0.008, 0.008)
    a = math.atan2(rise, 0.22); L_ = 2.62 / math.cos(a)
    for s in (-1, 1):
        x0, x1 = sorted((s * 0.337, s * 0.349))
        pts = [(-0.06, 0.0), (0.10, 0.0), (2.60, 2.60 * rise / 0.22 - 0.09), (2.60, DK), (2.42, DK), (-0.06, 0.21)]
        o = extrude("Stringer", [(-f, z) for f, z in pts], x0, x1, bs, 0.002); parts.append((o, 0))
    rail = [(0.36, 0.05, 1.02), (0.36, 2.35, 1.02 + 2.30 * rise / 0.22)]
    parts.append((cord("Rail", fp([(0.36, 0.02, 0.24), (0.36, 0.03, 0.9), rail[0], (0.36, 0.3, 1.02 + 0.25 * rise / 0.22), (0.36, 1.2, 1.02 + 1.15 * rise / 0.22), rail[1], (0.36, 2.45, 3.34), (0.36, 2.46, 3.2), (0.36, 2.46, 2.56)]), 0.017, bs, 5), 6))
    for f in (0.75, 1.55):
        parts.append((pipe("Baluster", [fp([(0.36, f, f * rise / 0.22 + 0.08), (0.36, f, 1.02 + (f - 0.05) * rise / 0.22)])], 0.010, bs), 6))
    return parts, hs

def build_big_window():
    """the workshop window 3.6 x 3.4 m: steel frame, glazing bars five by four, an opening vent with a peg stay, putty lines, a deep oak sill
    (origin: the middle of the opening's foot, in the plane of the glass)"""
    hs = Hulls(); parts = []; bs = BSTEEL(); W, Hh = 1.8, 3.4
    for a in ((-W, W, -0.03, 0.03, 0, 0.055), (-W, W, -0.03, 0.03, Hh - 0.055, Hh), (-W, -W + 0.055, -0.03, 0.03, 0.055, Hh - 0.055), (W - 0.055, W, -0.03, 0.03, 0.055, Hh - 0.055)):
        o = bx("Frame", *a, bs, 0.004); parts.append((o, 0)); hs.add(o)
    xs = [-W + 2 * W * k / 5 for k in range(1, 5)]; zs = [Hh * k / 4 for k in range(1, 4)]
    for x in xs:
        o = bx("BarV", x - 0.014, x + 0.014, -0.022, 0.022, 0.05, Hh - 0.05, bs, 0.003); parts.append((o, 1)); hs.add(o); parts.append((bx("BarVf", x - 0.024, x + 0.024, -0.004, 0.004, 0.05, Hh - 0.05, bs, 0.001, 1), 1))
    for z in zs:
        o = bx("BarH", -W + 0.05, W - 0.05, -0.020, 0.020, z - 0.013, z + 0.013, bs, 0.003); parts.append((o, 2)); hs.add(o); parts.append((bx("BarHf", -W + 0.05, W - 0.05, -0.004, 0.004, z - 0.023, z + 0.023, bs, 0.001, 1), 2))
    x0, x1, z0, z1 = xs[1] + 0.02, xs[2] - 0.02, zs[1] + 0.02, zs[2] - 0.02         # the vent: its own frame, tilted into the room
    rot = Matrix.Translation((0, 0, z0)) @ Matrix.Rotation(math.radians(16), 4, "X") @ Matrix.Translation((0, 0, -z0))
    for a in ((x0, x1, 0.03, 0.055, z0, z0 + 0.03), (x0, x1, 0.03, 0.055, z1 - 0.03, z1), (x0, x0 + 0.03, 0.03, 0.055, z0 + 0.03, z1 - 0.03), (x1 - 0.03, x1, 0.03, 0.055, z0 + 0.03, z1 - 0.03)):
        parts.append((mv(bx("Vent", *a, bs, 0.003), rot), 3))
    parts.append((cord("Stay", fp([(0.0, 0.05, z0 + 0.02), (0.0, 0.10, z0 - 0.08), (0.02, 0.09, z0 - 0.34)]), 0.006, BRASS()), 3))
    o = bx("Sill", -W - 0.06, W + 0.06, 0.03, 0.46, -0.045, -0.002, W_OAK("X"), 0.007, 3); parts.append((o, 4)); hs.add(o)
    for x in (-1.5, -0.5, 0.5, 1.5):
        parts.append((bx("Corbel", x - 0.012, x + 0.012, 0.15, 0.40, -0.075, -0.045, bs, 0.002), 4)); parts.append((bx("CorbelV", x - 0.012, x + 0.012, 0.15, 0.162, -0.28, -0.045, bs, 0.002), 4))
    return parts, hs

def build_light_string():
    """a rubber festoon cable with bulbs from the mezzanine's rail over the birthday table to the top of the window, one tail hanging
    down on the table: the ants' cableway (origin: the floor under the cable's lowest point)"""
    hs = Hulls(); parts = []; rub = M("FestoonRubber", H.rubber, (0.035, 0.035, 0.04), 0.65); bk = BLACKP()
    glow = M("Bulb", lambda n: emissive(n, (1.0, 0.80, 0.50), 5.0))
    def span(a, b, sag, n=22):
        return [(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t - 4 * sag * t * (1 - t)) for t in [k / n for k in range(n + 1)]]
    A_, B_, C_ = (-1.75, 1.55, 3.47), (0, 0, 2.95), (1.75, -1.74, 3.78)
    s1, s2 = span(A_, B_, 0.16), span(B_, C_, 0.14)
    parts.append((pipe("Cable", [fp(s1 + s2[1:])], 0.0085, rub), 0))
    def lamp(p, part):
        x, f, z = p
        parts.append((cyl("Socket", 0.016, 0.050, (x, -f, z - 0.030), bk, "Z", 14, 0.002), part)); parts.append((cyl("Collar", 0.0195, 0.008, (x, -f, z - 0.054), bk, "Z", 14), part))
        parts.append((lathe("Glass", [(0, -0.075), (0.012, -0.073), (0.026, -0.060), (0.031, -0.043), (0.027, -0.024), (0.016, -0.008), (0.012, 0.0)], glow, (x, -f, z - 0.056), 14), part))
    for k in range(2, 22, 3): lamp(s1[k], 1)
    for k in range(2, 22, 3): lamp(s2[k], 2)
    tail = [(0, 0, 2.95), (0.01, 0.0, 2.4), (-0.012, 0.01, 1.8), (0.01, -0.006, 1.2), (0.0, 0.0, 0.86), (0.03, 0.02, 0.775), (0.10, 0.05, 0.772), (0.13, 0.13, 0.772), (0.05, 0.17, 0.772), (-0.03, 0.12, 0.772), (0.0, 0.04, 0.782)]
    parts.append((cord("Tail", fp(tail), 0.0085, rub, 6), 3))
    for z in (2.55, 2.12, 1.70): lamp((0.004, 0.0, z), 3)
    for (x, f, z) in (A_, C_):
        parts.append((bx("Hook", x - 0.02, x + 0.02, f - 0.02, f + 0.02, z - 0.012, z + 0.012, GALV(), 0.004), 0))
    hs.box(-0.02, 0.02, -0.02, 0.02, 0.78, 2.95)
    return parts, hs

def _leaf(name, L_, W_, mx, m, seed, notch=0.62, thick=0.0035):
    """a split leaf along +X from its stem: a heart outline cut by deep notches between the veins, arched and drooping"""
    R = random.Random(seed); n = 36; q = 5; bm = bmesh.new(); mid = []
    def zc(u, v): return -0.42 * L_ * u * u + 0.10 * L_ * u - 0.55 * (v * v) / max(W_, 1e-3) * 0.55
    ph = R.uniform(-0.06, 0.06)
    for i in range(n + 1):
        u = i / n
        mid.append(bm.verts.new((L_ * u, 0, zc(u, 0) - 0.006 * math.sin(PI * u))))
    for s in (-1, 1):
        prev = None
        for i in range(n + 1):
            u = i / n
            wd = W_ * 0.5 * (math.sin(PI * min(1.0, 0.12 + 0.88 * u ** 0.78)) ** 0.75)
            lob = 0.5 + 0.5 * math.cos((u * 6.0 + ph) * 2 * PI)
            cut_ = 1.0 - notch * (lob ** 7) * (1.0 if 0.12 < u < 0.93 else 0.0)
            row = [mid[i]]
            for k in range(1, q + 1):
                v = wd * cut_ * k / q
                x = L_ * u + 0.33 * v - (0.16 * L_ * (1 - u) ** 5 if k > 2 else 0)
                row.append(bm.verts.new((x, s * v, zc(u, v) + 0.006 * L_ / 0.4 * math.cos((u * 6.0 + ph) * 2 * PI) * (k / q))))
            if prev:
                for k in range(q):
                    f = (prev[k], row[k], row[k + 1], prev[k + 1])
                    try: bm.faces.new(f if s > 0 else f[::-1])
                    except ValueError: pass
            prev = row
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = H.link(bpy.data.objects.new(name, me)); o.data.materials.append(m); o.matrix_world = mx
    sd = o.modifiers.new("solid", "SOLIDIFY"); sd.thickness = thick; sd.offset = 0
    for p in o.data.polygons: p.use_smooth = True
    return o

def build_monstera():
    """a monstera two metres tall in a terracotta pot: a moss pole, arching stems, split leaves as big as terraces (origin: under the pot)"""
    hs = Hulls(); parts = []; R = random.Random(77)
    terra = M("Terracotta", lambda n: H.plastic(n, (0.56, 0.25, 0.14), 0.86, 0.12, 0.35)); soil = M("PotSoil", lambda n: H.plastic(n, (0.085, 0.055, 0.035), 0.95, 0.5, 0.2))
    leafm = [M("MonsteraLeaf%d" % i, lambda n, c=c: H.plastic(n, c, 0.34, 0.05, 0.10)) for i, c in enumerate(((0.045, 0.17, 0.055), (0.065, 0.23, 0.07), (0.12, 0.33, 0.09)))]
    stemm = M("MonsteraStem", lambda n: H.plastic(n, (0.13, 0.25, 0.09), 0.5, 0.05, 0.1)); moss = TERRY("MossPole", (0.20, 0.17, 0.09))
    pot = lathe("Pot", [(0, 0.012), (0.125, 0.012), (0.132, 0.0), (0.140, 0.004), (0.176, 0.27), (0.192, 0.272), (0.196, 0.278), (0.198, 0.335), (0.192, 0.342), (0.172, 0.342), (0.168, 0.33), (0.166, 0.29), (0, 0.288)], terra, (0, 0, 0), 40)
    parts.append((pot, 0)); hs.add(pot)
    parts.append((ball("Soil", 0.165, 0.165, 0.025, (0, 0, 0.300), soil, None, 28), 0))
    parts.append((lathe("Saucer", [(0, 0.004), (0.17, 0.004), (0.215, 0.028), (0.222, 0.026), (0.176, 0.0), (0, 0.0)], terra, (0, 0, 0), 40), 0))
    pole = cyl("Pole", 0.034, 1.62, (0, 0, 0.29 + 0.81), moss, "Z", 18, 0.006); parts.append((pole, 1)); hs.add(pole)
    for k in range(9):
        z = 0.42 + 0.17 * k
        parts.append((pipe("Twine", [[(0.0352 * math.cos(t * 0.6), 0.0352 * math.sin(t * 0.6), z + 0.0012 * t) for t in range(12)]], 0.0018, THREAD()), 1))
    main_ = cr([(0.05, 0.03, 0.29), (0.048, 0.02, 0.6), (0.02, 0.046, 0.95), (-0.03, 0.036, 1.3), (-0.046, 0.0, 1.62), (-0.01, -0.03, 1.95)], 6)
    parts.append((pipe("Stem", [main_], 0.013, stemm), 1))
    # leaves: (where on the pole, compass angle in the model's frame, reach, size). Kept off the wall (+X) and off the walk behind.
    spec = [(0.45, 200, 0.42, 0.34), (0.55, 100, 0.40, 0.36), (0.70, 285, 0.44, 0.38), (0.85, 160, 0.50, 0.42), (1.00, 60, 0.30, 0.36), (1.10, 235, 0.52, 0.46), (1.25, 300, 0.40, 0.42),
            (1.38, 130, 0.50, 0.46), (1.50, 190, 0.56, 0.48), (1.62, 262, 0.44, 0.44), (1.72, 40, 0.26, 0.34), (1.85, 150, 0.40, 0.40), (1.92, 225, 0.30, 0.32)]
    for i, (z, a, reach, size) in enumerate(spec):
        ang = math.radians(a + R.uniform(-8, 8)); d = Vector((math.cos(ang), math.sin(ang), 0)); up = R.uniform(0.20, 0.32)
        end = Vector((0, 0, z)) + d * reach + Vector((0, 0, up))
        parts.append((pipe("Petiole", [cr([tuple(d * 0.02 + Vector((0, 0, z - 0.04))), tuple(d * reach * 0.35 + Vector((0, 0, z + up * 0.62))), tuple(end)], 7)], 0.0075, stemm), 2 + i % 3))
        mx = Matrix.Translation(end) @ Matrix.Rotation(ang, 4, "Z") @ Matrix.Rotation(math.radians(R.uniform(4, 16)), 4, "Y") @ Matrix.Rotation(math.radians(R.uniform(-10, 10)), 4, "X")
        parts.append((_leaf("Leaf%d" % i, size, size * 0.95, mx, leafm[i % 3 if i > 9 else i % 2], 100 + i), 2 + i % 3))
    roll = Matrix.Translation((-0.01, -0.03, 1.95)) @ Matrix.Rotation(math.radians(-78), 4, "Y")
    parts.append((_leaf("Young", 0.22, 0.05, roll, leafm[2], 9, 0.0), 1))
    return parts, hs

def build_bike():
    """a city bicycle parked behind the bookshelf: steel frame in racing green, chromed bars, a leather saddle, a bell, a chain with its guard,
    mudguards and a rear rack (origin: the floor under the middle of its wheelbase; it faces +X)"""
    hs = Hulls(); parts = []; fr = M("BikeGreen", glossy, (0.035, 0.14, 0.10), 0.18, 0.7); ch = CHROME(); rub = RUBK(); al = M("Alu", H.metal, (0.74, 0.75, 0.77), 0.38)
    lea = M("SaddleLeather", lambda n: H.plastic(n, (0.30, 0.13, 0.05), 0.45, 0.06, 0.35)); r = 0.335; wb = 0.52
    def ringp(cx, rad, y=0.0, n=48, a0=0, a1=360): return [(cx + rad * math.cos(math.radians(a0 + (a1 - a0) * k / n)), y, r + rad * math.sin(math.radians(a0 + (a1 - a0) * k / n))) for k in range(n + (0 if a1 - a0 == 360 else 1))]
    for i, cx in enumerate((-wb, wb)):
        parts.append((pipe("Tyre", [ringp(cx, r - 0.017)], 0.017, rub, True), 1 + i)); parts.append((pipe("Rim", [ringp(cx, r - 0.040, s * 0.008) for s in (-1, 1)], 0.008, al, True), 1 + i))
        parts.append((cyl("Hub", 0.020, 0.075, (cx, 0, r), al, "Y", 16, 0.003), 1 + i)); parts.append((cyl("Axle", 0.008, 0.125, (cx, 0, r), ch, "Y", 10), 1 + i))
        sp = []
        for k in range(28):
            a = 2 * PI * k / 28; b = a + (0.55 if k % 4 < 2 else -0.55); s = 1 if k % 2 else -1
            sp.append([(cx + 0.019 * math.cos(b), s * 0.032, r + 0.019 * math.sin(b)), (cx + (r - 0.045) * math.cos(a), s * 0.004, r + (r - 0.045) * math.sin(a))])
        parts.append((pipe("Spokes", sp, 0.0016, ch), 1 + i))
        parts.append((pipe("Mudguard", [ringp(cx, r + 0.016, y, 30, 25 if i else 15, 165 if i else 200) for y in (-0.018, -0.009, 0, 0.009, 0.018)], 0.006, fr), 1 + i))
    bb = (-0.09, 0.0, 0.285); st = (-0.22, 0.0, 0.80); hd0 = (0.36, 0.0, 0.62); hd1 = (0.325, 0.0, 0.80); ra = (-wb, 0.0, r); fa = (wb, 0.0, r)
    parts.append((pipe("Tubes", [[bb, st], [(-0.21, 0, 0.765), (0.33, 0, 0.775)], [bb, hd0]], 0.0165, fr), 0)); parts.append((pipe("Head", [[hd0, hd1]], 0.021, fr), 0))
    parts.append((pipe("Stays", [[(bb[0], s * 0.02, bb[2]), (ra[0], s * 0.055, r)] for s in (-1, 1)] + [[(st[0] + 0.01, s * 0.018, 0.755), (ra[0], s * 0.055, r)] for s in (-1, 1)], 0.008, fr), 0))
    parts.append((pipe("Fork", [cr([(0.362, s * 0.03, 0.60), (0.405, s * 0.045, 0.48), (0.46, s * 0.05, 0.38), (wb, s * 0.05, r)], 4) for s in (-1, 1)], 0.0105, fr), 2))
    parts.append((pipe("SeatPost", [[st, (-0.245, 0, 0.90)]], 0.0125, ch), 3)); parts.append((pipe("Stem", [[hd1, (0.31, 0, 0.93), (0.36, 0, 0.955)]], 0.0125, ch), 3))
    bar = cr([(0.13, -0.205, 0.985), (0.24, -0.20, 1.0), (0.335, -0.13, 0.985), (0.36, 0.0, 0.955), (0.335, 0.13, 0.985), (0.24, 0.20, 1.0), (0.13, 0.205, 0.985)], 6)
    parts.append((pipe("Bars", [bar], 0.011, ch), 3))
    for s in (-1, 1): parts.append((pipe("Grip", [[(0.135, s * 0.205, 0.985), (0.225, s * 0.201, 0.998)]], 0.0165, lea), 3))
    parts.append((ball("Bell", 0.026, 0.026, 0.017, (0.29, -0.165, 1.018), ch), 3))
    parts.append((loft("Saddle", [[(-0.375 + 0.28 * t, w_ * math.cos(a), 0.925 + 0.016 * math.sin(a) + 0.008 * (1 - t)) for a in [2 * PI * k / 14 for k in range(14)]]
                                 for t, w_ in ((0, 0.045), (0.06, 0.080), (0.22, 0.088), (0.42, 0.062), (0.62, 0.032), (0.85, 0.022), (1.0, 0.014))], lea), 3))
    parts.append((pipe("SaddleSprings", [[(-0.33 + 0.012 * math.cos(t * 0.9), s * 0.045 + 0.012 * math.sin(t * 0.9), 0.875 + 0.0013 * t) for t in range(30)] for s in (-1, 1)], 0.003, ch), 3))
    parts.append((cyl("Chainring", 0.085, 0.004, (bb[0], -0.045, bb[2]), al, "Y", 32), 0)); parts.append((cyl("BBShell", 0.024, 0.075, bb, fr, "Y", 18), 0))
    parts.append((pipe("Chain", [[(bb[0], -0.045, bb[2] + 0.087), (ra[0], -0.045, r + 0.036)], [(bb[0], -0.045, bb[2] - 0.087), (ra[0], -0.045, r - 0.036)]], 0.005, STEEL()), 0))
    for s, a in ((-1, -40), (1, 140)):
        e = (bb[0] + 0.165 * math.cos(math.radians(a)), s * 0.065, bb[2] + 0.165 * math.sin(math.radians(a)))
        parts.append((pipe("Crank", [[(bb[0], s * 0.055, bb[2]), e]], 0.009, al), 0)); parts.append((box("Pedal", e[0] - 0.045, e[0] + 0.045, min(e[1], e[1] + s * 0.075), max(e[1], e[1] + s * 0.075), e[2] - 0.011, e[2] + 0.011, rub, 0.003, 2), 0))
    rk = [[(-0.80, s * 0.055, 0.745), (-0.36, s * 0.055, 0.745)] for s in (-1, 1)] + [[(x, -0.055, 0.745), (x, 0.055, 0.745)] for x in (-0.80, -0.68, -0.52, -0.36)] + [[(-0.60, s * 0.055, 0.745), (-wb, s * 0.058, r)] for s in (-1, 1)]
    parts.append((pipe("Rack", rk, 0.006, BSTEEL()), 3))
    parts.append((pipe("KickStand", [[(-0.20, 0.03, 0.27), (-0.24, 0.135, 0.008)]], 0.008, STEEL()), 0)); parts.append((cyl("Lamp", 0.034, 0.055, (0.43, 0, 0.80), ch, "X", 20, 0.008), 3))
    for cx in (-wb, wb): hs.box(cx - 0.24, cx + 0.24, -0.02, 0.02, 0.0, 0.67)
    hs.box(-0.40, 0.40, -0.03, 0.03, 0.30, 0.93); hs.box(0.12, 0.37, -0.21, 0.21, 0.94, 1.02)
    return parts, hs

def build_telescope():
    """a brass telescope on a wooden tripod, aimed at the big window (origin: the floor between its feet)"""
    hs = Hulls(); parts = []; br = BRASS(); wn = W_WALNUT("Z"); bk = BLACKP(); top = Vector((0, 0, 0.88))
    for k in range(3):
        a = math.radians(90 + 120 * k); f = Vector((0.36 * math.cos(a), 0.36 * math.sin(a), 0.0))
        for s in (-1, 1):
            t = Vector((-math.sin(a), math.cos(a), 0)) * 0.018 * s
            parts.append((pipe("Leg", [[tuple(top + t * 1.4), tuple(f * 0.62 + Vector((0, 0, 0.33)) + t)]], 0.009, wn), 0))
        parts.append((pipe("LegLow", [[tuple(f * 0.55 + Vector((0, 0, 0.40))), tuple(f)]], 0.011, wn), 0)); parts.append((cyl("Clamp", 0.018, 0.03, tuple(f * 0.60 + Vector((0, 0, 0.35))), br, "Z", 14, 0.003), 0))
        parts.append((ball("Foot", 0.014, 0.014, 0.010, tuple(f + Vector((0, 0, 0.009))), M("RubberBlack", H.rubber, (0.04, 0.04, 0.045), 0.8)), 0))
    parts.append((cyl("Head", 0.042, 0.035, (0, 0, 0.885), br, "Z", 24, 0.004), 0)); parts.append((cyl("Yoke", 0.018, 0.09, (0, 0, 0.94), br, "Z", 16, 0.003), 0))
    mx = T(0, 0, 0.995) @ Rz(51) @ Matrix.Rotation(math.radians(90 - 8), 4, "Y")          # the tube's own axis is Z; it looks to +X+Y of the model (flat: east and south), a little up
    tube = [("Dew", 0.052, 0.12, 0.40), ("Tube", 0.043, 0.56, 0.06), ("Ring1", 0.049, 0.018, 0.32), ("Ring2", 0.049, 0.018, -0.20), ("Draw1", 0.033, 0.16, -0.30), ("Draw2", 0.025, 0.12, -0.42), ("Eye", 0.030, 0.035, -0.49)]
    for nm, r, h, z in tube: parts.append((mv(cyl(nm, r, h, (0, 0, z), wn if nm == "Tube" else bk if nm == "Eye" else br, "Z", 28, 0.003), mx), 1))
    parts.append((mv(cyl("Lens", 0.046, 0.004, (0, 0, 0.455), M("LensGlass", glossy, (0.03, 0.05, 0.09), 0.03, 0.9), "Z", 28), mx), 1))
    parts.append((mv(cyl("Finder", 0.012, 0.18, (0.062, 0, -0.10), br, "Z", 14, 0.002), mx), 1))
    hs.box(-0.05, 0.05, -0.05, 0.05, 0.3, 0.95); hs.add(parts[-6][0])
    return parts, hs

LOFT = {
    "SM_B2_MezzRail": P("Перила антресоли", build_mezz_rail, 4096, groups([[0], [1], [2], [3], [4]]), "metal", "the loft: steel edge of the mezzanine, column, cable railing"),
    "SM_B2_Stairs": P("Лестница на антресоль", build_stairs, 4096, groups([[0], [1], [2], [3], [4], [5], [6]]), "wood", "the loft: oak treads on steel stringers"),
    "SM_B2_BigWindow": P("Окно во всю стену", build_big_window, 4096, groups([[0], [1], [2], [3], [4]]), "metal", "the loft: steel workshop window with an oak sill"),
    "SM_B2_LightString": P("Трос с лампочками", build_light_string, 2048, groups([[0], [1], [2], [3]]), "plastic", "the loft: festoon cable over the table: the ants' cableway"),
    "SM_B2_Monstera": P("Монстера", build_monstera, 4096, groups([[0], [1], [2], [3], [4]]), "ceramic", "the loft: a two metre monstera"),
    "SM_B2_Bike": P("Велосипед", build_bike, 4096, groups([[0], [1], [2], [3]]), "metal", "the loft: a city bicycle"),
    "SM_B2_Telescope": P("Телескоп", build_telescope, 2048, groups([[0], [1]]), "wood", "the loft: a brass telescope on the mezzanine"),
}
ROOMS["loft"] = LOFT
