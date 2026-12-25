# -*- coding: utf-8 -*-
"""v15.15: what makes the flat "Двушка" lived in. Every model stands where it belongs already: metres of the flat (lab_A.json), its origin
is the flat's origin. Output: SourceArt/Home/SM_HM_*.fbx  (imported by Tools/levellab/home_import.py, placed by AntLabLife.cpp).
Run: blender -b --factory-startup -P Tools/levellab/home_build.py"""
import bpy, bmesh, json, math, os, random
from mathutils import Vector

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "SourceArt", "Home")
os.makedirs(OUT, exist_ok=True)
rng = random.Random(77)
S = math.sin; C = math.cos; PI = math.pi


class Obj:
    def __init__(self, name):
        self.name, self.bm, self.mats = name, bmesh.new(), []
        self.uv = self.bm.loops.layers.uv.new("UVMap")

    def mat(self, m):
        if m not in self.mats: self.mats.append(m)
        return self.mats.index(m)

    def face(self, vs, uvs, mi, smooth=True):
        try: f = self.bm.faces.new(vs)
        except ValueError: return
        f.material_index = mi; f.smooth = smooth
        for l, t in zip(f.loops, uvs): l[self.uv].uv = t

    def v(self, p): return self.bm.verts.new((p[0], -p[1], p[2]))     # the flat is left-handed, Blender is not

    def tube(self, pts, r, m, sides=12, loop=False, cap=True):
        mi = self.mat(m); pts = [Vector(p) for p in pts]; n = len(pts); rings = []; s = 0.0; prev = None
        for i, p in enumerate(pts):
            a = pts[(i - 1) % n] if loop or i else p; b = pts[(i + 1) % n] if loop or i < n - 1 else p
            d = (b - a).normalized()
            x = prev - d * prev.dot(d) if prev else d.orthogonal()
            x.normalize(); prev = x; y = d.cross(x)
            if i: s += (p - pts[i - 1]).length
            rr = r[i] if isinstance(r, (list, tuple)) else r
            rings.append(([self.v(p + x * C(2 * PI * k / sides) * rr + y * S(2 * PI * k / sides) * rr) for k in range(sides)], s))
        for i in range(n if loop else n - 1):
            (A, sa), (B, sb) = rings[i], rings[(i + 1) % n]
            for k in range(sides):
                j = (k + 1) % sides
                self.face([A[k], A[j], B[j], B[k]], [(k / sides, sa * 4), ((k + 1) / sides, sa * 4), ((k + 1) / sides, sb * 4), (k / sides, sb * 4)], mi)
        if cap and not loop:
            for (R, _s) in (rings[0], rings[-1]): self.face(R, [(.5 + .5 * C(2 * PI * k / sides), .5 + .5 * S(2 * PI * k / sides)) for k in range(sides)], mi)

    def sheet(self, fn, nu, nv, m, su=1.0, sv=1.0):
        mi = self.mat(m); g = [[self.v(fn(i / nu, j / nv)) for i in range(nu + 1)] for j in range(nv + 1)]
        for j in range(nv):
            for i in range(nu):
                self.face([g[j][i], g[j][i + 1], g[j + 1][i + 1], g[j + 1][i]], [(i / nu * su, 1 - j / nv * sv), ((i + 1) / nu * su, 1 - j / nv * sv), ((i + 1) / nu * su, 1 - (j + 1) / nv * sv), (i / nu * su, 1 - (j + 1) / nv * sv)], mi)

    def box(self, a, b, m, bev=0.004):
        mi = self.mat(m); t = bmesh.new(); bmesh.ops.create_cube(t, size=1.0)
        for v in t.verts: v.co = Vector([(a[k] + b[k]) / 2 + v.co[k] * (b[k] - a[k]) for k in range(3)])
        if bev: bmesh.ops.bevel(t, geom=list(t.edges), offset=min(bev, min(abs(b[k] - a[k]) for k in range(3)) * .3), segments=2, affect='EDGES')
        t.normal_update(); mp = {v: self.v(v.co) for v in t.verts}
        for f in t.faces:
            n = f.normal; ax = max(range(3), key=lambda k: abs(n[k])); q = [k for k in range(3) if k != ax]
            self.face([mp[v] for v in f.verts], [(v.co[q[0]] * 2, v.co[q[1]] * 2) for v in f.verts], mi, False)
        t.free()

    def ball(self, c, r, m, seg=16, rings=10, noise=0.0):
        r = (r, r, r) if not isinstance(r, tuple) else r
        def fn(u, v):
            a, b = 2 * PI * u, PI * v; k = 1 + noise * (S(3 * a + 5 * b) * .5 + S(7 * a * 1 + 2 * b + 1) * .3 + S(11 * b + 1) * .2) * S(b)
            return (c[0] + r[0] * S(b) * C(a) * k, c[1] + r[1] * S(b) * S(a) * k, c[2] + r[2] * C(b) * k)
        self.sheet(fn, seg, rings, m)

    def lathe(self, c, prof, m, seg=40):
        self.sheet(lambda u, v: (lambda p: (c[0] + p[0] * C(2 * PI * u), c[1] + p[0] * S(2 * PI * u), c[2] + p[1]))(prof[round(v * (len(prof) - 1))]), seg, len(prof) - 1, m, 4, 1)

    def prop(self):
        """v15.16: a thing of its own (it can be taken, thrown and broken): its origin is the middle of its bottom, where it stands goes to home_props.json"""
        vs = self.bm.verts; lo = [min(v.co[k] for v in vs) for k in range(3)]; hi = [max(v.co[k] for v in vs) for k in range(3)]
        c = Vector(((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]))
        for v in vs: v.co -= c
        PROPS[self.name] = [round(c.x, 4), round(-c.y, 4), round(c.z, 4)]
        self.save()

    def save(self):
        bmesh.ops.remove_doubles(self.bm, verts=self.bm.verts, dist=1e-5)
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        me = bpy.data.meshes.new(self.name); self.bm.to_mesh(me)
        for m in self.mats: me.materials.append(bpy.data.materials.get(m) or bpy.data.materials.new(m))
        ob = bpy.data.objects.new(self.name, me); bpy.context.scene.collection.objects.link(ob)
        bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True); bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, self.name + ".fbx"), use_selection=True, object_types={'MESH'}, mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False)
        print("HOME", self.name, len(me.polygons), "faces", self.mats)


