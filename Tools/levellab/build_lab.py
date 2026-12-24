# -*- coding: utf-8 -*-
"""KAN-37 «Лаборатория уровней»: grey-box floor plans as data.

One function per variant lays the flat out in metres (origin: the inner south-west corner of the flat, X east, Y north,
Z up, floor at 0). This script turns that into:
  docs/level/lab/lab_<X>.json        the variant (boxes, zones, hatches, nest, food, cake, Human, route graph)
  Saved/levellab/plan_<X>.png         a top-down plan (rooms, furniture, climb paths, tunnels, hatches, food, graph)
  Saved/levellab/check_<X>.txt/.json  the automatic check (nest -> first food per room, routes to the cake, unreachable food,
                                      the corridor blocked by the Human)
  Source/AntKitchen/AntLabData.inl    every docs/level/lab/lab_*.json as bytes (the game parses it at run time)

Run:  python Tools/levellab/build_lab.py [A]      (no argument: every variant that has a layout function)
Only A exists for now (the owner picked «Двушка», 26.11.2026); the loader takes more variants without code changes.
"""
import json, math, os, re, sys, heapq, itertools
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from flat_props import flat_props

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
UU = 1900.0                 # uu per metre (KitchenBuilder.h)
SPRINT = 456.0 / UU         # m/s: the ant's sprint
CLIMB_MUL = 1.3             # a metre up a curtain costs 1.3 metres of floor
CEIL = 2.6
FIRST_FOOD_LIMIT = 25.0     # s, nest -> the first food of every room

# ---------------------------------------------------------------------------------------------------------- the kitchen's art
# KAN-40: the flat is furnished with the game's own models (the kitchen and living-room sets, /Game/Hero). A piece keeps its
# parts (doors, drawers, knobs, burners) by taking a GROUP of rows of the kitchen's own table (LevelV3Art.inl) and mapping the
# box they stand in there onto a box of the flat: turned by a multiple of 90 degrees and scaled per axis. The gadget code is
# written in the kitchen's coordinates; the same mapping (a "home" per group) takes it to the flat.

_NUM = r'(-?[\d.]+)f?'
_V3 = r'\{\s*%s,\s*%s,\s*%s\s*\}' % (_NUM, _NUM, _NUM)
_ROW = re.compile(r'\{\s*TEXT\("(\w+)"\),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*' + r',\s*'.join([_V3] * 5) + r'\s*\},?\s*//\s*(\d+)')
_MOV = re.compile(r'\{\s*(\d+),\s*(\d+),\s*' + _V3 + r',\s*' + _NUM + r',\s*' + _V3 + r',\s*(\d+),\s*' + _NUM + r',\s*TEXT\("([^"]*)"\),\s*TEXT\("([^"]*)"\)\s*\}')
_KART = None
_BBOX = None

def kitchen_art():
    """(rows, movers) of the kitchen's base table: rows[k] = name, index, role, parent, loc, axes, scale; movers refer to rows."""
    global _KART
    if _KART is None:
        t = open(os.path.join(ROOT, 'Source', 'AntKitchen', 'LevelV3Art.inl'), encoding='utf-8-sig').read()
        rows = {}
        for m in _ROW.finditer(t):
            g = m.groups()
            f = [float(x) for x in g[4:19]]
            rows[int(g[19])] = dict(n=g[0], i=int(g[1]), role=int(g[2]), par=int(g[3]), loc=f[0:3], ax=f[3:6], ay=f[6:9], az=f[9:12], sc=f[12:15])
        movers = []
        for m in _MOV.finditer(t[t.index('GKitchenMoversV3'):]):
            g = m.groups()
            movers.append(dict(inst=int(g[0]), type=int(g[1]), axis=[float(x) for x in g[2:5]], angle=float(g[5]), slide=[float(x) for x in g[6:9]],
                               flags=int(g[9]), auto=float(g[10]), open=g[11], close=g[12]))
        _KART = (rows, movers)
    return _KART

def mesh_bbox(name):
    """(min, max) of a hero mesh in its own frame, metres (the art manifests)."""
    global _BBOX
    if _BBOX is None:
        _BBOX = {}
        for s in ('hero', 'hero_kitchen', 'hero_living', 'hero_props'):
            f = os.path.join(ROOT, 'SourceArt', 'Blender', s, s + '_manifest.json')
            if not os.path.isfile(f):
                continue
            for pc in json.load(open(f, encoding='utf-8'))['pieces']:
                _BBOX[pc['name']] = (pc['bbox_min_m'], pc['bbox_max_m'])
                for mv in pc.get('movers', []):
                    _BBOX[mv['name']] = (mv['bbox_min_m'], mv['bbox_max_m'])
    return _BBOX[name]

_FLAT = None

def flat_art():
    """The flat's own sets (KAN-41: bedroom, bath, hall; the living room's pieces too): name -> the mesh's box in the ENGINE's
    frame (metres; the manifests are written in Blender's frame and the importer mirrors Y, so a model's front is +Y here) and
    its `attach` (where a part sits on its parent and how it moves, still in Blender's frame)."""
    global _FLAT
    if _FLAT is None:
        _FLAT = {}
        for s in ('hero_living', 'hero_bedroom', 'hero_bath', 'hero_hall', 'hero_fkitchen', 'hero_fliving', 'hero_corridor', 'hero_loggia', 'hero_loft'):
            f = os.path.join(ROOT, 'SourceArt', 'Blender', s, s + '_manifest.json')
            if not os.path.isfile(f):
                continue
            for pc in json.load(open(f, encoding='utf-8'))['pieces']:
                a, b = pc['bbox_min_m'], pc['bbox_max_m']
                _FLAT[pc['name']] = dict(min=[a[0], -b[1], a[2]], max=[b[0], -a[1], b[2]], attach=pc.get('attach'))
    return _FLAT

# what the player reads on a moving part of the flat's sets: (open, close)
PART_TEXT = {
    'SM_B_Dresser_Drawer': ('Выдвинуть ящик комода', 'Задвинуть ящик комода'),
    'SM_B_Nightstand_Drawer': ('Выдвинуть ящик тумбы', 'Задвинуть ящик тумбы'),
    'SM_B_Wardrobe_DoorL': ('Открыть дверцу шкафа', 'Закрыть дверцу шкафа'),
    'SM_B_Wardrobe_DoorR': ('Открыть дверцу шкафа', 'Закрыть дверцу шкафа'),
    'SM_Bath_Cabinet_Door': ('Открыть шкафчик с зеркалом', 'Закрыть шкафчик с зеркалом'),
    'SM_Bath_Sink_Door': ('Открыть дверцу под раковиной', 'Закрыть дверцу под раковиной'),
    'SM_Bath_Toilet_Lid': ('Поднять крышку унитаза', 'Опустить крышку унитаза'),
    'SM_Bath_Toilet_Seat': ('Поднять сиденье унитаза', 'Опустить сиденье унитаза'),
    'SM_Bath_Toilet_TankLid': ('Снять крышку бачка', 'Вернуть крышку бачка'),
    'SM_Bath_Tub_Panel': ('Сдвинуть экран ванны', 'Задвинуть экран ванны'),
    'SM_Bath_Washer_Door': ('Открыть люк стиральной машины', 'Закрыть люк стиральной машины'),
    'SM_Bath_Washer_Drum': ('Провернуть барабан', 'Вернуть барабан'),
    'SM_Hall_EntryDoor_Leaf': ('Открыть входную дверь', 'Закрыть входную дверь'),
}

def rot_z(yaw, v):
    c, s = {0: (1, 0), 90: (0, 1), 180: (-1, 0), 270: (0, -1)}[int(yaw) % 360]
    return [c * v[0] - s * v[1], s * v[0] + c * v[1], v[2]]

def r3(v, n=3):
    return [round(float(x), n) for x in v]

# ---------------------------------------------------------------------------------------------------------- geometry

