# -*- coding: utf-8 -*-
# v15.0: the ant, modelled anew from nothing (no Meshy mesh in it). The same jointed rig: the pieces have the names, the joints and
# the frame of SM_AntB_* (Tools/blender/ant_build.py: ant-local units, head to +X, UE = (x, -y, z), limb pieces 100 long along +X),
# so AntBody.cpp, the ragdoll and the cosmetics move it as before. One atlas for the whole ant: C (AO in it), N, roughness.
#   blender --background --factory-startup --python ant_v2.py -- <out dir> [preview]
import sys, os, math, random, json
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import bpy, bmesh
import hero_lib as H
from mathutils import Vector, Matrix, noise
argv = sys.argv[sys.argv.index("--") + 1:]
OUT = os.path.abspath(argv[0]); PREVIEW = "preview" in argv; TEX = 1024 if "fast" in argv else 4096
os.makedirs(OUT, exist_ok=True)
H.reset(); PI = math.pi; N, L = H.N, H.L; U = 0.01          # 1 unit = 1 cm
R = random.Random(8)

# ------------------------------------------------------------------------------------------------ materials
def chitin(name, back, belly, rough=0.30, cell=75.0, bump=0.35, mott=0.35):
    """polished chitin: dark on the back, amber on the belly, a fine net of cells, dull patches"""
    m, p = H.mat(name)
    tc = N(m, "ShaderNodeTexCoord", -1500); ge = N(m, "ShaderNodeNewGeometry", -1500, 400)
    sp = N(m, "ShaderNodeSeparateXYZ", -1300, 400); L(m, ge.outputs["Normal"], sp.inputs["Vector"])
    big = N(m, "ShaderNodeTexNoise", -1300, 100); big.inputs["Scale"].default_value = 9.0; big.inputs["Detail"].default_value = 6; L(m, tc.outputs["Object"], big.inputs["Vector"])
    ad = N(m, "ShaderNodeMath", -1100, 300); ad.operation = "MULTIPLY_ADD"; ad.inputs[1].default_value = 0.9; L(m, big.outputs["Fac"], ad.inputs[0]); L(m, sp.outputs["Z"], ad.inputs[2])
    mr = N(m, "ShaderNodeMapRange", -900, 300); mr.interpolation_type = "SMOOTHSTEP"; mr.inputs["From Min"].default_value = -0.35; mr.inputs["From Max"].default_value = 1.05; L(m, ad.outputs[0], mr.inputs["Value"])
    mx = N(m, "ShaderNodeMix", -650, 300); mx.data_type = "RGBA"; mx.inputs[6].default_value = (*belly, 1); mx.inputs[7].default_value = (*back, 1); L(m, mr.outputs["Result"], mx.inputs[0])
    vo = N(m, "ShaderNodeTexVoronoi", -1300, -300); vo.feature = "DISTANCE_TO_EDGE"; vo.inputs["Scale"].default_value = cell; L(m, tc.outputs["Object"], vo.inputs["Vector"])
    vr = N(m, "ShaderNodeMapRange", -1100, -300); vr.inputs["From Max"].default_value = 0.10; L(m, vo.outputs["Distance"], vr.inputs["Value"])
    dk = N(m, "ShaderNodeMix", -420, 300); dk.data_type = "RGBA"; dk.blend_type = "MULTIPLY"; dk.inputs[0].default_value = 0.30
    gr = N(m, "ShaderNodeCombineColor", -650, 0)
    for k in range(3): L(m, vr.outputs["Result"], gr.inputs[k])
    L(m, mx.outputs[2], dk.inputs[6]); L(m, gr.outputs[0], dk.inputs[7])
    mo = N(m, "ShaderNodeTexNoise", -900, -600); mo.inputs["Scale"].default_value = 38; mo.inputs["Detail"].default_value = 8; L(m, tc.outputs["Object"], mo.inputs["Vector"])
    li = N(m, "ShaderNodeMix", -200, 300); li.data_type = "RGBA"; li.blend_type = "OVERLAY"; li.inputs[0].default_value = mott; L(m, dk.outputs[2], li.inputs[6]); L(m, mo.outputs["Fac"], li.inputs[7]); L(m, li.outputs[2], p.inputs["Base Color"])
    rr = N(m, "ShaderNodeMapRange", -650, -600); rr.inputs["From Min"].default_value = 0.35; rr.inputs["From Max"].default_value = 0.7; rr.inputs["To Min"].default_value = rough; rr.inputs["To Max"].default_value = rough + 0.24
    L(m, mo.outputs["Fac"], rr.inputs["Value"]); L(m, rr.outputs["Result"], p.inputs["Roughness"])
    b1 = N(m, "ShaderNodeBump", -400, -300); b1.inputs["Strength"].default_value = bump; b1.inputs["Distance"].default_value = 0.0016; L(m, vr.outputs["Result"], b1.inputs["Height"])
    b2 = N(m, "ShaderNodeBump", -200, -300); b2.inputs["Strength"].default_value = 0.12; b2.inputs["Distance"].default_value = 0.002; L(m, mo.outputs["Fac"], b2.inputs["Height"]); L(m, b1.outputs["Normal"], b2.inputs["Normal"]); L(m, b2.outputs["Normal"], p.inputs["Normal"])
    return H.tag(m, 0.0, 0.1)

