# KAN-45: the joinery of the flat «Двушка», modelled here (nothing from outside): skirting, thresholds, door frames with their
# architraves, panelled door leaves with handles, the balcony door, the bedroom window, the loggia glazing.
# Made the way the map v4 props are (Tools/map4/blender_*.py -> SourceArt/Map4/props/<Name>/ -> Tools/map4/import_m4_props.py ->
# /Game/Map4/Props/<Name>/): material slots named after what the game paints them with (AntLabFinish.cpp: FinTrim, FinDoor,
# FinSill, FinThresh, FinMetal, FinGlass - the look of the room's finish set), no textures of their own: the looks are
# world-space, so a piece scaled along its length (a skirting run, a threshold) keeps its grain.
# Frames: metres of the flat, x across / along, +y off the wall or through it, z up (the engine's frame: the exporter mirrors y).
# 1 m of the flat = 1900 uu = 19 Blender units. Collision: plain boxes (UCX), like the skirting of the kitchen.
#   blender --background --factory-startup --python Tools/map4/blender_flat_finish.py -- <out dir: SourceArt/Map4/props>
import bpy, bmesh, sys, os, math, json
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
OUT = argv[0]
K = 19.0
SLOTS = ["FinTrim", "FinDoor", "FinSill", "FinThresh", "FinMetal", "FinGlass"]


def E(p):
    """engine frame (metres) -> Blender"""
    return Vector((p[0] * K, -p[1] * K, p[2] * K))


class Piece:
    def __init__(self, name):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        self.name, self.bm, self.hulls = name, bmesh.new(), []

    def ring(self, a, b, slot):
        """a solid between two equal polygons (lists of engine points): caps and sides"""
        bm, m = self.bm, SLOTS.index(slot)
        va = [bm.verts.new(E(p)) for p in a]
        vb = [bm.verts.new(E(p)) for p in b]
        fs = [bm.faces.new(va), bm.faces.new(list(reversed(vb)))]
        n = len(va)
        for i in range(n):
            fs.append(bm.faces.new((va[i], vb[i], vb[(i + 1) % n], va[(i + 1) % n])))
        for f in fs:
            f.material_index = m
        return fs

    def box(self, mn, mx, slot, hull=False):
        x0, y0, z0 = mn; x1, y1, z1 = mx
        self.ring([(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)], [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], slot)
        if hull:
            self.hull(mn, mx)

    def hull(self, mn, mx):
        self.hulls.append((tuple(mn), tuple(mx)))

    def prism(self, prof, axis, a0, a1, place, slot):
        """a profile [(p, q)] swept along an axis from a0 to a1; place(p, q, a) -> engine point"""
        self.ring([place(p, q, a0) for (p, q) in prof], [place(p, q, a1) for (p, q) in prof], slot)

    def cyl(self, c, r, h, axis, slot, segs=14):
        """a cylinder centred at c along the axis 'x' | 'y' | 'z'"""
        def P(a, s):
            ca, sa = math.cos(a) * r, math.sin(a) * r
            if axis == "x": return (c[0] + s, c[1] + ca, c[2] + sa)
            if axis == "y": return (c[0] + ca, c[1] + s, c[2] + sa)
            return (c[0] + ca, c[1] + sa, c[2] + s)
        A = [P(2 * math.pi * i / segs, -h / 2) for i in range(segs)]
        B = [P(2 * math.pi * i / segs, h / 2) for i in range(segs)]
        self.ring(A, B, slot)

    def export(self):
        bm = self.bm
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        me = bpy.data.meshes.new(self.name)
        bm.to_mesh(me)
        tris = sum(len(f.verts) - 2 for f in bm.faces)
        used = sorted({f.material_index for f in bm.faces})
        bm.free()
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(ob)
        # only the slots the piece uses, in the order of SLOTS
        remap = {old: new for new, old in enumerate(used)}
        for p in me.polygons:
            p.material_index = remap[p.material_index]
            p.use_smooth = False
        for old in used:
            me.materials.append(bpy.data.materials.get(SLOTS[old]) or bpy.data.materials.new(SLOTS[old]))
        objs = [ob]
        for i, (mn, mx) in enumerate(self.hulls):
            hb = bmesh.new()
            for x in (mn[0], mx[0]):
                for y in (mn[1], mx[1]):
                    for z in (mn[2], mx[2]):
                        hb.verts.new(E((x, y, z)))
            bmesh.ops.convex_hull(hb, input=hb.verts)
            hm = bpy.data.meshes.new("UCX_%s_%02d" % (self.name, i))
            hb.to_mesh(hm); hb.free()
            ho = bpy.data.objects.new("UCX_%s_%02d" % (self.name, i), hm)
            bpy.context.scene.collection.objects.link(ho)
            objs.append(ho)
        d = os.path.join(OUT, self.name)
        os.makedirs(d, exist_ok=True)
        for o in bpy.context.scene.objects:
            o.select_set(o in objs)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(d, self.name + ".fbx"), use_selection=True, object_types={"MESH"}, use_mesh_modifiers=True,
                                 mesh_smooth_type="FACE", bake_anim=False, add_leaf_bones=False)
        bb = [[min(v.co[i] for v in me.vertices) for i in range(3)], [max(v.co[i] for v in me.vertices) for i in range(3)]]
        info = {"name": self.name, "tris": tris, "nanite": False, "slots": True, "complex_simple": False, "hulls": len(self.hulls),
                "slot_names": [SLOTS[o] for o in used], "bbox_bu": bb}
        json.dump(info, open(os.path.join(d, self.name + ".json"), "w"))
        print("M4PROP", self.name, tris, "hulls", len(self.hulls), [SLOTS[o] for o in used])


