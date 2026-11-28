# -*- coding: utf-8 -*-
# KAN-41 pass 2 (29.11.2026): the things of the flat "Dvushka" that were still grey boxes (docs: claude/flat-furnish-2026-11-27.md,
# section 5). Executed by hero_flat.py after its tables (it shares that file's names: box, cyl, lathe, pipe, loft, strip, M, P, A...).
# Same bar and pipeline. Every piece is written in the frame hero_flat.py uses: X right, the front is -Y, the wall is +Y, Z up,
# metres; the importer mirrors Y. Tools/levellab/build_lab.py stands a piece with Flat.hero(at, yaw):
#   yaw 0:   flat = at + ( x, -y)      yaw 180: flat = at + (-x,  y)
#   yaw 90:  flat = at + ( y,  x)      yaw 270: flat = at + (-y, -x)
# Cloth the game simulates (AntCloth: the festive tablecloth, the sheet on the loggia) is a "tile" piece like the living room's
# curtain panel: a seamless 300 uu weave on UV0 in tiles, the mesh is only the rest shape the cloth starts from.

def mv(o, mx):
    bpy.context.view_layer.update()      # (an object made through the data API has no world matrix yet: its location and scale would be lost)
    o.matrix_world = mx @ o.matrix_world
    return o

def Ry(d): return Matrix.Rotation(math.radians(d), 4, "Y")

def cr(pts, n=6):
    """a smooth line through the points (Catmull-Rom), n steps per span"""
    q = [Vector(p) for p in pts]; out = []
    for i in range(len(q) - 1):
        p0, p1, p2, p3 = q[max(i - 1, 0)], q[i], q[i + 1], q[min(i + 2, len(q) - 1)]
        for k in range(n):
            t = k / n
            out.append(tuple(0.5 * ((2 * p1) + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3)))
    out.append(tuple(q[-1]))
    return out

def cord(name, pts, r, m, n=6):
    """a cable through the points, smooth"""
    return pipe(name, [cr(pts, n)], r, m)

def ball(name, rx, ry, rz, loc, m, rot=None, steps=20):
    """an ellipsoid (a plush limb, a potato)"""
    n = 10
    prof = [(math.sin(PI * k / n), -math.cos(PI * k / n)) for k in range(n + 1)]
    prof[0] = (0.0, -1.0); prof[-1] = (0.0, 1.0)
    o = lathe(name, prof, m, loc, steps)
    o.scale = (rx, ry, rz)
    if rot: o.rotation_euler = rot
    return o