def flat(name, col, rough, col2=None, scale=60.0, bump=0.0):
    m, p = H.mat(name); p.inputs["Base Color"].default_value = (*col, 1); p.inputs["Roughness"].default_value = rough
    if col2 or bump:
        tc = N(m, "ShaderNodeTexCoord", -900); no = N(m, "ShaderNodeTexNoise", -700); no.inputs["Scale"].default_value = scale; no.inputs["Detail"].default_value = 6; L(m, tc.outputs["Object"], no.inputs["Vector"])
        if col2:
            mx = N(m, "ShaderNodeMix", -300, 200); mx.data_type = "RGBA"; mx.inputs[6].default_value = (*col, 1); mx.inputs[7].default_value = (*col2, 1); L(m, no.outputs["Fac"], mx.inputs[0]); L(m, mx.outputs[2], p.inputs["Base Color"])
        if bump:
            b = N(m, "ShaderNodeBump", -300, -200); b.inputs["Strength"].default_value = bump; b.inputs["Distance"].default_value = 0.002; L(m, no.outputs["Fac"], b.inputs["Height"]); L(m, b.outputs["Normal"], p.inputs["Normal"])
    return H.tag(m, 0.0, 0.1)

def eye_mat():
    """a compound eye: almost black, six-sided facets, a warm sheen at its rim"""
    m, p = H.mat("Eye"); p.inputs["Roughness"].default_value = 0.10
    tc = N(m, "ShaderNodeTexCoord", -900); vo = N(m, "ShaderNodeTexVoronoi", -700); vo.feature = "DISTANCE_TO_EDGE"; vo.inputs["Scale"].default_value = 150; vo.inputs["Randomness"].default_value = 0.25; L(m, tc.outputs["Object"], vo.inputs["Vector"])
    mr = N(m, "ShaderNodeMapRange", -500); mr.inputs["From Max"].default_value = 0.12; L(m, vo.outputs["Distance"], mr.inputs["Value"])
    mx = N(m, "ShaderNodeMix", -300, 200); mx.data_type = "RGBA"; mx.inputs[6].default_value = (0.10, 0.045, 0.03, 1); mx.inputs[7].default_value = (0.012, 0.010, 0.014, 1); L(m, mr.outputs["Result"], mx.inputs[0]); L(m, mx.outputs[2], p.inputs["Base Color"])
    b = N(m, "ShaderNodeBump", -300, -200); b.inputs["Strength"].default_value = 0.30; b.inputs["Distance"].default_value = 0.0012; L(m, mr.outputs["Result"], b.inputs["Height"]); L(m, b.outputs["Normal"], p.inputs["Normal"])
    return H.tag(m, 0.0, 0.0)

SHELL = chitin("Shell", (0.145, 0.050, 0.022), (0.47, 0.19, 0.055))
PLATE = chitin("Plate", (0.105, 0.036, 0.018), (0.36, 0.13, 0.040), 0.24, 62.0, 0.30, 0.30)
BAND = flat("Band", (0.72, 0.42, 0.13), 0.42, (0.52, 0.26, 0.07), 45.0, 0.2)
LEG = chitin("LegShell", (0.20, 0.075, 0.030), (0.50, 0.21, 0.065), 0.32, 70.0, 0.25, 0.3)
JOINT = flat("Joint", (0.44, 0.20, 0.06), 0.45, (0.27, 0.11, 0.035), 70.0, 0.2)
TOOTH = flat("Tooth", (0.045, 0.018, 0.012), 0.22, (0.16, 0.055, 0.025), 30.0, 0.15)
HAIR = flat("Seta", (0.86, 0.62, 0.28), 0.50)
EYE = eye_mat()

# ------------------------------------------------------------------------------------------------ geometry
def obj(name, bm, m, smooth=True):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    for f in me.polygons: f.use_smooth = smooth
    o = H.link(bpy.data.objects.new(name, me)); o.data.materials.append(m)
    return o

def ell(name, c, r, m, rot=None, seg=48, rings=28, fn=None):
    """an ellipsoid; fn(unit vector) -> scale of the radius there"""
    bm = bmesh.new(); bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=rings, radius=1.0)
    q = rot.to_4x4() if rot else Matrix.Identity(4)
    for v in bm.verts:
        d = v.co.normalized(); k = fn(d) if fn else 1.0
        v.co = Vector(c) + q @ Vector((d.x * r[0] * k, d.y * r[1] * k, d.z * r[2] * k))
    return obj(name, bm, m)

def rings(name, rs, mats, n=40, cap=True):
    """a skin through rings [(centre, ry, rz, material index)] standing across X; the material index is of the strip that follows"""
    bm = bmesh.new(); rows = []
    for (c, ry, rz, _) in rs:
        rows.append([bm.verts.new((c[0], c[1] + ry * math.cos(2 * PI * k / n), c[2] + rz * math.sin(2 * PI * k / n))) for k in range(n)])
    for a, b, r in zip(rows, rows[1:], rs):
        for k in range(n):
            f = bm.faces.new((a[k], a[(k + 1) % n], b[(k + 1) % n], b[k])); f.material_index = r[3]
    if cap:
        bm.faces.new(rows[0][::-1]); bm.faces.new(rows[-1])
    o = obj(name, bm, mats[0])
    for m in mats[1:]: o.data.materials.append(m)
    return o