class Flat:
    def __init__(self, vid, name):
        self.vid, self.name = vid, name
        self.rooms, self.boxes, self.zones, self.hatches = [], [], [], []
        self.nodes, self.edges, self.food, self.cover = {}, [], [], []
        self.nest, self.cake, self.human = None, None, None
        self.art, self.movers, self.homes, self.slots, self.basins = [], [], [], [], []
        self.climb_art = []
        self.ghost_art = []     # groups built without collision (hanging cloth: its box, tag 'proxy', stays under it unseen)
        self._idx = {}
        self.pets = dict(cat=[], dog=[])
        self.notes = []
        self._n = itertools.count()

    # -- rooms
    def room(self, rid, name, rect, hero, physics, floor_col):
        self.rooms.append(dict(id=rid, name=name, rect=list(rect), hero=hero, physics=physics,
                               area=round((rect[2] - rect[0]) * (rect[3] - rect[1]), 2)))
        x0, y0, x1, y1 = rect
        self.box('floor_' + rid, (x0, y0, 0.0), (x1, y1, 0.004), 'decal', floor_col, climb=False, collide=False, room=rid)

    def room_at(self, x, y):
        for r in self.rooms:
            x0, y0, x1, y1 = r['rect']
            if x0 - 1e-6 <= x <= x1 + 1e-6 and y0 - 1e-6 <= y <= y1 + 1e-6:
                return r['id']
        return ''

    # -- boxes
    def box(self, bid, mn, mx, kind, col, climb=False, collide=True, room=None, rot=None, tag='', art=''):
        mn, mx = [float(v) for v in mn], [float(v) for v in mx]
        for i in range(3):
            if mx[i] < mn[i]:
                mn[i], mx[i] = mx[i], mn[i]
        if any(mx[i] - mn[i] < 1e-5 for i in range(3)):
            return
        c = [(mn[i] + mx[i]) / 2 for i in range(3)]
        s = [mx[i] - mn[i] for i in range(3)]
        if room is None:
            room = self.room_at(c[0], c[1])
        b = dict(id='%s#%d' % (bid, next(self._n)), kind=kind, c=[round(v, 4) for v in c], s=[round(v, 4) for v in s],
                 climb=1 if climb else 0, col=col, room=room)
        if not collide:
            b['nocol'] = 1
        if rot:
            b['r'] = [round(v, 3) for v in rot]
        if tag:
            b['tag'] = tag
        if art:
            b['art'] = art      # the grey box stands in for this art group: not built where the group's models are there
        self.boxes.append(b)

    def beam(self, bid, a, b, w, t, kind, col, climb=True, art=''):
        """A thin board/cable/garland from point a to point b (centre line on its top face), w wide, t thick."""
        ax, ay, az = a; bx, by, bz = b
        dx, dy, dz = bx - ax, by - ay, bz - az
        L = math.sqrt(dx * dx + dy * dy + dz * dz)
        yaw = math.degrees(math.atan2(dy, dx))
        pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
        c = ((ax + bx) / 2, (ay + by) / 2, (az + bz) / 2 - t / 2)
        self.boxes.append(dict(id='%s#%d' % (bid, next(self._n)), kind=kind, c=[round(v, 4) for v in c], s=[round(L, 4), w, t],
                               r=[round(pitch, 3), round(yaw, 3), 0.0], climb=1 if climb else 0, col=col, room=self.room_at(c[0], c[1])))
        if art:
            self.boxes[-1]['art'] = art

    def slab(self, bid, mn, mx, holes, kind, col, climb=False, axis=None, art=''):
        """A box with rectangular holes through it along its thinnest axis (or `axis`). holes: [(a0, a1, b0, b1)] in the two
        other axes, in order (e.g. a wall along X with thickness in Y: holes are (x0, x1, z0, z1))."""
        s = [mx[i] - mn[i] for i in range(3)]
        n = axis if axis is not None else s.index(min(s))
        u, v = [i for i in range(3) if i != n]
        us = sorted(set([mn[u], mx[u]] + [h[k] for h in holes for k in (0, 1) if mn[u] < h[k] < mx[u]]))
        for i in range(len(us) - 1):
            a0, a1 = us[i], us[i + 1]
            cuts = sorted([(max(h[2], mn[v]), min(h[3], mx[v])) for h in holes if h[0] <= a0 + 1e-9 and h[1] >= a1 - 1e-9])
            z = mn[v]
            for c0, c1 in cuts + [(mx[v], mx[v])]:
                if c0 > z + 1e-6:
                    p0, p1 = list(mn), list(mx)
                    p0[u], p1[u], p0[v], p1[v] = a0, a1, z, c0
                    self.box(bid, p0, p1, kind, col, climb, art=art)
                z = max(z, c1)

    def wall(self, bid, mn, mx, holes=(), col='#c8c8c4'):
        self.slab(bid, mn, mx, list(holes), 'wall', col, climb=False)

    def shell(self, bid, mn, mx, t, holes, col_out, col_in='#8f8a80', top=False):
        """A hollow box (a ventilation block, a pipe chase): four sides (and a lid if top), outer half smooth (no climbing),
        inner half rough (ants climb it). holes: {'S'|'N'|'E'|'W': [(a0, a1, z0, z1)]} in world coordinates."""
        x0, y0, z0 = mn; x1, y1, z1 = mx
        h = t / 2
        sides = {
            'S': ((x0, y0, z0), (x1, y0 + h, z1), (x0, y0 + h, z0), (x1, y0 + t, z1)),
            'N': ((x0, y1 - h, z0), (x1, y1, z1), (x0, y1 - t, z0), (x1, y1 - h, z1)),
            'W': ((x0, y0 + t, z0), (x0 + h, y1 - t, z1), (x0 + h, y0 + t, z0), (x0 + t, y1 - t, z1)),
            'E': ((x1 - h, y0 + t, z0), (x1, y1 - t, z1), (x1 - t, y0 + t, z0), (x1 - h, y1 - t, z1)),
        }
        for k, (o0, o1, i0, i1) in sides.items():
            hs = holes.get(k, [])
            self.slab(bid + k + 'o', o0, o1, hs, 'shell', col_out, climb=False, axis=1 if k in 'SN' else 0)
            self.slab(bid + k + 'i', i0, i1, hs, 'shell_in', col_in, climb=True, axis=1 if k in 'SN' else 0)
        if top:
            self.box(bid + 'lid', (x0, y0, z1 - t), (x1, y1, z1), 'shell', col_out)

    # -- art (KAN-40)
    def group(self, gid, rows, kmin, kmax, lmin, lmax, yaw=0, index=None):
        """Rows of the kitchen's table (numbers), the box they stand in there (uu) -> a box of the flat (metres), turned by yaw."""
        K, M = kitchen_art()
        yaw = int(yaw) % 360
        kc = [(kmin[0] + kmax[0]) / 2.0, (kmin[1] + kmax[1]) / 2.0, float(kmin[2])]
        kd = [float(kmax[i] - kmin[i]) for i in range(3)]
        lc = [(lmin[0] + lmax[0]) / 2.0 * UU, (lmin[1] + lmax[1]) / 2.0 * UU, lmin[2] * UU]
        ld = [(lmax[i] - lmin[i]) * UU for i in range(3)]
        S = [ld[1] / kd[0], ld[0] / kd[1], ld[2] / kd[2]] if yaw in (90, 270) else [ld[0] / kd[0], ld[1] / kd[1], ld[2] / kd[2]]
        def P(p):
            r = rot_z(yaw, [S[i] * (p[i] - kc[i]) for i in range(3)])
            return [lc[i] + r[i] for i in range(3)]
        kmap = {}
        for k in rows:
            r = K[k]
            f = [math.sqrt(sum((S[j] * a[j]) ** 2 for j in range(3))) for a in (r['ax'], r['ay'], r['az'])]
            kmap[k] = len(self.art)
            self.art.append(dict(n=r['n'], i=(index or {}).get(r['n'], r['i']), role=r['role'] if r['role'] != 3 else 0, par=-1, loc=r3(P(r['loc']), 1),
                                 ax=r3(rot_z(yaw, r['ax']), 4), ay=r3(rot_z(yaw, r['ay']), 4), az=r3(rot_z(yaw, r['az']), 4),
                                 sc=r3([r['sc'][i] * f[i] for i in range(3)], 4), g=gid))
        for m in M:
            if m['inst'] in kmap:
                self.movers.append(dict(inst=kmap[m['inst']], type=m['type'], axis=r3(rot_z(yaw, m['axis']), 4), angle=m['angle'],
                                        slide=r3(rot_z(yaw, [S[i] * m['slide'][i] for i in range(3)]), 1), flags=m['flags'], auto=m['auto'],
                                        open=m['open'], close=m['close'], g=gid))
        self.homes.append(dict(id=gid, k=r3(kc, 1), l=r3(lc, 1), yaw=yaw, s=r3(S, 5)))

    def fit(self, gid, name, mn, mx, yaw=0, index=0):
        """One model, scaled per axis so that its own box fills the box mn..mx (metres), turned by yaw."""
        yaw = int(yaw) % 360
        b0, b1 = mesh_bbox(name)
        bd = [(b1[i] - b0[i]) * UU for i in range(3)]
        bc = [(b0[i] + b1[i]) / 2.0 * UU for i in range(3)]
        ld = [(mx[i] - mn[i]) * UU for i in range(3)]
        want = [ld[1], ld[0], ld[2]] if yaw in (90, 270) else ld
        s = [want[i] / bd[i] if bd[i] > 1.0 else 1.0 for i in range(3)]
        o = rot_z(yaw, [s[0] * bc[0], s[1] * bc[1], 0.0])
        loc = [(mn[0] + mx[0]) / 2.0 * UU - o[0], (mn[1] + mx[1]) / 2.0 * UU - o[1], mn[2] * UU - s[2] * b0[2] * UU]
        self.art.append(dict(n=name, i=index, role=0, par=-1, loc=r3(loc, 1), ax=r3(rot_z(yaw, [1, 0, 0]), 4), ay=r3(rot_z(yaw, [0, 1, 0]), 4),
                             az=[0.0, 0.0, 1.0], sc=r3(s, 4), g=gid))

    def place(self, gid, name, at, yaw=0, scale=1.0, index=0):
        """One model at a point (metres: its own origin), turned by any yaw, one scale."""
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        self.art.append(dict(n=name, i=index, role=0, par=-1, loc=r3([at[0] * UU, at[1] * UU, at[2] * UU], 1), ax=r3([c, s, 0], 4), ay=r3([-s, c, 0], 4),
                             az=[0.0, 0.0, 1.0], sc=[scale, scale, scale], g=gid))

    def hero(self, gid, name, at, yaw=0, by='back', parts=None, z=0.0):
        """One model of the flat's own sets at its TRUE size (scale 1: nothing is fitted, so nothing is squashed), with its parts.
        `at` (metres) is where the middle of its back edge stands (by='back': against a wall; a wall-hung model has its origin
        there already), the middle of its footprint (by='mid') or its own origin (by='origin'). yaw turns it: 180 = the front
        looks south, 270 = east, 0 = north, 90 = west. The parts the manifest attaches to it stand on their points: a hinge, a
        slide and a lift become movers (a row with the role 1 and a mover of the flat's table, as the kitchen's doors), what
        only lies or hangs there is one more row. parts: {part name: group} for parts that go to a group of their own."""
        A = flat_art()
        yaw = int(yaw) % 360
        b0, b1 = A[name]['min'], A[name]['max']
        off = {'back': [(b0[0] + b1[0]) / 2.0, b0[1], 0.0], 'mid': [(b0[0] + b1[0]) / 2.0, (b0[1] + b1[1]) / 2.0, 0.0], 'origin': [0.0, 0.0, 0.0]}[by]
        o = rot_z(yaw, off)
        org = [at[0] - o[0], at[1] - o[1], z]
        ax, ay = r3(rot_z(yaw, [1, 0, 0]), 4), r3(rot_z(yaw, [0, 1, 0]), 4)
        def row(n, p, role, g):
            w = rot_z(yaw, p)
            self._idx[n] = self._idx.get(n, -1) + 1
            self.art.append(dict(n=n, i=self._idx[n], role=role, par=-1, loc=r3([(org[i] + w[i]) * UU for i in range(3)], 1),
                                 ax=ax, ay=ay, az=[0.0, 0.0, 1.0], sc=[1.0, 1.0, 1.0], g=g))
            return len(self.art) - 1
        row(name, [0.0, 0.0, 0.0], 0, gid)
        for pn in sorted(A):
            t = A[pn]['attach']
            if not t or t['parent'] != name:
                continue
            g = (parts or {}).get(pn, gid)
            for p in t['at_m']:
                mv = t['move']
                k = row(pn, [p[0], -p[1], p[2]], 0 if mv == 'rest' else 1, g)
                if mv == 'rest':
                    continue
                txt = PART_TEXT[pn]
                if mv == 'hinge':     # (Blender's angle about its own axis; the mirrored Y turns its sense round)
                    axis = {'Z': [0, 0, 1], 'X': [1, 0, 0], 'Y': [0, 1, 0]}[t['axis']]
                    self.movers.append(dict(inst=k, type=0, axis=r3(rot_z(yaw, axis), 4), angle=-float(t['open_deg']), slide=[0.0, 0.0, 0.0],
                                            flags=0, auto=0.0, open=txt[0], close=txt[1], g=g))
                else:                  # slide, lift
                    s = t['slide_m']
                    self.movers.append(dict(inst=k, type=1, axis=[0.0, 0.0, 1.0], angle=0.0, slide=r3(rot_z(yaw, [s[0] * UU, -s[1] * UU, s[2] * UU]), 1),
                                            flags=0, auto=0.0, open=txt[0], close=txt[1], g=g))
        return org

    def slot(self, gid, names, mn, mx, yaw=0, note=''):
        """A place kept for a model that is not made yet (the bedroom, bath and hall sets): the first of `names` the game finds
        is fitted into the box mn..mx by its own bounds, and the grey boxes of this group step aside."""
        self.slots.append(dict(g=gid, names=list(names), min=list(mn), max=list(mx), yaw=int(yaw) % 360, note=note))

    def basin(self, name, mn, mx, z, ref, up, down, dx, fill=None, sub=1):
        """A basin of the liquid simulation: a rectangle (metres), the level z of its bed, the point where that level is measured,
        how far above / below the level the bed is looked for (uu), the cell size (uu). fill: a water level to start with (metres)."""
        b = dict(name=name, min=list(mn), max=list(mx), z=z, ref=list(ref), up=up, down=down, dx=dx, sub=sub)
        if fill is not None:
            b['fill'] = fill
        self.basins.append(b)

    # -- the rest
    def zone(self, kind, mn, mx, note, temp=None, rate=None):
        z = dict(kind=kind, min=list(mn), max=list(mx), note=note)
        if temp is not None:
            z['temp'], z['rate'] = temp, rate
        self.zones.append(z)

    def hatch(self, hid, name, mn, mx, cls, use, note):
        c = [(mn[i] + mx[i]) / 2 for i in range(3)]
        s = [mx[i] - mn[i] for i in range(3)]
        self.hatches.append(dict(id=hid, name=name, c=c, s=s, cls=cls, use=[list(p) for p in use], note=note))

    def node(self, nid, at, name, hole=False):
        self.nodes[nid] = dict(id=nid, at=list(at), name=name, room=self.room_at(at[0], at[1]), hole=1 if (hole or at[2] > 0.3) else 0)

    def edge(self, a, b, kind, gate=''):
        A, B = self.nodes[a]['at'], self.nodes[b]['at']
        horiz = math.hypot(A[0] - B[0], A[1] - B[1])
        vert = abs(A[2] - B[2])
        run = (horiz + vert * CLIMB_MUL) / SPRINT
        seen = {'floor': 0.9, 'cover': 0.2, 'loggia': 0.6, 'climb': 0.6, 'high': 0.4, 'wall': 0.0}[kind] * run
        self.edges.append(dict(a=a, b=b, kind=kind, run=round(run, 2), seen=round(seen, 2), gate=gate))

    def chain(self, ids, kind):
        for a, b in zip(ids, ids[1:]):
            self.edge(a, b, kind)

    def add_food(self, at, tier, node, heavy=False, what=''):
        self.food.append(dict(at=list(at), tier=tier, node=node, room=self.room_at(at[0], at[1]), heavy=1 if heavy else 0, what=what))


# ---------------------------------------------------------------------------------------------------------- palette
WALL = '#d2cdc4'      # plaster: smooth, ants do not climb it
OUTW = '#b9b3a8'      # outer walls
FURN = '#8c9198'      # furniture bodies: lacquer, laminate, enamel (no climbing)
FURN2 = '#a3a7ad'
TOP = '#b5b9be'       # worktops, table tops, shelves
CLIMB = '#e8902a'     # what ants climb: towels, curtains, cables, coats, blocks, boxes (orange on purpose)
SHELL = '#9aa1a8'     # vent block / pipe chase outside
SHELL_IN = '#6f6a62'  # their rough inside (climbable)
GLASS = '#a9d6ee'
NEST = '#6b4a2b'
WATER = '#4f8fd0'
HOT = '#d0503a'
COLD = '#7fb7e0'

# ---------------------------------------------------------------------------------------------------------- KAN-46: media
# Pictures and small screens of the flat as DATA ("media" in the JSON; the game builds them in AntFlatMedia.cpp). A place: the
# point on the surface (metres), the surface's normal, where the picture's top points, its size, the room, and a POOL: the
# pictures the place can show (Content/Media/Textures/T_Media_<name>, made by Tools/media/make_media.py). The game takes one
# picture of the pool by the seed (-AntMediaSeed=N); `slot` counts the places of one pool, so two places never show the same.
# To add a picture: put it into a pool here (and make / import its texture); to add a place: one more spot() / frame() below.
MEDIA_POOLS = {
    'liv_paint': ['liv_paint_a', 'liv_paint_b', 'liv_paint_c'],          # the living room: the big painting over the sofa
    'liv_photo': ['liv_photo_a', 'liv_photo_b', 'liv_photo_c'],          # family photos
    'bed_paint': ['bed_paint_a', 'bed_paint_b', 'bed_paint_c'],          # the bedroom: over the bed
    'kid_poster': ['kid_poster_a', 'kid_poster_b', 'kid_poster_c'],      # the kid's corner
    'kid_draw': ['kid_draw_a', 'kid_draw_b', 'kid_draw_c', 'kid_draw_d'],  # the kid's drawings (the fridge, the bedroom wall)
    'sticker': ['stick_a', 'stick_b', 'stick_d'],
    'kit_pic': ['kit_pic_a', 'kit_pic_b'],                               # the kitchen: a still life
    'cal': ['cal_a', 'cal_b'],                                           # the wall calendar (November, the 23rd circled)
    'magnet': ['magnet_a', 'magnet_b', 'magnet_c', 'magnet_d', 'magnet_e', 'magnet_f'],
    'cor_pic': ['cor_pic_a', 'cor_pic_b'],
    'hall_pic': ['hall_pic_a', 'hall_pic_b'],
    'wc_pic': ['wc_pic_a', 'wc_pic_b'],
    'bath_pic': ['bath_pic_a'],                                          # (2.12) the seaside print over the washing machine
    'kit_print': ['kit_print_a'],                                        # (2.12) the still life by the kitchen door
    'mag': ['mag_a', 'mag_b', 'mag_c'],                                  # magazines
    'book': ['book_a', 'book_b'],
    'boxlabel': ['boxlabel_a', 'boxlabel_b', 'boxlabel_c', 'boxlabel_d'],  # the loggia's boxes
    'tablet': ['tablet_a', 'tablet_b'],                                  # screens
    'phone': ['phone_a', 'phone_b'],
    'washer': ['washer_a', 'washer_b'],
    'router': ['router_a', 'router_b'],
}

def hero_org(name, at, yaw, by='back'):
    """Where Flat.hero() puts the origin of a model of the flat's sets (metres)."""
    A = flat_art()
    b0, b1 = A[name]['min'], A[name]['max']
    off = {'back': [(b0[0] + b1[0]) / 2.0, b0[1], 0.0], 'mid': [(b0[0] + b1[0]) / 2.0, (b0[1] + b1[1]) / 2.0, 0.0], 'origin': [0.0, 0.0, 0.0]}[by]
    o = rot_z(yaw, off)
    return [at[0] - o[0], at[1] - o[1], 0.0]

def hero_point(org, yaw, p):
    """A point of such a model, given in its BLENDER frame (metres; Tools/blender/hero_flat.py), in the flat."""
    w = rot_z(yaw, [p[0], -p[1], p[2]])
    return [org[0] + w[0], org[1] + w[1], org[2] + w[2]]

def hero_top(name, at, yaw, by='back'):
    """The middle of the top of such a model, in the flat."""
    A = flat_art()
    b0, b1 = A[name]['min'], A[name]['max']
    org = hero_org(name, at, yaw, by)
    w = rot_z(yaw, [(b0[0] + b1[0]) / 2.0, (b0[1] + b1[1]) / 2.0, 0.0])
    return [org[0] + w[0], org[1] + w[1], b1[2]]