def drape(name, path, m, width, top_w, flare, fold, thick=0.010, nx=24, step=0.025, seed=1, xc=0.0, pleats=6, wob=1.0, noise=0.003, flute=0.0045):
    """cloth hanging from one point (a loop on a hook) along a path [(y, z)]: gathered to top_w at the start, flaring to
    `width` over `flare` metres of the path, in deep folds (`fold` metres at the hook) that die out as it widens"""
    pts = []
    for a, b in zip(path, path[1:]):
        a = Vector(a); b = Vector(b); n = max(1, int(round((b - a).length / step)))
        for k in range(n): pts.append(a + (b - a) * (k / n))
    pts.append(Vector(path[-1]))
    rnd = random.Random(seed); ph = [rnd.uniform(0, 6.28) for _ in range(4)]
    bm = bmesh.new(); rows = []; s = 0.0
    for i, p in enumerate(pts):
        if i: s += (p - pts[i - 1]).length
        q = pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]
        nr = Vector((-q.y, q.x)).normalized() if q.length > 1e-9 else Vector((0, 1))
        f = min(1.0, s / flare); e = 1 - (1 - f) ** 2
        wd = top_w + (width - top_w) * e; amp = fold * (1 - f) ** 1.6 + flute * abs(nr.x)      # (soft flutes stay where it hangs, none where it lies)
        wd *= 1.0 + 0.025 * wob * math.sin(i * 0.19 + ph[1]) * f
        row = []
        for j in range(nx + 1):
            u = j / nx
            w = amp * math.cos((u - 0.5) * 2 * PI * pleats + ph[0] * 0.2) \
                + noise * (math.sin(u * 9.0 + ph[1] + i * 0.11) * 0.6 + math.sin(u * 4.0 + ph[2] - i * 0.07) * 0.4 + math.sin(i * 0.3 + ph[3]) * 0.5)
            sag = 0.012 * (1 - f) * (1 - (2 * u - 1) ** 2)          # (the gathered top hangs a little lower at its middle)
            row.append(bm.verts.new((xc + (u - 0.5) * wd + 0.004 * wob * math.sin(i * 0.13 + ph[2]) * f, p.x + nr.x * w, max(0.5 * thick + 0.002, p.y + nr.y * w - sag))))
        rows.append(row)
    for a, b in zip(rows, rows[1:]):
        for j in range(nx): bm.faces.new((a[j], a[j + 1], b[j + 1], b[j]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = H.link(bpy.data.objects.new(name, me))
    sd = o.modifiers.new("solid", "SOLIDIFY"); sd.thickness = thick; sd.offset = 0.0
    for p_ in o.data.polygons: p_.use_smooth = True
    o.data.materials.append(m)
    return o

def PL(key, col, rough=0.4, peel=0.03, scuff=0.2): return M(key, lambda n: H.plastic(n, col, rough, peel, scuff))
def FAB(key, col, dark=None, scale=400.0, sheen=0.5, slub=0.25, pores=0.9): return M(key, fabric, col, dark or tuple(c * 0.7 for c in col), scale, sheen, slub, pores)

def cut(o, c):
    """o minus the cutter c (the cutter is removed)"""
    c.data.materials.clear(); c.data.materials.append(o.data.materials[0])
    md = o.modifiers.new("cut", "BOOLEAN"); md.object = c; md.operation = "DIFFERENCE"
    for x in H.S().objects: x.select_set(False)
    o.select_set(True); bpy.context.view_layer.objects.active = o
    while o.modifiers[0].name != "cut": bpy.ops.object.modifier_move_up(modifier="cut")
    bpy.ops.object.modifier_apply(modifier="cut")
    bpy.data.objects.remove(c)
    return o

# ================================================================================================ BEDROOM, pass 2
def build_blocks():
    """the kid's building blocks: six wooden blocks 0.10 x 0.10 x 0.133 m stacked one, two and three high - a staircase
    0.13 / 0.27 / 0.40 m up to the toy box (origin: the floor under the front edge of the first block; the row goes to -Y).
    Beech, painted, every side with a routed frame and a raised sign in another colour; each block turned a little"""
    hs = Hulls(); parts = []; R = random.Random(41)
    cols = [("BlockRed", (0.62, 0.10, 0.07)), ("BlockMustard", (0.74, 0.52, 0.10)), ("BlockTeal", (0.08, 0.36, 0.40)),
            ("BlockGreen", (0.30, 0.46, 0.33)), ("BlockCream", (0.86, 0.84, 0.76)), ("BlockBlue", (0.16, 0.27, 0.50))]
    def PM(k): return M(cols[k][0], paint, cols[k][1], 0.38, 0.03, 0.45, (0.80, 0.62, 0.40))
    beech = W_BEECH("Z"); h = 0.1333; k = 0
    for i, n in enumerate((1, 2, 3)):
        for j in range(n):
            cm = beech if k % 3 == 2 else PM(k); acc = PM((k + 3) % 6)
            mx = T(R.uniform(-0.004, 0.004), -0.05 - 0.10 * i + R.uniform(-0.003, 0.003), j * h) @ Rz(R.uniform(-7, 7) if j else R.uniform(-3, 3))
            parts.append((mv(box("Block", -0.05, 0.05, -0.05, 0.05, 0.0, h, cm, 0.007, 3), mx), k))
            for q in range(4):
                fm = mx @ Rz(90 * q)
                parts.append((mv(pipe("Frame", [rot_xz(rect_loop(-0.034, 0.034, 0.016, h - 0.016, -0.0502, 0.008, 3))], 0.0022, acc, True), fm), k))
                s = (k + q) % 4
                if s == 0: d = cyl("Dot", 0.019, 0.003, (0, -0.0505, h / 2), acc, "Y", 20)
                elif s == 1: d = box("Diamond", -0.016, 0.016, -0.052, -0.049, h / 2 - 0.016, h / 2 + 0.016, acc, 0.002, 2, Ry(45))
                elif s == 2: d = pipe("Ring", [[(0.018 * math.cos(2 * PI * t / 16), -0.0505, h / 2 + 0.018 * math.sin(2 * PI * t / 16)) for t in range(16)]], 0.0035, acc, True)
                else: d = box("Bar", -0.022, 0.022, -0.052, -0.049, h / 2 - 0.006, h / 2 + 0.006, acc, 0.002, 2)
                parts.append((mv(d, fm), k))
            k += 1
        hs.box(-0.055, 0.055, -0.105 - 0.10 * i, 0.005 - 0.10 * i, 0.0, n * h)
    return parts, hs

def build_bear():
    """plush teddy bear sitting on the floor, 0.30 m tall and 0.27 wide (the front is -Y): terry plush, felt muzzle, inner ears
    and soles, glass eyes, an embroidered nose and mouth, a satin ribbon with a bow, a belly seam and a felt patch"""
    hs = Hulls(); parts = []
    fur = TERRY("BearPlush", (0.50, 0.32, 0.15)); pad = FAB("BearFelt", (0.78, 0.66, 0.46), None, 700.0, 0.3)
    blk = M("BearEye", glossy, (0.015, 0.012, 0.010), 0.05, 0.6); rib = M("BearRibbon", glossy, (0.62, 0.09, 0.07), 0.30, 0.0)
    body = ball("Body", 0.086, 0.078, 0.098, (0, 0.0, 0.102), fur); parts.append((body, 0)); hs.add(body)
    head = ball("Head", 0.068, 0.064, 0.064, (0, -0.006, 0.222), fur); parts.append((head, 1)); hs.add(head)
    parts.append((ball("Muzzle", 0.032, 0.026, 0.025, (0, -0.062, 0.208), pad), 1))
    parts.append((ball("Nose", 0.011, 0.008, 0.008, (0, -0.087, 0.216), blk), 1))
    parts.append((pipe("Mouth", [cr([(-0.012, -0.084, 0.198), (0, -0.0885, 0.202), (0.012, -0.084, 0.198)], 4), [(0, -0.0885, 0.202), (0, -0.088, 0.211)]], 0.0012, blk), 1))
    parts.append((ball("Tail", 0.022, 0.020, 0.020, (0, 0.076, 0.050), fur), 0))
    for s in (-1, 1):
        g = 2 if s < 0 else 3
        parts.append((ball("Eye", 0.008, 0.007, 0.008, (s * 0.026, -0.060, 0.240), blk), 1))
        parts.append((ball("Ear", 0.027, 0.013, 0.027, (s * 0.050, -0.002, 0.270), fur), 1))
        parts.append((ball("EarIn", 0.017, 0.006, 0.017, (s * 0.050, -0.012, 0.270), pad), 1))
        parts.append((ball("Arm", 0.030, 0.030, 0.066, (s * 0.098, -0.022, 0.128), fur, (math.radians(-22), math.radians(-s * 24), 0)), g))
        lm = T(s * 0.062, -0.090, 0.040) @ Rz(s * 14)
        parts.append((mv(ball("Leg", 0.037, 0.072, 0.037, (0, 0, 0), fur), lm), g + 2))
        parts.append((mv(cyl("Sole", 0.026, 0.005, (0, -0.069, 0.0), pad, "Y", 20), lm), g + 2))
    parts.append((pipe("Ribbon", [[(0.053 * math.cos(2 * PI * t / 24), -0.003 + 0.048 * math.sin(2 * PI * t / 24), 0.168) for t in range(24)]], 0.006, rib, True), 0))
    for s in (-1, 1):
        parts.append((ball("Bow", 0.022, 0.008, 0.014, (s * 0.025, -0.056, 0.170), rib, (0, math.radians(s * 18), 0)), 0))
        parts.append((box("BowTail", s * 0.004, s * 0.004 + s * 0.012, -0.062, -0.058, 0.118, 0.164, rib, 0.001, 1, Ry(s * 12)) if s > 0 else
                      box("BowTail", -0.016, -0.004, -0.062, -0.058, 0.118, 0.164, rib, 0.001, 1, Ry(-12)), 0))
    parts.append((ball("Knot", 0.009, 0.008, 0.009, (0, -0.058, 0.168), rib), 0))
    seam = [(0, -0.078 * math.sqrt(max(0.0, 1 - ((z - 0.102) / 0.098) ** 2)) - 0.0006, z) for z in (0.150, 0.135, 0.118, 0.100, 0.082, 0.064, 0.046, 0.030)]
    parts.append((pipe("BellySeam", [seam], 0.0012, M("BearThread", lambda n: H.plastic(n, (0.22, 0.13, 0.06), 0.7, 0.0, 0.0))), 0))
    parts.append((ball("Patch", 0.026, 0.006, 0.030, (0.034, -0.0685, 0.092), pad, (0, 0, math.radians(24))), 0))
    hs.box(-0.10, 0.10, -0.165, -0.03, 0.0, 0.08)
    return parts, hs

def build_sill_b():
    """the bedroom's window sill 1.20 x 0.20 x 0.03 m (origin: the middle of its back edge at the wall, at its underside): oak
    board with a rounded nosing and a drip groove, on two black steel brackets screwed to the wall; the ring of a plant pot"""
    hs = Hulls(); parts = []; oak = W_OAK("X"); bs = BLKSTEEL()
    b = box("Sill", -0.60, 0.60, -0.20, 0.0, 0.0, 0.03, oak, 0.007, 4); parts.append((b, 0)); hs.add(b)
    parts.append((box("Drip", -0.58, 0.58, -0.186, -0.182, -0.0002, 0.003, M("Hole", H.rubber, (0.02, 0.015, 0.01), 0.9), 0.0, 0), 0))
    stain = M("Stain", lambda n: H.plastic(n, (0.30, 0.17, 0.07), 0.25, 0.02, 0.1))
    parts.append((lathe("Ring", [(0.040, 0.0302), (0.045, 0.0302), (0.045, 0.0304), (0.040, 0.0304)], stain, (-0.38, -0.09, 0), 40), 0))
    for k, x in enumerate((-0.42, 0.42)):
        parts.append((box("BracketWall", x - 0.014, x + 0.014, -0.005, 0.0, -0.13, 0.0, bs, 0.0015, 2), 1 + k))
        parts.append((box("BracketArm", x - 0.014, x + 0.014, -0.16, 0.0, -0.005, 0.0, bs, 0.0015, 2), 1 + k))
        parts.append((pipe("BracketBrace", [[(x, -0.15, -0.005), (x, -0.005, -0.12)]], 0.004, bs), 1 + k))
        parts += [(o, 1 + k) for o in screws_at("BracketScrew%d" % k, [(x, -0.0058, z, -1) for z in (-0.03, -0.10)], "Y", STEEL(), 0.004)]
    return parts, hs

# ================================================================================================ HALL, pass 2
def build_boot():
    """a tall rubber boot standing by the shoe rack and leaning on it, 0.30 long x 0.11 wide x 0.42 m tall (origin under its
    middle, the toe to -Y, it leans to -X): moulded upper and shaft, black sole with a welt, foxing band, top band, back
    seam, a strap with a buckle, a pull loop; hollow"""
    hs = Hulls(); parts = []
    rb = M("BootGreen", H.rubber, (0.06, 0.12, 0.07), 0.42); sole = RUBK()
    def O(rx, ry, z, cy=0.0): return oval(0.0, cy, rx, ry, z, 28)
    sl = loft("Sole", [O(0.050, 0.148, 0.0), O(0.054, 0.152, 0.004), O(0.055, 0.153, 0.020), O(0.052, 0.150, 0.026)], sole); parts.append((sl, 1))
    up = loft("Upper", [O(0.051, 0.148, 0.024), O(0.050, 0.143, 0.050, 0.004), O(0.047, 0.118, 0.080, 0.028), O(0.044, 0.085, 0.105, 0.060), O(0.042, 0.060, 0.140, 0.086),
                        O(0.043, 0.056, 0.190, 0.092), O(0.047, 0.060, 0.280, 0.094), O(0.052, 0.066, 0.370, 0.096), O(0.055, 0.070, 0.420, 0.097),
                        O(0.051, 0.066, 0.420, 0.097), O(0.048, 0.062, 0.300, 0.095)], rb); parts.append((up, 0))
    parts.append((pipe("Welt", [O(0.0535, 0.1515, 0.024)], 0.003, sole, True), 1))
    parts.append((pipe("Foxing", [O(0.0508, 0.1445, 0.046, 0.004)], 0.0025, rb, True), 0))
    parts.append((pipe("TopBand", [O(0.0555, 0.0705, 0.404, 0.097)], 0.004, rb, True), 0))
    parts.append((pipe("TopBand2", [O(0.0537, 0.0682, 0.384, 0.0965)], 0.002, rb, True), 0))
    parts.append((pipe("BackSeam", [[(0, 0.1492, 0.030), (0, 0.1475, 0.100), (0, 0.1487, 0.190), (0, 0.1548, 0.280), (0, 0.1626, 0.370), (0, 0.1672, 0.414)]], 0.0025, rb), 0))
    parts.append((box("Strap", 0.049, 0.058, 0.060, 0.125, 0.378, 0.396, rb, 0.002, 2), 0))
    parts.append((box("Buckle", 0.056, 0.060, 0.070, 0.095, 0.374, 0.400, STEEL(), 0.0015, 2), 0))
    parts.append((pipe("PullLoop", [[(-0.010, 0.166, 0.412), (-0.008, 0.172, 0.436), (0.0, 0.174, 0.444), (0.008, 0.172, 0.436), (0.010, 0.166, 0.412)]], 0.003, FAB("BootLoop", (0.10, 0.10, 0.10), None, 600.0, 0.2)), 0))
    for k in range(7):
        y = -0.115 + k * 0.04
        w = 0.050 * math.sqrt(1 - (y / 0.150) ** 2) - 0.010      # (inside the sole's outline)
        parts.append((box("Lug", -w, w, y - 0.008, y + 0.008, -0.0005, 0.003, sole, 0.001, 1), 1))
    parts.append((pipe("ToeCap", [cr([(-0.047, -0.060, 0.050), (-0.036, -0.075, 0.078), (0.0, -0.083, 0.090), (0.036, -0.075, 0.078), (0.047, -0.060, 0.050)], 5)], 0.0022, rb), 0))
    lean = T(0, 0, 0.004) @ Ry(-3.5)
    for o, _ in parts: mv(o, lean)
    hs.add(up, sl)
    return parts, hs

# ================================================================================================ BATH, pass 2
def build_towel():
    """a bath sheet hung by its loop on a chrome hook right under the vent grille (the hook 1.96 m up; the towel rail's frame:
    origin on the floor at the wall), gathered at the hook, down in front of the towel rail and on to the floor: the ants' way
    up to the grille at 2.0 m (the old towel ended on the rail's top rung, 1.62 m)"""
    path = [(-0.031, 1.994), (-0.040, 1.975), (-0.047, 1.930), (-0.062, 1.800), (-0.100, 1.670), (-0.122, 1.560), (-0.126, 1.300), (-0.126, 0.062)] \
           + arc(-0.176, 0.062, 0.05, 0, -90, 4) + [(-0.31, 0.012)]
    tm = TERRY("TowelTeal", (0.10, 0.34, 0.38))
    o = drape("Towel", path, tm, 0.32, 0.05, 0.75, 0.024, 0.010, 28, 0.025, 3)
    ch = CHROME(); hs = Hulls(); parts = [(o, 0)]
    parts.append((box("HookPlate", -0.020, 0.020, -0.004, 0.0, 1.925, 1.985, ch, 0.003, 2), 1))
    parts.append((pipe("Hook", [cr([(0, -0.004, 1.952), (0, -0.022, 1.946), (0, -0.034, 1.956), (0, -0.036, 1.976), (0, -0.033, 1.992)], 5)], 0.004, ch), 1))
    parts.append((ball("HookTip", 0.006, 0.006, 0.006, (0, -0.033, 1.994), ch), 1))
    parts += [(s_, 1) for s_ in screws_at("HookScrew", [(0, -0.0048, 1.936, -1), (0, -0.0048, 1.975, -1)], "Y", STEEL(), 0.0035)]
    parts.append((pipe("Loop", [cr([(-0.012, -0.031, 1.990), (-0.006, -0.036, 1.972), (0, -0.0395, 1.960), (0.006, -0.036, 1.972), (0.012, -0.031, 1.990)], 4)], 0.0028, TERRY("TowelTeal", (0.10, 0.34, 0.38))), 0))
    hs.box(-0.16, 0.16, -0.135, -0.05, 0.0, 1.62); hs.box(-0.06, 0.06, -0.10, -0.005, 1.60, 1.995); hs.box(-0.16, 0.16, -0.31, -0.11, 0.0, 0.03)
    return parts, hs

DRUM_AT = (0.0, -0.30, 0.43)        # the drum's origin on the washing machine: its axis (front to back) in the plane of the front panel

def build_washer_drum():
    """the drum of the washing machine as a piece of its own so that it can turn: origin on its axis in the plane of the
    machine's front, the axis is Y (the drum goes back to +Y). Perforated stainless steel shell 0.41 m across and 0.44 deep
    with a rolled front rim, three plastic lifters, the back plate with its spider bosses, a towel left inside"""
    hs = Hulls(); parts = []; gp = GREYP(); st = M("DrumSteel", perforated)
    # (the lathe's axis is turned from Z to -Y: a profile height z is y = -z)
    drum = lathe("Drum", [(0, -0.49), (0.19, -0.49), (0.20, -0.47), (0.20, -0.07), (0.128, -0.052), (0.128, -0.058), (0.205, -0.078), (0.205, -0.48), (0.195, -0.50), (0, -0.50)], st, (0, 0, 0), 48, 0, (PI / 2, 0, 0))
    parts.append((drum, 0))
    parts.append((lathe("Rim", closed([(0.124, -0.050), (0.130, -0.050), (0.132, -0.056), (0.126, -0.060)]), STEEL(), (0, 0, 0), 48, 0, (PI / 2, 0, 0)), 0))
    parts.append((cyl("Hub", 0.030, 0.012, (0, 0.484, 0), STEEL(), "Y", 24, 0.003), 0))
    for a in (90, 210, 330):
        parts.append((box("Spoke", -0.012, 0.012, 0.484, 0.490, 0.03, 0.17, STEEL(), 0.003, 2, Ry(a), (0, 0, 0)), 0))
    for a in (30, 150, 270):
        parts.append((box("Lifter", -0.02, 0.02, 0.09, 0.45, 0.165, 0.20, gp, 0.008, 3, Ry(a), (0, 0, 0)), 1))
    parts.append((box("Towel", -0.11, 0.10, 0.13, 0.37, -0.196, -0.13, TERRY("TowelTeal", (0.10, 0.34, 0.38)), 0.028, 3, Rz(12)), 2))
    hs.box(-0.12, 0.12, 0.05, 0.49, -0.205, -0.185)
    return parts, hs

# ================================================================================================ the tables, pass 2
BEDROOM.update({
    "SM_B_Blocks": P("Кубики (лесенка к ящику с игрушками)", build_blocks, 2048, groups([[0], [1], [2], [3], [4], [5]]), "wood",
                     "six painted beech building blocks stacked one, two and three high: a staircase 0.13 / 0.27 / 0.40 m (the ants' way up to the toy box)"),
    "SM_B_Bear": P("Плюшевый мишка", build_bear, 2048, groups([[0], [1], [2], [3], [4], [5]]), "cloth",
                   "sitting plush teddy bear 0.30 m: felt muzzle and soles, glass eyes, satin bow, belly seam and patch (the ants climb it)"),
    "SM_B_WindowSill": P("Подоконник спальни", build_sill_b, 2048, groups([[0], [1], [2]], [(0, (0.1, -0.1, 0.015), (1, 0.15, 0), 0.004, 40, 0.01)]), "wood",
                         "bedroom window sill 1.20 x 0.20 m: oak board with nosing and drip groove on two black steel brackets"),
})
HALL.update({
    "SM_Hall_Boot": P("Сапог резиновый у обувницы", build_boot, 2048, groups([[0], [1]]), "plastic",
                      "tall green rubber boot leaning on the shoe rack: moulded shaft, black lugged sole with a welt, strap and buckle, pull loop (the ants climb it)"),
})
BATH["SM_Bath_Towel"] = P("Полотенце на крючке под решёткой (до пола)", build_towel, 2048, groups([[0], [1]], [(0, (0, -0.126, 0.8), (0.1, 0, 1), 0.01, 20, 0.0)]), "cloth",
                          "terry bath sheet on a chrome hook right under the vent grille (1.99 m), down in front of the towel rail to the floor (the ants climb it to the grille)",
                          None, A("SM_Bath_TowelRail", [(0, 0, 0)], "rest"))
BATH["SM_Bath_Washer"]["kids"] = BATH["SM_Bath_Washer"]["kids"] + [("SM_Bath_Washer_Drum", T(*DRUM_AT), None)]
BATH["SM_Bath_Washer"]["note"] = "front-loading washing machine: enamelled cabinet, laminate top, control strip, kick plate with filter flap, gasket, the tub; hoses and cord behind (the drum is SM_Bath_Washer_Drum)"
BATH["SM_Bath_Washer_Drum"] = P("Барабан стиральной машины (вращается)", build_washer_drum, 2048, groups([[0], [1], [2]]), "metal",
                                "the washing machine's drum, its own piece on its axis (Y) so that it turns: perforated steel shell, rolled rim, lifters, spider, a towel inside",
                                None, A("SM_Bath_Washer", [DRUM_AT], "hinge", "Y", 120))

# ================================================================================================ shared: plugs, power strips, clips
def SWRED(): return PL("SwitchRed", (0.75, 0.08, 0.06), 0.30, 0.02, 0.1)

def power_strip(parts, part, hs, x0, y0, body, sockets=3, plugged=(), pm=None):
    """a power strip lying on the floor along X: x0 = its left end, y0 = its middle line; 0.062 per socket + the switch end.
    Rounded body, socket wells with earth clips and pin holes, a lit rocker switch, feet. plugged: socket numbers that hold a plug
    (returns their top points, where the cords come in)"""
    L_ = 0.045 + 0.062 * sockets; tops = []
    b = box("Strip", x0, x0 + L_, y0 - 0.0275, y0 + 0.0275, 0.003, 0.040, body, 0.007, 3); parts.append((b, part)); hs.add(b)
    blk = RUBK()
    for k in range(sockets):
        cx = x0 + 0.040 + 0.062 * k
        parts.append((cyl("Well", 0.0195, 0.002, (cx, y0, 0.0398), blk, "Z", 28), part))
        parts.append((lathe("WellRim", closed([(0.0195, 0.0), (0.0225, 0.0), (0.0225, 0.0016), (0.0205, 0.0022)]), body, (cx, y0, 0.040), 28), part))
        for s in (-1, 1):
            parts.append((box("EarthClip", cx - 0.003, cx + 0.003, y0 + s * 0.0185 - 0.0012, y0 + s * 0.0185 + 0.0012, 0.0395, 0.0418, STEEL(), 0.0, 0), part))
        if k in plugged:
            parts.append((lathe("Plug", [(0, 0.0), (0.0185, 0.0), (0.0185, 0.016), (0.015, 0.026), (0.008, 0.030), (0.0065, 0.046), (0, 0.046)], pm or blk, (cx, y0, 0.040), 24), part))
            parts.append((pipe("PlugGrip", [[(cx + 0.0188 * math.cos(2 * PI * t / 20), y0 + 0.0188 * math.sin(2 * PI * t / 20), 0.050) for t in range(20)]], 0.0012, pm or blk, True), part))
            tops.append((cx, y0, 0.073))          # (inside the plug's neck: the cord runs into it)
    sx = x0 + L_ - 0.022
    parts.append((box("SwitchBezel", sx - 0.013, sx + 0.013, y0 - 0.010, y0 + 0.010, 0.0395, 0.0412, blk, 0.001, 1), part))
    parts.append((box("Switch", sx - 0.010, sx + 0.010, y0 - 0.0075, y0 + 0.0075, 0.040, 0.0445, SWRED(), 0.0015, 2, Ry(9)), part))
    for fx in (x0 + 0.02, x0 + L_ - 0.02):
        for fy in (-0.018, 0.018): parts.append((cyl("StripFoot", 0.005, 0.004, (fx, y0 + fy, 0.002), blk, "Z", 10), part))
    return tops, (x0, y0, 0.020)

def clips(parts, part, pts, m, axis="Z", r=0.006):
    """nail-in cable clips on a wall (+Y) at the points: a saddle over the cable and the head of its nail"""
    for (x, y, z) in pts:
        if axis == "Z":
            parts.append((box("Clip", x - r - 0.004, x + r + 0.0015, y - r - 0.002, 0.0, z - 0.004, z + 0.004, m, 0.0015, 2), part))
            parts.append((cyl("ClipNail", 0.0022, 0.002, (x - r - 0.0018, y - r - 0.0028, z), STEEL(), "Y", 8), part))
        else:
            parts.append((box("Clip", x - 0.004, x + 0.004, y - r - 0.002, 0.0, z - r - 0.0015, z + r + 0.004, m, 0.0015, 2), part))
            parts.append((cyl("ClipNail", 0.0022, 0.002, (x, y - r - 0.0028, z + r + 0.0018), STEEL(), "Y", 8), part))

# ================================================================================================ KITCHEN of the flat
def build_kettle_cord():
    """the kettle's cord (origin: the floor under the front edge of the worktop, which is 0.85 m up; the cabinets are +Y):
    from the kettle's base it lies on the worktop, goes over the edge and down to a power strip on the floor - the ants'
    way up to the worktop. White strip with three sockets and a lit switch, its own cord away under the plinth"""
    hs = Hulls(); parts = []; blk = PL("CordBlack", (0.03, 0.03, 0.035), 0.5, 0.02, 0.2); wp = WHITEP()
    tops, tail = power_strip(parts, 1, hs, -0.150, -0.060, wp, 3, (1,), blk)
    px, py, pz = tops[0]
    pts = [(0.012, 0.325, 0.8548), (0.030, 0.250, 0.8548), (-0.012, 0.150, 0.8548), (0.006, 0.050, 0.8548), (0.0, 0.004, 0.8545), (0.0, -0.0105, 0.842),
           (0.0, -0.0125, 0.780), (0.006, -0.0120, 0.520), (-0.004, -0.0150, 0.250), (-0.020, -0.032, 0.130), (px, py + 0.004, pz + 0.020), (px, py, pz)]
    parts.append((cord("Cord", pts, 0.0048, blk, 7), 0))
    parts.append((lathe("StrainRelief", [(0, 0.0), (0.0075, 0.0), (0.0062, 0.018), (0.0052, 0.020), (0, 0.020)], blk, (px, py, pz - 0.004), 14), 0))
    parts.append((cord("StripCord", [(-0.150, -0.060, 0.020), (-0.190, -0.060, 0.010), (-0.260, -0.050, 0.0045), (-0.340, -0.020, 0.0045), (-0.385, 0.030, 0.0045)], 0.0042, wp, 6), 1))
    parts.append((box("CordTie", -0.008, 0.008, -0.019, -0.006, 0.596, 0.606, PL("TieWhite", (0.86, 0.85, 0.80), 0.5), 0.002, 2), 0))
    hs.box(-0.012, 0.012, -0.022, -0.004, 0.09, 0.85); hs.box(-0.02, 0.04, 0.0, 0.33, 0.850, 0.861)
    return parts, hs

def build_hood_cord():
    """the cooker hood's cord on the strip of wall beside the cabinets (origin: the floor at the wall; the cabinets' side is
    at x = +0.01, the door opening at x = -0.05): a surface socket 0.95 m up, the plug in it, the slack hanging in a loop down
    to the worktop's level, then up the wall in nail clips to a junction box above the wall cabinets (2.15 m): the ants' way
    from the worktop to the cabinet tops"""
    hs = Hulls(); parts = []; wp = WHITEP(); wc = PL("CordWhite", (0.84, 0.83, 0.78), 0.45, 0.02, 0.2); blk = RUBK()
    sk = box("Socket", -0.050, 0.0, -0.030, 0.0, 0.950, 1.006, wp, 0.006, 3); parts.append((sk, 1)); hs.add(sk)
    parts.append((cyl("SocketWell", 0.0195, 0.002, (-0.025, -0.0298, 0.978), blk, "Y", 28), 1))
    parts.append((lathe("Plug", [(0, 0.0), (0.0185, 0.0), (0.0185, 0.014), (0.016, 0.022), (0, 0.022)], wc, (-0.025, -0.030, 0.978), 24, 0, (PI / 2, 0, 0)), 1))
    parts.append((box("PlugNeck", -0.031, -0.019, -0.050, -0.034, 0.952, 0.972, wc, 0.003, 2), 1))
    pts = [(-0.025, -0.043, 0.952), (-0.025, -0.045, 0.920), (-0.018, -0.042, 0.880), (-0.006, -0.034, 0.860), (0.004, -0.022, 0.866), (0.006, -0.010, 0.900),
           (0.0055, -0.0052, 0.960), (0.0055, -0.0050, 1.20), (0.0055, -0.0050, 1.60), (0.0055, -0.0050, 2.00), (0.0055, -0.0052, 2.140), (0.012, -0.008, 2.166),
           (0.040, -0.012, 2.176), (0.075, -0.012, 2.186)]
    parts.append((cord("Cord", pts, 0.0045, wc, 7), 0))
    clips(parts, 0, [(0.0055, -0.005, z) for z in (1.04, 1.30, 1.56, 1.82, 2.08)], wp, "Z", 0.0045)
    jb = cyl("JunctionBox", 0.036, 0.032, (0.105, -0.016, 2.192), wp, "Y", 28, 0.004); parts.append((jb, 2)); hs.add(jb)
    parts.append((cyl("JunctionLid", 0.039, 0.004, (0.105, -0.034, 2.192), wp, "Y", 28, 0.0015), 2))
    parts += [(o, 2) for o in screws_at("JunctionScrew", [(0.105 - 0.026, -0.0362, 2.192, -1), (0.105 + 0.026, -0.0362, 2.192, -1)], "Y", STEEL(), 0.003)]
    parts.append((lathe("Gland", [(0, 0.0), (0.008, 0.0), (0.008, 0.008), (0.006, 0.012), (0, 0.012)], wp, (0.069, -0.012, 2.186), 12, 0, (0, -PI / 2, 0)), 2))
    hs.box(-0.002, 0.013, -0.012, 0.0, 0.86, 2.15)
    return parts, hs

def gingham(name, a=(0.86, 0.85, 0.80), b=(0.62, 0.09, 0.07), cell=0.03):
    """printed oilcloth: glossy PVC with a woven-check print (two crossing sets of bands; the second runs along y + z, so the
    print goes on unbroken from the table top down the hanging end)"""
    m = glossy(name, a, 0.22, 0.3); p = m.node_tree.nodes["Principled BSDF"]
    def fn(m, src):
        tc = N(m, "ShaderNodeTexCoord", -1900, 1200); sp = N(m, "ShaderNodeSeparateXYZ", -1700, 1200); L(m, tc.outputs["Object"], sp.inputs[0])
        def op(o, a_, b_=None, x=0, y=0):
            n = N(m, "ShaderNodeMath", x, y); n.operation = o
            for i, s in enumerate((a_, b_)):
                if s is None: continue
                if isinstance(s, (int, float)): n.inputs[i].default_value = s
                else: L(m, s, n.inputs[i])
            return n.outputs[0]
        sx = op("GREATER_THAN", op("FRACT", op("MULTIPLY", sp.outputs["X"], 0.5 / cell, -1500, 1300), None, -1300, 1300), 0.5, -1100, 1300)
        sy = op("GREATER_THAN", op("FRACT", op("MULTIPLY", op("ADD", sp.outputs["Y"], sp.outputs["Z"], -1500, 1100), 0.5 / cell, -1350, 1100), None, -1200, 1100), 0.5, -1050, 1100)
        mx = N(m, "ShaderNodeMix", -500, 1200); mx.data_type = "RGBA"; mx.inputs[7].default_value = (*b, 1)
        L(m, op("MULTIPLY", op("ADD", sx, sy, -900, 1200), 0.5, -750, 1200), mx.inputs[0]); L(m, src, mx.inputs[6]); return mx.outputs[2]
    HL._wrap_base(m, p, fn)
    return m

def build_oilcloth():
    """the oilcloth runner of the kitchen table, 0.60 m wide (origin: the floor under the middle of the table's south edge;
    the table top, 0.75 m up and 0.80 deep, is +Y): over the far edge it hangs 0.14 m, over the near edge it hangs down to the
    floor - the ants' way up to the table. Stiff printed PVC with a red check, welded edges"""
    top = 0.7535
    path = [(0.8125, 0.612)] + arc(0.800, top - 0.0125, 0.0125, 0, 90, 4) + [(0.40, top + 0.0003)] + arc(0.0, top - 0.0125, 0.0125, 90, 180, 4) \
           + [(-0.0125, 0.50), (-0.0135, 0.20), (-0.0150, 0.040), (-0.0200, 0.012)]
    m = M("OilclothCheck", gingham)
    o = drape("Oilcloth", path, m, 0.60, 0.60, 0.01, 0.0, 0.0016, 24, 0.03, 11, 0.0, 2.5, 0.0, 0.0007, 0.006)      # (flat on the table, soft flutes where it hangs)
    hs = Hulls(); parts = [(o, 0)]
    edge = M("OilclothEdge", glossy, (0.86, 0.85, 0.80), 0.25, 0.3)
    side = []
    for a, b in zip(path, path[1:]):
        a = Vector(a); b = Vector(b); n = max(1, int(round((b - a).length / 0.03)))
        for k in range(n): side.append(a + (b - a) * (k / n))
    side.append(Vector(path[-1]))
    for s in (-1, 1):
        parts.append((pipe("Weld", [[(s * 0.300, p.x, max(0.005, p.y)) for p in side]], 0.0016, edge), 0))
    hs.box(-0.30, 0.30, 0.0, 0.80, 0.750, 0.755); hs.box(-0.30, 0.30, -0.021, -0.008, 0.0, 0.75); hs.box(-0.30, 0.30, 0.806, 0.819, 0.61, 0.75)
    return parts, hs

def build_sink_top():
    """the worktop round the kitchen sink, 0.60 x 0.60 x 0.04 m with the cut-out 0.512 x 0.45 for the bowl (origin: the floor
    at the wall under the middle of its back edge; the top is 0.81..0.85 m up): butcher block as the west run, a rounded front
    nosing, a silicone bead round the cut-out, a drip groove under the front edge, two cleats under it"""
    hs = Hulls(); parts = []
    bt = M("ButcherTop", lambda n: H.wood(n, light=(0.70, 0.43, 0.19), dark=(0.40, 0.22, 0.09), grain=16, varnish=0.15))
    b = box("Top", -0.30, 0.30, -0.60, 0.0, 0.81, 0.85, bt, 0.0, 0)
    c = box("Cutter", -0.256, 0.256, -0.506, -0.056, 0.79, 0.87, bt, 0.022, 4)
    for x in H.S().objects: x.select_set(False)
    c.select_set(True); bpy.context.view_layer.objects.active = c; bpy.ops.object.modifier_apply(modifier="bev")
    cut(b, c); HL._mod_bevel(b, 0.005, 3); parts.append((b, 0))
    sil = M("Silicone", glossy, (0.88, 0.88, 0.86), 0.25, 0.2)
    parts.append((pipe("Bead", [rect_loop(-0.256, 0.256, -0.506, -0.056, 0.8502, 0.022, 5)], 0.0028, sil, True), 0))
    parts.append((box("Drip", -0.29, 0.29, -0.588, -0.584, 0.8098, 0.813, M("Hole", H.rubber, (0.02, 0.015, 0.01), 0.9), 0.0, 0), 0))
    for x in (-0.278, 0.278):
        parts.append((box("Cleat", x - 0.018, x + 0.018, -0.56, -0.02, 0.792, 0.81, W_BEECH("Y"), 0.002, 2), 1))
    hs.box(-0.30, 0.30, -0.60, -0.506, 0.81, 0.85); hs.box(-0.30, 0.30, -0.056, 0.0, 0.81, 0.85)
    hs.box(-0.30, -0.256, -0.506, -0.056, 0.81, 0.85); hs.box(0.256, 0.30, -0.506, -0.056, 0.81, 0.85)
    return parts, hs
HL.OWNER_SLOTS["SM_FK_SinkWorktop"] = {"ButcherTop": "Butcher"}      # (the owner's palette, as the kitchen block's worktops wear it)

FKITCHEN = {
    "SM_FK_KettleCord": P("Шнур чайника с удлинителем", build_kettle_cord, 2048, groups([[0], [1]]), "plastic",
                          "the kettle's cord: over the worktop's edge and down to a white power strip on the floor (the ants climb it to the worktop)"),
    "SM_FK_HoodCord": P("Шнур вытяжки с розеткой", build_hood_cord, 2048, groups([[0], [1], [2]]), "plastic",
                        "the hood's cord: surface socket and plug, a hanging loop of slack, up the wall in nail clips to a junction box over the cabinets (the ants climb it)"),
    "SM_FK_Oilcloth": P("Клеёнка на кухонном столе (свисает до пола)", build_oilcloth, 2048, groups([[0]]), "cloth",
                        "oilcloth runner 0.60 m wide over the kitchen table, its near end down to the floor (the ants climb it): printed PVC, red check, welded edges"),
    "SM_FK_SinkWorktop": P("Столешница вокруг мойки", build_sink_top, 2048, groups([[0], [1]], [(0, (0.0, -0.55, 0.83), (1, 0.1, 0), 0.006, 42, 0.01)]), "wood",
                       "butcher-block worktop round the sink with the bowl's cut-out, silicone bead, drip groove"),
}
ROOMS["fkitchen"] = FKITCHEN

# ================================================================================================ cloth the game simulates: tile pieces
def tile_piece(name, mat, mode, mesh_fn, note=""):
    """as hero_living.produce_tile (the curtain panel, the throw), with a mesh of our own instead of an old model's: the tile is
    baked from `mat` on a unit plane, the mesh gets UV0 in tiles of 300 uu - what AntCloth draws its simulated copy with"""
    t0 = time.time()
    out = os.path.join(OUT, name); os.makedirs(out, exist_ok=True); tdir = os.path.join(out, "tex")
    bpy.ops.mesh.primitive_plane_add(size=1, location=(0, 0, -5)); pl = bpy.context.object; pl.name = name + "_tile"
    pl.data.uv_layers[0].name = "UV0"; pl.data.materials.append(mat)
    if NOBAKE and os.path.exists(os.path.join(tdir, "T_%s_C.png" % name)):
        paths = {k: os.path.join(tdir, "T_%s_%s.png" % (name, k)) for k in "CNR"}
    else:
        paths = H.bake_set(pl, name, tdir, 1024, grime=0.0)
    bpy.data.objects.remove(pl)
    lod0 = H.join(mesh_fn(), name)
    lod0.name = name; lod0.data.name = name
    H.set_part(lod0, 0)
    tile_uv(lod0, mode)
    H.game_material(lod0, name)
    mn, mx = H.bounds([lod0])
    hs = [H.hull("UCX_%s_00" % name, H.box_pts(mn.x, mx.x, mn.y, mx.y, mn.z, mx.z))]
    l1 = H.lod(lod0, 0.4, name + "_LOD1"); l2 = H.lod(lod0, 0.15, name + "_LOD2")
    H.export_fbx([lod0] + hs, os.path.join(out, name + ".fbx"))
    H.export_fbx([l1], os.path.join(out, name + "_LOD1.fbx")); H.export_fbx([l2], os.path.join(out, name + "_LOD2.fbx"))
    man = {"name": name, "file": name + ".fbx", "set": "hero_" + ROOM, "break_class": "cloth", "tiling": True,
           "textures": {k: os.path.relpath(v, OUT).replace("\\", "/") for k, v in paths.items()},
           "collision_lod": 0, "movers": [], "breaks": [], "note": note, "kept_slots": []}
    man.update(H.info(lod0)); man["lod_triangles"] = [H.tris(lod0), H.tris(l1), H.tris(l2)]; man["ucx"] = 1
    for x in hs + [l1, l2]: bpy.data.objects.remove(x)
    print("HERO %s (tiling cloth): LOD %s, %.0f s" % (name, man["lod_triangles"], time.time() - t0))
    return man, lod0, [], paths

_produce0 = HL.produce
def _produce(name, parts, hulls, breaks=None, **kw):
    if isinstance(parts, tuple) and parts and parts[0] == "TILE":
        return tile_piece(name, parts[1], parts[2], parts[3], kw.get("note", ""))
    return _produce0(name, parts, hulls, breaks, **kw)
HL.produce = _produce

def _solid(o, m, thick):
    sd = o.modifiers.new("solid", "SOLIDIFY"); sd.thickness = thick; sd.offset = 0.0
    for p_ in o.data.polygons: p_.use_smooth = True
    o.data.materials.append(m)
    return o

def _tablecloth_mesh():
    """the festive tablecloth at rest: over the top of the table 1.60 x 1.20 m, 0.75 m up (origin: the floor under the table's
    middle), down to the floor on all four sides in soft folds, deeper at the corners"""
    hx, hy, top, bot, off, rc = 0.80, 0.60, 0.7545, 0.014, 0.007, 0.035
    loop = [Vector(p) for p in rect_loop(-hx - off, hx + off, -hy - off, hy + off, 0.0, rc, 6)]
    seg = [(loop[i], loop[(i + 1) % len(loop)]) for i in range(len(loop))]
    per = sum((b - a).length for a, b in seg); NS, NT = 168, 15
    corners = [Vector((sx * (hx + off), sy * (hy + off), 0)) for sx in (-1, 1) for sy in (-1, 1)]
    base = []
    for k in range(NS):
        s = per * k / NS; acc = 0.0
        for a, b in seg:
            l_ = (b - a).length
            if acc + l_ >= s - 1e-9:
                p = a + (b - a) * ((s - acc) / l_); tg = (b - a).normalized(); base.append((p, Vector((tg.y, -tg.x, 0)), s)); break
            acc += l_
    bm = bmesh.new()
    inner = [bm.verts.new((p.x - n.x * 0.02, p.y - n.y * 0.02, top)) for p, n, s in base]
    rows = [inner]
    for j in range(NT + 1):
        t = j / NT; z = top - 0.0025 - t * (top - 0.0025 - bot); row = []
        for p, n, s in base:
            dc = min((p - c).length for c in corners); cw = math.exp(-(dc / 0.09) ** 2)
            rip = math.sin(2 * PI * s / 0.118 + 0.7) * 0.7 + math.sin(2 * PI * s / 0.049 + 2.1) * 0.3
            a = 0.019 * t ** 1.25 * (1.0 + 1.5 * cw)
            q = p + n * (a * rip + 0.030 * t * cw + 0.004 * t)
            row.append(bm.verts.new((q.x, q.y, z)))
        rows.append(row)
    bm.faces.new(inner)
    for a, b in zip(rows, rows[1:]):
        for k in range(NS): bm.faces.new((a[k], a[(k + 1) % NS], b[(k + 1) % NS], b[k]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new("Tablecloth"); bm.to_mesh(me); bm.free()
    o = H.link(bpy.data.objects.new("Tablecloth", me))
    return [_solid(o, bpy.data.materials.new("TileTmp"), 0.002)]

def _sheet_mesh():
    """the sheet at rest, in the drying rack's frame: 0.60 m wide (x -0.20..0.40), pegged to the front of the rail 1.40 m up,
    hanging in soft folds to just above the floor"""
    x0, x1, top, bot, NX, NZ = -0.20, 0.40, 1.400, 0.014, 22, 26
    bm = bmesh.new(); rows = []
    for j in range(NZ + 1):
        t = j / NZ; row = []
        for i in range(NX + 1):
            u = i / NX; x = x0 + (x1 - x0) * u
            sag = 0.012 * math.sin(PI * ((u * 2) % 1.0)) * (1 - t) ** 3          # (it hangs from three pegs: a little lower between them)
            y = -0.0125 - (0.003 + 0.016 * t) * (0.5 + 0.5 * math.sin(2 * PI * u * 2.6 + 0.8 + 0.6 * t)) - 0.004 * t * math.sin(2 * PI * u * 6.1 + 1.3)
            row.append(bm.verts.new((x + 0.006 * t * math.sin(u * 7.0), y, top - sag - t * (top - bot))))
        rows.append(row)
    for a, b in zip(rows, rows[1:]):
        for i in range(NX): bm.faces.new((a[i], a[i + 1], b[i + 1], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new("Sheet"); bm.to_mesh(me); bm.free()
    o = H.link(bpy.data.objects.new("Sheet", me))
    return [_solid(o, bpy.data.materials.new("TileTmp"), 0.002)]

def build_tablecloth():
    m = M("FestiveLinen", tile_fabric, (0.90, 0.87, 0.80), (0.80, 0.76, 0.68), 44, [(0.44, 0.56, (0.62, 0.09, 0.07), "uv"), (0.03, 0.055, (0.78, 0.60, 0.24), "uv"), (0.945, 0.97, (0.78, 0.60, 0.24), "uv")], 0.5, 0.30)
    return ("TILE", m, "box", _tablecloth_mesh), None

def build_sheet():
    m = M("SheetCotton", tile_fabric, (0.88, 0.89, 0.90), (0.78, 0.80, 0.83), 52, [(0.18, 0.30, (0.36, 0.48, 0.63), "u"), (0.36, 0.385, (0.36, 0.48, 0.63), "u"), (0.70, 0.725, (0.36, 0.48, 0.63), "u")], 0.35, 0.28)
    return ("TILE", m, "xz", _sheet_mesh), None

# ================================================================================================ LIVING ROOM of the flat
def FLAGS():
    return [PL("FlagRed", (0.62, 0.10, 0.07), 0.6, 0.02, 0.15), PL("FlagMustard", (0.74, 0.52, 0.10), 0.6, 0.02, 0.15), PL("FlagTeal", (0.08, 0.36, 0.40), 0.6, 0.02, 0.15), PL("FlagCream", (0.86, 0.84, 0.76), 0.6, 0.02, 0.15)]

def _garland(end, tie, seed):
    """a birthday bunting from the festive table's edge up to `end` (origin: the floor under its table end; the tablecloth is
    0.755 m up): a taut cotton tape 26 mm wide the ants walk along, paper pennants hanging plumb from it in four colours, a strip
    of paper tape holding it to the table; at the top the same on the shelf (tie='tape') or a loop round the curtain pole ('pole')"""
    hs = Hulls(); parts = []; R = random.Random(seed)
    a = Vector((0, 0, 0.7575)); b = Vector(end); d = b - a; L_ = d.length; u = d / L_
    hz = Vector((u.x, u.y, 0)).normalized(); side = Vector((-hz.y, hz.x, 0)); nrm = u.cross(side)
    if nrm.z < 0: nrm = -nrm
    def at(t): return a + d * t - Vector((0, 0, 0.016 * 4 * t * (1 - t)))
    tm = FAB("GarlandTape", (0.84, 0.82, 0.74), None, 520.0, 0.3); n = 44
    bm = bmesh.new(); rings = []
    for k in range(n + 1):
        p = at(k / n)
        rings.append([bm.verts.new(p + side * (sx * 0.013) + nrm * (sz * 0.0009)) for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
    for r0, r1 in zip(rings, rings[1:]):
        for q in range(4): bm.faces.new((r0[q], r0[(q + 1) % 4], r1[(q + 1) % 4], r1[q]))
    bm.faces.new(rings[0][::-1]); bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new("Tape"); bm.to_mesh(me); bm.free()
    tape = H.link(bpy.data.objects.new("Tape", me)); tape.data.materials.append(tm); parts.append((tape, 0)); hs.add(tape)
    cols = FLAGS(); nf = max(3, int((L_ - 0.20) / 0.17)); th = Vector(side) * 0.0008
    for k in range(nf):
        t = (0.12 + k * (L_ - 0.24) / max(1, nf - 1)) / L_; p = at(t) - nrm * 0.001
        tw = Matrix.Rotation(math.radians(R.uniform(-14, 14)), 3, "Z"); ln = R.uniform(0.135, 0.155)
        A_, B_, C_ = (tw @ (-u * 0.056)), (tw @ (u * 0.056)), Vector((0, 0, -ln))
        bm = bmesh.new()
        f0 = [bm.verts.new(p + v + th) for v in (A_, B_, C_)]; f1 = [bm.verts.new(p + v - th) for v in (A_, B_, C_)]
        bm.faces.new(f0); bm.faces.new(f1[::-1])
        for q in range(3): bm.faces.new((f0[q], f1[q], f1[(q + 1) % 3], f0[(q + 1) % 3]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
        me = bpy.data.meshes.new("Flag"); bm.to_mesh(me); bm.free()
        fl = H.link(bpy.data.objects.new("Flag", me)); fl.data.materials.append(cols[k % 4]); parts.append((fl, 1))
        parts.append((pipe("FlagHem", [[tuple(p + A_ * 0.98 + nrm * 0.0016), tuple(p + B_ * 0.98 + nrm * 0.0016)]], 0.0016, cols[k % 4]), 1))
    wt = M("PaperTape", glossy, (0.80, 0.70, 0.45), 0.5, 0.0); ang = math.degrees(math.atan2(side.y, side.x))
    parts.append((box("TableTape", -0.035, 0.035, -0.011, 0.011, 0.7588, 0.7596, wt, 0.0, 0, Rz(ang), (0, 0, 0.759)), 0))
    parts.append((mv(box("TableTape2", -0.035, 0.035, -0.011, 0.011, 0.7590, 0.7598, wt, 0.0, 0, Rz(ang + 32), (0, 0, 0.759)), T(hz.x * 0.03, hz.y * 0.03, 0)), 0))
    if tie == "tape":
        parts.append((box("TopTape", b.x - 0.035, b.x + 0.035, b.y - 0.011, b.y + 0.011, b.z + 0.0011, b.z + 0.0019, wt, 0.0, 0, Rz(ang), tuple(b)), 0))
        parts.append((mv(box("TopTape2", b.x - 0.035, b.x + 0.035, b.y - 0.011, b.y + 0.011, b.z + 0.0013, b.z + 0.0021, wt, 0.0, 0, Rz(ang - 28), tuple(b)), T(-hz.x * 0.03, -hz.y * 0.03, 0)), 0))
    else:
        c = b - Vector((0, 0, 0.017))            # the pole's axis (it runs along X), the end of the tape lies on its top
        parts.append((pipe("PoleLoop", [[(c.x, c.y + 0.0195 * math.cos(2 * PI * k / 20), c.z + 0.0195 * math.sin(2 * PI * k / 20)) for k in range(20)]], 0.0028, tm, True), 0))
        parts.append((ball("PoleKnot", 0.007, 0.006, 0.006, (c.x, c.y - 0.021, c.z + 0.004), tm), 0))
        parts.append((pipe("KnotEnds", [[(c.x, c.y - 0.021, c.z + 0.004), (c.x + 0.012, c.y - 0.03, c.z - 0.03)], [(c.x, c.y - 0.021, c.z + 0.004), (c.x - 0.01, c.y - 0.028, c.z - 0.04)]], 0.002, tm), 0))
    return parts, hs

GARLAND_A = (0.20, -0.88, 2.0005)      # table (6.2, 2.39) -> the top of the bookshelf (6.4, 3.27, 2.0): yaw 0, flat = at + (x, -y)
GARLAND_B = (0.0, 1.068, 2.467)        # table (5.8, 1.21) -> the top of the curtain pole (5.8, 0.142, 2.467)
def build_garland_a(): return _garland(GARLAND_A, "tape", 5)
def build_garland_b(): return _garland(GARLAND_B, "pole", 9)

def build_tv_cable():
    """the cables of the TV on the front of its stand (origin: the floor under the front edge of the stand's top, which is
    0.50 m up; the stand is +Y): two mains cords and the aerial cable come from the TV over the edge, tied together, down to a
    black power strip on the floor - the ants' way up to the stand"""
    hs = Hulls(); parts = []; blk = PL("CordBlack", (0.03, 0.03, 0.035), 0.5, 0.02, 0.2); wc = PL("CordWhite", (0.84, 0.83, 0.78), 0.45, 0.02, 0.2); bp = BLACKP()
    tops, tail = power_strip(parts, 1, hs, -0.120, -0.070, bp, 4, (0, 2), blk)
    (ax, ay, az), (bx, by, bz) = tops
    c1 = [(0.010, 0.300, 0.5046), (0.018, 0.200, 0.5046), (0.006, 0.080, 0.5046), (0.008, 0.004, 0.5043), (0.008, -0.0105, 0.492), (0.008, -0.0120, 0.440), (0.006, -0.0125, 0.300),
          (0.004, -0.018, 0.180), (bx + 0.006, -0.045, 0.125), (bx, by + 0.004, bz + 0.022), (bx, by, bz)]
    c2 = [(-0.012, 0.300, 0.5046), (-0.002, 0.200, 0.5046), (-0.008, 0.080, 0.5046), (-0.003, 0.004, 0.5043), (-0.003, -0.0105, 0.492), (-0.003, -0.0120, 0.440), (-0.005, -0.0125, 0.300),
          (-0.020, -0.018, 0.180), (ax + 0.012, -0.045, 0.125), (ax, ay + 0.004, az + 0.022), (ax, ay, az)]
    c3 = [(0.034, 0.300, 0.5042), (0.030, 0.180, 0.5042), (0.020, 0.060, 0.5042), (0.019, 0.004, 0.5040), (0.019, -0.0095, 0.492), (0.019, -0.0110, 0.440), (0.018, -0.0115, 0.300),
          (0.022, -0.0120, 0.100), (0.030, -0.016, 0.030), (0.060, -0.024, 0.0048), (0.200, -0.022, 0.0042), (0.330, -0.010, 0.0042), (0.380, 0.020, 0.0042)]
    parts.append((cord("Mains1", c1, 0.0045, blk, 6), 0)); parts.append((cord("Mains2", c2, 0.0045, blk, 6), 0)); parts.append((cord("Aerial", c3, 0.0038, wc, 6), 0))
    for (x, y, z) in ((ax, ay, az), (bx, by, bz)):
        parts.append((lathe("StrainRelief", [(0, 0.0), (0.0075, 0.0), (0.0062, 0.018), (0.0052, 0.020), (0, 0.020)], blk, (x, y, z - 0.004), 14), 0))
    vel = FAB("VelcroTie", (0.05, 0.05, 0.055), None, 700.0, 0.2)
    for z in (0.415, 0.325): parts.append((box("Tie", -0.010, 0.026, -0.0185, -0.0055, z - 0.007, z + 0.007, vel, 0.003, 2), 0))
    parts.append((cord("StripCord", [(-0.120, -0.070, 0.020), (-0.160, -0.070, 0.010), (-0.230, -0.055, 0.0045), (-0.300, -0.020, 0.0045), (-0.340, 0.030, 0.0045)], 0.0042, blk, 6), 1))
    hs.box(-0.012, 0.028, -0.020, -0.004, 0.09, 0.50); hs.box(-0.02, 0.04, 0.0, 0.31, 0.500, 0.510)
    return parts, hs

def DUCTP(): return PL("DuctWhite", (0.88, 0.87, 0.82), 0.42, 0.02, 0.25)
def UTP():   return PL("CableGrey", (0.50, 0.52, 0.55), 0.5, 0.02, 0.2)

def trunk_x(parts, part, hs, x0, x1, y0, z0, z1, m, couplers=()):
    """a run of cable trunking along X on a wall (+Y; the wall is y = 0, the front y0): body, the lid's seam on its front, couplers"""
    b = box("Duct", x0, x1, y0, 0.0, z0, z1, m, 0.0018, 2); parts.append((b, part)); hs.add(b)
    parts.append((box("LidSeam", x0 + 0.003, x1 - 0.003, y0 - 0.0003, y0 + 0.0006, z1 - 0.0052, z1 - 0.0044, PL("DuctSeam", (0.30, 0.30, 0.29), 0.6), 0.0, 0), part))
    for x in couplers:
        parts.append((box("Coupler", x - 0.013, x + 0.013, y0 - 0.0014, 0.0, z0 - 0.0014, z1 + 0.0014, m, 0.002, 2), part))

def build_cable_duct_l():
    """the cable channel of the living room (origin: the floor at the wall under the west end, where it comes through the wall
    from the corridor; it runs to -X): white trunking 40 x 20 mm under the ceiling, its top 2.44 m up - the ants' road from the
    corridor to the top of the bookshelf. The sleeve through the wall (0.16 m into +Y), 1.40 m of run, an elbow and a drop of
    0.42 m to the shelf's top (2.0 m), where a network cable and an aerial cable come out and lie coiled"""
    hs = Hulls(); parts = []; m = DUCTP(); z0, z1 = 2.42, 2.44
    th = box("Sleeve", -0.08, 0.0, -0.04, 0.16, z0, z1, m, 0.0018, 2); parts.append((th, 2)); hs.add(th)
    parts.append((box("SleeveCollar", -0.086, 0.006, -0.0025, 0.0, z0 - 0.006, z1 + 0.006, m, 0.002, 2), 2))
    parts.append((box("Corner", -0.083, 0.003, -0.043, -0.0005, z0 - 0.0015, z1 + 0.0015, m, 0.003, 2), 2))
    trunk_x(parts, 0, hs, -1.445, -0.083, -0.04, z0, z1, m, (-0.52, -0.98))
    eb = box("Elbow", -1.486, -1.434, -0.043, 0.0, z0 - 0.022, z1 + 0.0015, m, 0.004, 3); parts.append((eb, 1)); hs.add(eb)
    dr = box("Drop", -1.480, -1.440, -0.020, 0.0, 2.004, z0 - 0.02, m, 0.0018, 2); parts.append((dr, 1)); hs.add(dr)
    parts.append((box("DropSeam", -1.4448, -1.4440, -0.0206, -0.0194, 2.01, z0 - 0.025, PL("DuctSeam", (0.30, 0.30, 0.29), 0.6), 0.0, 0), 1))
    parts.append((box("DropCap", -1.483, -1.437, -0.023, 0.0, 2.0, 2.012, m, 0.002, 2), 1))
    g = UTP(); wc = PL("CordWhite", (0.84, 0.83, 0.78), 0.45, 0.02, 0.2)
    coil = [(-1.465, -0.012, 2.012), (-1.465, -0.032, 2.0045), (-1.45, -0.075, 2.0035), (-1.41, -0.11, 2.0035)]
    for k in range(17): coil.append((-1.36 + 0.045 * math.cos(PI + 2 * PI * k / 8), -0.135 + 0.040 * math.sin(PI + 2 * PI * k / 8) - 0.0, 2.0035 + 0.0012 * (k // 8) + 0.0004 * k))
    coil += [(-1.33, -0.185, 2.0045), (-1.29, -0.20, 2.004)]
    parts.append((cord("NetCable", coil, 0.0032, g, 4), 2))
    parts.append((box("NetPlug", -1.292, -1.270, -0.2055, -0.1945, 2.0008, 2.0088, M("PlugClear", glossy, (0.80, 0.82, 0.80), 0.15, 0.3), 0.001, 1, Rz(-14)), 2))
    parts.append((cord("AerialCable", [(-1.452, -0.012, 2.012), (-1.455, -0.035, 2.0045), (-1.49, -0.08, 2.0038), (-1.55, -0.12, 2.0038), (-1.60, -0.19, 2.0038)], 0.0036, wc, 5), 2))
    parts.append((cyl("AerialPlug", 0.0048, 0.022, (-1.606, -0.199, 2.0048), STEEL(), "Y", 12), 2))
    hs.box(-1.48, -1.44, -0.02, 0.0, 2.0, 2.40)
    return parts, hs

def build_cable_duct_c():
    """the cable channel of the corridor (origin: the floor at the wall under its west end, at the vent block; it runs to +X):
    white trunking 40 x 20 mm under the ceiling, 2.96 m long, its top 2.44 m up - the ants' road from the vent block's top hole.
    At the west end two cables rise out of it into the vent block's hole, a tee under it 1.41 m along for the router's cable"""
    hs = Hulls(); parts = []; m = DUCTP(); z0, z1 = 2.42, 2.44
    trunk_x(parts, 0, hs, 0.0, 2.96, -0.04, z0, z1, m, (0.74, 1.48, 2.22))
    parts.append((box("EndCap", -0.0005, 0.004, -0.0415, 0.0, z0 - 0.0015, z1 + 0.0015, m, 0.0015, 2), 0))
    parts.append((box("Tee", 1.392, 1.428, -0.030, 0.0, z0 - 0.014, z0 + 0.002, m, 0.003, 2), 1))
    g = UTP(); wc = PL("CordWhite", (0.84, 0.83, 0.78), 0.45, 0.02, 0.2)
    parts.append((cord("NetCable", [(0.060, -0.026, z1 - 0.002), (0.040, -0.028, z1 + 0.006), (0.018, -0.034, z1 + 0.030), (0.004, -0.045, z1 + 0.055), (-0.030, -0.060, z1 + 0.070)], 0.0032, g, 5), 1))
    parts.append((cord("AerialCable", [(0.075, -0.014, z1 - 0.002), (0.052, -0.016, z1 + 0.006), (0.026, -0.024, z1 + 0.034), (0.006, -0.040, z1 + 0.066), (-0.030, -0.075, z1 + 0.085)], 0.0036, wc, 5), 1))
    parts.append((lathe("Grommet", closed([(0.007, 0.0), (0.012, 0.0), (0.012, 0.003), (0.007, 0.003)]), RUBK(), (0.066, -0.020, z1), 14), 1))
    return parts, hs

def build_router_cable():
    """the router's cable in the corridor (origin: the floor at the wall under it): a grey network cable from the tee of the cable
    channel (2.42 m) down the wall in nail clips to a small router hung 0.30 m up; the router's power lead to its adapter in a
    socket by the floor, and a spare yellow patch cord from the router down onto the floor - the ants' way up to the channel"""
    hs = Hulls(); parts = []; wp = WHITEP(); g = UTP(); blk = PL("CordBlack", (0.03, 0.03, 0.035), 0.5, 0.02, 0.2); yl = PL("PatchYellow", (0.80, 0.62, 0.08), 0.45, 0.02, 0.2)
    parts.append((cord("NetCable", [(0.0, -0.0062, 2.408), (0.0, -0.0062, 2.20), (0.0, -0.0062, 1.50), (0.0, -0.0062, 0.80), (0.0, -0.0075, 0.47), (0.0, -0.016, 0.425), (0.0, -0.018, 0.408)], 0.0042, g, 5), 0))
    clips(parts, 0, [(0.0, -0.0062, z) for z in (2.25, 1.95, 1.65, 1.35, 1.05, 0.75, 0.50)], wp, "Z", 0.0042)
    rt = box("Router", -0.085, 0.085, -0.034, -0.006, 0.300, 0.410, wp, 0.008, 3); parts.append((rt, 1)); hs.add(rt)
    for x in (-0.06, 0.06): parts.append((box("Standoff", x - 0.008, x + 0.008, -0.006, 0.0, 0.37, 0.39, wp, 0.002, 1), 1))
    for k in range(7): parts.append((box("Vent", -0.060 + k * 0.018, -0.050 + k * 0.018, -0.0345, -0.0335, 0.375, 0.398, RUBK(), 0.0, 0), 1))
    for k in range(5): parts.append((cyl("Led", 0.0022, 0.002, (-0.050 + k * 0.016, -0.0345, 0.322), M("LedGreen", emissive, (0.1, 1.0, 0.2), 2.0), "Y", 8), 1))
    for s in (-1, 1):
        parts.append((cyl("AntennaHinge", 0.007, 0.016, (s * 0.070, -0.020, 0.414), BLACKP(), "X", 12), 1))
        parts.append((cyl("Antenna", 0.0052, 0.120, (s * 0.070, -0.020, 0.478), BLACKP(), "Z", 12, 0.002), 1))
    sk = box("Socket", 0.010, 0.094, -0.012, 0.0, 0.085, 0.169, wp, 0.006, 3); parts.append((sk, 2)); hs.add(sk)
    ad = box("Adapter", 0.030, 0.076, -0.052, -0.012, 0.100, 0.156, BLACKP(), 0.005, 3); parts.append((ad, 2)); hs.add(ad)
    parts.append((cord("PowerLead", [(0.040, -0.020, 0.300), (0.040, -0.024, 0.270), (0.048, -0.040, 0.215), (0.053, -0.046, 0.175), (0.053, -0.040, 0.156)], 0.003, blk, 5), 2))
    parts.append((cord("PatchCord", [(-0.040, -0.020, 0.300), (-0.040, -0.022, 0.270), (-0.044, -0.016, 0.180), (-0.046, -0.012, 0.060), (-0.050, -0.020, 0.018), (-0.070, -0.050, 0.0048), (-0.120, -0.075, 0.0042), (-0.170, -0.070, 0.0042)], 0.0038, yl, 6), 0))
    parts.append((box("PatchPlug", -0.192, -0.168, -0.0755, -0.0645, 0.0006, 0.0090, M("PlugClear", glossy, (0.80, 0.82, 0.80), 0.15, 0.3), 0.001, 1), 0))
    hs.box(-0.008, 0.008, -0.012, 0.0, 0.41, 2.41); hs.box(-0.052, -0.036, -0.026, -0.006, 0.0, 0.30)
    return parts, hs

FLIVING = {
    "SM_FL_Tablecloth": P("Скатерть праздничная (до пола)", build_tablecloth, 1024, None, "cloth",
                          "festive tablecloth down to the floor on all sides: a seamless 300 uu linen weave with a red and gold check (AntCloth tiles it and simulates it; the ants climb it and pull it)"),
    "SM_FL_GarlandA": P("Гирлянда из флажков: стеллаж — стол", build_garland_a, 2048, groups([[0], [1]]), "paper",
                        "birthday bunting from the bookshelf's top down to the festive table: cotton tape, paper pennants in four colours, paper tape at both ends (the ants walk along it)"),
    "SM_FL_GarlandB": P("Гирлянда из флажков: карниз — стол", build_garland_b, 2048, groups([[0], [1]]), "paper",
                        "birthday bunting from the curtain pole down to the festive table: cotton tape tied round the pole, paper pennants (the ants walk along it)"),
    "SM_FL_TVCable": P("Кабели телевизора с удлинителем", build_tv_cable, 2048, groups([[0], [1]]), "plastic",
                       "the TV's cables over the front edge of its stand: two mains cords and the aerial cable in velcro ties down to a black power strip (the ants climb them)"),
    "SM_FL_CableDuct": P("Кабель-канал в гостиной", build_cable_duct_l, 2048, groups([[0], [1], [2]]), "plastic",
                         "white cable trunking under the living room's ceiling: sleeve through the wall, run, elbow, drop to the bookshelf's top, cables coiled there (the ants' road)"),
}
CORRIDOR = {
    "SM_FC_CableDuct": P("Кабель-канал в коридоре", build_cable_duct_c, 2048, groups([[0], [1]]), "plastic",
                         "white cable trunking under the corridor's ceiling, 2.96 m: couplers, end cap, a tee for the router, cables up into the vent block's hole (the ants' road)"),
    "SM_FC_RouterCable": P("Кабель роутера с роутером", build_router_cable, 2048, groups([[0], [1], [2]]), "plastic",
                           "network cable from the cable channel down the wall in clips to a small router; its adapter in a socket, a spare patch cord down to the floor (the ants climb it)"),
}
ROOMS["fliving"] = FLIVING; ROOMS["corridor"] = CORRIDOR

# ================================================================================================ LOGGIA
def CARTON(): return M("Carton", lambda n: H.plastic(n, (0.60, 0.45, 0.28), 0.85, 0.10, 0.5))

def _carton(w, d, h, v):
    """a cardboard box w x d x h m (origin: the floor under the middle of its back edge; it stands at a wall, +Y): shut, the
    two top flaps meeting on the middle line and sealed with packing tape that runs down both ends. v = 0: arrows «this way
    up» and a shipping label; 1: tied crosswise with twine, a «fragile» glass; 2: hand holes, a round stamp"""
    hs = Hulls(); parts = []; cb = CARTON(); tape = M("PackTape", glossy, (0.52, 0.38, 0.20), 0.2, 0.4); ink = PL("CartonInk", (0.10, 0.08, 0.07), 0.7, 0.0, 0.1)
    b = box("Box", -w / 2, w / 2, -d, 0.0, 0.0, h - 0.004, cb, 0.004, 2); parts.append((b, 0)); hs.add(b)
    for s in (-1, 1):
        y0, y1 = sorted((-d / 2 + s * 0.0015, -d / 2 + s * d / 2 - s * 0.001))
        parts.append((box("Flap", -w / 2 + 0.001, w / 2 - 0.001, y0, y1, h - 0.0048, h, cb, 0.0015, 2), 1))
        parts.append((box("InnerFlapEdge", s * (w / 2) - (0.0012 if s > 0 else 0.0), s * (w / 2) + (0.0012 if s < 0 else 0.0), -d + 0.02, -0.02, h - 0.0096, h - 0.0052, cb, 0.0, 0), 1))
        parts.append((box("TapeEnd", min(s * (w / 2), s * (w / 2 + 0.0006)), max(s * (w / 2), s * (w / 2 + 0.0006)), -d / 2 - 0.024, -d / 2 + 0.024, h - 0.065, h, tape, 0.0, 0), 2))
    parts.append((box("Tape", -w / 2 - 0.0004, w / 2 + 0.0004, -d / 2 - 0.024, -d / 2 + 0.024, h - 0.0002, h + 0.0006, tape, 0.0, 0), 2))
    yf = -d - 0.0005; zc = h * 0.55
    if v == 0:
        for ax_ in (-w * 0.30, -w * 0.30 + 0.05):
            parts.append((box("ArrowShaft", ax_ - 0.004, ax_ + 0.004, yf, yf + 0.0006, zc - 0.045, zc + 0.03, ink, 0.0, 0), 2))
            for sg in (-1, 1):
                parts.append((box("ArrowHead", ax_ - 0.003, ax_ + 0.003, yf, yf + 0.0006, zc + 0.008, zc + 0.04, ink, 0.0, 0, Ry(sg * 38), (ax_, yf, zc + 0.04)), 2))
            parts.append((box("ArrowBar", ax_ - 0.020, ax_ + 0.020, yf, yf + 0.0006, zc - 0.058, zc - 0.051, ink, 0.0, 0), 2))
        lx = w * 0.10
        parts.append((box("Label", lx, lx + 0.13, yf - 0.0003, yf + 0.0005, zc - 0.04, zc + 0.05, PAPER(), 0.0, 0), 2))
        for k in range(11):
            parts.append((box("Barcode", lx + 0.012 + k * 0.0068, lx + 0.012 + k * 0.0068 + (0.0036 if k % 3 else 0.0018), yf - 0.0006, yf, zc - 0.03, zc - 0.002, ink, 0.0, 0), 2))
        for k in range(3):
            parts.append((box("LabelLine", lx + 0.012, lx + 0.10 - k * 0.02, yf - 0.0006, yf, zc + 0.012 + k * 0.011, zc + 0.016 + k * 0.011, ink, 0.0, 0), 2))
    elif v == 1:
        tw = FAB("Twine", (0.62, 0.50, 0.30), None, 260.0, 0.2)
        e = 0.0035
        parts.append((pipe("TwineX", [[(-w / 2 - e, -d * 0.42, 0.004), (-w / 2 - e, -d * 0.42, h + e), (w / 2 + e, -d * 0.42, h + e), (w / 2 + e, -d * 0.42, 0.004)]], 0.0022, tw), 2))
        parts.append((pipe("TwineY", [[(w * 0.08, -d - e, 0.004), (w * 0.08, -d - e, h + e), (w * 0.08, e * 0.2, h + e)]], 0.0022, tw), 2))
        parts.append((ball("TwineKnot", 0.006, 0.006, 0.004, (w * 0.08, -d * 0.42, h + e + 0.002), tw), 2))
        parts.append((pipe("TwineBow", [cr([(w * 0.08, -d * 0.42, h + 0.006), (w * 0.08 + 0.03, -d * 0.42 + 0.02, h + 0.012), (w * 0.08 + 0.045, -d * 0.42 - 0.004, h + 0.004)], 4),
                                        cr([(w * 0.08, -d * 0.42, h + 0.006), (w * 0.08 - 0.028, -d * 0.42 - 0.02, h + 0.012), (w * 0.08 - 0.05, -d * 0.42 + 0.006, h + 0.004)], 4)], 0.0022, tw), 2))
        gx = -w * 0.22        # the «fragile» glass: bowl, stem, foot
        parts.append((box("GlassBowl", gx - 0.020, gx + 0.020, yf, yf + 0.0006, zc + 0.005, zc + 0.05, ink, 0.0, 0), 2))
        parts.append((box("GlassStem", gx - 0.003, gx + 0.003, yf, yf + 0.0006, zc - 0.035, zc + 0.005, ink, 0.0, 0), 2))
        parts.append((box("GlassFoot", gx - 0.017, gx + 0.017, yf, yf + 0.0006, zc - 0.041, zc - 0.035, ink, 0.0, 0), 2))
    else:
        for s in (-1, 1):
            x0, x1 = sorted((s * (w / 2 - 0.001), s * (w / 2 + 0.0006)))
            parts.append((box("HandHole", x0, x1, -d / 2 - 0.045, -d / 2 + 0.045, h * 0.70, h * 0.70 + 0.028, ink, 0.0, 0), 2))
        parts.append((pipe("Stamp", [[(w * 0.18 + 0.034 * math.cos(2 * PI * k / 24), yf, zc + 0.034 * math.sin(2 * PI * k / 24)) for k in range(24)]], 0.0022, PL("StampRed", (0.55, 0.10, 0.08), 0.7, 0.0, 0.1), True), 2))
        parts.append((box("StampBar", w * 0.18 - 0.022, w * 0.18 + 0.022, yf, yf + 0.0006, zc - 0.004, zc + 0.004, PL("StampRed", (0.55, 0.10, 0.08), 0.7, 0.0, 0.1), 0.0, 0), 2))
    return parts, hs

def build_carton1(): return _carton(0.50, 0.45, 0.40, 0)
def build_carton2(): return _carton(0.40, 0.40, 0.40, 1)
def build_carton3(): return _carton(0.40, 0.35, 0.40, 2)

def build_g_shelf():
    """the shelf in the corner of the loggia, 0.50 wide x 0.42 deep, its top 1.20 m up (origin: the floor at the wall under its
    middle): beech board on two black steel brackets with braces, screwed to the wall; a hook under it with a coil of spare
    clothesline"""
    hs = Hulls(); parts = []; wd = W_BEECH("X"); bs = BLKSTEEL()
    b = box("Board", -0.25, 0.25, -0.42, 0.0, 1.18, 1.20, wd, 0.004, 3); parts.append((b, 0)); hs.add(b)
    for k, x in enumerate((-0.17, 0.17)):
        parts.append((box("BracketWall", x - 0.015, x + 0.015, -0.005, 0.0, 0.93, 1.18, bs, 0.0015, 2), 1))
        parts.append((box("BracketArm", x - 0.015, x + 0.015, -0.32, 0.0, 1.175, 1.18, bs, 0.0015, 2), 1))
        parts.append((pipe("BracketBrace", [[(x, -0.30, 1.175), (x, -0.005, 0.95)]], 0.005, bs), 1))
        parts += [(o, 1) for o in screws_at("BracketScrew%d" % k, [(x, -0.0058, z, -1) for z in (0.97, 1.06, 1.14)], "Y", STEEL(), 0.004)]
    parts.append((pipe("Hook", [cr([(0.0, -0.36, 1.18), (0.0, -0.36, 1.150), (0.0, -0.368, 1.136), (0.0, -0.380, 1.140), (0.0, -0.383, 1.152)], 4)], 0.0025, STEEL()), 2))
    ln = FAB("Clothesline", (0.82, 0.80, 0.72), None, 300.0, 0.2)
    loops = [[(0.052 * math.cos(2 * PI * t / 20) + 0.004 * k, -0.371 + 0.004 * (k - 2), 1.066 + 0.074 * math.sin(2 * PI * t / 20) + 0.002 * k) for t in range(20)] for k in range(5)]
    parts.append((pipe("LineCoil", loops, 0.0032, ln, True), 2))
    parts.append((pipe("LineWrap", [[(0.014 * math.cos(2 * PI * t / 10), -0.371 + 0.014 * math.sin(2 * PI * t / 10), 1.085 + 0.004 * q) for t in range(10)] for q in range(3)], 0.0030, ln, True), 2))
    return parts, hs

def _peg(parts, part, x, zr, m):
    """a wooden clothes peg on the rail (which runs along X at height zr), pinching what hangs on its front"""
    for s in (-1, 1):
        y0, y1 = sorted((s * 0.0135, s * 0.0195))
        parts.append((box("PegProng", x - 0.005, x + 0.005, y0 - 0.004, y1 - 0.004, zr - 0.024, zr + 0.052, m, 0.0015, 2, Rx(s * 5.0), (x, -0.004, zr + 0.030)), part))
    parts.append((cyl("PegSpring", 0.0048, 0.0125, (x, -0.004, zr + 0.030), STEEL(), "X", 12), part))
    parts.append((pipe("PegWire", [[(x - 0.0062, -0.022, zr + 0.016), (x - 0.0062, -0.004, zr + 0.030), (x - 0.0062, 0.014, zr + 0.016)]], 0.0009, STEEL()), part))

def build_dry_rack():
    """the drying rack of the loggia (origin: the floor under the middle of its rail; the rail runs along X): two telescopic
    poles sprung between the floor and the ceiling (2.60 m) 1.56 m apart, rubber pads at both ends, locking collars; a steel rail
    1.40 m up in two clamps; clothes pegs on it and a peg bag"""
    hs = Hulls(); parts = []; st = STEEL(); wp = WHITEP(); gp = GREYP(); rk = RUBK(); zr = 1.40; pg = W_BEECH("Z")
    for s in (-1, 1):
        x = s * 0.78
        lo = cyl("PoleLower", 0.016, 1.49, (x, 0, 0.012 + 0.745), wp, "Z", 20); parts.append((lo, 0)); hs.add(lo)
        up = cyl("PoleUpper", 0.0125, 1.09, (x, 0, 1.495 + 0.545), st, "Z", 20); parts.append((up, 0)); hs.add(up)
        parts.append((cyl("Collar", 0.022, 0.045, (x, 0, 1.505), gp, "Z", 20, 0.004), 0))
        x0, x1 = sorted((x + s * 0.018, x + s * 0.046))
        parts.append((box("CollarLever", x0, x1, -0.006, 0.006, 1.496, 1.513, gp, 0.003, 2), 0))
        parts.append((lathe("FootPad", [(0, 0.0), (0.032, 0.0), (0.034, 0.004), (0.030, 0.012), (0.018, 0.016), (0, 0.016)], rk, (x, 0, 0), 24), 0))
        parts.append((lathe("TopPad", [(0, 0.0), (0.018, 0.0), (0.030, 0.004), (0.034, 0.012), (0.032, 0.016), (0, 0.016)], rk, (x, 0, 2.584), 24), 0))
        parts.append((box("Clamp", x - 0.024, x + 0.024, -0.022, 0.022, zr - 0.020, zr + 0.020, gp, 0.006, 3), 1))
        parts.append((cyl("ClampKnob", 0.012, 0.016, (x, -0.030, zr), gp, "Y", 16, 0.003), 1))
        parts.append((cyl("RailCap", 0.0125, 0.012, (s * 0.826, 0, zr), gp, "X", 16, 0.003), 1))
    rail = cyl("Rail", 0.011, 1.64, (0, 0, zr), st, "X", 20); parts.append((rail, 1)); hs.add(rail)
    for x in (-0.15, 0.10, 0.35, -0.60, -0.555): _peg(parts, 2, x, zr, pg)
    bag = soft("PegBag", -0.50, -0.36, -0.040, 0.040, 1.165, 1.335, FAB("PegBagCloth", (0.72, 0.50, 0.10), None, 300.0, 0.4), 0.03, 4, 0.6, 1); parts.append((bag, 2)); hs.add(bag)
    parts.append((pipe("BagHook", [cr([(-0.43, 0.0, 1.335), (-0.43, 0.0, 1.384), (-0.43, -0.013, 1.404), (-0.43, 0.0, 1.4135), (-0.43, 0.013, 1.404)], 4)], 0.002, st), 2))
    return parts, hs

def build_sack():
    """a burlap sack of potatoes slumped on the floor, 0.50 across and 0.35 m tall (origin under its middle): creased sides
    bulging over the potatoes, the mouth rolled down in an uneven roll, potatoes heaped in it up to 0.35 m, a stitched side
    seam, two woven blue bands round it"""
    hs = Hulls(); parts = []; R = random.Random(7)
    bur = M("Burlap", fabric, (0.50, 0.40, 0.24), (0.30, 0.22, 0.12), 60.0, 0.15, 0.7, 1.0)
    def Bp(rx, ry, z, a, ph, t, cr_=0.0):
        r = 1.0 + (a / rx) * (math.sin(3 * t + ph) + 0.6 * math.sin(5 * t + 2 * ph)) + cr_ * (0.6 * math.sin(17 * t + 3 * ph) + 0.4 * math.sin(29 * t + ph))
        return (rx * r * math.cos(t) + 0.04 * z, ry * r * math.sin(t) + 0.025 * z, z + 0.012 * cr_ * 30 * math.sin(7 * t + ph) * (z > 0.2))
    def B(rx, ry, z, a=0.012, ph=0.0, n=64, grow=0.0, cr_=0.0): return [Bp(rx + grow, ry + grow, z, a, ph, 2 * PI * k / n, cr_) for k in range(n)]
    rings = [(0.19, 0.17, 0.0, 0.004, 0.0, 0.0), (0.238, 0.218, 0.014, 0.008, 0.4, 0.004), (0.252, 0.232, 0.06, 0.014, 0.9, 0.008), (0.250, 0.230, 0.11, 0.016, 1.4, 0.010),
             (0.246, 0.226, 0.16, 0.016, 1.8, 0.014), (0.236, 0.216, 0.22, 0.014, 2.2, 0.020), (0.226, 0.206, 0.27, 0.012, 2.6, 0.028), (0.222, 0.202, 0.300, 0.010, 2.8, 0.032)]
    body = loft("Sack", [B(r[0], r[1], r[2], r[3], r[4], 64, 0.0, r[5]) for r in rings] + [B(0.200, 0.180, 0.302, 0.006, 2.8, 64, 0.0, 0.02), B(0.185, 0.165, 0.270, 0.004, 2.8, 64)], bur, True, True, False, 60.0)
    parts.append((body, 0)); hs.add(body)
    roll = [Bp(0.224, 0.204, 0.306, 0.010, 2.8, 2 * PI * k / 64, 0.03) for k in range(64)]
    parts.append((pipe("RolledMouth", [roll], 0.017, bur, True), 0))
    parts.append((pipe("RolledMouth2", [[(x * 0.985, y * 0.985, z + 0.014 + 0.004 * math.sin(k * 0.7)) for k, (x, y, z) in enumerate(roll)]], 0.009, bur, True), 0))
    t0 = 0.6
    parts.append((pipe("SideSeam", [[Bp(r[0] + 0.002, r[1] + 0.002, r[2], r[3], r[4], t0, r[5]) for r in rings[1:]]], 0.0035, bur), 0))
    parts.append((stitches("SeamStitch", cr([Bp(r[0] + 0.0056, r[1] + 0.0056, r[2], r[3], r[4], t0, r[5]) for r in rings[1:]], 6), THREAD(), 0.012, 0.007, 0.0012), 0))
    blue = FAB("SackStripe", (0.14, 0.24, 0.46), None, 60.0, 0.15, 0.7, 1.0)
    def ring_at(z, grow):
        k = max(i for i in range(len(rings) - 1) if rings[i][2] <= z); r0, r1 = rings[k], rings[k + 1]; f = (z - r0[2]) / (r1[2] - r0[2])
        v = [r0[i] + (r1[i] - r0[i]) * f for i in range(6)]
        return B(v[0], v[1], z, v[3], v[4], 64, grow, v[5])
    for za, zb in ((0.090, 0.118), (0.128, 0.137)):
        parts.append((loft("Band", [ring_at(za, 0.0006), ring_at(za + 0.002, 0.0022), ring_at(zb - 0.002, 0.0022), ring_at(zb, 0.0006)], blue, False, False), 0))
    pm = M("Potato", lambda n: H.plastic(n, (0.52, 0.39, 0.22), 0.9, 0.16, 0.8)); soil = M("PotatoSoil", lambda n: H.plastic(n, (0.20, 0.14, 0.09), 0.95, 0.1, 0.5))
    parts.append((ball("SoilBed", 0.19, 0.17, 0.03, (0.012, 0.008, 0.285), soil), 1))
    for k in range(22):
        a = R.uniform(0, 2 * PI); rr_ = 0.150 * math.sqrt((k + 0.5) / 22); z = 0.292 + 0.030 * (1 - rr_ / 0.150) + R.uniform(-0.006, 0.006)
        parts.append((ball("Potato", R.uniform(0.030, 0.044), R.uniform(0.040, 0.058), R.uniform(0.024, 0.031), (0.012 + rr_ * math.cos(a), 0.008 + rr_ * math.sin(a), z), pm,
                           (R.uniform(-0.5, 0.5), R.uniform(-0.5, 0.5), R.uniform(0, 3.1)), 12), 1))
    hs.box(-0.15, 0.17, -0.14, 0.16, 0.27, 0.345)
    return parts, hs

def build_threshold():
    """the threshold of a balcony door, 0.80 x 0.30 x 0.02 m (origin under its middle; the wall it lies in runs along X):
    oak board chamfered on both long edges, two aluminium strips with ribbed rubber inserts, countersunk screws"""
    hs = Hulls(); parts = []; oak = W_OAK("X")
    b = extrude("Board", [(-0.15, 0.0), (-0.15, 0.007), (-0.128, 0.02), (0.128, 0.02), (0.15, 0.007), (0.15, 0.0)], -0.40, 0.40, oak, 0.0015); parts.append((b, 0)); hs.add(b)
    for s in (-1, 1):
        y = s * 0.095
        parts.append((box("Strip", -0.398, 0.398, y - 0.016, y + 0.016, 0.0198, 0.0218, ALU(), 0.0008, 1), 1))
        for k in range(5): parts.append((box("Rib", -0.396, 0.396, y - 0.012 + k * 0.006 - 0.0012, y - 0.012 + k * 0.006 + 0.0012, 0.0216, 0.0226, RUBK(), 0.0, 0), 1))
    parts += [(o, 1) for o in screws_at("Screw", [(x, 0.0, 0.0202, 1) for x in (-0.33, -0.11, 0.11, 0.33)], "Z", STEEL(), 0.0045)]
    return parts, hs

LOGGIA = {
    "SM_G_Carton1": P("Коробка картонная (нижняя)", build_carton1, 2048, groups([[0], [1], [2]]), "paper",
                      "cardboard box 0.50 x 0.45 x 0.40 m, taped shut, arrows and a shipping label (the first step of the ants' staircase)"),
    "SM_G_Carton2": P("Коробка картонная (средняя)", build_carton2, 2048, groups([[0], [1], [2]]), "paper",
                      "cardboard box 0.40 x 0.40 x 0.40 m, taped and tied with twine, a «fragile» glass (the second step)"),
    "SM_G_Carton3": P("Коробка картонная (верхняя)", build_carton3, 2048, groups([[0], [1], [2]]), "paper",
                      "cardboard box 0.40 x 0.35 x 0.40 m, taped, hand holes, a stamp (the third step, level with the shelf)"),
    "SM_G_Shelf": P("Полка на лоджии", build_g_shelf, 2048, groups([[0], [1], [2]], [(0, (0.05, -0.2, 1.19), (1, 0.1, 0), 0.004, 43, 0.01)]), "wood",
                    "beech shelf on two braced black steel brackets, a hook with a coil of clothesline under it"),
    "SM_G_DryRack": P("Сушилка-распорка", build_dry_rack, 2048, groups([[0], [1], [2]]), "metal",
                      "drying rack: two telescopic poles sprung between floor and ceiling, a steel rail in clamps 1.40 m up, wooden pegs and a peg bag",
                      [("SM_G_Sheet", I4, None)]),
    "SM_G_Sheet": P("Простыня на сушилке (до пола)", build_sheet, 1024, None, "cloth",
                    "striped cotton sheet pegged to the rail, down to the floor: a seamless 300 uu weave (AntCloth tiles it and simulates it; the ants climb its unseen proxy)",
                    None, A("SM_G_DryRack", [(0, 0, 0)], "rest")),
    "SM_G_Sack": P("Мешок картошки", build_sack, 2048, groups([[0], [1]]), "cloth",
                   "burlap sack of potatoes, the mouth rolled down, a stitched seam and two blue stripes (the ants climb it; the heavy food lies on the heap)"),
    "SM_G_Threshold": P("Порог балконной двери", build_threshold, 1024, groups([[0], [1]]), "wood",
                        "balcony door threshold: chamfered oak board, two aluminium strips with ribbed rubber, screws"),
}
ROOMS["loggia"] = LOGGIA