def tube(name, pts, rad, m, n=14):
    """a tapering limb through points; rad: a radius (or (ry, rz)) per point"""
    bm = bmesh.new(); rows = []; pts = [Vector(p) for p in pts]; up = Vector((0, 0, 1))
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        s = d.cross(up); s = s.normalized() if s.length > 1e-4 else Vector((0, 1, 0)); u = s.cross(d).normalized()
        r = rad[i] if isinstance(rad[i], tuple) else (rad[i], rad[i])
        rows.append([bm.verts.new(p + s * r[0] * math.cos(2 * PI * k / n) + u * r[1] * math.sin(2 * PI * k / n)) for k in range(n)])
    for a, b in zip(rows, rows[1:]):
        for k in range(n): bm.faces.new((a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]))
    bm.faces.new(rows[0][::-1]); bm.faces.new(rows[-1])
    return obj(name, bm, m)

def cr(pts, rad, n=5):
    """points and radii refined by Catmull-Rom"""
    P = [Vector(p) for p in pts]; o, r = [], []
    for i in range(len(P) - 1):
        a, b, c, d = P[max(i - 1, 0)], P[i], P[i + 1], P[min(i + 2, len(P) - 1)]
        for k in range(n):
            t = k / n; o.append(0.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)); r.append(rad[i] + (rad[i + 1] - rad[i]) * (t * t * (3 - 2 * t)))
    o.append(P[-1]); r.append(rad[-1]); return o, r

def fuse(name, objs, m, voxel, it=8, target=None):
    """one skin of overlapping bodies: voxel remesh, relaxed, thinned"""
    o = H.join(objs, name)
    rm = o.modifiers.new("rm", "REMESH"); rm.mode = "VOXEL"; rm.voxel_size = voxel; rm.use_smooth_shade = True
    s = o.modifiers.new("sm", "SMOOTH"); s.factor = 0.5; s.iterations = it
    o = H.bake_mesh(o, name)
    if target and H.tris(o) > target:
        d = o.modifiers.new("dec", "DECIMATE"); d.ratio = target / H.tris(o); o = H.bake_mesh(o, name)
    o.data.materials.clear(); o.data.materials.append(m)
    for p in o.data.polygons: p.material_index = 0; p.use_smooth = True
    return o

def hairs(name, src, count, length, r=0.10, lean=(-0.55, 0, 0), keep=None, seed=1):
    """setae: thin curved spikes standing on the faces of src, leaning back"""
    rn = random.Random(seed); bm = bmesh.new(); me = src.data; fs = [p for p in me.polygons if (keep is None or keep(p.center, p.normal))]
    if not fs: bm.free(); return None
    cum = []; t = 0
    for p in fs: t += p.area; cum.append(t)
    import bisect
    for _ in range(count):
        p = fs[bisect.bisect(cum, rn.random() * t) % len(fs)]
        vs = [me.vertices[i].co for i in p.vertices]; w = [rn.random() for _ in vs]; s = sum(w); q = sum((v * (a / s) for v, a in zip(vs, w)), Vector())
        nr = p.normal; d = (nr + Vector(lean) * rn.uniform(0.6, 1.1) + Vector((rn.uniform(-.2, .2), rn.uniform(-.2, .2), rn.uniform(-.2, .2)))).normalized(); ln = length * rn.uniform(0.6, 1.2)
        a = d.orthogonal().normalized(); b = d.cross(a); mid = q + d * ln * 0.55; tip = q + (d + Vector(lean) * 0.35).normalized() * ln; q = q - nr * r * 0.8
        lo = [bm.verts.new(q + (a * math.cos(k * 2.094) + b * math.sin(k * 2.094)) * r) for k in range(3)]; md = [bm.verts.new(mid + (a * math.cos(k * 2.094) + b * math.sin(k * 2.094)) * r * 0.62) for k in range(3)]; tp = bm.verts.new(tip)
        for k in range(3):
            j = (k + 1) % 3; bm.faces.new((lo[k], lo[j], md[j], md[k])); bm.faces.new((md[k], md[j], tp))
    return obj(name, bm, HAIR)

PIECE = {}
def piece(name, objs): PIECE[name] = [o for o in objs if o]

def both(fn):
    return [fn(-1), fn(1)]