def flat_media(F):
    M = F.media = []
    def spot(mid, room, kind, at, n, w, h, pool, up=(0, 0, 1), glow=0.0, blink=0.0, host='', drop=0, off=0.002, yaw=0.0):
        slot = sum(1 for m in M if m['pool'] == pool)
        M.append(dict(id=mid, room=room, kind=kind, at=r3(at, 4), n=[float(x) for x in n], up=[float(x) for x in up], w=round(w, 4), h=round(h, 4),
                      pool=pool, slot=slot, pics=list(MEDIA_POOLS[pool]), glow=glow, blink=blink, host=host, drop=int(drop), off=off, yaw=float(yaw)))
    FR = 1.0 / UU
    def frame(mid, room, wall, top, n, scale, pool):
        """A picture in a frame (SM_V3_PictureFrame, 47 x 37 cm at scale 1: its origin is the middle of its top edge on the
        wall, its front is its +Y, the opening is 800 x 520 uu, 390 uu under the origin)."""
        yaw = {(0, 1): 0, (-1, 0): 90, (0, -1): 180, (1, 0): 270}[(n[0], n[1])]
        F.place('m_' + mid, 'SM_V3_PictureFrame', (wall[0], wall[1], top), yaw=yaw, scale=scale)
        c = (wall[0] + n[0] * 34 * scale * FR, wall[1] + n[1] * 34 * scale * FR, top - 390 * scale * FR)
        spot(mid, room, 'print', c, (n[0], n[1], 0), 800 * scale * FR, 520 * scale * FR, pool, host='SM_V3_PictureFrame', off=0.0)
    N_, S_, E_, W_, UP = (0, 1, 0), (0, -1, 0), (1, 0, 0), (-1, 0, 0), (0, 0, 1)
    # ---- living room: the painting over the sofa (east wall), two family photos (north wall, east of the bookshelf), the
    #      kid's tablet on the sofa (between the cat's two places), the TV's remote on the stand (south of the TV)
    frame('liv_paint', 'living', (8.42, 1.85), 1.78, (-1, 0), 1.6, 'liv_paint')
    frame('liv_photo0', 'living', (7.05, 3.6), 1.62, (0, -1), 0.75, 'liv_photo')
    frame('liv_photo1', 'living', (7.75, 3.6), 1.50, (0, -1), 0.75, 'liv_photo')
    spot('liv_tablet', 'living', 'tablet', (7.82, 1.85, 1.1), UP, 0.224, 0.156, 'tablet', glow=1.5, blink=1.0, drop=1, yaw=20.0)
    F.place('m_remote', 'SM_L_Remote', (3.47, 1.14, 0.502), yaw=10, scale=0.6)
    # ---- kitchen: the calendar and a still life on the wall to the living room, the kid's drawings under magnets on the
    #      fridge's side (the side that looks north, over the worktop), a magazine on the table
    spot('kit_cal', 'kitchen', 'print', (3.0, 1.45, 1.50), W_, 0.30, 0.42, 'cal')
    frame('kit_pic', 'kitchen', (3.0, 0.62), 1.68, (-1, 0), 0.8, 'kit_pic')
    spot('kit_draw0', 'kitchen', 'print', (0.20, 1.15, 1.20), N_, 0.20, 0.15, 'kid_draw', up=(0.06, 0, 1))
    spot('kit_draw1', 'kitchen', 'print', (0.46, 1.15, 1.05), N_, 0.20, 0.15, 'kid_draw', up=(-0.08, 0, 1), off=0.0025)
    spot('kit_magnet0', 'kitchen', 'print', (0.20, 1.15, 1.262), N_, 0.05, 0.05, 'magnet', off=0.005)
    spot('kit_magnet1', 'kitchen', 'print', (0.46, 1.15, 1.112), N_, 0.05, 0.05, 'magnet', off=0.005)
    spot('kit_magnet2', 'kitchen', 'print', (0.50, 1.15, 1.58), N_, 0.05, 0.05, 'magnet', up=(0.1, 0, 1), off=0.005)
    spot('kit_magnet3', 'kitchen', 'print', (0.41, 1.15, 1.70), N_, 0.05, 0.05, 'magnet', up=(-0.12, 0, 1), off=0.005)
    spot('kit_mag', 'kitchen', 'print', (1.62, 1.22, 1.05), UP, 0.21, 0.28, 'mag', up=(0.25, 1, 0), drop=1)
    # ---- corridor: a picture between the bathroom and the toilet doors; the router where its cable ends (a plain dark case,
    #      it does not block the cable the ants climb), its lamps wink
    frame('cor_pic', 'corridor', (1.78, 5.0), 1.62, (0, -1), 0.6, 'cor_pic')
    F.box('router', (1.90, 3.72, 2.20), (2.12, 3.765, 2.34), 'furn', '#26272b', collide=False)
    spot('cor_router', 'corridor', 'screen', (2.01, 3.765, 2.27), N_, 0.21, 0.105, 'router', glow=2.5, blink=2.0, off=0.001)
    # ---- bedroom: the painting over the bed, the kid's posters and drawings over the toy box (south wall), stickers at a
    #      kid's height, the phone on one bedside table and a book on the other, a magazine on the chest of drawers
    frame('bed_paint', 'bedroom', (8.42, 5.0), 1.95, (-1, 0), 1.4, 'bed_paint')
    spot('bed_poster0', 'bedroom', 'print', (5.25, 3.72, 1.40), N_, 0.42, 0.56, 'kid_poster')
    spot('bed_poster1', 'bedroom', 'print', (5.85, 3.72, 1.43), N_, 0.42, 0.56, 'kid_poster')
    spot('bed_draw0', 'bedroom', 'print', (6.55, 3.72, 1.15), N_, 0.28, 0.21, 'kid_draw', up=(0.07, 0, 1))
    spot('bed_draw1', 'bedroom', 'print', (6.95, 3.72, 1.28), N_, 0.28, 0.21, 'kid_draw', up=(-0.05, 0, 1))
    spot('bed_sticker0', 'bedroom', 'print', (5.00, 3.72, 0.62), N_, 0.075, 0.075, 'sticker', up=(0.1, 0, 1))
    spot('bed_sticker1', 'bedroom', 'print', (5.14, 3.72, 0.52), N_, 0.075, 0.075, 'sticker', up=(-0.15, 0, 1))
    t0 = hero_top('SM_B_Nightstand', (8.42, 3.957), 90)
    t1 = hero_top('SM_B_Nightstand', (8.42, 6.08), 90)
    td = hero_top('SM_B_Dresser', (4.6, 5.255), 270)
    ph, pyaw = (t0[0] - 0.05, t0[1] + 0.02, t0[2] + 0.001), 25.0
    F.place('m_phone', 'SM_V3_Phone', ph, yaw=pyaw)
    spot('bed_phone', 'bedroom', 'screen', (ph[0], ph[1], ph[2] + 0.0102), UP, 0.076, 0.152, 'phone',
         up=(math.sin(math.radians(pyaw)), -math.cos(math.radians(pyaw)), 0), glow=1.4, host='SM_V3_Phone', off=0.0005)
    spot('bed_book', 'bedroom', 'print', (t1[0] - 0.06, t1[1] + 0.03, t1[2] + 0.35), UP, 0.14, 0.19, 'book', up=(1, 0.2, 0), drop=1)
    spot('bed_mag', 'bedroom', 'print', (td[0] + 0.03, td[1] - 0.22, td[2] + 0.35), UP, 0.21, 0.28, 'mag', up=(-1, 0.15, 0), drop=1)
    # ---- hall, toilet, bathroom: a picture over the shoe rack, a small print, a sticker over the washing machine and the
    #      machine's display (the smoked window of its control strip: Tools/blender/hero_flat.py build_washer)
    frame('hall_pic', 'hall', (2.98, 5.8), 1.62, (1, 0), 0.7, 'hall_pic')
    spot('wc_pic', 'wc', 'print', (2.86, 6.0, 1.45), W_, 0.24, 0.32, 'wc_pic')
    spot('bath_pic', 'bath', 'print', (0.0, 5.8, 1.50), E_, 0.27, 0.36, 'bath_pic')
    spot('kit_print', 'kitchen', 'print', (3.0, 2.45, 1.55), W_, 0.44, 0.33, 'kit_print')
    spot('bath_sticker', 'bath', 'print', (0.0, 5.92, 1.15), E_, 0.09, 0.09, 'sticker', up=(0.08, 0, 1))
    wo = hero_org('SM_Bath_Washer', (0.0, 5.8), 270)
    spot('bath_washer', 'bath', 'screen', hero_point(wo, 270, (0.10, -0.3072, 0.758)), E_, 0.096, 0.032, 'washer', glow=2.0, blink=1.0,
         host='SM_Bath_Washer', off=0.0006)
    # ---- loggia: what is written on the boxes (their faces towards the rooms)
    spot('log_box0', 'loggia', 'print', (7.85, -0.95, 0.22), N_, 0.30, 0.15, 'boxlabel')
    spot('log_box1', 'loggia', 'print', (7.90, -1.00, 0.62), N_, 0.30, 0.15, 'boxlabel')
    spot('log_box2', 'loggia', 'print', (8.00, -1.05, 1.00), N_, 0.30, 0.15, 'boxlabel')


# ---------------------------------------------------------------------------------------------------------- variant A