bpy.ops.wm.read_factory_settings(use_empty=True)
PROPS = {}


# ---- the wool carpet on the wall over the sofa
o = Obj("SM_HM_Carpet")
def carp(u, v):
    y, z = 0.72 + 2.26 * u, 2.36 - 1.46 * v
    sag = 0.010 * abs(S(PI * u * 9)) * (1 - v) ** 3
    return (8.409 - 0.004 * S(u * 17 + v * 3) - 0.006 * v * v, y, z - sag)
o.sheet(carp, 72, 40, "HM_Carpet")
for i in range(10): o.tube([(8.418, 0.72 + 2.26 * i / 9, 2.358), (8.398, 0.72 + 2.26 * i / 9, 2.356)], 0.004, "HM_Steel", 8)
o.save()

# ---- tulle on the windows (over the sill), gathered
o = Obj("SM_HM_Tulle")
def tulle(x0, x1, y, z0, z1, ph, fold=0.028):
    def fn(u, v):
        a = 2 * PI * u * (x1 - x0) / 0.115 + ph
        k = 0.55 + 0.45 * v + 0.12 * S(u * 9 + ph)
        return (x0 + (x1 - x0) * u + 0.012 * S(a * .5) * v, y + fold * k * (S(a) + .3 * S(a * 2.3 + 1)), z1 + (z0 - z1) * v + 0.006 * S(a) * v)
    o.sheet(fn, int((x1 - x0) * 110), 14, "HM_Lace", (x1 - x0) * 2.2, (z1 - z0) * 1.1)