# ---------------------------------------------------------------- head (origin: the neck joint)
def head():
    tilt = Matrix.Rotation(math.radians(24), 3, "Y")          # the face looks forward and down
    base = [ell("H0", (8.2, 0, -1.6), (10.4, 9.0, 8.2), SHELL, tilt), ell("H1", (14.5, 0, -5.8), (6.8, 6.9, 6.8), SHELL, tilt), ell("Neck", (0.2, 0, 0.0), (3.2, 3.4, 3.4), SHELL)]
    base += both(lambda s: ell("Lobe", (2.6, s * 4.4, 1.2), (5.4, 4.6, 5.4), SHELL)) + both(lambda s: ell("Cheek", (14.6, s * 4.6, -7.4), (4.0, 3.0, 3.6), SHELL))
    sk = fuse("Skull", base, SHELL, 0.42, 10, 5200)
    out = [sk]
    # the clypeus (the shield over the mouth), the frons with its ridges, sockets of the feelers, brows, eyes, three small eyes
    out.append(ell("Clypeus", (19.6, 0, -7.0), (2.6, 4.6, 3.5), PLATE, Matrix.Rotation(math.radians(38), 3, "Y"), 32, 18, lambda d: 1.0 + 0.05 * math.cos(6 * math.atan2(d.y, d.z))))
    out.append(tube("Labrum", [(20.6, -3.0, -10.0), (21.8, -1.4, -10.7), (22.0, 0, -10.9), (21.8, 1.4, -10.7), (20.6, 3.0, -10.0)], [0.5, 0.95, 1.05, 0.95, 0.5], JOINT, 10))
    for s in (-1, 1):
        out.append(ell("Eye", (10.9, s * 7.1, 2.0), (4.7, 3.0, 5.1), EYE, Matrix.Rotation(math.radians(-s * 26), 3, "Z") @ Matrix.Rotation(math.radians(18), 3, "Y"), 40, 26))
        p, r = cr([(5.8, s * 8.3, 5.2), (8.6, s * 8.7, 7.2), (12.2, s * 7.9, 7.2), (15.2, s * 6.1, 5.0)], [0.35, 0.95, 1.10, 0.35]); out.append(tube("Brow", p, r, PLATE, 12))
        p, r = cr([(6.4, s * 9.2, -1.4), (10.4, s * 9.4, -3.6), (14.4, s * 7.7, -2.5)], [0.25, 0.60, 0.25]); out.append(tube("LowerLid", p, r, PLATE, 10))
        ax = Vector((0.80, s * 0.45, 0.40)).normalized(); c = Vector((15.5, s * 4.5, 1.9)); a = ax.orthogonal().normalized(); b = ax.cross(a)
        ring = [c + (a * math.cos(t) + b * math.sin(t)) * 1.75 for t in [2 * PI * k / 20 for k in range(21)]]; out.append(tube("Socket", ring, [0.62] * 21, PLATE, 10)); out.append(ell("SocketIn", c + ax * 0.05, (1.55, 1.55, 1.55), TOOTH, None, 20, 12))
        p, r = cr([(15.6, s * 2.5, 3.2), (17.6, s * 2.3, 0.6), (19.4, s * 2.5, -2.6)], [0.30, 0.62, 0.30]); out.append(tube("Carina", p, r, PLATE, 10))
        # palps under the mouth
        p, r = cr([(16.4, s * 2.4, -11.4), (18.6, s * 3.2, -13.4), (20.4, s * 2.7, -14.6), (21.8, s * 2.2, -14.2)], [0.55, 0.62, 0.50, 0.28]); out.append(tube("Palp", p, r, JOINT, 8))
    for (x, y, z) in ((6.6, 0, 6.65), (4.6, -1.7, 6.45), (4.6, 1.7, 6.45)): out.append(ell("Ocellus", (x, y, z), (0.72, 0.72, 0.55), EYE, None, 16, 10))
    out.append(hairs("HeadSetae", sk, 150, 2.6, 0.085, (0.25, 0, 0.2), lambda c, n: abs(c.y) < 6.5 and not (7 < c.x < 13 and abs(c.y) > 5.5), 3))
    return out

# ---------------------------------------------------------------- jaw: two toothed mandibles on their labium (origin: the corner of the mouth)
def jaw():
    out = [ell("Labium", (0.2, 0, -2.3), (4.6, 3.3, 1.9), JOINT, Matrix.Rotation(math.radians(14), 3, "Y"), 28, 16)]
    for s in (-1, 1):
        pts = [(-2.4, s * 4.3, -0.8), (0.6, s * 5.7, -1.2), (4.2, s * 5.9, -2.2), (7.6, s * 4.4, -3.6), (9.7, s * 1.9, -4.9), (10.3, s * 0.35, -5.5)]
        p, r = cr(pts, [1.7, 2.05, 1.9, 1.45, 0.95, 0.30], 6); r = [(k * 0.80, k * 1.18) for k in r]; out.append(tube("Mandible", p, r, PLATE, 18))
        for i, (t, h) in enumerate(((0.38, 2.2), (0.52, 2.5), (0.66, 2.6), (0.79, 2.2))):
            k = int(t * (len(p) - 1)); b = p[k]; inn = Vector((0.45, -s * 1.0, -0.25)).normalized()
            out.append(tube("Tooth", [b, b + inn * h * 0.75, b + inn * h * 1.45 + Vector((0.35, 0, 0))], [0.92, 0.62, 0.06], TOOTH, 10))
        out.append(tube("Tip", [p[-7], p[-4], p[-1] + Vector((0.25, 0, -0.15))], [(0.98, 1.38), (0.72, 1.0), 0.10], TOOTH, 14))
        out.append(ell("Hinge", (-1.6, s * 4.2, -0.7), (1.9, 1.5, 1.9), JOINT, None, 18, 12))
    out.append(hairs("JawSetae", out[1], 26, 2.0, 0.07, (0.3, 0, -0.2), None, 5))
    return out