def variant_A():
    F = Flat('A', 'Двушка')
    F.area_note = 'панельная двушка 54 м²: коридор посередине, кухня 10.8, гостиная 19.1, спальня 12.1, ванная и туалет раздельно, прихожая, лоджия вдоль кухни и гостиной'
    T = 0.12          # partitions
    O = 0.3           # outer walls
    DOOR = 2.0
    # ---- rooms (inner rectangles)
    F.room('kitchen', 'Кухня', (0.0, 0.0, 3.0, 3.6), 'плита с духовкой', 'жар и холод: конфорки и батарея жгут, подоконник у окна дует холодом', '#cfc6b4')
    F.room('living', 'Гостиная', (3.12, 0.0, 8.42, 3.6), 'праздничный стол с тортом', 'ткань и провода: шторы, скатерть, гирлянда, кабель ТВ, плед', '#c9c2b8')
    F.room('loggia', 'Лоджия', (0.0, -1.4, 8.42, -0.3), 'сушилка с простынёй', 'ветер и погода: холодно, у форточки лужа (ветер пока только в данных)', '#b8bcb6')
    F.room('corridor', 'Коридор', (0.6, 3.72, 4.48, 5.0), 'кабель-канал под потолком', 'узкое место: Человек здесь перекрывает всё', '#c4bfb3')
    F.room('bedroom', 'Спальня', (4.6, 3.72, 8.42, 6.9), 'кровать с одеялом', 'мягкое и игрушки детей: одеяло, кубики, мишка', '#c7c0c9')
    F.room('bath', 'Ванная', (0.0, 5.12, 1.74, 6.9), 'ванна с водой', 'вода и пар: в ванне мокро, над ней тепло и влажно, лужа у ванны', '#b9c9cf')
    F.room('wc', 'Туалет', (1.86, 5.12, 2.86, 6.9), 'держатель с рулоном', 'бумага как верёвка', '#bcc8cc')
    F.room('hall', 'Прихожая', (2.98, 5.12, 4.48, 6.9), 'вешалка с пальто', 'обувь и пальто как вертикаль', '#c8bfae')

    # ---- floor slab, ceiling, outer shell
    F.box('slab', (-O, -1.5, -0.12), (8.42 + O, 6.9 + O, 0.0), 'floor', '#a7a39b', room='')
    F.box('ceiling', (-O, -1.5, CEIL), (8.42 + O, 6.9 + O, CEIL + 0.1), 'ceiling', '#e9e7e2', room='', tag='ceiling')
    # the bedroom window; the opening of the front door (its frame stands in it; behind the leaf a shut dark recess, not a way out)
    F.wall('outN', (-O, 6.9, 0), (8.42 + O, 6.9 + O, CEIL), [(3.08, 4.22, 0.0, 2.18), (6.0, 7.2, 0.85, 2.3)], OUTW)
    F.box('doorBack', (3.08, 7.0, 0.0), (4.22, 6.9 + O, 2.18), 'wall', '#2c2a28')
    F.box('glassN', (6.0, 7.02, 0.85), (7.2, 7.06, 2.3), 'glass', GLASS)
    F.box('sillN', (6.0, 6.7, 0.82), (7.2, 6.9, 0.85), 'top', TOP, art='bsill')
    F.box('frontdoor', (3.2, 6.88, 0.0), (4.1, 6.9, 2.05), 'furn', '#6d5a48', art='frontdoor')                          # the front door, shut
    F.wall('outW', (-O, -1.5, 0), (0.0, 6.9, CEIL), [], OUTW)
    F.wall('outE', (8.42, -1.5, 0), (8.42 + O, 6.9, CEIL), [], OUTW)
    # the wall between the rooms and the loggia: two windows, two balcony doors
    F.wall('outS', (0.0, -0.3, 0), (8.42, 0.0, CEIL), [(0.8, 1.8, 0.88, 2.4), (2.0, 2.8, 0.0, 2.1), (4.5, 5.6, 0.88, 2.4), (6.0, 6.8, 0.0, 2.1)], OUTW)
    F.box('glassK', (0.8, -0.17, 0.88), (1.8, -0.13, 2.4), 'glass', GLASS, art='kwin')
    F.box('glassL', (4.5, -0.17, 0.88), (5.6, -0.13, 2.4), 'glass', GLASS, art='lwin')
    F.box('thrK', (2.0, -0.3, 0.0), (2.8, 0.0, 0.02), 'climb', CLIMB, climb=True, art='thrk')
    F.box('thrL', (6.0, -0.3, 0.0), (6.8, 0.0, 0.02), 'climb', CLIMB, climb=True, art='thrl')
    # loggia front: a concrete parapet, glazing above (one pane is an open transom: the wind and the rain come in there)
    F.wall('parapet', (0.0, -1.5, 0), (8.42, -1.4, 1.0), [], OUTW)
    F.box('glassG', (0.0, -1.48, 1.0), (8.42, -1.44, CEIL), 'glass', GLASS)

    # ---- partitions (doors 0.8 wide, 2.0 high)
    F.wall('wKC', (0.6, 3.6, 0), (3.0, 3.6 + T, CEIL), [(2.1, 2.9, 0, DOOR), (0.62, 0.82, 2.28, 2.40)])     # kitchen | corridor (+ the riser duct)
    F.wall('wLC', (3.0, 3.6, 0), (8.42, 3.6 + T, CEIL), [(3.5, 4.3, 0, DOOR), (3.56, 3.64, 2.42, 2.52), (6.0, 6.4, 0.0, 0.05)])   # living | corridor, bedroom (+ cable hole, skirting gap)
    F.wall('wKL', (3.0, 0.0, 0), (3.0 + T, 3.6, CEIL), [])                                                     # kitchen | living: no door (the loop goes round)
    F.wall('wCN', (0.6, 5.0, 0), (4.48, 5.0 + T, CEIL), [(0.9, 1.5, 0, DOOR), (0.62, 0.82, 2.28, 2.40), (2.06, 2.66, 0, DOOR), (3.1, 4.36, 0, 2.2)])   # corridor | bath, wc, hall
    F.wall('wTW', (1.74, 5.12, 0), (1.74 + T, 6.9, CEIL), [])
    F.wall('wWH', (2.86, 5.12, 0), (2.86 + T, 6.9, CEIL), [])
    F.wall('wHB', (4.48, 3.72, 0), (4.48 + T, 6.9, CEIL), [(4.0, 4.8, 0, DOOR)])                           # corridor, hall | bedroom

    # ---- the ventilation block (вентблок) between the kitchen, the corridor and the bath: the nest is at its foot
    F.shell('vent', (0.0, 3.0, 0.0), (0.6, 5.12, CEIL), 0.06, {
        'S': [(0.18, 0.42, 0.0, 0.07)],                                  # the nest's kitchen entrance (a gap under the grille)
        'E': [(4.15, 4.45, 0.0, 0.07), (3.74, 3.92, 2.44, 2.56)],        # the corridor entrance; the hole up to the cable channel
        'N': [(0.2, 0.4, 2.0, 2.14)],                                     # the bathroom grille (hatch «vent»)
    }, SHELL)
    F.box('nestbed', (0.08, 3.08, 0.0), (0.52, 3.6, 0.03), 'decal', NEST, collide=False)
    F.box('nestmound', (0.15, 3.15, 0.0), (0.45, 3.45, 0.06), 'decal', NEST, collide=False)
    F.cover.append(dict(min=[0.06, 3.06, 0.0], max=[0.54, 5.06, CEIL], name='в вентблоке'))
    F.nest = dict(main=[0.3, 2.82, 0.0], second=[0.75, 4.3, 0.0], radius=0.3, spawn=[0.9, 2.5, 0.0], spawn_r=0.22,
                  note='гнездо в основании вентблока; вход из кухни (щель под решёткой) и из коридора')

    # ---- the riser (стояк): bath -> up -> a duct over the corridor -> down a chase in the kitchen corner -> under the sink
    F.shell('chaseK', (0.62, 3.42, 0.0), (0.82, 3.6 + 0.02, 2.28), 0.02, {'E': [(3.44, 3.6, 0.0, 0.12)], 'N': [(0.62, 0.82, 0.0, 2.28)]}, SHELL)
    F.shell('riser', (0.62, 5.14, 0.0), (0.82, 5.34, 2.28), 0.02, {'E': [(5.16, 5.32, 0.0, 0.08)]}, SHELL)
    F.box('ductF', (0.64, 3.6, 2.28), (0.80, 5.14, 2.30), 'shell_in', SHELL_IN, climb=True)
    F.box('ductR', (0.62, 3.42, 2.38), (0.82, 5.34, 2.40), 'shell', SHELL)
    F.box('ductW', (0.62, 3.42, 2.28), (0.64, 5.34, 2.38), 'shell_in', SHELL_IN, climb=True)
    F.box('ductE', (0.80, 3.42, 2.28), (0.82, 5.34, 2.38), 'shell_in', SHELL_IN, climb=True)
    F.cover.append(dict(min=[0.62, 3.42, 0.0], max=[0.82, 5.34, 2.4], name='в стояке'))

    # ---- kitchen
    F.box('kCabW', (0.0, 1.2, 0.0), (0.6, 3.0, 0.81), 'furn', FURN, art='drawers')                     # the west run
    F.box('kTopW', (0.0, 1.2, 0.81), (0.62, 3.0, 0.85), 'top', TOP, art='ktopw')
    F.box('kettle', (0.1, 2.1, 0.85), (0.32, 2.32, 1.1), 'furn', FURN2, art='kettle')
    F.box('kCable', (0.62, 2.2, 0.0), (0.64, 2.24, 0.85), 'climb', CLIMB, climb=True, art='kcord')    # the kettle's cable down to the socket
    F.box('fridge', (0.0, 0.45, 0.0), (0.62, 1.15, 1.85), 'furn', '#d9dcdf', art='fridge')            # enamel: not climbable
    F.box('sinkL', (0.84, 3.0, 0.0), (0.86, 3.4, 0.81), 'furn', FURN, art='sink')                   # the sink cabinet: hollow, the back corner open for the pipes
    F.box('sinkR', (1.42, 3.0, 0.0), (1.44, 3.6, 0.81), 'furn', FURN, art='sink')
    F.box('sinkD', (0.86, 3.0, 0.03), (1.42, 3.02, 0.81), 'furn', FURN2, art='sink')                 # its door: a 3 cm gap under it
    F.slab('sinkT', (0.84, 3.0, 0.81), (1.44, 3.6, 0.85), [(0.884, 1.396, 3.094, 3.544)], 'top', TOP, axis=2, art='ksinktop')   # (KAN-40: a hole for the bowl)
    F.cover.append(dict(min=[0.86, 3.02, 0.0], max=[1.42, 3.6, 0.81], name='под мойкой'))
    F.box('stove', (1.44, 3.0, 0.0), (2.04, 3.6, 0.85), 'furn', '#7d8186', art='range')
    F.box('towel', (1.6, 2.97, 0.0), (1.88, 3.0, 0.85), 'climb', CLIMB, climb=True, art='towel')      # the tea towel on the oven handle
    F.box('wcabN', (0.84, 3.28, 1.45), (2.04, 3.6, 2.15), 'furn', FURN, art='wcabn0')
    F.box('wcabW', (0.0, 1.2, 1.45), (0.33, 3.0, 2.15), 'furn', FURN, art='wcabw0')
    F.box('hoodCable', (2.04, 3.55, 0.85), (2.06, 3.6, 2.15), 'climb', CLIMB, climb=True, art='hoodcord') # the hood's cable up to the cabinet tops
    F.box('kTable', (1.4, 1.0, 0.72), (2.4, 1.8, 0.75), 'top', TOP, art='ktable')
    for (lx, ly) in ((1.43, 1.03), (2.33, 1.03), (1.43, 1.73), (2.33, 1.73)):
        F.box('kLeg', (lx, ly, 0.0), (lx + 0.04, ly + 0.04, 0.72), 'furn', FURN, art='ktable')
    F.box('kCloth', (1.6, 0.98, 0.0), (2.2, 1.0, 0.75), 'climb', CLIMB, climb=True, art='kcloth')      # the oilcloth hangs down to the floor on one side
    for cy in (0.55, 1.85):
        F.box('kChair', (1.62, cy, 0.42), (2.02, cy + 0.4, 0.45), 'furn', FURN2, art='kchair0' if cy < 1.0 else 'kchair1')
        for (lx, ly) in ((1.63, cy + 0.01), (1.98, cy + 0.01), (1.63, cy + 0.36), (1.98, cy + 0.36)):
            F.box('kChairLeg', (lx, ly, 0.0), (lx + 0.03, ly + 0.03, 0.42), 'furn', FURN, art='kchair0' if cy < 1.0 else 'kchair1')
    F.box('kSill', (0.8, 0.0, 0.85), (1.8, 0.25, 0.88), 'top', TOP, art='ksill')
    # (KAN-41 pass 2) the curtain hangs drawn back beside the window, from the pole to the floor in one plane 0.142 off the wall
    # (the pole's brackets): on the window it would hang through the sill, which is 0.25 deep here. Its east edge touches the
    # sill's west end: floor -> sill -> pole as before. Under the model (cloth: it sways) this box stays, unseen, as what the
    # ants climb (tag 'proxy'); the pole is the kitchen's own, 2.36 m long, over the window and the balcony door.
    F.box('kCurt', (0.52, 0.13, 0.0), (0.80, 0.155, 2.40), 'climb', CLIMB, climb=True, tag='proxy', art='kcurt')
    F.box('kRod', (0.42, 0.125, 2.398), (2.78, 0.159, 2.432), 'climb', CLIMB, climb=True, art='krod')
    F.box('radiator', (0.9, 0.04, 0.12), (1.7, 0.12, 0.7), 'climb', '#c9c9c9', climb=True, art='kradiator')
    F.zone('hot', (1.48, 3.04, 0.85), (2.0, 3.56, 0.95), 'конфорки (включены): горячо', temp=75, rate=14)
    F.zone('hot', (0.88, 0.0, 0.1), (1.72, 0.2, 0.75), 'батарея', temp=48, rate=6)
    F.zone('cold', (0.8, 0.0, 0.88), (1.8, 0.25, 1.0), 'подоконник: из окна дует', temp=6, rate=5)
    F.box('hotplate', (1.52, 3.08, 0.85), (1.96, 3.52, 0.852), 'decal', HOT, collide=False, art='range')

    # ---- living room
    F.box('tvStand', (3.12, 1.0, 0.0), (3.6, 2.6, 0.5), 'furn', FURN, art='tvstand')
    F.box('tv', (3.15, 1.3, 0.5), (3.25, 2.3, 1.2), 'furn', '#2a2c30', art='tv')
    F.box('tvCable', (3.6, 1.75, 0.0), (3.62, 1.79, 0.5), 'climb', CLIMB, climb=True, art='tvcable')
    F.box('shelf', (5.0, 3.25, 0.0), (6.6, 3.6, 2.0), 'furn', FURN, art='bookshelf')
    F.box('fTable', (5.0, 1.2, 0.72), (6.6, 2.4, 0.75), 'top', TOP, art='ftable')                     # the birthday table
    for (lx, ly) in ((5.03, 1.23), (6.53, 1.23), (5.03, 2.33), (6.53, 2.33)):
        F.box('fLeg', (lx, ly, 0.0), (lx + 0.04, ly + 0.04, 0.72), 'furn', FURN, art='ftable')
    F.box('fCloth', (5.0, 1.18, 0.0), (6.6, 1.2, 0.75), 'climb', CLIMB, climb=True, art='fcloth')      # the festive tablecloth, down to the floor
    F.box('lSill', (4.5, 0.0, 0.85), (5.6, 0.25, 0.88), 'top', TOP, art='lsill')
    F.box('lCurt', (4.20, 0.13, 0.0), (4.50, 0.155, 2.45), 'climb', CLIMB, climb=True, tag='proxy', art='lcurt')     # (as the kitchen's: beside the window)
    F.box('lRod', (4.1, 0.125, 2.433), (7.0, 0.159, 2.467), 'climb', CLIMB, climb=True, art='lrod')
    F.beam('garland1', (6.4, 3.27, 2.0), (6.2, 2.39, 0.75), 0.03, 0.01, 'climb', CLIMB, art='garland1')  # the garland: shelf top -> table
    F.beam('garland2', (5.8, 0.142, 2.467), (5.8, 1.21, 0.75), 0.03, 0.01, 'climb', CLIMB, art='garland2') # and rod -> table
    F.box('sofaBase', (7.5, 0.8, 0.12), (8.42, 2.9, 0.45), 'furn', FURN2, art='sofa')
    F.box('sofaBack', (8.2, 0.8, 0.45), (8.42, 2.9, 0.85), 'furn', FURN2, art='sofa')
    for (lx, ly) in ((7.52, 0.82), (8.36, 0.82), (7.52, 2.84), (8.36, 2.84)):
        F.box('sofaLeg', (lx, ly, 0.0), (lx + 0.04, ly + 0.04, 0.12), 'furn', FURN, art='sofa')
    F.box('blanket', (7.48, 1.5, 0.0), (7.5, 2.0, 0.45), 'climb', CLIMB, climb=True, art='blanket')
    F.cover.append(dict(min=[7.5, 0.8, 0.0], max=[8.42, 2.9, 0.12], name='под диваном'))
    # the cable channel: from the vent block's top hole along the corridor, through the wall, along the living room to the shelf
    F.box('cabC', (0.6, 3.72, 2.42), (3.64, 3.76, 2.44), 'climb', CLIMB, climb=True, art='cabc')
    F.box('cabThru', (3.56, 3.56, 2.42), (3.64, 3.76, 2.44), 'climb', CLIMB, climb=True, art='cabl')
    F.box('cabL', (3.56, 3.56, 2.42), (5.04, 3.6, 2.44), 'climb', CLIMB, climb=True, art='cabl')
    F.box('cabDrop', (5.0, 3.56, 2.0), (5.04, 3.6, 2.44), 'climb', CLIMB, climb=True, art='cabl')
    F.box('cabFloor', (2.0, 3.72, 0.0), (2.02, 3.76, 2.44), 'climb', CLIMB, climb=True, art='cabrouter')  # the router cable down to the corridor floor
    F.box('ductS', (0.62, 3.42, 2.28), (0.82, 3.44, 2.38), 'shell_in', SHELL_IN, climb=True)
    F.box('ductN', (0.62, 5.32, 2.28), (0.82, 5.34, 2.38), 'shell_in', SHELL_IN, climb=True)

    # ---- bedroom
    F.box('bed', (6.4, 4.2, 0.25), (8.42, 5.8, 0.55), 'furn', FURN2, art='bed')
    for (lx, ly) in ((6.42, 4.22), (8.36, 4.22), (6.42, 5.74), (8.36, 5.74)):
        F.box('bedLeg', (lx, ly, 0.0), (lx + 0.04, ly + 0.04, 0.25), 'furn', FURN, art='bed')
    F.box('duvet', (6.38, 4.3, 0.0), (6.4, 5.7, 0.55), 'climb', CLIMB, climb=True, art='duvet')       # the duvet slipped down to the floor
    F.box('headboard', (8.3, 4.2, 0.55), (8.42, 5.8, 1.1), 'climb', CLIMB, climb=True, art='bed')   # padded headboard
    F.cover.append(dict(min=[6.4, 4.2, 0.0], max=[8.42, 5.8, 0.25], name='под кроватью'))
    F.box('wardrobe', (4.6, 6.3, 0.0), (5.8, 6.9, 2.2), 'furn', FURN, art='wardrobe')
    F.box('toybox', (5.72, 3.9, 0.0), (6.32, 4.35, 0.4), 'furn', '#9a8fb0', art='toybox')   # (2.12: it stood in the bedroom's doorway)
    for i, h in enumerate((0.13, 0.26, 0.4)):                                            # the kid's blocks, a staircase up to the toy box
        F.box('block', (5.0, 3.95 + 0.1 * i, 0.0), (5.1, 4.05 + 0.1 * i, h), 'climb', CLIMB, climb=True, art='blocks')
    F.box('bear', (7.0, 6.3, 0.0), (7.3, 6.6, 0.3), 'climb', CLIMB, climb=True, art='bear')          # a plush bear
    F.zone('soft', (6.4, 4.2, 0.55), (8.3, 5.8, 0.7), 'мягкое: на одеяле не слышно шагов (пока только в данных)')
    F.box('skirtB', (4.6, 3.72, 0.05), (8.42, 3.74, 0.08), 'furn', '#7b6a58', art='bskirt')            # the bedroom's skirting board

    # ---- bath
    F.box('washer', (0.0, 5.5, 0.0), (0.6, 6.1, 0.85), 'furn', '#dcdfe2', art='washer')
    F.box('hose', (0.6, 5.7, 0.0), (0.62, 5.74, 0.85), 'climb', CLIMB, climb=True, art='washer')
    # (the washbasin stands at the east wall: at the south wall, where the grey plan had it, it stood in the doorway)
    F.box('bSink', (1.41, 5.5, 0.0), (1.74, 6.0, 0.85), 'furn', '#dcdfe2', art='bsink')
    F.box('bTowel', (0.15, 5.12, 0.4), (0.45, 5.15, 2.0), 'climb', CLIMB, climb=True, art='btowel')    # a towel on a hook under the grille
    F.box('bTowelLow', (0.15, 5.15, 0.0), (0.45, 5.17, 0.42), 'climb', CLIMB, climb=True, art='btowel') # its end on the floor
    # (the tub's model holds the water in its own collision: at its true size the rim stands at 0.55, the grey boxes step aside)
    F.box('tubFloor', (0.0, 6.2, 0.0), (1.74, 6.9, 0.1), 'furn', '#e3e6e8', art='tub')
    F.box('tubS', (0.0, 6.2, 0.1), (1.74, 6.26, 0.55), 'furn', '#e3e6e8', art='tub')
    F.box('tubW', (0.0, 6.26, 0.1), (0.06, 6.9, 0.55), 'furn', '#e3e6e8', art='tub')
    F.box('tubE', (1.68, 6.26, 0.1), (1.74, 6.9, 0.55), 'furn', '#e3e6e8', art='tub')
    F.box('water', (0.06, 6.26, 0.38), (1.68, 6.9, 0.384), 'decal', WATER, collide=False, tag='fluid')   # (stands in for the real water: the tub basin below)
    F.box('mat', (0.6, 6.18, 0.0), (1.0, 6.2, 0.55), 'climb', CLIMB, climb=True, art='mat')        # the bath mat hung over the side
    F.zone('wet', (0.06, 6.26, 0.1), (1.68, 6.9, 0.42), 'вода в ванне')
    F.zone('steam', (0.0, 6.2, 0.55), (1.74, 6.9, 1.6), 'пар над ванной: тепло и влажно', temp=36, rate=3)
    F.zone('wet', (0.9, 5.7, 0.0), (1.6, 6.18, 0.03), 'лужа у ванны')
    F.box('puddle', (0.9, 5.7, 0.0), (1.6, 6.18, 0.005), 'decal', WATER, collide=False)

    # ---- wc
    F.box('toilet', (2.1, 6.3, 0.0), (2.6, 6.9, 0.42), 'furn', '#e3e6e8', art='toilet')
    F.box('tank', (2.1, 6.72, 0.42), (2.6, 6.9, 0.8), 'furn', '#e3e6e8', art='toilet')
    F.box('paperShelf', (1.86, 5.95, 0.70), (1.98, 6.15, 0.72), 'top', TOP, art='paper')
    F.box('paper', (1.98, 6.0, 0.0), (2.0, 6.1, 0.72), 'climb', CLIMB, climb=True, art='paper')       # the unrolled paper down to the floor

    # ---- hall (the shoe rack stands at the west wall: in front of the door, where the grey plan had it, the door could not open)
    F.box('shoeRack', (2.98, 5.35, 0.0), (3.3, 6.25, 0.58), 'furn', FURN, art='shoerack')
    F.box('boot', (3.3, 5.75, 0.0), (3.42, 6.05, 0.45), 'climb', CLIMB, climb=True, art='boot')       # a tall boot leans on the rack
    F.box('hatShelf', (4.2, 5.3, 1.75), (4.48, 6.4, 1.78), 'top', TOP, art='hatshelf')
    F.box('coat', (4.17, 5.45, 0.05), (4.2, 5.75, 1.78), 'climb', CLIMB, climb=True, art='coat')     # a long coat on the hook
    F.box('coat2', (4.17, 5.9, 0.6), (4.2, 6.2, 1.78), 'climb', CLIMB, climb=True, art='coat')       # a short jacket (does not reach the floor)

    # ---- loggia
    F.box('box1', (7.6, -1.4, 0.0), (8.1, -0.95, 0.4), 'climb', CLIMB, climb=True, art='gbox1')       # cardboard boxes, a staircase
    F.box('box2', (7.7, -1.4, 0.4), (8.1, -1.0, 0.8), 'climb', CLIMB, climb=True, art='gbox2')
    F.box('box3', (7.8, -1.4, 0.8), (8.2, -1.05, 1.2), 'climb', CLIMB, climb=True, art='gbox3')
    F.box('gShelf', (8.0, -1.4, 1.18), (8.42, -0.9, 1.2), 'top', TOP, art='gshelf')
    F.box('rackRail', (3.6, -0.62, 1.38), (5.2, -0.58, 1.42), 'climb', CLIMB, climb=True, art='grack')
    for lx in (3.6, 5.16):
        F.box('rackLeg', (lx, -0.62, 0.0), (lx + 0.04, -0.58, 1.38), 'furn', FURN, art='grack')
    F.box('sheet', (4.2, -0.6, 0.0), (4.8, -0.58, 1.42), 'climb', CLIMB, climb=True, tag='proxy', art='gsheet')      # the sheet drying on the rack, down to the floor
    F.box('sack', (6.7, -1.2, 0.0), (7.2, -0.7, 0.35), 'furn', '#8a7650', art='gsack')
    F.zone('cold', (0.0, -1.4, 0.0), (8.42, -0.3, CEIL), 'лоджия: холодно', temp=5, rate=2)
    F.zone('wet', (3.0, -1.4, 0.0), (3.6, -1.0, 0.03), 'лужа под форточкой')
    F.box('gPuddle', (3.0, -1.4, 0.0), (3.6, -1.0, 0.005), 'decal', WATER, collide=False)
    F.zone('wind', (3.0, -1.4, 1.0), (3.6, -0.8, CEIL), 'форточка: сквозняк (пока только в данных)')

    # ---- KAN-40: the game's own models instead of the grey boxes. Kitchen and living room: the kitchen's and the living room's
    #      sets, group by group (rows of the kitchen's table, the box they stand in there in uu -> the box of the flat in metres).
    G = F.group
    G('sink', [13, 14, 15, 16, 22, 23, 24, 25, 176, 177], (-4203, 3036, 0), (-2797, 4850, 1710), (0.84, 3.0, 0.0), (1.44, 3.6, 0.85))
    G('range', list(range(52, 65)) + [157], (-1491, 2880, 0), (-9, 5008, 1740), (1.44, 3.0, 0.0), (2.04, 3.6, 0.85))
    G('wcabn0', [27, 31, 35], (-7002, 4300, 3000), (-5748, 5000, 4406), (0.84, 3.28, 1.45), (1.44, 3.6, 2.15))
    G('wcabn1', [28, 32, 36], (-5752, 4300, 3000), (-4498, 5000, 4406), (1.44, 3.28, 1.45), (2.04, 3.6, 2.15))
    # the west run faces east: from its north end the cabinet, the drawers, the dishwasher; the worktop over them
    G('base1400', [0, 1, 2], (-7003, 3036, 0), (-5597, 4750, 1710), (0.0, 2.4, 0.0), (0.6, 3.0, 0.85), yaw=90)
    G('drawers', [3, 4, 5, 6], (-5603, 3036, 0), (-4197, 4750, 1710), (0.0, 1.8, 0.0), (0.6, 2.4, 0.85), yaw=90)
    G('dishwasher', [66, 67, 68, 69], (4, 3036, 0), (1296, 4750, 1710), (0.0, 1.2, 0.0), (0.6, 1.8, 0.85), yaw=90)
    F.fit('ktopw', 'SM_K_WorktopB', (0.0, 1.2, 0.81), (0.62, 3.0, 0.85), yaw=90)
    G('wcabw0', [29, 33, 37], (-4502, 4300, 3000), (-3248, 5000, 4406), (0.0, 2.4, 1.45), (0.33, 3.0, 2.15), yaw=90)
    G('wcabw1', [30, 34, 38], (-3252, 4300, 3000), (-1998, 5000, 4406), (0.0, 1.8, 1.45), (0.33, 2.4, 2.15), yaw=90)
    G('wcabw2', [39, 40, 41], (1009, 4300, 3000), (2491, 5000, 4406), (0.0, 1.2, 1.45), (0.33, 1.8, 2.15), yaw=90)
    G('toaster', [73, 74, 75, 76], (-6600, 3870, 1710), (-5880, 4500, 2150), (0.15, 2.5, 0.85), (0.41, 2.8, 1.035), yaw=90)
    G('microwave', [70, 71, 72], (1299, 3984, 1710), (2401, 4896, 2356), (0.04, 1.22, 0.85), (0.44, 1.68, 1.15), yaw=90)
    F.place('kettle', 'SM_K_Kettle', (0.21, 2.21, 0.85), yaw=20, scale=0.8)
    G('fridge', [42, 43, 44, 45], (2693, 3099, 0), (4707, 4771, 3705), (0.0, 0.45, 0.0), (0.62, 1.15, 1.85), yaw=90)
    G('ktable', [77], (-1704, -1792, 0), (2704, 792, 1406), (1.4, 1.0, 0.0), (2.4, 1.8, 0.75))
    G('kchair0', [78], (-456, -3206, 0), (456, -2218, 2109), (1.60, 0.53, 0.0), (2.04, 0.99, 1.0))
    G('kchair1', [79], (744, 718, 0), (1656, 1706, 2109), (1.60, 1.81, 0.0), (2.04, 2.27, 1.0))
    G('bin', [81, 82, 83], (5335, -2390, 0), (6665, -800, 1640), (2.52, 2.40, 0.0), (2.98, 2.78, 0.48), yaw=270)
    G('switch', [87, 88], (-7000, 1820, 2190), (-6950, 1980, 2420), (2.974, 3.158, 1.10), (3.0, 3.242, 1.221), yaw=180)
    G('kwin', [89], (-1650, -5150, 2200), (1650, -5026, 4309), (0.8, -0.2, 0.88), (1.8, -0.08, 2.4))
    G('ksill', [91], (-1650, -5005, 2120), (1650, -4815, 2196), (0.8, 0.0, 0.85), (1.8, 0.25, 0.88))
    G('kradiator', [299], (-692, -4995, -4), (692, -4767, 1402), (0.9, 0.02, 0.12), (1.7, 0.14, 0.70))
    F.place('klamp', 'SM_K_CeilingLamp', (1.5, 1.8, CEIL - 0.1316))
    # gadgets that have no model of their own in the table: the bare wire (in the kitchen: behind the fridge; here: in the corner
    # south of it, out of the west wall) and the desk fan on the west worktop
    G('wire', [], (3100, 4780, 0), (3650, 5000, 800), (0.0, 0.08, 0.0), (0.116, 0.37, 0.42), yaw=90)
    G('fan', [], (120, 3020, 1710), (880, 3780, 2500), (0.22, 1.78, 0.85), (0.50, 2.06, 1.141), yaw=90)
    # living room
    G('tvstand', [194, 195, 196, 198], (10395, -8996, 0), (15905, -7704, 1102), (3.12, 1.0, 0.0), (3.6, 2.6, 0.5), yaw=270)
    G('tv', [197], (11193, -8909, 1099), (15107, -8491, 3303), (3.14, 1.3, 0.5), (3.26, 2.3, 1.2), yaw=270)
    KR = kitchen_art()[0]
    G('bookshelf', sorted(k for k, r in KR.items() if r['n'].startswith('SM_L_Book') and 19100 <= r['loc'][0] <= 20250 and -7150 <= r['loc'][1] <= -1850),
      (19206, -7103, 0), (20194, -1897, 4655), (5.0, 3.25, 0.0), (6.6, 3.6, 2.0), yaw=90)
    G('ftable', [77], (-1704, -1792, 0), (2704, 792, 1406), (5.0, 1.2, 0.0), (6.6, 2.4, 0.75), index={'SM_K_Table': 1})
    G('sofa', list(range(178, 187)), (9776, -324, 0), (17224, 1424, 2109), (7.5, 0.8, 0.0), (8.42, 2.9, 0.85), yaw=270)
    G('lwin', [90], (16635, -9150, 2200), (19935, -9026, 4309), (4.5, -0.2, 0.88), (5.6, -0.08, 2.4))
    G('lsill', [93], (16635, -9005, 2120), (19935, -8815, 2196), (4.5, 0.0, 0.85), (5.6, 0.25, 0.88))
    F.fit('carpet', 'SM_L_Carpet', (4.2, 0.9, 0.0), (6.6, 2.7, 0.012))
    # grandma's armchair (no box in the grey plan: the corner south of the TV stand; it faces east, as in the kitchen's living room)
    G('armchair', [295], (8295, -6902, 0), (10005, -4698, 1900), (3.14, 0.10, 0.0), (3.72, 0.85, 0.75))
    F.place('llamp', 'SM_L_CeilingLamp', (5.77, 1.8, CEIL - 0.1316))
    F.climb_art = ['kradiator', 'bed', 'bear', 'sofa', 'carpet', 'armchair']     # what ants climb like the box it replaces; the rest is smooth furniture
    # ---- places kept for the sets that are being modelled (bedroom, bath, hall): a model with one of these names is fitted
    #      into the box by its own bounds as soon as the game has it; until then the grey boxes stand there.
    S = F.slot
    #      Names: those of Tools/blender/hero_flat.py (the sets hero_bedroom, hero_bath, hero_hall, branch code/ANT-flat-art).
    #      yaw turns the model's own axes (in the engine a model's front is its +Y): 180 = the front looks south, 270 = east,
    #      0 = north, 90 = west.
    #      (29.11: the last of them, the bear, is made: no place is kept any more)
    # ---- the bedroom, bath and hall sets (KAN-41) at their true size, every part on its point (docs/flat-art-list.md); doors,
    #      drawers, lids and the front door are movers. What is cloth and reaches the floor is a group of its own: the ants climb it.
    Hm = F.hero
    # bedroom: the bed's head at the east wall, a bedside table on each side of it, the wardrobe at the north wall (clear of the
    # window), the chest of drawers at the west wall between the door and the wardrobe; the toy box (the living room's set, with
    # its lid) at the south wall, 17 cm off it for the lid
    Hm('bed', 'SM_B_Bed', (8.42, 5.0), yaw=90, parts={'SM_B_Duvet': 'duvet'})
    Hm('nightstand0', 'SM_B_Nightstand', (8.42, 3.957), yaw=90)
    Hm('nightstand1', 'SM_B_Nightstand', (8.42, 6.08), yaw=90)
    Hm('wardrobe', 'SM_B_Wardrobe', (5.385, 6.9), yaw=180)
    Hm('dresser', 'SM_B_Dresser', (4.6, 5.255), yaw=270)
    # (KAN-41 pass 2) the kid's blocks, a staircase to the toy box; the bear on the floor by the window; the window sill on its
    # brackets; the skirting board of the south wall, 5 cm off the floor as its box was (the gap under it is the hatch «skirt»)
    Hm('blocks', 'SM_B_Blocks', (5.05, 3.95), yaw=0, by='origin')
    Hm('bear', 'SM_B_Bear', (7.15, 6.45), yaw=180, by='mid')
    Hm('bsill', 'SM_B_WindowSill', (6.6, 6.9), yaw=180, by='origin', z=0.82)
    for k in range(4):
        F.fit('bskirt', 'SM_L_Skirting', (4.6 + 0.955 * k, 3.72, 0.05), (4.6 + 0.955 * (k + 1), 3.737, 0.166), index=k)
    G('toybox', [602, 603, 604, 605], (8306, 520, 0), (9854, 1427, 780), (5.5, 3.886, 0.0), (5.5 + 1548 / UU, 3.886 + 907 / UU, 780 / UU), yaw=180)
    # bath: the tub along the north wall (its screen to the south, the mixer at the west end), the washing machine at the west
    # wall, the washbasin with the mirror cabinet over it at the east wall, the towel rail under the vent grille
    Hm('tub', 'SM_Bath_Tub', (0.87, 6.9), yaw=180, parts={'SM_Bath_Mat': 'mat'})
    Hm('washer', 'SM_Bath_Washer', (0.0, 5.8), yaw=270)
    Hm('bsink', 'SM_Bath_Sink', (1.74, 5.75), yaw=90)
    Hm('bcabinet', 'SM_Bath_Cabinet', (1.74, 5.75), yaw=90, by='origin')
    Hm('towelrail', 'SM_Bath_TowelRail', (0.3, 5.12), yaw=0, by='origin', parts={'SM_Bath_Towel': 'btowel'})
    # wc: the pan's axis on the middle of the door, the paper holder on the west wall
    Hm('toilet', 'SM_Bath_Toilet', (2.36, 6.6), yaw=180, by='origin')
    Hm('paper', 'SM_Bath_PaperHolder', (1.86, 6.05), yaw=270, by='origin')
    # hall: the front door in its opening in the north wall (it opens into the hall), the mat before it, the coat rack on the east
    # wall, the shoe rack (the living room's set) and the mirror on the west wall, clear of the door's swing
    Hm('frontdoor', 'SM_Hall_EntryDoor_Frame', (3.65, 6.9), yaw=180, by='origin')
    Hm('doormat', 'SM_Hall_DoorMat', (3.65, 6.62), yaw=0, by='mid')
    Hm('hatshelf', 'SM_Hall_CoatRack', (4.48, 5.85), yaw=90, by='origin', parts={'SM_Hall_Coat': 'coat', 'SM_Hall_Jacket': 'coat'})
    Hm('hmirror', 'SM_Hall_Mirror', (2.98, 6.56), yaw=270, by='origin')
    Hm('shoerack', 'SM_L_ShoeRack', (2.98, 5.8), yaw=270)
    Hm('boot', 'SM_Hall_Boot', (3.375, 5.9), yaw=0, by='origin')      # (pass 2) the tall boot leaning on the rack, its toe to the door
    F.climb_art += ['duvet', 'mat', 'btowel', 'paper', 'coat', 'washer', 'shoerack']
    F.climb_art += ['blocks', 'boot']                                  # (pass 2)
    # ---- KAN-41 pass 2 (29.11): the last grey boxes of the kitchen, the living room, the corridor and the loggia
    #      (Tools/blender/hero_flat_more.py: the sets hero_fkitchen, hero_fliving, hero_corridor, hero_loggia), each on its box's place.
    #      Cloth the game simulates (AntCloth) is the kitchen's own curtain panel and throw, the tablecloth and the sheet.
    RANGE = ((-1491, 2880, 0), (-9, 5008, 1740), (1.44, 3.0, 0.0), (2.04, 3.6, 0.85))
    G('towel', [163], *RANGE)                                          # the tea towel on the oven's handle, down to the floor (the kitchen's own row)
    Hm('kcord', 'SM_FK_KettleCord', (0.62, 2.22), yaw=270, by='origin')
    Hm('hoodcord', 'SM_FK_HoodCord', (2.05, 3.6), yaw=180, by='origin')
    Hm('kcloth', 'SM_FK_Oilcloth', (1.9, 1.0), yaw=180, by='origin')
    Hm('ksinktop', 'SM_FK_SinkWorktop', (1.14, 3.6), yaw=180, by='origin')
    def curtain(g, x, x0, x1, ztop):
        """a curtain panel (cloth) at x on the south wall, its pole from x0 to x1 with two brackets and six rings; ztop: the pole's axis"""
        F.fit(g + 'curt', 'SM_V3_CurtainPanel', (x - 0.147, 0.100, 0.018), (x + 0.147, 0.184, ztop - 0.017))
        F.fit(g + 'rod', 'SM_V3_CurtainRod', (x0, 0.125, ztop - 0.017), (x1, 0.159, ztop + 0.017))
        for bx in (x0 + 0.06, x1 - 0.06):
            F.place(g + 'rod', 'SM_V3_RodBracket', (bx, 0.0, ztop))
        for k in range(6):
            F.place(g + 'rod', 'SM_V3_CurtainRing', (x - 0.11 + 0.044 * k, 0.142, ztop))
    curtain('k', 0.66, 0.422, 2.778, 2.415)
    curtain('l', 4.35, 4.10, 7.00, 2.45)
    Hm('fcloth', 'SM_FL_Tablecloth', (5.8, 1.8), yaw=0, by='origin')
    Hm('garland1', 'SM_FL_GarlandA', (6.2, 2.39), yaw=0, by='origin')
    Hm('garland2', 'SM_FL_GarlandB', (5.8, 1.21), yaw=0, by='origin')
    # the throw over the front of the sofa's seat down to the floor: the kitchen's own row, with the sofa's mapping along its
    # depth and height, moved along the sofa to where its box hung (y 1.5..2.0)
    G('blanket', [488], (12138, -324, 0), (18094, 1424, 2109), (7.5, 0.8, 0.0), (8.42, 2.9, 0.85), yaw=270)
    Hm('tvcable', 'SM_FL_TVCable', (3.6, 1.77), yaw=270, by='origin')
    Hm('cabl', 'SM_FL_CableDuct', (3.56, 3.6), yaw=180, by='origin')
    Hm('cabc', 'SM_FC_CableDuct', (0.6, 3.72), yaw=0, by='origin')
    Hm('cabrouter', 'SM_FC_RouterCable', (2.01, 3.72), yaw=0, by='origin')
    Hm('gbox1', 'SM_G_Carton1', (7.85, -1.4), yaw=0, by='origin')
    Hm('gbox2', 'SM_G_Carton2', (7.9, -1.4), yaw=0, by='origin', z=0.4)
    Hm('gbox3', 'SM_G_Carton3', (8.0, -1.4), yaw=0, by='origin', z=0.8)
    Hm('gshelf', 'SM_G_Shelf', (8.42, -1.15), yaw=90, by='origin')
    Hm('grack', 'SM_G_DryRack', (4.4, -0.6), yaw=0, by='origin', parts={'SM_G_Sheet': 'gsheet'})
    Hm('gsack', 'SM_G_Sack', (6.95, -0.95), yaw=0, by='origin')
    Hm('thrk', 'SM_G_Threshold', (2.4, -0.15), yaw=0, by='origin')
    Hm('thrl', 'SM_G_Threshold', (6.4, -0.15), yaw=0, by='origin')
    F.climb_art += ['towel', 'kcord', 'hoodcord', 'kcloth', 'krod', 'lrod', 'fcloth', 'garland1', 'garland2', 'blanket', 'tvcable', 'cabl', 'cabc',
                    'cabrouter', 'gbox1', 'gbox2', 'gbox3', 'grack', 'gsack', 'thrk', 'thrl']
    F.ghost_art += ['kcurt', 'lcurt', 'gsheet']   # cloth, paper, the hoses behind the washer, the rack's slats
    flat_media(F)   # KAN-46: pictures and small screens (the frames, the phone, the remote are rows of the art table)
    flat_props(F, mesh_bbox)   # the small hero_props on the tables, sills, shelves and the free floor (Tools/levellab/flat_props.py)
    # ---- the pets (KAN-40): where the cat and the dog sleep, sit and sniff (do: 0 sleep, 1 eat or sniff, 2 sit; high: on furniture)
    F.pets = dict(
        cat=[dict(at=[7.95, 1.25, 0.45], do=0, time=55, high=1, yaw=180),     # asleep on the south end of the sofa
             dict(at=[7.95, 2.5, 0.45], do=2, time=25, high=1, yaw=180),      # the other end, watching the floor
             dict(at=[1.3, 0.125, 0.88], do=2, time=25, high=1, yaw=0),       # the kitchen window sill, lying along it
             dict(at=[3.38, 2.42, 0.5], do=2, time=18, high=1, yaw=0),        # on the TV stand, beside the TV
             dict(at=[4.6, 1.3, 0.0], do=2, time=12),                         # on the carpet
             dict(at=[5.8, 5.6, 0.0], do=0, time=30)],                        # a nap on the bedroom floor
        dog=[dict(at=[2.72, 1.4, 0.0], do=0, time=50),                        # asleep by the dining table
             dict(at=[2.35, 2.6, 0.0], do=1, time=8),                         # sniffing at the bin
             dict(at=[3.6, 6.1, 0.0], do=1, time=6),                          # the shoes in the hall
             dict(at=[7.2, 2.6, 0.0], do=2, time=12),                         # sitting by the sofa, begging
             dict(at=[7.2, 3.2, 0.0], do=0, time=45),                         # asleep in the corner of the living room
             dict(at=[0.95, 1.9, 0.0], do=1, time=7)])                        # licking the floor by the worktop
    # ---- the red clan (KAN-40): they come in at the west end of the loggia (no mound in a flat: a patch of soil on the floor)
    F.nest['rival'] = [0.4, -0.85, 0.0]
    F.box('rivalbed', (0.12, -1.13, 0.0), (0.68, -0.57, 0.02), 'decal', '#7a2e22', collide=False)
    # ---- water (the liquid simulation's basins; the order matters: the worktop with the sink, the floor, the tub)
    F.basin('worktop', (0.80, 2.90), (2.14, 3.62), 0.85, (1.14, 3.04), 70, 640, 20)
    F.basin('floor', (-0.02, -1.42), (8.44, 6.92), 0.0, (1.5, 2.3), 45, 40, 30)
    F.basin('tub', (-0.02, 6.08), (1.76, 6.92), 0.55, (0.87, 6.23), 70, 900, 20, fill=0.38)

    # ---- hatches: three shortcuts in the walls, shut at the start of a raid (pull with [E])
    F.hatch('vent', 'Решётка вентиляции в ванной', (0.19, 5.12, 1.99), (0.41, 5.14, 2.15), 2,
            [(0.3, 5.2, 2.0), (0.3, 5.05, 2.0)], 'вентблок -> ванная (высоко, под потолком)')
    F.hatch('riser', 'Люк стояка в ванной', (0.82, 5.15, 0.0), (0.84, 5.33, 0.09), 2,
            [(0.9, 5.24, 0.0), (0.72, 5.24, 0.0)], 'стояк: ванная -> короб над коридором -> под мойку на кухне')
    F.hatch('skirt', 'Плинтус между гостиной и спальней', (5.98, 3.58, 0.0), (6.42, 3.6, 0.07), 1,
            [(6.2, 3.5, 0.0), (6.2, 3.8, 0.0)], 'щель под плинтусом: гостиная <-> спальня')

    # ---- the Human: comes in at the front door, walks his round (door to door, both loops)
    F.human = dict(spawn=[3.7, 6.2], patrol=[
        [3.7, 6.0], [3.7, 4.36], [2.5, 4.36], [2.5, 3.2], [1.2, 2.2], [2.4, 0.6], [2.4, -0.85], [4.2, -0.85], [6.4, -0.85],
        [6.4, 0.6], [4.4, 1.8], [7.0, 3.0], [3.9, 3.1], [3.9, 4.36], [5.9, 4.95], [5.6, 5.9], [3.9, 4.36], [1.2, 4.36], [1.2, 5.9], [1.2, 4.36]])

    # ---- the route graph (metres; z of the surface)
    N = F.node
    N('nest', (0.3, 2.82, 0), 'Гнездо (кухня)')
    N('nest2', (0.75, 4.3, 0), 'Гнездо (коридор)')
    N('nestIn', (0.3, 3.4, 0), 'Вентблок, низ', hole=True)
    N('shaftUp', (0.3, 4.4, 2.0), 'Вентблок, верх', hole=True)
    N('ventTop', (0.5, 3.83, 2.44), 'Выход к кабель-каналу', hole=True)
    N('grille', (0.3, 5.14, 2.0), 'Решётка в ванной', hole=True)
    # kitchen
    N('kMid', (1.5, 2.3, 0), 'Кухня, середина')
    N('kTowel', (1.74, 2.9, 0), 'У плиты')
    N('kWork', (1.74, 3.25, 0.85), 'Столешница')
    N('kHood', (2.05, 3.5, 1.5), 'Шнур вытяжки')
    N('kCabTop', (1.5, 3.45, 2.15), 'Верх шкафчиков')
    N('kSink', (1.13, 2.9, 0), 'Перед мойкой')
    N('kSinkIn', (1.1, 3.35, 0), 'Под мойкой')
    N('kChaseBot', (0.72, 3.52, 0.02), 'Короб, низ', hole=True)
    N('kChaseTop', (0.72, 3.52, 2.3), 'Короб, верх', hole=True)
    N('kCableF', (0.7, 2.22, 0), 'Шнур чайника')
    N('kWorkW', (0.3, 2.0, 0.85), 'Столешница у окна')
    N('kTableF', (1.9, 0.9, 0), 'Под клеёнкой')
    N('kTable', (1.9, 1.4, 0.75), 'Обеденный стол')
    N('kCurtF', (0.9, 0.35, 0), 'Штора на кухне')
    N('kSill', (1.3, 0.15, 0.88), 'Подоконник кухни')
    N('kRod', (1.3, 0.14, 2.43), 'Карниз кухни')
    N('kDoorC', (2.5, 3.66, 0), 'Дверь кухни')
    N('kBal', (2.4, 0.3, 0), 'Балконная дверь кухни')
    # loggia
    N('gK', (2.4, -0.7, 0), 'Лоджия у кухни')
    N('gMid', (4.0, -1.0, 0), 'Лоджия, середина')
    N('gSheet', (4.5, -0.7, 0), 'Простыня')
    N('gRail', (4.5, -0.6, 1.42), 'Сушилка')
    N('gL', (6.4, -0.7, 0), 'Лоджия у гостиной')
    N('gBoxes', (7.5, -1.1, 0), 'Коробки')
    N('gShelf', (8.1, -1.2, 1.2), 'Полка на лоджии')
    # corridor
    N('cW', (1.2, 4.36, 0), 'Коридор, запад')
    N('cMid', (2.5, 4.36, 0), 'Коридор, середина')
    N('cCable', (2.01, 3.85, 0), 'Кабель роутера')
    N('cE', (3.9, 4.36, 0), 'Коридор, восток')
    N('cabMid', (2.0, 3.74, 2.44), 'Кабель-канал, коридор')
    N('cabHole', (3.6, 3.66, 2.44), 'Кабель-канал, сквозь стену', hole=True)
    N('cabL', (4.6, 3.58, 2.44), 'Кабель-канал, гостиная')
    # living
    N('lDoor', (3.9, 3.2, 0), 'Дверь гостиной')
    N('lMid', (4.6, 2.0, 0), 'Гостиная, середина')
    N('lTvF', (3.7, 1.77, 0), 'Кабель ТВ')
    N('lTv', (3.4, 1.8, 0.5), 'Тумба ТВ')
    N('lClothF', (5.8, 1.05, 0), 'Под скатертью')
    N('cake', (5.8, 1.8, 0.75), 'Праздничный стол')
    N('lShelfTop', (5.8, 3.42, 2.0), 'Верх стеллажа')
    N('lCurtF', (4.6, 0.4, 0), 'Штора в гостиной')
    N('lSill', (5.1, 0.15, 0.88), 'Подоконник гостиной')
    N('lRod', (5.8, 0.14, 2.48), 'Карниз гостиной')
    N('lBal', (6.4, 0.3, 0), 'Балконная дверь гостиной')
    N('lSofaF', (7.3, 1.75, 0), 'У дивана')
    N('lSofa', (7.9, 1.6, 0.45), 'Диван')
    N('lUnderSofa', (7.95, 2.3, 0), 'Под диваном')
    N('lSkirt', (6.2, 3.45, 0), 'Плинтус (гостиная)')
    # bedroom
    N('bDoor', (4.8, 4.4, 0), 'Дверь спальни')
    N('bMid', (5.8, 5.0, 0), 'Спальня, середина')
    N('bSkirt', (6.2, 3.85, 0), 'Плинтус (спальня)')
    N('bBlocks', (5.75, 4.0, 0), 'Кубики')
    N('bToy', (5.3, 4.1, 0.4), 'Ящик с игрушками')
    N('bDuvet', (6.3, 5.0, 0), 'Одеяло')
    N('bBed', (7.4, 5.0, 0.55), 'Кровать')
    N('bHead', (8.36, 5.0, 1.1), 'Изголовье')
    N('bUnder', (7.3, 4.6, 0), 'Под кроватью')
    N('bBear', (6.9, 6.45, 0), 'Мишка')
    # bath, wc, hall
    N('tDoor', (1.2, 5.3, 0), 'Дверь ванной')
    N('tMid', (1.2, 5.9, 0), 'Ванная, середина')
    N('tTowel', (0.3, 5.3, 0), 'Полотенце')
    N('tRiser', (0.92, 5.24, 0), 'Люк стояка')
    N('riserIn', (0.72, 5.24, 0), 'Стояк, низ', hole=True)
    N('riserTop', (0.72, 5.24, 2.3), 'Стояк, верх', hole=True)
    N('duct', (0.72, 4.4, 2.3), 'Короб над коридором', hole=True)
    N('tHose', (0.7, 5.72, 0), 'Шланг стиралки')
    N('tWasher', (0.3, 5.8, 0.85), 'Стиральная машина')
    N('tMat', (0.8, 6.1, 0), 'Коврик')
    N('tRim', (1.0, 6.23, 0.55), 'Край ванны')
    N('wDoor', (2.36, 5.3, 0), 'Дверь туалета')
    N('wMid', (2.36, 5.9, 0), 'Туалет')
    N('wPaper', (2.05, 6.05, 0), 'Рулон')
    N('wShelf', (1.92, 6.05, 0.72), 'Полочка с бумагой')
    N('hMid', (3.7, 5.7, 0), 'Прихожая')
    N('hBoot', (3.5, 5.9, 0), 'Сапог')
    N('hRack', (3.14, 5.8, 0.58), 'Обувница')
    N('hCoat', (4.1, 5.6, 0), 'Пальто')
    N('hShelf', (4.34, 5.6, 1.78), 'Полка для шапок')

    E = F.edge
    # the nest
    E('nest', 'nestIn', 'cover'); E('nest2', 'nestIn', 'cover'); E('nest', 'kMid', 'floor'); E('nest2', 'cW', 'floor')
    E('nestIn', 'shaftUp', 'wall'); E('shaftUp', 'ventTop', 'wall'); E('shaftUp', 'grille', 'wall', gate='vent')
    E('ventTop', 'cabMid', 'high')
    # kitchen floor and heights
    E('kMid', 'kTowel', 'floor'); F.chain(['kTowel', 'kWork', 'kHood', 'kCabTop'], 'climb')
    E('kMid', 'kSink', 'floor'); E('kSink', 'kSinkIn', 'cover'); E('kSinkIn', 'kChaseBot', 'cover')
    E('kChaseBot', 'kChaseTop', 'wall'); E('kChaseTop', 'duct', 'wall'); E('duct', 'riserTop', 'wall'); E('riserTop', 'riserIn', 'wall')
    E('riserIn', 'tRiser', 'wall', gate='riser')
    E('nest', 'kCableF', 'floor'); E('kCableF', 'kWorkW', 'climb'); E('kMid', 'kCableF', 'floor')
    E('kMid', 'kTableF', 'floor'); E('kTableF', 'kTable', 'climb')
    E('kMid', 'kCurtF', 'floor'); E('kCurtF', 'kSill', 'climb'); E('kSill', 'kRod', 'climb')
    E('kMid', 'kDoorC', 'floor'); E('kDoorC', 'cMid', 'floor'); E('kMid', 'kBal', 'floor'); E('kBal', 'gK', 'loggia')
    # loggia
    F.chain(['gK', 'gMid', 'gL'], 'loggia'); E('gMid', 'gSheet', 'loggia'); E('gSheet', 'gRail', 'climb')
    E('gL', 'gBoxes', 'loggia'); E('gBoxes', 'gShelf', 'climb'); E('gL', 'lBal', 'loggia')
    # corridor
    F.chain(['cW', 'cMid', 'cE'], 'floor'); E('cMid', 'cCable', 'floor'); E('cCable', 'cabMid', 'climb')
    E('cabMid', 'cabHole', 'high'); E('cabHole', 'cabL', 'high'); E('cabL', 'lShelfTop', 'high')
    E('cE', 'lDoor', 'floor'); E('cE', 'bDoor', 'floor'); E('cW', 'tDoor', 'floor'); E('cMid', 'wDoor', 'floor'); E('cE', 'hMid', 'floor')
    # living
    E('lDoor', 'lMid', 'floor'); E('lMid', 'lTvF', 'floor'); E('lTvF', 'lTv', 'climb')
    E('lMid', 'lClothF', 'floor'); E('lClothF', 'cake', 'climb')
    E('lShelfTop', 'cake', 'high')                                    # garland 1
    E('lMid', 'lCurtF', 'floor'); E('lCurtF', 'lSill', 'climb'); E('lSill', 'lRod', 'climb'); E('lRod', 'cake', 'high')   # garland 2
    E('lMid', 'lBal', 'floor'); E('lMid', 'lSofaF', 'floor'); E('lSofaF', 'lSofa', 'climb'); E('lSofaF', 'lUnderSofa', 'cover')
    E('lMid', 'lSkirt', 'floor'); E('lSkirt', 'bSkirt', 'wall', gate='skirt')
    # bedroom
    E('bDoor', 'bMid', 'floor'); E('bMid', 'bSkirt', 'floor'); E('bDoor', 'bBlocks', 'floor'); E('bBlocks', 'bToy', 'climb')
    E('bMid', 'bDuvet', 'floor'); E('bDuvet', 'bBed', 'climb'); E('bBed', 'bHead', 'climb'); E('bMid', 'bUnder', 'cover'); E('bMid', 'bBear', 'floor')
    # bath
    E('tDoor', 'tMid', 'floor'); E('tDoor', 'tRiser', 'floor'); E('tDoor', 'tTowel', 'floor'); E('tTowel', 'grille', 'climb')
    E('tMid', 'tHose', 'floor'); E('tHose', 'tWasher', 'climb'); E('tMid', 'tMat', 'floor'); E('tMat', 'tRim', 'climb')
    # wc, hall
    E('wDoor', 'wMid', 'floor'); E('wMid', 'wPaper', 'floor'); E('wPaper', 'wShelf', 'climb')
    E('hMid', 'hBoot', 'floor'); E('hBoot', 'hRack', 'climb'); E('hMid', 'hCoat', 'floor'); E('hCoat', 'hShelf', 'climb')

    # ---- food (surface points; tiers 0..3 by the gradient rule: the dear things deep or high). The same count and the same
    #      heavy pieces in every variant, so that the comparison is fair: 38 spots + 3 heavy + the cake.
    A = F.add_food
    A((0.9, 2.45, 0), 0, 'kMid', what='крошки у гнезда'); A((1.6, 2.6, 0), 0, 'kMid', what='крошки')
    A((1.9, 1.4, 0), 1, 'kTableF', what='под столом'); A((1.1, 3.35, 0), 1, 'kSinkIn', what='под мойкой')
    A((0.35, 2.8, 0.85), 1, 'kWork', what='у мойки'); A((2.0, 3.06, 0.85), 2, 'kWork', what='у плиты')
    A((1.65, 1.3, 0.75), 2, 'kTable', what='на столе'); A((1.05, 0.13, 0.88), 2, 'kSill', what='на подоконнике')
    A((1.2, 3.45, 2.15), 3, 'kCabTop', what='на шкафчиках'); A((0.3, 1.75, 0.85), 1, 'kWorkW', what='у окна на столешнице')
    A((1.7, 4.45, 0), 0, 'cMid', what='в коридоре'); A((3.3, 4.6, 0), 1, 'cE', what='в коридоре у прихожей')
    A((3.7, 5.55, 0), 1, 'hMid', what='в прихожей'); A((3.14, 5.8, 0.58), 2, 'hRack', what='на обувнице'); A((4.34, 5.9, 1.78), 3, 'hShelf', what='на полке для шапок')
    A((1.3, 5.95, 0), 1, 'tMid', what='в ванной'); A((0.3, 5.8, 0.85), 2, 'tWasher', what='на стиралке'); A((1.2, 6.23, 0.55), 2, 'tRim', what='на краю ванны')
    A((2.4, 5.8, 0), 1, 'wMid', what='в туалете'); A((1.92, 6.05, 0.72), 2, 'wShelf', what='на полочке')
    A((3.6, 3.15, 0), 1, 'lDoor', what='у двери гостиной'); A((4.7, 2.6, 0), 1, 'lMid', what='на ковре')
    A((7.95, 2.3, 0), 2, 'lUnderSofa', what='под диваном'); A((3.35, 2.2, 0.5), 2, 'lTv', what='на тумбе')
    A((5.1, 0.13, 0.88), 2, 'lSill', what='на подоконнике'); A((7.9, 1.3, 0.41), 2, 'lSofa', what='на диване')
    A((6.0, 3.42, 2.0), 3, 'lShelfTop', what='на стеллаже'); A((5.3, 1.5, 0.75), 2, 'cake', what='на праздничном столе')
    A((6.3, 2.1, 0.75), 3, 'cake', what='на праздничном столе')
    A((4.85, 4.55, 0), 1, 'bDoor', what='в спальне у двери'); A((5.3, 4.15, 0.45), 2, 'bToy', what='на ящике с игрушками')
    A((7.4, 5.3, 0.63), 2, 'bBed', what='на кровати'); A((8.36, 4.6, 1.1), 3, 'bHead', what='на изголовье')
    A((7.2, 5.0, 0), 2, 'bUnder', what='под кроватью'); A((7.15, 6.45, 0.3), 2, 'bBear', what='на мишке')
    A((2.9, -0.8, 0), 1, 'gK', what='на лоджии'); A((4.5, -0.6, 1.42), 2, 'gRail', what='на сушилке'); A((8.1, -1.2, 1.2), 3, 'gShelf', what='банки на полке')
    A((6.95, -0.95, 0.35), 3, 'gL', heavy=True, what='мешок картошки (тяжёлое)')
    A((1.9, 1.5, 0.75), 3, 'kTable', heavy=True, what='батон на столе (тяжёлое)')
    A((7.6, 4.9, 0.63), 3, 'bBed', heavy=True, what='бутерброд ребёнка (тяжёлое)')
    F.cake = dict(at=[5.8, 1.8, 0.75], node='cake', where='на праздничном столе в гостиной')
    return F