# ------------------------------------------------------------------------------------------------- skirting, threshold
def skirting():
    P = Piece("SM_Fin_Skirting")
    prof = [(0.0, 0.0), (0.016, 0.0), (0.016, 0.040), (0.0155, 0.047), (0.014, 0.053), (0.0118, 0.058), (0.0095, 0.0615),
            (0.0082, 0.065), (0.0076, 0.068), (0.0062, 0.070), (0.0, 0.070)]
    P.prism(prof, "x", 0.0, 1.0, lambda p, q, a: (a, p, q), "FinTrim")
    P.hull((0.0, 0.0, 0.0), (1.0, 0.016, 0.070))
    P.export()


def threshold():
    P = Piece("SM_Fin_Threshold")
    prof = [(-0.06, 0.0), (0.06, 0.0), (0.06, 0.002), (0.0585, 0.0042), (0.055, 0.0056), (0.050, 0.006), (-0.050, 0.006),
            (-0.055, 0.0056), (-0.0585, 0.0042), (-0.06, 0.002)]
    P.prism(prof, "x", -0.5, 0.5, lambda p, q, a: (a, p, q), "FinThresh")
    for x in (-0.38, 0.0, 0.38):          # three countersunk screws
        P.cyl((x, 0.0, 0.0061), 0.004, 0.0006, "z", "FinMetal", segs=10)
    P.hull((-0.5, -0.06, 0.0), (0.5, 0.06, 0.006))
    P.export()


# ------------------------------------------------------------------------------------------------- door frames
ARCH = [(0.0, 0.0), (0.072, 0.0), (0.072, 0.007), (0.0695, 0.0105), (0.066, 0.012), (0.010, 0.012), (0.004, 0.0105), (0.0, 0.006)]
LIN = 0.012


def frame(name, W, H, T, slot="FinTrim", stop=True):
    P = Piece(name)
    hw, ht = W / 2.0, T / 2.0
    # the lining of the opening: two jambs and the head
    P.box((-hw, -ht, 0.0), (-hw + LIN, ht, H), slot)
    P.box((hw - LIN, -ht, 0.0), (hw, ht, H), slot)
    P.box((-hw + LIN, -ht, H - LIN), (hw - LIN, ht, H), slot)
    # architraves on both faces: jambs up to the head piece, the head piece across
    for sy in (1.0, -1.0):
        for sx in (1.0, -1.0):
            P.prism(ARCH, "z", 0.0, H - 0.006, lambda w, t, a, sx=sx, sy=sy: (sx * (hw - 0.006 + w), sy * (ht + t), a), slot)
        P.prism(ARCH, "x", -(hw + 0.066), hw + 0.066, lambda w, t, a, sy=sy: (a, sy * (ht + t), H - 0.006 + w), slot)
    if stop:   # the stop the leaf shuts against
        P.box((-hw + LIN, -0.004, 0.0), (-hw + LIN + 0.008, 0.012, H - LIN), slot)
        P.box((hw - LIN - 0.008, -0.004, 0.0), (hw - LIN, 0.012, H - LIN), slot)
        P.box((-hw + LIN + 0.008, -0.004, H - LIN - 0.008), (hw - LIN - 0.008, 0.012, H - LIN), slot)
        for z in (0.25, H - 0.25):   # the hinges' leaves let into the jamb
            P.box((hw - LIN - 0.0015, 0.014, z - 0.05), (hw - LIN, 0.014 + 0.03, z + 0.05), "FinMetal")
            P.cyl((hw - LIN - 0.006, ht + 0.006, z), 0.006, 0.1, "z", "FinMetal", segs=10)
    P.hull((-hw - 0.066, -ht - 0.012, 0.0), (-hw + LIN, ht + 0.012, H))
    P.hull((hw - LIN, -ht - 0.012, 0.0), (hw + 0.066, ht + 0.012, H))
    P.hull((-hw - 0.066, -ht - 0.012, H - LIN), (hw + 0.066, ht + 0.012, H + 0.066))
    P.export()