# ---------------------------------------------------------------- thorax (origin: its middle)
HIPS = [(3.63, 6.6, -6.42), (-2.07, 7.0, -7.02), (-6.87, 5.8, -6.22)]
def thorax():
    base = [ell("Pro", (8.0, 0, 1.2), (6.6, 7.1, 7.0), PLATE), ell("Collar", (12.6, 0, 1.6), (3.2, 4.3, 4.4), PLATE), ell("Meso", (0.6, 0, 2.6), (7.6, 6.4, 7.3), PLATE),
            ell("Propod", (-8.0, 0, -0.6), (6.2, 5.6, 6.2), PLATE), ell("Sternum", (-1.0, 0, -5.2), (11.4, 5.6, 4.5), PLATE)]
    for (x, y, z) in HIPS: base += both(lambda s: ell("Hip", (x, s * (y - 1.5), z + 0.8), (3.0, 3.0, 3.2), PLATE))
    bd = fuse("ThoraxShell", base, PLATE, 0.40, 9, 5600); out = [bd]
    # sutures between the three segments and round the hips, the two spiracles, a pair of blunt spines behind
    for x, ry, rz, zc in ((4.6, 6.75, 7.05, 1.75), (-3.9, 5.75, 6.35, 0.95)):
        pts = [Vector((x + 0.7 * math.sin(t), ry * math.cos(t) * 0.985, zc + rz * math.sin(t) * 0.985)) for t in [math.radians(-12 + 204 * k / 26) for k in range(27)]]
        out.append(tube("Suture", pts, [0.1] + [0.42] * 25 + [0.1], BAND, 8))
    for (x, y, z) in HIPS:
        for s in (-1, 1):
            c = Vector((x, s * (y + 0.55), z)); n = Vector((0.0, s * 0.9, -0.35)).normalized(); a = n.orthogonal().normalized(); b = n.cross(a)
            out.append(tube("HipRing", [c + (a * math.cos(t) + b * math.sin(t)) * 2.25 for t in [2 * PI * k / 18 for k in range(19)]], [0.45] * 19, BAND, 8))
    for s in (-1, 1):
        out.append(ell("Spiracle", (-6.4, s * 5.35, 1.7), (0.95, 0.45, 0.65), TOOTH, None, 16, 10))
        p, r = cr([(-10.4, s * 2.6, 3.6), (-12.4, s * 3.2, 5.6), (-14.3, s * 3.7, 6.7)], [1.25, 0.75, 0.12]); out.append(tube("Spine", p, r, PLATE, 12))
    out.append(hairs("ThoraxSetae", bd, 190, 3.0, 0.09, (-0.5, 0, 0.1), lambda c, n: n.z > 0.05, 7))
    return out

# ---------------------------------------------------------------- petiole (origin: where it hangs on the thorax)
def petiole():
    base = [ell("Stem", (-3.8, 0, 0.0), (5.4, 2.0, 2.0), SHELL), ell("Node", (-4.2, 0, 2.3), (1.9, 3.7, 3.4), SHELL, Matrix.Rotation(math.radians(-10), 3, "Y")), ell("Keel", (-3.9, 0, -1.7), (2.3, 1.1, 1.6), SHELL)]
    o = fuse("PetioleShell", base, SHELL, 0.26, 6, 1500)
    return [o, ell("P0", (0.2, 0, 0), (1.5, 1.8, 1.8), JOINT, None, 20, 12), ell("P1", (-7.4, 0, 0.1), (1.6, 2.1, 2.1), JOINT, None, 20, 12), hairs("PetioleSetae", o, 26, 2.2, 0.08, (-0.4, 0, 0.3), lambda c, n: n.z > 0.3, 9)]