def variant_B():
    import types, variant_loft
    return variant_loft.make(types.SimpleNamespace(**globals()))      # v15.0 «Лофт»

VARIANTS = {'A': variant_A, 'B': variant_B}

# ---------------------------------------------------------------------------------------------------------- export

def export(F):
    xs = [r['rect'][0] for r in F.rooms] + [r['rect'][2] for r in F.rooms]
    ys = [r['rect'][1] for r in F.rooms] + [r['rect'][3] for r in F.rooms]
    return dict(id=F.vid, name=F.name, note=F.area_note, version=2, uu_per_m=UU, sprint_mps=round(SPRINT, 4),
                origin_uu=[60000.0, 0.0, 0.0], bounds=[min(xs), min(ys), max(xs), max(ys)], ceiling=getattr(F, 'ceil', CEIL),
                rooms=F.rooms, boxes=F.boxes, zones=F.zones, hatches=F.hatches, cover=F.cover, nest=F.nest,
                food=F.food, cake=F.cake, human=F.human, nodes=list(F.nodes.values()), edges=F.edges,
                art=F.art, movers=F.movers, homes=F.homes, slots=F.slots, climb_art=F.climb_art, ghost_art=F.ghost_art, pets=F.pets, water=dict(basins=F.basins), media=getattr(F, 'media', []), **(dict(entries=F.entries) if hasattr(F, 'entries') else {}))