tulle(4.52, 5.92, 0.168, 0.895, 2.43, 0.3)
tulle(0.84, 1.90, 0.168, 0.895, 2.395, 1.7)
tulle(5.92, 7.30, 6.735, 0.87, 2.44, 2.6)
o.save()

# ---- cast-iron radiators, the riser, the runs; the bedroom's curtain rail
o = Obj("SM_HM_Heating")
def radiator(x0, n, y, z0, z1, d):
    for i in range(n):
        x = x0 + i * 0.082
        for dy in (-d * .28, d * .28):
            o.tube([(x, y + dy, z0 + .02), (x, y + dy, z1 - .02)], 0.021, "HM_Paint", 10)
        o.box((x - .036, y - d / 2, z1 - .075), (x + .036, y + d / 2, z1), "HM_Paint", .014)
        o.box((x - .036, y - d / 2, z0), (x + .036, y + d / 2, z0 + .075), "HM_Paint", .014)
        o.box((x - .012, y - d * .45, z0 + .07), (x + .012, y + d * .45, z1 - .07), "HM_Paint", .004)
    return x0 + (n - 1) * .082
def riser(x, y, r=0.0135): o.tube([(x, y, 0.0), (x, y, 2.6)], r, "HM_Paint", 14)
xe = radiator(4.72, 9, 0.085, 0.16, 0.70, 0.13)
riser(5.80, 0.05); riser(5.88, 0.05)
o.tube([(xe, .085, .662), (5.70, .085, .662), (5.80, .05, .662)], .0125, "HM_Paint"); o.tube([(xe, .085, .198), (5.78, .085, .198), (5.88, .05, .198)], .0125, "HM_Paint")
o.tube([(5.62, .085, .662), (5.62, .085, .70)], .009, "HM_Steel"); o.tube([(5.60, .085, .705), (5.64, .085, .705)], .006, "HM_RedPlastic")
xe = radiator(6.12, 9, 6.80, 0.16, 0.70, 0.13)
riser(7.40, 6.85); riser(7.48, 6.85)
o.tube([(xe, 6.80, .662), (7.28, 6.80, .662), (7.40, 6.85, .662)], .0125, "HM_Paint"); o.tube([(xe, 6.80, .198), (7.36, 6.80, .198), (7.48, 6.85, .198)], .0125, "HM_Paint")
o.box((5.86, 6.705, 2.445), (7.36, 6.765, 2.475), "HM_PlasticOld", .005)
for z in (0.0, 2.592):
    for x, y in ((5.80, .05), (5.88, .05), (7.40, 6.85), (7.48, 6.85)): o.lathe((x, y, z), [(.014, .0), (.034, .0), (.034, .006), (.014, .008)], "HM_PlasticOld", 20)
o.save()