# ---------------------------------------------------------------- gaster: five overlapping plates (origin: its front joint)
def gaster():
    # the outline: x (from the joint back), radius y, radius z, the middle's height
    prof = [(1.6, 1.6, 1.6, 0.0), (0.2, 4.0, 4.2, -0.3), (-2.0, 7.6, 8.0, -0.9), (-6.0, 12.0, 12.4, -1.8), (-12.0, 15.0, 15.6, -2.5), (-19.0, 15.3, 16.0, -2.8), (-26.0, 12.9, 13.6, -2.5), (-32.0, 8.9, 9.4, -1.9), (-36.5, 4.6, 4.9, -1.3), (-39.2, 1.7, 1.8, -0.9)]
    def at(x):
        for a, b in zip(prof, prof[1:]):
            if a[0] >= x >= b[0]:
                t = (a[0] - x) / (a[0] - b[0]); t2 = t
                return [a[i] + (b[i] - a[i]) * t2 for i in range(1, 4)]
        return list(prof[-1][1:])
    def sm(x): return [sum(at(max(-39.2, min(1.6, x + d)))[i] * w for d, w in ((-1.6, .2), (-.8, .2), (0, .2), (.8, .2), (1.6, .2))) for i in range(3)]
    segs = [(1.6, -10.5), (-9.6, -20.0), (-19.1, -28.4), (-27.6, -34.6), (-33.9, -39.2)]; out = []
    for i, (x0, x1) in enumerate(segs):
        rs = []; n = 16; fl = 0.0 if i == 0 else -0.62
        for k in range(n + 1):
            t = k / n; x = x0 + (x1 - x0) * t; ry, rz, zc = sm(x)
            sw = fl + 0.62 * min(1.0, t * 2.2) + 0.26 * math.sin(PI * t) + (0.34 if t > 0.80 and i < 4 else 0.0)       # it comes out from under the plate before, swells, ends in a lip
            rs.append(((x, 0, zc), max(0.3, ry + sw), max(0.3, rz + sw), 1 if (t >= 0.80 and i < 4) else 0))
        if i < 4:
            x = x1 - 0.12; ry, rz, zc = sm(x); rs.append(((x, 0, zc), max(0.3, ry - 0.2), max(0.3, rz - 0.2), 1))
        out.append(rings("Tergite%d" % i, rs, [PLATE, BAND], 56))
    p, r = cr([(-38.4, 0, -1.0), (-40.6, 0, -1.6), (-42.0, 0, -2.4)], [1.7, 1.15, 0.6]); out.append(tube("Acidopore", p, r, JOINT, 14))
    for i, cnt in enumerate((80, 95, 85, 60, 40)): out.append(hairs("GasterSetae%d" % i, out[i], cnt, 3.6, 0.10, (-0.75, 0, 0), lambda c, n: n.z > -0.35 and abs(n.x) < 0.9, 20 + i))
    return out

# ---------------------------------------------------------------- limbs, 100 long along +X from the joint
def limb(name, prof, m, n=18, spines=0, spine_len=5.0, seed=1, ends=(0, 0), hair=0, hair_len=5.0, hr=0.35, under=True):
    p = [(x, 0, z) for x, _, _, z in prof]; r = [(a, b) for _, a, b, _ in prof]
    q, k = [], []
    for i in range(len(p) - 1):
        for j in range(4):
            t = j / 4; s = t * t * (3 - 2 * t); q.append(Vector(p[i]).lerp(Vector(p[i + 1]), t)); k.append((r[i][0] + (r[i + 1][0] - r[i][0]) * s, r[i][1] + (r[i + 1][1] - r[i][1]) * s))
    q.append(Vector(p[-1])); k.append(r[-1])
    b = tube(name, q, k, m, n); out = [b]
    for e, x in zip(ends, (prof[0][0], prof[-1][0])):
        if e: out.append(ell("Joint", (x, 0, 0), (e * 0.9, e, e), JOINT, None, 20, 12))
    rn = random.Random(seed)
    for i in range(spines):
        x = 14 + 78 * (i + 0.5) / spines; s = 1 if i % 2 else -1; j = min(range(len(q)), key=lambda t: abs(q[t].x - x)); c = q[j]; ry, rz = k[j]
        a = Vector((x, s * ry * 0.72, c.z - rz * 0.66)); d = Vector((0.75, s * 0.55, -0.65)).normalized(); out.append(tube("Spur", [a - d * 0.6, a + d * spine_len * 0.55, a + d * spine_len + Vector((0.8, 0, 0))], [0.95, 0.60, 0.06], TOOTH, 7))
    if hair: out.append(hairs(name + "Setae", b, hair, hair_len, hr, (0.7, 0, 0), None, seed))
    return out

def coxa(): return limb("CoxaShell", [(-47, 13, 13, 0), (-38, 19, 18, 0), (-12, 21.5, 18.5, 0), (18, 17, 15, 0), (38, 12, 11, 0), (47.5, 9, 9, 0)], LEG, 22, 0, 0, 3, (15, 11), 40, 14.0, 0.9)
def femur():
    o = limb("FemurShell", [(-47, 4.6, 4.6, 0), (-41, 6.6, 7.0, 0), (-22, 9.2, 10.2, 0.2), (4, 8.6, 9.4, 0.2), (28, 5.9, 6.3, 0), (41, 5.0, 5.2, 0), (47, 5.6, 5.8, 0)], LEG, 20, 0, 0, 4, (5.4, 5.7), 54, 6.0, 0.36)
    return o
def tibia(): return limb("TibiaShell", [(0, 4.8, 4.9, 0), (6, 3.7, 4.0, 0.3), (18, 4.2, 4.9, 0.5), (42, 5.2, 6.2, 0.4), (72, 4.3, 4.7, 0), (92, 5.0, 5.2, 0), (99, 4.0, 4.2, 0)], LEG, 18, 9, 9.0, 5, (4.9, 4.2), 60, 7.5, 0.34)
def tarsus():
    out = []; xs = [0, 34, 52, 66, 78, 90]; z = 0
    for i in range(5):
        a, b = xs[i], xs[i + 1]; r0 = 13.5 - i * 0.9
        out += [tube("Tarsomere", *[list(v) for v in cr([(a, 0, 0), (a + (b - a) * 0.2, 0, 0), (a + (b - a) * 0.8, 0, -0.6), (b + 1.0, 0, -0.8)], [r0 * 0.55, r0 * 0.78, r0 * 1.04, r0 * 0.62], 4)], LEG, 14)]
        for s in (-1, 1):
            q = Vector((b - 2, s * r0 * 0.6, -r0 * 0.6)); out.append(tube("Bristle", [q, q + Vector((7, s * 6, -8))], [1.5, 0.1], TOOTH, 6))
    for s in (-1, 1):
        p, r = cr([(88, s * 4, -1), (95, s * 13, 5), (101, s * 20, -3), (99, s * 23, -19)], [5.4, 4.6, 3.0, 0.25]); out.append(tube("Claw", p, r, TOOTH, 12))
    out.append(ell("Pad", (95, 0, -8), (8, 7.5, 7), JOINT, None, 20, 12)); return out