# ---------------------------------------------------------------------------------------------------------- the check

def dijkstra(D, sources, open_gates, banned_rooms=(), kinds=None):
    adj = {n['id']: [] for n in D['nodes']}
    room = {n['id']: n['room'] for n in D['nodes']}
    for e in D['edges']:
        if e['gate'] and e['gate'] not in open_gates:
            continue
        if kinds is not None and e['kind'] not in kinds:
            continue
        if room[e['a']] in banned_rooms or room[e['b']] in banned_rooms:
            continue
        adj[e['a']].append((e['b'], e['run'], e))
        adj[e['b']].append((e['a'], e['run'], e))
    dist, prev = {}, {}
    pq = [(0.0, s) for s in sources]
    for s in sources:
        dist[s] = 0.0
    while pq:
        d, u = heapq.heappop(pq)
        if d > dist.get(u, 1e18):
            continue
        for v, w, e in adj[u]:
            if d + w < dist.get(v, 1e18):
                dist[v], prev[v] = d + w, (u, e)
                heapq.heappush(pq, (d + w, v))
    return dist, prev

def edge_disjoint_paths(D, sources, target, open_gates):
    """Max number of edge-disjoint routes nest -> cake (unit capacities, undirected): how many squads can go at once
    without sharing a single stretch."""
    cap = {}
    def add(a, b):
        cap[(a, b)] = cap.get((a, b), 0) + 1
        cap[(b, a)] = cap.get((b, a), 0) + 1
    for e in D['edges']:
        if not e['gate'] or e['gate'] in open_gates:
            add(e['a'], e['b'])
    S = '__src'
    for s in sources:
        cap[(S, s)] = 99
        cap.setdefault((s, S), 0)
    nbr = {}
    for (a, b) in cap:
        nbr.setdefault(a, set()).add(b)
    flow = 0
    while True:
        par = {S: None}
        q = [S]
        while q and target not in par:
            u = q.pop(0)
            for v in nbr.get(u, ()):
                if v not in par and cap.get((u, v), 0) > 0:
                    par[v] = u
                    q.append(v)
        if target not in par:
            return flow
        v = target
        while par[v] is not None:
            u = par[v]
            cap[(u, v)] -= 1
            cap[(v, u)] = cap.get((v, u), 0) + 1
            v = u
        flow += 1