# ------------------------------------------------------------------------------------------------- door leaves
def handle(P, x, z, y0, y1, toward):
    """a lever handle on both faces of a leaf (faces at y0 and y1); the lever points along toward (+1 / -1) on x"""
    for (yf, sy) in ((y0, -1.0), (y1, 1.0)):
        P.cyl((x, yf + sy * 0.004, z), 0.026, 0.008, "y", "FinMetal", segs=20)            # the rose
        P.cyl((x, yf + sy * 0.026, z), 0.009, 0.044, "y", "FinMetal", segs=12)            # the neck
        P.cyl((x + toward * 0.05, yf + sy * 0.046, z), 0.0085, 0.118, "x", "FinMetal", segs=12)   # the lever
        P.cyl((x + toward * 0.109, yf + sy * 0.046, z), 0.0095, 0.006, "x", "FinMetal", segs=12)  # its end cap
        P.cyl((x, yf + sy * 0.003, z - 0.075), 0.011, 0.006, "y", "FinMetal", segs=14)    # the keyhole's rose


def leaf(name, W, H=2.0):
    P = Piece(name)
    lw, th = W - 0.034, 0.04
    z0, z1 = 0.008, H - 0.02
    st, rb, rm, rt = 0.105, 0.20, 0.105, 0.105          # stiles, bottom / middle / top rails
    zm = 0.95
    slot = "FinDoor"
    P.box((0.0, 0.0, z0), (st, th, z1), slot)                         # the stiles
    P.box((lw - st, 0.0, z0), (lw, th, z1), slot)
    P.box((st, 0.0, z0), (lw - st, th, z0 + rb), slot)                # the rails
    P.box((st, 0.0, zm), (lw - st, th, zm + rm), slot)
    P.box((st, 0.0, z1 - rt), (lw - st, th, z1), slot)
    for (a, b) in ((z0 + rb, zm), (zm + rm, z1 - rt)):                # two panels, each fielded: a recess, a moulding round it, a raised field
        P.box((st, 0.010, a), (lw - st, th - 0.010, b), slot)
        for (yb, yt) in ((0.010, 0.0), (th - 0.010, th)):
            m = 0.014
            x0, x1 = st, lw - st
            # the moulding: a bevel from the frame's face down to the panel, on the four sides of the recess
            P.ring([(x0, yt, a), (x0 + m, yb, a + m), (x0 + m, yb, b - m), (x0, yt, b)], [(x0, yb, a), (x0, yb, a + m), (x0, yb, b - m), (x0, yb, b)], slot)
            P.ring([(x1, yt, a), (x1 - m, yb, a + m), (x1 - m, yb, b - m), (x1, yt, b)], [(x1, yb, a), (x1, yb, a + m), (x1, yb, b - m), (x1, yb, b)], slot)
            P.ring([(x0, yt, a), (x1, yt, a), (x1 - m, yb, a + m), (x0 + m, yb, a + m)], [(x0, yb, a), (x1, yb, a), (x1 - m, yb, a), (x0 + m, yb, a)], slot)
            P.ring([(x0, yt, b), (x1, yt, b), (x1 - m, yb, b - m), (x0 + m, yb, b - m)], [(x0, yb, b), (x1, yb, b), (x1 - m, yb, b), (x0 + m, yb, b)], slot)
            # the raised field
            f, e = 0.045, 0.016
            yr = yb + (yt - yb) * 0.55
            P.ring([(x0 + f, yb, a + f), (x1 - f, yb, a + f), (x1 - f, yb, b - f), (x0 + f, yb, b - f)],
                   [(x0 + f + e, yr, a + f + e), (x1 - f - e, yr, a + f + e), (x1 - f - e, yr, b - f - e), (x0 + f + e, yr, b - f - e)], slot)
    handle(P, lw - 0.062, 1.0, 0.0, th, -1.0)
    for z in (0.25, H - 0.25):   # the hinges' knuckles on the leaf's edge
        P.cyl((-0.004, th * 0.5, z), 0.006, 0.1, "z", "FinMetal", segs=10)
    P.hull((0.0, 0.0, z0), (lw, th, z1))
    P.export()