def scape(): return limb("ScapeShell", [(-47, 4.6, 4.6, 0), (-41, 3.0, 3.0, 0), (-20, 4.0, 4.0, 0.2), (20, 5.0, 5.0, 0.2), (40, 6.2, 6.2, 0), (47, 5.0, 5.0, 0)], LEG, 16, 0, 0, 6, (5.0, 0), 46, 6.0, 0.30)
def flag(n, r0, r1, club, seed):
    out = []; L_ = 100.0 / n
    for i in range(n):
        t0, t1 = i / n, (i + 1) / n; r = r0 + (r1 - r0) * (i + 0.5) / n
        if club and i >= n - 3: r *= 1.0 + 0.13 * (i - (n - 4))
        a, b = i * L_, (i + 1) * L_; last = club and i == n - 1
        pr = [(a - 0.6, 0, 0), (a + L_ * 0.16, 0, 0), (a + L_ * 0.72, 0, 0), (b, 0, 0)]
        out.append(tube("Funicle", *[list(v) for v in cr(pr, [r * 0.55, r * 0.86, r * 1.06, 0.4 if last else r * 0.62], 4)], LEG if i % 2 or not club else SHELL, 14))
    out.append(hairs("FlagSetae", out[-1], 26, 5.0, 0.34, (0.6, 0, 0), None, seed)); return out

piece("Head", head()); piece("Jaw", jaw()); piece("Thorax", thorax()); piece("Petiole", petiole()); piece("Gaster", gaster())
piece("Coxa", coxa()); piece("Femur", femur()); piece("Tibia", tibia()); piece("Tarsus", tarsus()); piece("Scape", scape())
piece("FlagA", flag(5, 7.0, 7.4, False, 41)); piece("FlagB", flag(6, 7.6, 8.6, True, 42))

# ------------------------------------------------------------------------------------------------ one atlas, bake, split
ORDER = list(PIECE); objs = []; OFF = {}
SC = {"Head": 1.35, "Jaw": 1.3}
for i, n in enumerate(ORDER):
    o = H.join(PIECE[n], n); OFF[n] = Vector((160.0 * i, 0, 0))
    o.data.transform(Matrix.Translation(OFF[n])); H.set_part(o, i); objs.append(o); print("ANT2 piece", n, H.tris(o))
whole = H.join(objs, "AntV2"); whole.data.transform(Matrix.Scale(U, 4)); whole.data.update()
print("ANT2 tris", H.tris(whole)); H.unwrap(whole, 62.0, 0.0015)
# the head gets more of the atlas than its size: people look at faces
paths = H.bake_set(whole, "AntV2", os.path.join(OUT, "tex"), TEX, 32, None, 0.004, 0.35, 0.05)
import numpy as np
C, RR = [bpy.data.images.load(paths[k]) for k in "CR"]
c = H._px(C); RR.colorspace_settings.name = "Non-Color"; r = H._px(RR)
c[..., :3] *= (0.42 + 0.58 * r[..., 0:1]); im = H._img("T_AntV2_BaseColor", TEX); im.pixels.foreach_set(c.ravel()); im.filepath_raw = os.path.join(OUT, "tex", "T_AntV2_BaseColor.png"); im.file_format = "PNG"; im.save()
g = np.ones_like(r); g[..., 0] = g[..., 1] = g[..., 2] = r[..., 1]; im = H._img("T_AntV2_Roughness", TEX, data=True); im.pixels.foreach_set(g.ravel()); im.filepath_raw = os.path.join(OUT, "tex", "T_AntV2_Roughness.png"); im.file_format = "PNG"; im.save()
mat = H.game_material(whole, "AntV2"); FIN = {}; man = {}
for i, n in enumerate(ORDER):
    o = H.keep_parts(whole, [i], "SM_AntV2_" + n); o.data.transform(Matrix.Translation(-OFF[n] * U)); o.data.update()
    H.export_fbx([o], os.path.join(OUT, "SM_AntV2_%s.fbx" % n)); FIN[n] = o; mn, mx = H.bounds([o]); man[n] = dict(min=[round(v / U, 2) for v in mn], max=[round(v / U, 2) for v in mx], tris=H.tris(o))