# ---- the toilet's sewer riser and water pipes, a valve; the gas pipe and the meter of the kitchen
o = Obj("SM_HM_Pipes")
o.tube([(2.79, 6.83, 0), (2.79, 6.83, 2.6)], .055, "HM_Paint", 20)
for z in (.35, 1.45, 2.3): o.lathe((2.79, 6.83, z), [(.055, 0), (.068, .004), (.068, .075), (.055, .08)], "HM_Paint", 24)
o.tube([(2.68, 6.86, 0), (2.68, 6.86, 2.6)], .0135, "HM_Paint"); o.tube([(2.63, 6.86, 0), (2.63, 6.86, 2.6)], .0135, "HM_Rust")
o.tube([(2.63, 6.86, .92), (2.63, 6.80, .92), (2.50, 6.80, .92), (2.50, 6.80, .80)], .009, "HM_Steel")
o.tube([(2.56, 6.80, .92), (2.56, 6.76, .92)], .007, "HM_Steel"); o.tube([(2.53, 6.755, .92), (2.59, 6.755, .92)], .008, "HM_BluePlastic")
o.tube([(2.19, 3.575, 2.6), (2.19, 3.575, 1.98)], .0135, "HM_YellowPaint")
o.tube([(2.19, 3.575, 1.72), (2.19, 3.575, .62), (2.06, 3.575, .62)], .0135, "HM_YellowPaint")
o.box((2.09, 3.44, 1.72), (2.29, 3.58, 1.98), "HM_MeterGrey", .018); o.box((2.13, 3.432, 1.83), (2.25, 3.442, 1.89), "HM_Glass", .002)
o.tube([(2.15, 3.50, 1.98), (2.15, 3.50, 2.03), (2.19, 3.575, 2.06)], .012, "HM_YellowPaint")
o.tube([(2.19, 3.575, 1.30), (2.19, 3.53, 1.30)], .008, "HM_Steel"); o.box((2.17, 3.52, 1.27), (2.21, 3.53, 1.36), "HM_RedPlastic", .003)
o.save()

# ---- the cloth lampshade with a fringe over the big table
o = Obj("SM_HM_Shade")
cx, cy = 5.8, 1.8
o.tube([(cx, cy, 2.6), (cx, cy, 2.17)], .004, "HM_CordBrown", 8)
o.lathe((cx, cy, 2.565), [(.004, .035), (.05, .035), (.055, .02), (.03, .0), (.004, -.01)], "HM_PlasticOld", 28)
o.tube([(cx, cy, 2.18), (cx, cy, 2.10)], .018, "HM_Rubber", 14); o.ball((cx, cy, 2.055), (.03, .03, .042), "HM_Porcelain", 16, 10)
o.save()
o = Obj("SM_HP_LampShade")
prof = [(.07 + .21 * (i / 12) ** .8 + .012 * S(PI * i / 12), 2.17 - .27 * (i / 12) ** 1.35) for i in range(13)]
def shade(u, v):
    r, z = prof[round(v * 12)]; a = 2 * PI * u; k = 1 - .035 * abs(S(a * 6))
    return (cx + r * k * C(a), cy + r * k * S(a), z)
o.sheet(shade, 96, 12, "HM_Shade", 12, 1)
for r, z in ((.071, 2.17), (.281, 1.90)): o.tube([(cx + r * (1 - .035 * abs(S(6 * 2 * PI * k / 96))) * C(2 * PI * k / 96), cy + r * (1 - .035 * abs(S(6 * 2 * PI * k / 96))) * S(2 * PI * k / 96), z) for k in range(96)], .004, "HM_Fringe", 6, True)
for k in range(150):
    a = 2 * PI * k / 150; r = .281 * (1 - .035 * abs(S(a * 6))); l = .075 + .008 * rng.random()
    o.tube([(cx + r * C(a), cy + r * S(a), 1.90), (cx + (r + .002) * C(a + .004), cy + (r + .002) * S(a + .004), 1.90 - l)], .0022, "HM_Fringe", 4)
o.prop()

# ---- laundry over the bath
o = Obj("SM_HM_Laundry")
for y in (6.36, 6.52, 6.68):
    o.tube([(0.0 + 1.74 * i / 12, y, 2.16 - .03 * S(PI * i / 12)) for i in range(13)], .0022, "HM_Cord", 6)
def hang(name, x0, x1, y, l1, l2, m, su, sv, ph):
    L = l1 + l2
    def fn(u, v):
        s = v * L - l1; x = x0 + (x1 - x0) * u; zt = 2.163 - .03 * S(PI * x / 1.74); d = abs(s)
        yy = y + (.006 if s > 0 else -.006) + (1 if s > 0 else -1) * min(d, .03) * .25 + .011 * S(u * 9 + ph) * min(1, d * 4)
        return (x + .008 * S(d * 7 + ph) * d, yy, zt - d + .006 * S(u * 7 + ph) * min(1, d * 3))
    q = Obj("SM_HP_Laundry%s" % name); q.sheet(fn, 26, 34, m, su, sv); q.prop()