def leaf_balcony(name, W, H=2.1):
    P = Piece(name)
    lw, th = W - 0.034, 0.05
    z0, z1 = 0.008, H - 0.02
    m = 0.085
    slot = "FinSill"
    zs = 0.80                                                          # the solid panel below, the glazing above
    P.box((0.0, 0.0, z0), (m, th, z1), slot)
    P.box((lw - m, 0.0, z0), (lw, th, z1), slot)
    P.box((m, 0.0, z0), (lw - m, th, z0 + m), slot)
    P.box((m, 0.0, zs), (lw - m, th, zs + m), slot)
    P.box((m, 0.0, z1 - m), (lw - m, th, z1), slot)
    P.box((m, 0.012, z0 + m), (lw - m, th - 0.012, zs), slot)        # the sandwich panel
    P.box((m, 0.021, zs + m), (lw - m, 0.029, z1 - m), "FinGlass")   # the pane
    for (yb, yt) in ((0.021, 0.006), (0.029, th - 0.006)):            # glazing beads round the pane, sloped
        b, x0, x1, a, c = 0.012, m, lw - m, zs + m, z1 - m
        P.ring([(x0, yt, a), (x0 + b, yb, a + b), (x0 + b, yb, c - b), (x0, yt, c)], [(x0, yb, a), (x0, yb, a + b), (x0, yb, c - b), (x0, yb, c)], slot)
        P.ring([(x1, yt, a), (x1 - b, yb, a + b), (x1 - b, yb, c - b), (x1, yt, c)], [(x1, yb, a), (x1, yb, a + b), (x1, yb, c - b), (x1, yb, c)], slot)
        P.ring([(x0, yt, a), (x1, yt, a), (x1 - b, yb, a + b), (x0 + b, yb, a + b)], [(x0, yb, a), (x1, yb, a), (x1 - b, yb, a), (x0 + b, yb, a)], slot)
        P.ring([(x0, yt, c), (x1, yt, c), (x1 - b, yb, c - b), (x0 + b, yb, c - b)], [(x0, yb, c), (x1, yb, c), (x1 - b, yb, c), (x0 + b, yb, c)], slot)
    handle(P, lw - 0.045, 1.05, 0.0, th, -1.0)
    P.hull((0.0, 0.0, z0), (lw, th, z1))
    P.export()


# ------------------------------------------------------------------------------------------------- window, loggia glazing
def window(name, W, H):
    """a two-sash window in its opening: x across (centre 0), y through the wall (the room at -y), z from the opening's foot"""
    P = Piece(name)
    hw, d, f, s = W / 2.0, 0.035, 0.055, 0.050
    slot = "FinSill"
    P.box((-hw, -d, 0.0), (-hw + f, d, H), slot, hull=True)           # the fixed frame
    P.box((hw - f, -d, 0.0), (hw, d, H), slot, hull=True)
    P.box((-hw + f, -d, 0.0), (hw - f, d, f), slot, hull=True)
    P.box((-hw + f, -d, H - f), (hw - f, d, H), slot, hull=True)
    P.box((-0.03, -d, f), (0.03, d, H - f), slot, hull=True)          # the mullion
    for (x0, x1) in ((-hw + f, -0.03), (0.03, hw - f)):               # the sashes: proud of the frame on the room side
        y0, y1 = -d - 0.012, d - 0.01
        P.box((x0, y0, f), (x0 + s, y1, H - f), slot)
        P.box((x1 - s, y0, f), (x1, y1, H - f), slot)
        P.box((x0 + s, y0, f), (x1 - s, y1, f + s), slot)
        P.box((x0 + s, y0, H - f - s), (x1 - s, y1, H - f), slot)
        b, gx0, gx1, a, c = 0.010, x0 + s, x1 - s, f + s, H - f - s    # the glazing bead on the room side
        yt, yb = y0, y0 + 0.02
        P.ring([(gx0, yt, a), (gx0 + b, yb, a + b), (gx0 + b, yb, c - b), (gx0, yt, c)], [(gx0, yb, a), (gx0, yb, a + b), (gx0, yb, c - b), (gx0, yb, c)], slot)
        P.ring([(gx1, yt, a), (gx1 - b, yb, a + b), (gx1 - b, yb, c - b), (gx1, yt, c)], [(gx1, yb, a), (gx1, yb, a + b), (gx1, yb, c - b), (gx1, yb, c)], slot)
        P.ring([(gx0, yt, a), (gx1, yt, a), (gx1 - b, yb, a + b), (gx0 + b, yb, a + b)], [(gx0, yb, a), (gx1, yb, a), (gx1 - b, yb, a), (gx0 + b, yb, a)], slot)
        P.ring([(gx0, yt, c), (gx1, yt, c), (gx1 - b, yb, c - b), (gx0 + b, yb, c - b)], [(gx0, yb, c), (gx1, yb, c), (gx1 - b, yb, c), (gx0 + b, yb, c)], slot)
    # the handle of the right sash, on its inner stile, pointing down
    hx, hz, hy = 0.03 + s * 0.5, H * 0.5, -d - 0.012
    P.box((hx - 0.014, hy - 0.008, hz - 0.035), (hx + 0.014, hy, hz + 0.035), "FinMetal")
    P.cyl((hx, hy - 0.02, hz), 0.007, 0.03, "y", "FinMetal", segs=10)
    P.box((hx - 0.009, hy - 0.04, hz - 0.11), (hx + 0.009, hy - 0.028, hz + 0.012), "FinMetal")
    P.export()