def path_of(prev, t):
    out = []
    while t in prev:
        u, e = prev[t]
        out.append(e)
        t = u
    return list(reversed(out))

def food_time(D, dist, f):
    n = next(x for x in D['nodes'] if x['id'] == f['node'])
    if f['node'] not in dist:
        return None
    A, B = n['at'], f['at']
    return dist[f['node']] + (math.hypot(A[0] - B[0], A[1] - B[1]) + abs(A[2] - B[2]) * CLIMB_MUL) / SPRINT

def check(D):
    allg = {h['id'] for h in D['hatches']}
    src = ['nest', 'nest2']
    lines, res = [], dict(variant=D['id'], rooms={}, problems=[])
    lines.append('KAN-37 level lab check: variant %s «%s»' % (D['id'], D['name']))
    lines.append('rooms %d, boxes %d (climbable %d), zones %d, hatches %d, food %d (+cake), graph %d nodes / %d edges' % (
        len(D['rooms']), len(D['boxes']), sum(b['climb'] for b in D['boxes']), len(D['zones']), len(D['hatches']), len(D['food']), len(D['nodes']), len(D['edges'])))
    for label, gates in (('hatches shut', set()), ('hatches open', allg)):
        dist, prev = dijkstra(D, src, gates)
        lines.append('')
        lines.append('-- nest -> first food per room (%s), limit %.0f s' % (label, FIRST_FOOD_LIMIT))
        for r in D['rooms']:
            ts = [(food_time(D, dist, f), f) for f in D['food'] if f['room'] == r['id']]
            ts = [(t, f) for t, f in ts if t is not None]
            if not ts:
                lines.append('  %-9s no reachable food' % r['id'])
                res['problems'].append('%s: no reachable food (%s)' % (r['id'], label))
                continue
            t, f = min(ts, key=lambda x: x[0])
            ok = t <= FIRST_FOOD_LIMIT
            lines.append('  %-9s %5.1f s  %s  (%s, tier %d)' % (r['id'], t, 'ok' if ok else 'TOO FAR', f['what'], f['tier']))
            res['rooms'].setdefault(r['id'], {})[label] = round(t, 1)
            if not ok and label == 'hatches shut':
                res['problems'].append('%s: first food %.1f s' % (r['id'], t))
        bad = [f for f in D['food'] if food_time(D, dist, f) is None]
        lines.append('  unreachable food: %d %s' % (len(bad), ', '.join('%s (%s)' % (f['what'], f['room']) for f in bad)))
        res['unreachable_' + label.replace(' ', '_')] = [f['what'] for f in bad]
        if bad and label == 'hatches open':
            res['problems'].append('unreachable food with every hatch open: %d' % len(bad))
        # routes to the cake
        n_disj = edge_disjoint_paths(D, src, D['cake']['node'], gates)
        best = dist.get(D['cake']['node'])
        lines.append('-- the cake (%s): fastest %.1f s, edge-disjoint routes %d' % (D['cake']['where'], best if best is not None else -1, n_disj))
        res['cake_routes_' + label.replace(' ', '_')] = n_disj
        # floor: every edge floor/cover/loggia except the final climb onto the table
        cake = D['cake']['node']
        floor_ok = any(dijkstra(D, src, gates, kinds={'floor', 'cover', 'loggia'})[0].get(n) is not None for n in ('lClothF',))
        high_ok = False; wall_ok = False
        d2, p2 = dijkstra(D, src, gates, kinds={'floor', 'cover', 'loggia', 'climb', 'high', 'wall'})
        # high: a route that arrives at the cake by a 'high' edge (garland)
        for e in D['edges']:
            if e['kind'] == 'high' and cake in (e['a'], e['b']):
                other = e['b'] if e['a'] == cake else e['a']
                if other in d2:
                    high_ok = True
        # walls: a route that uses a wall edge on the way (the skirting gap from the bedroom, or the riser...)
        dw, pw = dijkstra(D, src, gates, banned_rooms=('corridor',))
        lines.append('   floor route: %s; high route: %s' % ('yes' if floor_ok else 'NO', 'yes' if high_ok else 'NO'))
        # every distinct way in: which first edge into the living room the fastest path uses, banning the others in turn
        ways = []
        entries = D.get('entries') or [('дверь из коридора', ('cE', 'lDoor')), ('лоджия', ('gL', 'lBal')), ('кабель-канал', ('cabHole', 'cabL')), ('плинтус из спальни', ('lSkirt', 'bSkirt'))]
        for name, (a, b) in entries:
            DD = dict(D); DD['edges'] = [e for e in D['edges'] if not any(set((e['a'], e['b'])) == set(pr) for nm, pr in entries if nm != name)]
            dd, _ = dijkstra(DD, src, gates)
            t = dd.get(cake)
            ways.append((name, t))
            lines.append('   via %-20s %s' % (name, ('%.1f s' % t) if t is not None else 'no way'))
        res['cake_ways_' + label.replace(' ', '_')] = {n: (round(t, 1) if t is not None else None) for n, t in ways}
        n_ways = sum(1 for n, t in ways if t is not None)
        if n_ways < 3:
            res['problems'].append('fewer than 3 ways to the cake (%s): %d' % (label, n_ways))
        # the Human stands in the corridor
        lines.append('-- the Human blocks the corridor (%s):' % label)
        reach = []
        for r in D['rooms']:
            if r['id'] == 'corridor':
                continue
            ok = any(food_time(D, dw, f) is not None for f in D['food'] if f['room'] == r['id'])
            reach.append((r['id'], ok))
        lines.append('   rooms still reachable: %s' % ', '.join('%s %s' % (r, 'yes' if ok else 'NO') for r, ok in reach))
        lines.append('   the cake: %s' % (('%.1f s' % dw[cake]) if cake in dw else 'NO WAY'))
        res['corridor_blocked_' + label.replace(' ', '_')] = dict(rooms={r: ok for r, ok in reach}, cake=round(dw[cake], 1) if cake in dw else None)
    lines.append('')
    lines.append('problems: %d %s' % (len(res['problems']), '; '.join(res['problems'])))
    return '\n'.join(lines), res