hang('TowelA', .14, .56, 6.36, .20, .42, "HM_Towel", 1, 1.6, .4); hang('Floral', .66, 1.10, 6.36, .30, .36, "HM_Floral", 2, 3, 1.9); hang('Linen', .30, .86, 6.52, .28, .44, "HM_Linen", 1, 1, 3.1); hang('TowelB', 1.0, 1.42, 6.68, .16, .50, "HM_Towel", 1, 1.6, 4.4)
for x, y in ((.16, 6.36), (.54, 6.36), (.68, 6.36), (1.08, 6.36), (.33, 6.52), (.83, 6.52), (1.03, 6.68), (1.39, 6.68)):
    z = 2.163 - .03 * S(PI * x / 1.74); o.box((x - .005, y - .010, z - .045), (x + .005, y + .010, z + .025), rng.choice(["HM_RedPlastic", "HM_BluePlastic", "HM_PlasticOld"]), .002)
o.save()

# ---- on the wardrobe: an old suitcase, a box, a rolled rug
o = Obj("SM_HP_Suitcase")
o.box((4.72, 6.38, 2.203), (5.36, 6.80, 2.40), "HM_Leather", .02)
for x in (4.86, 5.20): o.box((x - .018, 6.372, 2.20), (x + .018, 6.81, 2.405), "HM_LeatherDark", .003)
for x in (4.86, 5.20): o.box((x - .014, 6.362, 2.29), (x + .014, 6.374, 2.33), "HM_Steel", .003)
o.tube([(4.97, 6.375, 2.31), (4.98, 6.345, 2.315), (5.08, 6.345, 2.315), (5.09, 6.375, 2.31)], .009, "HM_LeatherDark", 8)
o.prop()
o = Obj("SM_HP_CardboardBox")
o.box((5.42, 6.42, 2.203), (5.76, 6.78, 2.43), "HM_Cardboard", .006); o.box((5.565, 6.415, 2.21), (5.615, 6.785, 2.433), "HM_Tape", .001)
o.prop()

# ---- the hall: the entry phone, the meter panel with breakers, wires in clips; switches and sockets of the flat
o = Obj("SM_HM_Electric")
o.box((4.24, 6.855, 1.36), (4.33, 6.898, 1.58), "HM_PlasticOld", .010); o.tube([(4.262, 6.845, 1.385), (4.262, 6.832, 1.41), (4.262, 6.830, 1.47), (4.262, 6.832, 1.53), (4.262, 6.845, 1.555)], [.017, .013, .010, .013, .017], "HM_PlasticOld", 12)
o.tube([(4.262, 6.845, 1.385)] + [(4.262 + .012 * C(i * 1.3), 6.85 + .012 * S(i * 1.3), 1.37 - .0035 * i + (0 if i < 60 else (i - 60) * .007)) for i in range(1, 90)] + [(4.30, 6.87, 1.36)], .002, "HM_PlasticOld", 5)
for i in range(3): o.box((4.29, 6.850, 1.50 - i * .022), (4.32, 6.857, 1.513 - i * .022), "HM_Rubber", .001)
o.box((2.982, 6.40, 1.62), (3.07, 6.68, 2.02), "HM_MeterGrey", .008); o.box((3.068, 6.44, 1.86), (3.074, 6.64, 1.98), "HM_Glass", .002)
for i in range(4): o.box((3.066, 6.45 + i * .048, 1.68), (3.084, 6.49 + i * .048, 1.77), "HM_Rubber", .003); o.box((3.08, 6.463 + i * .048, 1.715), (3.096, 6.477 + i * .048, 1.74), "HM_PlasticOld", .002)
o.tube([(3.0, 6.50, 2.02), (3.0, 6.50, 2.56), (3.0, 5.14, 2.56)], .005, "HM_Cord", 6); o.tube([(3.0, 6.53, 2.02), (3.0, 6.53, 2.572), (3.0, 5.14, 2.572)], .005, "HM_Cord", 6)
def plate(p, n, kind):
    """p on the wall, n: the way it looks (x or y)"""
    ax = 0 if n[0] else 1; h = .041; a = list(p); b = list(p); q = 1 - ax
    a[q] -= h; b[q] += h; a[2] -= h; b[2] += h; b[ax] += .012 * n[ax]
    lo = [min(a[k], b[k]) for k in range(3)]; hi = [max(a[k], b[k]) for k in range(3)]; o.box(lo, hi, "HM_PlasticOld", .005)
    f = p[ax] + .012 * n[ax]
    if kind == 's':
        c = list(p); a = c[:]; b = c[:]; a[q] -= .017; b[q] += .017; a[2] -= .028; b[2] += .028; a[ax] = f - .002 * n[ax]; b[ax] = f + .006 * n[ax]
        o.box([min(a[k], b[k]) for k in range(3)], [max(a[k], b[k]) for k in range(3)], "HM_PlasticOld", .003)
    else:
        for s in (-1, 1):
            c = list(p); c[q] += s * .0095; c[ax] = f - .001 * n[ax]; d = c[:]; d[ax] += .0022 * n[ax]; o.tube([c, d], .0031, "HM_Rubber", 10)