# the whole body in one mesh: what the swarm wears (its legs are parts of their own there)
JB = dict(Thorax=(4.671, 0, 9.819), Head=(17.681, 0, 12.081), Jaw=(35.044, 0, 4.303), Petiole=(-8.339, 0, 7.558), Gaster=(-15.183, 0, 8.387)); cp = []
for n, q in JB.items():
    c2 = FIN[n].copy(); c2.data = FIN[n].data.copy(); H.link(c2); c2.data.transform(Matrix.Translation(Vector(q) * U)); cp.append(c2)
wb = H.join(cp, "SM_AntV2_Whole"); H.export_fbx([wb], os.path.join(OUT, "SM_AntV2_Whole.fbx")); bpy.data.objects.remove(wb)
json.dump(man, open(os.path.join(OUT, "antv2_manifest.json"), "w"), indent=1); print("ANT2 BUILD_DONE", man)

# ------------------------------------------------------------------------------------------------ preview: the ant on its legs
prev = H.preview_material("AntV2", dict(C=os.path.join(OUT, "tex", "T_AntV2_BaseColor.png"), N=paths["N"], R=paths["R"]))
whole.hide_render = True
for o in FIN.values(): o.data.materials.clear(); o.data.materials.append(prev); o.hide_render = True
J = dict(Thorax=(4.671, 0, 9.819), Head=(17.681, 0, 12.081), Jaw=(35.044, 0, 4.303), Petiole=(-8.339, 0, 7.558), Gaster=(-15.183, 0, 8.387))
def inst(n, mw): o = bpy.data.objects.new(n, FIN[n].data); H.link(o); o.matrix_world = Matrix.Scale(U, 4) @ mw @ Matrix.Scale(1 / U, 4); return o
def along(n, a, b, across, natural=None, up=(0, 0, 1)):
    a, b = Vector(a), Vector(b); d = b - a; x = d.normalized(); z = (Vector(up) - x * x.dot(Vector(up))).normalized(); y = z.cross(x); q = Matrix((x, y, z)).transposed().to_4x4(); m = man[n]
    if natural: return inst(n, Matrix.Translation(a) @ q @ Matrix.Diagonal((d.length / 100, across / natural, across / natural, 1)))
    e = [m["max"][k] - m["min"][k] for k in range(3)]; ce = Vector([(m["max"][k] + m["min"][k]) / 2 for k in range(3)]); s = Matrix.Diagonal((d.length / e[0], across / e[1], across / e[2], 1)); return inst(n, Matrix.Translation((a + b) / 2) @ q @ s @ Matrix.Translation(-ce))
G = 0.0
for n, p in J.items():
    rot = Matrix.Rotation(math.radians(9), 4, "Y") if n == "Gaster" else Matrix.Rotation(math.radians(-6), 4, "Y") if n in ("Head", "Jaw") else Matrix.Identity(4); inst(n, Matrix.Translation(p) @ rot)
hips = [(8.3, 6.6, 3.4), (2.6, 7.0, 2.8), (-2.2, 5.8, 3.6)]; feet = [(40, 30, -24), (3, 44, -24), (-47, 33, -24)]
for (hx, hy, hz), (fx, fy, fz) in zip(hips, feet):
    for s in (-1, 1):
        h = Vector((hx, s * hy, hz)); f = Vector((fx, s * fy, fz)); d = (f - h); d.z = 0; d.normalize(); ce = h + d * 6 + Vector((0, 0, -1.5)); kn = h.lerp(f, 0.46); kn.z = 20; an = kn.lerp(f, 0.80); an.z = f.z + 3.5
        along("Coxa", h - d * 2.5, ce + d, 8); along("Femur", ce, kn + (kn - ce).normalized() * 1.3, 7.5); along("Tibia", kn, an, 5.5 * 1.0, 17.435); along("Tarsus", an, f, 5.2, 70.634)
for s in (-1, 1):
    b = Vector((17.681 + 15.5, s * 5.2, 12.081 + 2.2)); e = b + Vector((11, s * 9, 9)); m1 = e + Vector((10, s * 5, -3)); t = m1 + Vector((10, s * 2, -8)); along("Scape", b, e, 3.4); along("FlagA", e, m1, 2.0, 16.168); along("FlagB", m1, t, 3.2, 20.789)
H.stage(wall_y=2.2); fl = [o for o in H.S().objects if o.type == "MESH" and o.name.startswith("Stage")]
for o in H.S().objects:
    if o.type == "MESH" and not o.hide_render and o.data.materials and o.data.materials[0] == prev: o.matrix_world = Matrix.Translation((0, 0, 0.24)) @ o.matrix_world
shots = []
for k, (loc, look, lens) in enumerate((((1.35, -1.25, 0.72), (0.08, 0, 0.25), 45), ((1.25, -0.30, 0.33), (0.35, 0, 0.27), 62), ((0.0, -1.9, 0.45), (0, 0, 0.26), 50), ((-1.25, -1.05, 0.95), (-0.05, 0, 0.25), 48))):
    H.camera(loc, look, lens, 11); p = os.path.join(OUT, "prev%d.jpg" % k); H.render(p, 1280, 800, 96); shots.append(p)
H.sheet(shots, os.path.join(OUT, "preview.jpg"), 2); print("ANT2 PREVIEW_DONE")