def loggia(name, Lx, H):
    """the loggia's glazing on its parapet: x along (0..Lx), y through (the loggia at +y), z from the parapet's top"""
    P = Piece(name)
    slot = "FinSill"
    n = 9
    bay = Lx / n
    d0, d1 = -0.04, 0.02                                               # the frame's depth, centred on the glass
    P.box((0.0, -0.03, 0.0), (Lx, 0.115, 0.022), slot, hull=True)     # the sill board on the parapet, overhanging the loggia
    P.prism([(0.115, 0.0), (0.125, 0.004), (0.129, 0.011), (0.125, 0.018), (0.115, 0.022)], "x", 0.0, Lx, lambda p, q, a: (a, p, q), slot)   # its rounded nose
    P.box((0.0, d0, 0.022), (Lx, d1, 0.072), slot, hull=True)         # the bottom rail
    P.box((0.0, d0, H - 0.05), (Lx, d1, H), slot, hull=True)          # the top rail
    zt = 1.16                                                          # the transom: fanlights above it
    P.box((0.0, d0, zt), (Lx, d1, zt + 0.04), slot)
    for i in range(n + 1):
        x = min(max(i * bay, 0.025), Lx - 0.025)
        P.box((x - 0.025, d0, 0.072), (x + 0.025, d1, H - 0.05), slot, hull=True)
    for i in range(n):                                                 # a sash in every second bay, with a handle
        if i % 2 == 0:
            continue
        x0, x1 = i * bay + 0.025, (i + 1) * bay - 0.025
        s, y0, y1 = 0.04, d1, d1 + 0.012
        P.box((x0, y0, 0.072), (x0 + s, y1, zt), slot)
        P.box((x1 - s, y0, 0.072), (x1, y1, zt), slot)
        P.box((x0 + s, y0, 0.072), (x1 - s, y1, 0.072 + s), slot)
        P.box((x0 + s, y0, zt - s), (x1 - s, y1, zt), slot)
        hx, hz = x1 - s * 0.5, 0.6
        P.box((hx - 0.012, y1, hz - 0.03), (hx + 0.012, y1 + 0.008, hz + 0.03), "FinMetal")
        P.box((hx - 0.008, y1 + 0.02, hz - 0.1), (hx + 0.008, y1 + 0.032, hz + 0.012), "FinMetal")
        P.cyl((hx, y1 + 0.016, hz), 0.006, 0.022, "y", "FinMetal", segs=10)
    P.export()


skirting()
threshold()
frame("SM_Fin_Frame80", 0.8, 2.0, 0.12)
frame("SM_Fin_Frame60", 0.6, 2.0, 0.12)
frame("SM_Fin_FrameArch", 1.26, 2.2, 0.12, stop=False)
frame("SM_Fin_FrameBalcony", 0.8, 2.1, 0.30, slot="FinSill")
leaf("SM_Fin_Leaf80", 0.8)
leaf("SM_Fin_Leaf60", 0.6)
leaf_balcony("SM_Fin_LeafBalcony", 0.8)
window("SM_Fin_Window120", 1.2, 1.45)
loggia("SM_Fin_LoggiaFrame", 8.42, 1.6)
print("FLATFIN_PROPS_DONE")