# ---------------------------------------------------------------------------------------------------------- the plan image

def hexc(s, a=255):
    s = s.lstrip('#')
    return (int(s[0:2], 16), int(s[2:4], 16), int(s[4:6], 16), a)

def render(D, path, check_text):
    from PIL import Image, ImageDraw, ImageFont
    S = 150                                   # px per metre
    x0, y0, x1, y1 = D['bounds']
    pad = 0.6
    W = int((x1 - x0 + 2 * pad) * S) + 560
    H = int((y1 - y0 + 2 * pad) * S) + 120
    img = Image.new('RGBA', (W, H), (250, 249, 246, 255))
    dr = ImageDraw.Draw(img, 'RGBA')
    def font(sz):
        for f in ('C:/Windows/Fonts/segoeui.ttf', 'C:/Windows/Fonts/arial.ttf', 'DejaVuSans.ttf'):
            try:
                return ImageFont.truetype(f, sz)
            except Exception:
                pass
        return ImageFont.load_default()
    f10, f12, f14, f18, f24 = font(13), font(15), font(17), font(22), font(30)
    def P(x, y):
        return ((x - x0 + pad) * S, (y1 + pad - y) * S + 60)
    def rect(mn, mx, fill, outline=None, w=1):
        a, b = P(mn[0], mx[1]), P(mx[0], mn[1])
        dr.rectangle([a, b], fill=fill, outline=outline, width=w)
    dr.text((20, 14), 'Вариант %s «%s» — %s' % (D['id'], D['name'], D['note']), fill=(30, 30, 30), font=f18)
    # rooms
    for r in D['rooms']:
        rx0, ry0, rx1, ry1 = r['rect']
        col = next((b['col'] for b in D['boxes'] if b['id'].startswith('floor_' + r['id'] + '#')), '#dddddd')
        rect((rx0, ry0), (rx1, ry1), hexc(col, 255))
    # boxes, low to high (what is higher is drawn later); walls dark
    def zmax(b):
        return b['c'][2] + b['s'][2] / 2
    order = sorted([b for b in D['boxes'] if b['kind'] not in ('decal', 'floor', 'ceiling')], key=lambda b: (b['kind'] == 'climb', zmax(b)))
    for b in order:
        c, s = b['c'], b['s']
        if 'r' in b:
            yaw = math.radians(b['r'][1]); pitch = math.radians(b['r'][0])
            L = s[0] * math.cos(pitch) / 2
            ax, ay = c[0] - math.cos(yaw) * L, c[1] - math.sin(yaw) * L
            bx, by = c[0] + math.cos(yaw) * L, c[1] + math.sin(yaw) * L
            dr.line([P(ax, ay), P(bx, by)], fill=hexc(b['col']), width=4)
            continue
        mn = (c[0] - s[0] / 2, c[1] - s[1] / 2); mx = (c[0] + s[0] / 2, c[1] + s[1] / 2)
        if b['kind'] == 'wall':
            rect(mn, mx, (70, 68, 64, 255))
        elif b['kind'] in ('shell',):
            rect(mn, mx, (90, 100, 110, 200))
        elif b['kind'] == 'shell_in':
            rect(mn, mx, (60, 55, 50, 160))
        elif b['kind'] == 'glass':
            rect(mn, mx, (120, 190, 230, 255))
        elif b['kind'] == 'climb':
            rect(mn, mx, hexc(b['col'], 235), outline=(150, 80, 10, 255))
        else:
            shade = int(max(60, 200 - zmax(b) * 55))
            rect(mn, mx, (shade, shade + 4, shade + 10, 220), outline=(50, 50, 55, 255))
    for b in D['boxes']:
        if b['kind'] == 'decal' and not b['id'].startswith('floor_'):
            c, s = b['c'], b['s']
            rect((c[0] - s[0] / 2, c[1] - s[1] / 2), (c[0] + s[0] / 2, c[1] + s[1] / 2), hexc(b['col'], 200))
    # zones
    zc = {'hot': (220, 60, 40), 'cold': (60, 140, 230), 'wet': (40, 110, 220), 'steam': (200, 120, 200), 'wind': (120, 200, 200), 'soft': (230, 160, 200), 'sticky': (180, 120, 30)}
    for z in D['zones']:
        c = zc.get(z['kind'], (128, 128, 128))
        a, bb = P(z['min'][0], z['max'][1]), P(z['max'][0], z['min'][1])
        dr.rectangle([a, bb], outline=c + (255,), width=2)
        if z['kind'] != 'cold' or (z['max'][0] - z['min'][0]) < 2:
            dr.text((a[0] + 3, a[1] + 2), z['kind'], fill=c + (255,), font=f10)
    # hatches
    for h in D['hatches']:
        mn = (h['c'][0] - h['s'][0] / 2 - 0.03, h['c'][1] - h['s'][1] / 2 - 0.03); mx = (h['c'][0] + h['s'][0] / 2 + 0.03, h['c'][1] + h['s'][1] / 2 + 0.03)
        rect(mn, mx, (220, 30, 30, 255))
        p = P(h['c'][0], h['c'][1])
        dr.text((p[0] + 8, p[1] - 22), 'люк «%s» (%d)' % (h['id'], h['cls']), fill=(200, 20, 20), font=f12)
    # the graph
    nodes = {n['id']: n for n in D['nodes']}
    ec = {'floor': (90, 90, 90, 150), 'cover': (60, 140, 60, 200), 'loggia': (60, 120, 160, 200), 'climb': (230, 130, 20, 230), 'high': (210, 40, 160, 230), 'wall': (40, 40, 200, 230)}
    for e in D['edges']:
        a, b = nodes[e['a']]['at'], nodes[e['b']]['at']
        dr.line([P(a[0], a[1]), P(b[0], b[1])], fill=ec[e['kind']], width=3 if e['kind'] in ('wall', 'high') else 2)
    for n in D['nodes']:
        p = P(n['at'][0], n['at'][1])
        r = 4
        dr.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=(30, 30, 30, 255) if not n['hole'] else (40, 40, 200, 255))
    # food, cake, nest, the Human
    tc = [(250, 230, 120), (240, 180, 60), (230, 110, 40), (200, 40, 40)]
    for f in D['food']:
        p = P(f['at'][0], f['at'][1])
        r = 9 if f['heavy'] else 6
        dr.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=tc[f['tier']] + (255,), outline=(60, 30, 0, 255), width=2 if f['heavy'] else 1)
    p = P(D['cake']['at'][0], D['cake']['at'][1])
    dr.rectangle([p[0] - 16, p[1] - 11, p[0] + 16, p[1] + 11], fill=(255, 150, 200, 255), outline=(150, 30, 90, 255), width=3)
    dr.text((p[0] - 18, p[1] + 13), 'ТОРТ', fill=(150, 30, 90), font=f14)
    for k, lab in (('main', 'ГНЕЗДО'), ('second', 'гнездо-2')):
        q = D['nest'][k]
        p = P(q[0], q[1])
        rr = D['nest']['radius'] * S
        dr.ellipse([p[0] - rr, p[1] - rr, p[0] + rr, p[1] + rr], outline=(107, 74, 43, 255), width=3)
        dr.text((p[0] + rr + 2, p[1] - 9), lab, fill=(107, 74, 43), font=f14)
    pts = [P(x, y) for x, y in D['human']['patrol']]
    dr.line(pts + [pts[0]], fill=(200, 30, 30, 110), width=2)
    for q in pts:
        dr.rectangle([q[0] - 3, q[1] - 3, q[0] + 3, q[1] + 3], fill=(200, 30, 30, 200))
    p = P(*D['human']['spawn'])
    dr.text((p[0] - 30, p[1] + 6), 'Человек', fill=(200, 30, 30), font=f14)
    # room labels
    for r in D['rooms']:
        rx0, ry0, rx1, ry1 = r['rect']
        p = P(rx0, ry1)
        dr.text((p[0] + 6, p[1] + 4), '%s %.1f м²' % (r['name'], r['area']), fill=(20, 20, 20), font=f18)
    # scale bar
    a = P(x0, y0 - 0.45); b = P(x0 + 1.0, y0 - 0.45)
    dr.line([a, b], fill=(0, 0, 0), width=4)
    dr.text((a[0], a[1] + 4), '1 м = 1900 uu (муравей 8 мм)', fill=(0, 0, 0), font=f12)
    # legend and the check
    LX = int((x1 - x0 + 2 * pad) * S) + 20
    y = 70
    leg = [('стена (не лезут)', (70, 68, 64)), ('мебель (не лезут), темнее = выше', (120, 124, 130)), ('по чему лезут: ткань, провода, кубики', (232, 144, 42)),
           ('вентблок / стояк / короб', (90, 100, 110)), ('люк в стене (закрыт в начале)', (220, 30, 30)), ('стекло', (120, 190, 230)),
           ('граф: пол', (90, 90, 90)), ('граф: укрытие', (60, 140, 60)), ('граф: лоджия', (60, 120, 160)), ('граф: подъём', (230, 130, 20)),
           ('граф: верх (кабели, гирлянды)', (210, 40, 160)), ('граф: внутри стен', (40, 40, 200)), ('маршрут Человека', (200, 30, 30)),
           ('еда: ярус 0..3 (круг побольше — тяжёлая)', (230, 110, 40))]
    for t, c in leg:
        dr.rectangle([LX, y, LX + 22, y + 14], fill=c + (255,))
        dr.text((LX + 30, y - 3), t, fill=(20, 20, 20), font=f12)
        y += 22
    y += 10
    for ln in check_text.split('\n'):
        dr.text((LX, y), ln[:78], fill=(20, 20, 20), font=f10)
        y += 16
        if y > H - 20:
            break
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.convert('RGB').save(path)

# ---------------------------------------------------------------------------------------------------------- the .inl

def write_inl():
    lab = os.path.join(ROOT, 'docs', 'level', 'lab')
    files = sorted(f for f in os.listdir(lab) if f.startswith('lab_') and f.endswith('.json'))
    out = ['// Generated by Tools/levellab/build_lab.py from docs/level/lab/lab_*.json. Do not edit by hand.',
           '// Each variant: its letter and its JSON (UTF-8 bytes); AntLab.cpp parses it at run time.', '']
    entries = []
    for f in files:
        vid = f[4:-5]
        data = open(os.path.join(lab, f), 'rb').read()
        name = 'GAntLabJson_%s' % vid
        out.append('static const uint8 %s[] = {' % name)
        for i in range(0, len(data), 40):
            out.append('\t' + ','.join(str(b) for b in data[i:i + 40]) + ',')
        out.append('};')
        entries.append('\t{ TEXT("%s"), %s, sizeof(%s) },' % (vid, name, name))
    out.append('struct FAntLabEmbedded { const TCHAR* Id; const uint8* Data; int32 Size; };')
    out.append('static const FAntLabEmbedded GAntLabEmbedded[] = {')
    out += entries
    out.append('};')
    path = os.path.join(ROOT, 'Source', 'AntKitchen', 'AntLabData.inl')
    with open(path, 'w', encoding='utf-8-sig', newline='\r\n') as fh:
        fh.write('\n'.join(out) + '\n')
    return path, files

def main():
    want = [a.upper() for a in sys.argv[1:]] or sorted(VARIANTS)
    for vid in want:
        F = VARIANTS[vid]()
        D = export(F)
        jpath = os.path.join(ROOT, 'docs', 'level', 'lab', 'lab_%s.json' % vid)
        with open(jpath, 'w', encoding='utf-8', newline='\n') as fh:
            json.dump(D, fh, ensure_ascii=False, separators=(',', ':'))
        text, res = check(D)
        sdir = os.path.join(ROOT, 'Saved', 'levellab')
        os.makedirs(sdir, exist_ok=True)
        open(os.path.join(sdir, 'check_%s.txt' % vid), 'w', encoding='utf-8').write(text + '\n')
        json.dump(res, open(os.path.join(sdir, 'check_%s.json' % vid), 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
        render(D, os.path.join(sdir, 'plan_%s.png' % vid), text)
        print(text)
        print('-> %s (%d bytes), plan_%s.png' % (jpath, os.path.getsize(jpath), vid))
    path, files = write_inl()
    print('-> %s: %s' % (path, ', '.join(files)))
    # KAN-45: the finish (panels on the walls, skirting, doors) is made from this same layout: keep docs/level/lab/finish_<X>.json
    # and AntLabFinishData.inl in step with it (the game refuses a finish made for another set of boxes)
    import build_finish
    build_finish.main(want)

if __name__ == '__main__':
    main()