for p, n, k in (((2.03, 3.598, 1.45), (0, -1), 's'), ((4.36, 3.722, 1.45), (0, 1), 's'), ((3.43, 3.598, 1.45), (0, -1), 's'), ((4.602, 4.90, 1.45), (1, 0), 's'), ((1.60, 4.998, 1.45), (0, -1), 's'), ((2.72, 4.998, 1.45), (0, -1), 's'), ((2.982, 6.28, 1.45), (1, 0), 's'),
                ((2.998, 2.55, .32), (-1, 0), 'o'), ((3.122, 2.72, .32), (1, 0), 'o'), ((3.122, 2.80, .32), (1, 0), 'o'), ((7.10, 3.598, .32), (0, -1), 'o'), ((8.418, 4.05, .32), (-1, 0), 'o'), ((8.418, 3.97, .32), (-1, 0), 'o'), ((.002, 2.55, 1.10), (1, 0), 'o'), ((.002, 2.64, 1.10), (1, 0), 'o')): plate(p, n, k)
# an extension lead along the living-room wall, stapled as it came
pts = [(3.135, 2.72, .32), (3.16, 2.72, .30), (3.14, 2.76, .12), (3.135, 2.95, .062), (3.14, 3.40, .058), (3.16, 3.57, .06), (3.45, 3.585, .058)]
o.tube(pts, .0042, "HM_Cord", 6)
o.save()

# ---- small porcelain: the row of elephants on a crocheted doily, on the TV stand
o = Obj("SM_HM_Elephants")
def dol(u, v):
    a, r = 2 * PI * u, .16 * v; return (3.36 + r * C(a), 1.20 + r * S(a), .5025 + .0012 * S(a * 9) * v)
mi = o.mat("HM_Doily"); n = 48; cc = o.v((3.36, 1.20, .5025)); ring = [o.v(dol(k / n, 1)) for k in range(n)]
for k in range(n):
    a, b = 2 * PI * k / n, 2 * PI * (k + 1) / n; o.face([cc, ring[k], ring[(k + 1) % n]], [(.5, .5), (.5 + .5 * C(a), .5 + .5 * S(a)), (.5 + .5 * C(b), .5 + .5 * S(b))], mi)
o.save()
y = 1.075
for i, s in enumerate((1.0, .82, .67, .54, .44)):
    o = Obj("SM_HP_Elephant%d" % i); L = .062 * s; x = 3.36; z = .504; y += L * .62
    o.ball((x, y, z + L * .72), (L * .34, L * .52, L * .38), "HM_Porcelain", 20, 12)
    o.ball((x, y - L * .56, z + L * .86), (L * .24, L * .26, L * .27), "HM_Porcelain", 16, 10)
    for sx in (-1, 1):
        o.ball((x + sx * L * .25, y - L * .46, z + L * .84), (L * .05, L * .20, L * .24), "HM_Porcelain", 12, 8)
        for sy in (-.30, .32): o.tube([(x + sx * L * .19, y + sy * L, z + L * .55), (x + sx * L * .19, y + sy * L, z)], [L * .13, L * .12], "HM_Porcelain", 12)
    o.tube([(x, y - L * .74, z + L * .80), (x, y - L * .90, z + L * .55), (x, y - L * .93, z + L * .34), (x, y - L * 1.05, z + L * .28)], [L * .11, L * .08, L * .06, L * .045], "HM_Porcelain", 10)
    y += L * .72
    o.prop()

# ---- the runner of the corridor and a rag rug by the bed
o = Obj("SM_HM_Runner")
def runner(x0, x1, y0, y1, m, su, sv, a=0.0):
    def fn(u, v):
        e = 1 - max(abs(u - .5), abs(v - .5)) * 2; h = .006 * min(1, e * 30) + .0025 * max(0, S(u * 23 + v * 3)) * (1 if e > .02 else 0)
        x, y = x0 + (x1 - x0) * u, y0 + (y1 - y0) * v + .012 * S(u * 5 + a); return (x, y, .0015 + h)
    o.sheet(fn, 90, 18, m, su, sv)
runner(1.05, 4.05, 4.12, 4.72, "HM_Runner", 5, 1); runner(6.15, 7.55, 3.92, 4.14, "HM_RagRug", 2, 1, 2)
o.save()

# ---- the bag of bags on a hook, a string of onions, a calendar's nail: the kitchen's corner by the door
o = Obj("SM_HM_KitchenHooks")
o.tube([(2.998, 3.30, 1.52), (2.965, 3.30, 1.52), (2.955, 3.30, 1.50), (2.962, 3.30, 1.485)], .004, "HM_Steel", 8)
o.tube([(2.998, 2.98, 1.76), (2.962, 2.98, 1.76), (2.955, 2.98, 1.775)], .004, "HM_Steel", 8)
o.save()
o = Obj("SM_HP_BagOfBags")
o.ball((2.905, 3.30, 1.20), (.088, .125, .17), "HM_Bag", 40, 26, .16)
o.tube([(2.93, 3.33, 1.33), (2.955, 3.31, 1.45), (2.957, 3.30, 1.497), (2.95, 3.29, 1.45), (2.92, 3.265, 1.33)], [.022, .010, .006, .010, .022], "HM_Bag", 10)
o.prop()
o = Obj("SM_HP_OnionString")
o.tube([(2.975, 2.98, 1.76), (2.962, 2.98, 1.30)], .005, "HM_Twine", 8)
for i in range(13):
    a = i * 2.2; z = 1.66 - i * .029; r = .024 + .006 * rng.random()
    c = (2.948 + .018 * C(a), 2.98 + .034 * S(a), z); o.ball(c, (r, r, r * .88), "HM_Onion", 16, 10); o.tube([(c[0], c[1], z + r * .8), (2.968, 2.98, z + r * 2.0)], [.006, .003], "HM_Twine", 6)
o.prop()

# ---- an old iron on the washing machine, a cut-glass vase on the bookcase, an alarm clock by the bed
o = Obj("SM_HP_Iron")
ix, iy, iz = .30, 5.62, .853
def sole(u, v):
    a = 2 * PI * u; f = max(0, C(a)); r = (.055 + .075 * f ** 3) * (1 - .30 * v * v); return (ix + S(a) * r * (1 - .45 * f ** 2), iy + C(a) * r * 1.0, iz + .055 * v)
o.sheet(sole, 48, 8, "HM_Steel", 1, 1)
mt = o.mat("HM_Steel"); mb = o.mat("HM_BluePlastic")
for vv, mm in ((0, mt), (1, mb)):
    rr = [o.v(sole(k / 48, vv)) for k in range(48)]; o.face(rr, [(.5, .5)] * 48, mm)
o.tube([(ix, iy - .038, iz + .05), (ix, iy - .042, iz + .105), (ix, iy - .02, iz + .122), (ix, iy + .035, iz + .118), (ix, iy + .055, iz + .085), (ix, iy + .055, iz + .05)], [.012, .013, .015, .015, .012, .012], "HM_Rubber", 14)
o.lathe((ix, iy + .01, iz + .055), [(.0, .012), (.017, .012), (.018, .0)], "HM_RedPlastic", 20)
o.prop()
o = Obj("SM_HP_CrystalVase")
vx, vy, vz = 6.25, 3.43, 2.003
pr = [(.0, .004), (.045, .0), (.048, .01), (.036, .03), (.040, .07), (.056, .13), (.066, .19), (.074, .235), (.079, .25), (.073, .25), (.062, .19), (.050, .13), (.034, .07), (.028, .035), (.0, .03)]
def cut(u, v):
    r, z = pr[round(v * (len(pr) - 1))]; a = 2 * PI * u; k = 1 + (.06 * abs(S(a * 8 + z * 30)) if .06 < z < .24 and v < .6 else 0); return (vx + r * k * C(a), vy + r * k * S(a), vz + z)
o.sheet(cut, 96, len(pr) - 1, "HM_Crystal")
o.prop()
o = Obj("SM_HP_AlarmClock")
kx, ky, kz = 3.42, 2.60, .503   # (on the TV stand, by the set)
def disc(x, r0, m, seg=40):
    mi = o.mat(m); rr = [o.v((x, ky + r0 * C(2 * PI * k / seg), kz + .062 + r0 * S(2 * PI * k / seg))) for k in range(seg)]; o.face(rr, [(.5 + .5 * C(2 * PI * k / seg), .5 + .5 * S(2 * PI * k / seg)) for k in range(seg)], mi, False)
o.sheet(lambda u, v: (kx - .022 + .044 * v, ky + .046 * C(2 * PI * u), kz + .062 + .046 * S(2 * PI * u)), 40, 1, "HM_RedPlastic")
disc(kx + .022, .046, "HM_RedPlastic"); disc(kx - .022, .046, "HM_RedPlastic"); disc(kx + .0225, .039, "HM_PlasticOld")
for ang, ln in ((60, .020), (-50, .031)):
    o.tube([(kx + .024, ky, kz + .062), (kx + .024, ky + ln * S(ang * PI / 180), kz + .062 + ln * C(ang * PI / 180))], .0016, "HM_Rubber", 6)
for k in range(12): o.tube([(kx + .0238, ky + .034 * C(k * PI / 6), kz + .062 + .034 * S(k * PI / 6)), (kx + .0238, ky + .037 * C(k * PI / 6), kz + .062 + .037 * S(k * PI / 6))], .0011, "HM_Rubber", 5)
for s in (-1, 1):
    o.ball((kx, ky + s * .027, kz + .116), (.020, .020, .013), "HM_Steel", 18, 9); o.tube([(kx, ky + s * .025, kz + .100), (kx, ky + s * .027, kz + .116)], .003, "HM_Steel", 8)
    o.tube([(kx, ky + s * .028, kz + .027), (kx, ky + s * .038, kz)], .004, "HM_Steel", 8)
o.prop()
json.dump(PROPS, open(os.path.join(OUT, "home_props.json"), "w"), indent=1)
print("HOME DONE")
