# -*- coding: utf-8 -*-
"""KAN-45: the finish of a lab flat (walls, floors, ceilings, skirting, door frames and leaves, window frames, thresholds).

The grey boxes of Tools/levellab/build_lab.py stay what they are for the game (collision, climbing, routes): nothing of theirs
is changed here. This script reads the same layout and writes, beside the variant's own file:
  docs/level/lab/finish_<X>.json          the finish of the variant
  Source/AntKitchen/AntLabFinishData.inl  every finish_*.json as bytes (AntLabFinish.cpp parses it at run time)

What the file holds:
  looks    the materials: a texture set of ours (/Game/Map4/Textures/T_M4_<set>_{C,N,R}, made by Tools/blender/make_flat_finish.py
           and the kitchen's own sets of KAN-24), the size of one repeat in metres, tint, gloss, the ant-scale detail normal, the
           matter tag (tile, wood, wallpaper, stone...) and the footstep.
  finish   per room THREE sets: which look every class of surface wears (wall, dado, apron, floor, ceiling, trim, door ...).
           Set 1 is the default; -AntLabFinish=N picks a set for the whole flat; AntLabFinish::SetRoomChoice() (the entry for a
           seeded shuffle) picks per room.
  panels   the skin of the structure: one flat panel per visible face of every wall / shell / floor / ceiling box, cut where
           another box covers it, split by room and by the zones (the kitchen's apron, the dado of the wc). The game hides the
           structural boxes (they keep their collision and their shadow) and draws these instead, each in its room's look.
  trims    the modelled pieces (/Game/Map4/Props/SM_Fin_*, Tools/map4/blender_flat_finish.py): skirting runs, door frames and
           leaves (standing open), the bedroom window, the loggia glazing, thresholds.
  paint    grey boxes that are part of the finish already (the bedroom's skirting bar and sill, the balcony thresholds): they
           wear a look of their room.

Run:  python Tools/levellab/build_finish.py [A]     (build_lab.py runs it too, so the two files never drift apart)
"""
import json, math, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_lab as L

ROOT, UU, CEIL = L.ROOT, L.UU, L.CEIL
EPS = 1e-5
STRUCT = ('wall', 'shell', 'floor', 'ceiling')      # hidden and skinned
COVER = STRUCT + ('shell_in',)                      # what hides a face it lies against
KEEP = ('doorBack',)                                # structural boxes that stay as they are (the dark recess behind the front door)
CLASSES = ['wall', 'dado', 'apron', 'floor', 'ceiling', 'reveal', 'out', 'raw', 'gap', 'trim', 'door', 'sill', 'thresh', 'glass', 'metal']

# ---------------------------------------------------------------------------------------------------------- looks
# set: T_M4_<set>; tile: metres per repeat; w: 1 = laid upright on walls (M_M4_W); mat: AntMat_<id>; step: Surf_<..> or '';
# det / ds / dk: the ant-scale detail normal (set, uu per repeat, strength); rm / ra: roughness x and +; ns: normal strength.
def look(set_, tile, mat, w=0, det='Detail', ds=45.0, dk=0.14, rm=1.0, ra=0.0, ns=1.0, tint=(1, 1, 1), dust=0.0, grime=0.0, step='', metal=0.0):
    return dict(set=set_, tile=tile, mat=mat, w=w, det=det, ds=ds, dk=dk, rm=rm, ra=ra, ns=ns, tint=list(tint), dust=dust, grime=grime, step=step, metal=metal)

def wp(set_):
    return look(set_, 0.64, 'wallpaper', w=1, det='FfDWall', ds=50.0, dk=0.30, grime=0.25)

def wtile(set_, tile, **k):
    return look(set_, tile, 'tile', w=1, det='FfDGlaze', ds=60.0, dk=0.10, grime=0.15, **k)

def ftile(set_, tile, **k):
    return look(set_, tile, 'tile', det='FfDGlaze', ds=60.0, dk=0.12, dust=0.10, **k)

def wood(set_, tile, **k):
    k.setdefault('dk', 0.22)
    return look(set_, tile, 'wood', det='FfDWood', ds=60.0, dust=0.08, step='Surf_Wood', **k)

LOOKS = {
    'WpSprig': wp('FfWpSprig'), 'WpStripe': wp('FfWpStripe'), 'WpDamask': wp('FfWpDamask'), 'WpLinen': wp('FfWpLinen'),
    'WpFloral': wp('FfWpFloral'), 'WpDiamond': wp('FfWpDiamond'), 'WpDots': wp('FfWpDots'), 'WpLeaf': wp('FfWpLeaf'), 'WpGeo': wp('FfWpGeo'),
    'WallPaint': look('FfWallPaint', 0.5, 'stone', w=1, grime=0.25),
    'Whitewash': look('FfWhitewash', 0.8, 'stone'),
    'CeilPaint': look('FfWallPaint', 0.5, 'stone'),
    'CeilPanel': look('FfCeilPanel', 0.8, 'plastic', det='FfDGlaze', ds=60.0, dk=0.06),
    'TileSq10': wtile('FfTileSq10', 0.8), 'TileSubway': wtile('FfTileSubway', 0.6), 'TileMosaic': wtile('FfTileMosaic', 0.4),
    'TileRect': wtile('FfTileRect', 0.6), 'TileSq20': wtile('FfTileSq20', 0.8), 'TileBeige': wtile('FfTileBeige', 1.0),
    'FloorTile30': ftile('FfFloorTile30', 1.2), 'FloorChecker': ftile('FfFloorChecker', 0.8), 'FloorHex': ftile('FfFloorHex', 0.7),
    'FloorSq10': ftile('FfTileSq10', 0.8, ra=0.30),
    'Lam3Strip': wood('FfLam3Strip', 0.84), 'LamPlank': wood('FfLamPlank', 1.158), 'DeckPaint': wood('FfDeckPaint', 0.88),
    'Parquet': wood('Parquet', 0.895, dk=0.12),
    'LinoGeo': look('FfLinoGeo', 0.6, 'linoleum', det='FfDLino', ds=40.0, dk=0.20, dust=0.08),
    'LinoChip': look('FfLinoChip', 0.6, 'linoleum', det='FfDLino', ds=40.0, dk=0.20, dust=0.08),
    'Lining': look('FfLining', 0.72, 'wood', w=1, det='FfDWood', ds=60.0, dk=0.18, step='Surf_Wood'),
    'LiningCeil': look('FfLining', 0.72, 'wood', det='FfDWood', ds=60.0, dk=0.18, step='Surf_Wood'),
    'BrickPaint': look('FfBrickPaint', 0.75, 'stone', w=1, grime=0.3),
    'Plaster': look('Plaster', 0.37, 'stone', w=1, grime=0.3),
    'Concrete': look('Plaster', 0.37, 'stone', tint=(0.74, 0.77, 0.80)),
    'ConcreteRaw': look('Plaster', 0.37, 'stone', tint=(0.52, 0.54, 0.56), dust=0.3),
    # joinery: painted wood (the kitchen's own PaintWood set), oak and walnut veneer; laid upright
    'TrimWhite': look('Enamel', 0.32, 'wood', w=1, det='FfDWood', ds=60.0, dk=0.07, ra=0.16, ns=0.8, tint=(1.0, 0.985, 0.95), step='Surf_Wood'),
    'TrimOak': look('Walnut', 0.47, 'wood', w=1, det='FfDWood', ds=60.0, dk=0.18, tint=(1.55, 1.55, 1.36), step='Surf_Wood'),
    'TrimWalnut': look('Walnut', 0.47, 'wood', w=1, det='FfDWood', ds=60.0, dk=0.18, tint=(0.78, 0.68, 0.60), step='Surf_Wood'),
    'Pvc': look('Enamel', 0.32, 'plastic', w=1, det='FfDGlaze', ds=60.0, dk=0.04, ra=0.22, ns=0.5, tint=(1.0, 1.0, 1.0)),
    'ThreshAlu': look('Brushed2', 0.26, 'metal', det='FfDGlaze', ds=60.0, dk=0.05, rm=1.6, ra=0.12, tint=(0.80, 0.78, 0.74), step='Surf_Metal', metal=1.0),
    'Chrome': look('Brushed2', 0.26, 'metal', det='FfDGlaze', ds=60.0, dk=0.04, rm=0.5, tint=(1.1, 1.1, 1.12), step='Surf_Metal', metal=1.0),
    'Brass': look('Brushed2', 0.21, 'metal', det='FfDGlaze', ds=60.0, dk=0.04, rm=0.7, tint=(1.3, 0.93, 0.4), step='Surf_Metal', metal=1.0),
    'Glass': look('Enamel', 0.32, 'glass', det='FfDGlaze', ds=60.0, dk=0.03, rm=0.3, ns=0.2, tint=(0.62, 0.82, 0.88)),
}

def T(name, r, g, b):
    """a look with another tint"""
    return [name, [r, g, b]]

WHITE_J = dict(trim='TrimWhite', door='TrimWhite', sill='Pvc', thresh='TrimOak', metal='Chrome', glass='Glass')
OAK_J = dict(trim='TrimOak', door='TrimOak', sill='Pvc', thresh='TrimOak', metal='Brass', glass='Glass')
WALNUT_J = dict(trim='TrimWalnut', door='TrimWalnut', sill='Pvc', thresh='TrimWalnut', metal='Brass', glass='Glass')
ALU = dict(thresh='ThreshAlu')

def S(*js, **k):
    d = {}
    for j in js:
        d.update(j)
    d.update(k)
    return d

# room -> three sets. '*' = what belongs to no room (reveals of openings, the outside, the shafts, the floor under a doorway).
FINISH = {
    'kitchen': [
        S(WHITE_J, wall='WpSprig', apron='TileSq10', floor='FloorTile30', ceiling='Whitewash'),
        S(WHITE_J, wall=T('WallPaint', 0.80, 0.87, 0.76), apron=T('TileSubway', 1.0, 0.97, 0.90), floor='LinoGeo', ceiling='Whitewash'),
        S(OAK_J, wall=T('WpStripe', 1.02, 1.0, 0.90), apron='TileMosaic', floor='FloorChecker', ceiling='CeilPaint'),
    ],
    'living': [
        S(WHITE_J, wall='WpDamask', floor='Lam3Strip', ceiling='Whitewash'),
        S(OAK_J, wall='WpLeaf', floor='Parquet', ceiling='Whitewash'),
        S(WALNUT_J, wall=T('WpLinen', 1.0, 0.98, 0.95), floor=T('LamPlank', 0.70, 0.58, 0.48), ceiling='CeilPaint'),
    ],
    'bedroom': [
        S(WHITE_J, wall='WpFloral', floor='LamPlank', ceiling='Whitewash'),
        S(WHITE_J, wall='WpDots', floor=T('Lam3Strip', 1.10, 1.08, 1.02), ceiling='Whitewash'),
        S(OAK_J, wall='WpDiamond', floor=T('LamPlank', 0.86, 0.84, 0.80), ceiling='CeilPaint'),
    ],
    'bath': [
        S(WHITE_J, ALU, wall=T('TileRect', 0.84, 0.93, 1.0), floor=T('FloorSq10', 0.60, 0.70, 0.80), ceiling='CeilPanel'),
        S(WHITE_J, ALU, wall='TileSq20', floor='FloorHex', ceiling='CeilPaint'),
        S(OAK_J, ALU, wall='TileBeige', floor=T('FloorTile30', 0.95, 0.90, 0.85), ceiling='CeilPanel'),
    ],
    'wc': [
        S(WHITE_J, ALU, dado='TileRect', wall=T('WallPaint', 0.82, 0.90, 0.95), floor=T('FloorSq10', 0.66, 0.72, 0.78), ceiling='Whitewash'),
        S(WHITE_J, ALU, dado=T('TileSq10', 0.84, 0.95, 0.86), wall=T('WallPaint', 1.0, 0.97, 0.88), floor='FloorHex', ceiling='Whitewash'),
        S(OAK_J, ALU, dado='TileBeige', wall='TileBeige', floor=T('FloorTile30', 0.95, 0.90, 0.85), ceiling='CeilPanel'),
    ],
    'hall': [
        S(WHITE_J, wall='WpStripe', floor='FloorTile30', ceiling='Whitewash'),
        S(OAK_J, wall=T('WpDiamond', 1.0, 0.97, 0.90), floor='LinoGeo', ceiling='Whitewash'),
        S(WALNUT_J, wall=T('WpLinen', 0.90, 0.95, 1.0), floor=T('FloorChecker', 0.90, 0.92, 0.95), ceiling='CeilPaint'),
    ],
    'corridor': [
        S(WHITE_J, wall='WpLinen', floor='LinoChip', ceiling='Whitewash'),
        S(OAK_J, wall='WpGeo', floor='LamPlank', ceiling='Whitewash'),
        S(WALNUT_J, wall=T('WpStripe', 0.92, 1.0, 0.94), floor=T('LinoGeo', 0.92, 0.96, 1.0), ceiling='CeilPaint'),
    ],
    'loggia': [
        S(WHITE_J, wall='Lining', floor=T('FloorTile30', 0.80, 0.82, 0.86), ceiling='LiningCeil', trim='Pvc', sill='Pvc'),
        S(WHITE_J, wall='BrickPaint', floor='DeckPaint', ceiling='Whitewash', trim='Pvc', sill='Pvc'),
        S(WHITE_J, wall=T('Plaster', 0.90, 1.0, 1.10), floor=T('LinoChip', 0.95, 0.97, 1.0), ceiling='CeilPanel', trim='Pvc', sill='Pvc'),
    ],
    '*': [
        S(WHITE_J, reveal='WallPaint', out='Concrete', raw='ConcreteRaw', gap='TrimOak'),
        S(OAK_J, reveal='WallPaint', out='Concrete', raw='ConcreteRaw', gap='TrimOak'),
        S(WALNUT_J, reveal='WallPaint', out='Concrete', raw='ConcreteRaw', gap='TrimWalnut'),
    ],
}

_BRICK = T('BrickPaint', 0.50, 0.300, 0.255)
_BRICKW = T('BrickPaint', 0.92, 0.91, 0.89)
_BRICKD = T('BrickPaint', 0.36, 0.37, 0.39)
def _loft(wall, floor, **k):
    """the loft: brick, one floor through the whole flat, dark steel joinery"""
    return S(WALNUT_J, wall=wall, floor=floor, ceiling='CeilPaint', trim=T('TrimWhite', 0.10, 0.10, 0.11), sill='TrimWalnut', **k)
_F1, _F2, _F3 = 'LamPlank', 'Parquet', T('LamPlank', 0.62, 0.50, 0.42)
# v15.0, variant B: its own finish of the rooms (the rest of FINISH stays variant A's)
FINISH_OF = {
    'B': {
        # (one tall room: brick and floor are the same in every set, or the game's draw per room paints one wall in two colours)
        'kitchen': [_loft(_BRICK, _F1, apron='TileSubway'), _loft(_BRICK, _F1, apron='TileSq10'), _loft(_BRICK, _F1, apron='TileMosaic')],
        'living': [_loft(_BRICK, _F1)] * 3,
        'bedroom': [_loft(_BRICK, _F1)] * 3,
        'hall': [_loft(T('WallPaint', 0.30, 0.38, 0.40), _F1), _loft(T('WallPaint', 0.80, 0.62, 0.30), _F1), _loft(T('WallPaint', 0.36, 0.42, 0.34), _F1)],
        'mezz': [_loft(_BRICK, _F1)] * 3,
    },
}

# zones of a room's walls that wear another class: (class, min, max) in metres
ZONES = {
    'A': {
        'kitchen': [('apron', (0.55, 3.38, 0.85), (2.10, 3.65, 1.45)),       # behind the sink and the range, round the pipe chase
                    ('apron', (-0.05, 1.20, 0.85), (0.10, 3.05, 1.45)),      # behind the west worktop
                    ('apron', (-0.05, 2.95, 0.85), (0.65, 3.45, 1.45))],     # the vent block's faces at the end of the worktop
        'wc': [('dado', (1.8, 5.0, 0.0), (2.9, 7.0, 1.5))],
    },
}
ZONES['B'] = dict(kitchen=ZONES['A']['kitchen'])
RAW_COVER = ('в вентблоке', 'в стояке')            # the shafts: bare concrete inside
SKIRT_ROOMS = ('kitchen', 'living', 'bedroom', 'hall', 'corridor')
SKIRT_T, SKIRT_H, ARCH_W = 0.016, 0.07, 0.066
# doors of variant A: wall box id, the opening along the wall (a0, a1), height, the wall's axis ('x': the wall runs along x),
# the position of its two faces, the frame's model, the leaf's model (None: an open archway), the rooms on the low / high side
DOORS = {
    'A': [
        dict(id='kitchen', axis='x', a=(2.1, 2.9), p=(3.6, 3.72), h=2.0, frame='SM_Fin_Frame80', leaf='SM_Fin_Leaf80', rooms=('kitchen', 'corridor'), into=('kitchen',)),
        dict(id='living', axis='x', a=(3.5, 4.3), p=(3.6, 3.72), h=2.0, frame='SM_Fin_Frame80', leaf='SM_Fin_Leaf80', rooms=('living', 'corridor'), into=('living',)),
        dict(id='bath', axis='x', a=(0.9, 1.5), p=(5.0, 5.12), h=2.0, frame='SM_Fin_Frame60', leaf='SM_Fin_Leaf60', rooms=('corridor', 'bath'), into=('bath', 'corridor')),
        dict(id='wc', axis='x', a=(2.06, 2.66), p=(5.0, 5.12), h=2.0, frame='SM_Fin_Frame60', leaf='SM_Fin_Leaf60', rooms=('corridor', 'wc'), into=('wc',)),
        dict(id='hall', axis='x', a=(3.1, 4.36), p=(5.0, 5.12), h=2.2, frame='SM_Fin_FrameArch', leaf=None, rooms=('corridor', 'hall'), into=()),
        dict(id='bedroom', axis='y', a=(4.0, 4.8), p=(4.48, 4.6), h=2.0, frame='SM_Fin_Frame80', leaf='SM_Fin_Leaf80', rooms=('corridor', 'bedroom'), into=('bedroom',)),
        dict(id='balK', axis='x', a=(2.0, 2.8), p=(-0.3, 0.0), h=2.1, frame='SM_Fin_FrameBalcony', leaf='SM_Fin_LeafBalcony', rooms=('loggia', 'kitchen'), into=('kitchen', 'loggia'), sill=False),
        dict(id='entry', axis='x', a=(3.08, 4.22), p=(6.9, 7.2), h=2.18, frame=None, leaf=None, rooms=('hall', ''), into=()),
        dict(id='balL', axis='x', a=(6.0, 6.8), p=(-0.3, 0.0), h=2.1, frame='SM_Fin_FrameBalcony', leaf='SM_Fin_LeafBalcony', rooms=('loggia', 'living'), into=('living', 'loggia'), sill=False),
    ],
}
DOORS['B'] = [
    dict(id='bath', axis='y', a=(4.2, 5.0), p=(2.6, 2.72), h=2.0, frame='SM_Fin_Frame80', leaf='SM_Fin_Leaf80', rooms=('bath', 'hall'), into=('bath', 'hall')),
    dict(id='entry', axis='x', a=(3.08, 4.22), p=(6.9, 7.2), h=2.18, frame=None, leaf=None, rooms=('hall', ''), into=()),
]
LEAF_T = 0.04

# ---------------------------------------------------------------------------------------------------------- geometry

def bmin(b):
    return [b['c'][i] - b['s'][i] / 2.0 for i in range(3)]

def bmax(b):
    return [b['c'][i] + b['s'][i] / 2.0 for i in range(3)]

def bname(b):
    return b['id'].split('#')[0]

def rect_minus(rects, cut):
    out = []
    for (a0, a1, b0, b1) in rects:
        c0, c1, d0, d1 = max(a0, cut[0]), min(a1, cut[1]), max(b0, cut[2]), min(b1, cut[3])
        if c1 - c0 <= EPS or d1 - d0 <= EPS:
            out.append((a0, a1, b0, b1))
            continue
        if c0 - a0 > EPS: out.append((a0, c0, b0, b1))
        if a1 - c1 > EPS: out.append((c1, a1, b0, b1))
        if d0 - b0 > EPS: out.append((c0, c1, b0, d0))
        if b1 - d1 > EPS: out.append((c0, c1, d1, b1))
    return out

def split_at(rects, k, values):
    """cut the rects at the given values of their first (k = 0) or second (k = 1) axis"""
    for val in sorted(set(values)):
        out = []
        for r in rects:
            lo, hi = r[2 * k], r[2 * k + 1]
            if lo + EPS < val < hi - EPS:
                a, b = list(r), list(r)
                a[2 * k + 1] = val
                b[2 * k] = val
                out += [tuple(a), tuple(b)]
            else:
                out.append(r)
        rects = out
    return rects

def room_strict(F, x, y):
    for r in F.rooms:
        x0, y0, x1, y1 = r['rect']
        if x0 + EPS < x < x1 - EPS and y0 + EPS < y < y1 - EPS:
            return r['id']
    return ''

def in_box(p, mn, mx, grow=0.0):
    return all(mn[i] - grow <= p[i] <= mx[i] + grow for i in range(3))

def merge(panels):
    """join panels of one plane, class and room that share a whole edge"""
    done = False
    while not done:
        done = True
        for i in range(len(panels)):
            a = panels[i]
            if a is None:
                continue
            for j in range(i + 1, len(panels)):
                b = panels[j]
                if b is None or a['key'] != b['key']:
                    continue
                ra, rb = a['r'], b['r']
                if abs(ra[2] - rb[2]) < EPS and abs(ra[3] - rb[3]) < EPS and (abs(ra[1] - rb[0]) < EPS or abs(rb[1] - ra[0]) < EPS):
                    a['r'] = (min(ra[0], rb[0]), max(ra[1], rb[1]), ra[2], ra[3])
                elif abs(ra[0] - rb[0]) < EPS and abs(ra[1] - rb[1]) < EPS and (abs(ra[3] - rb[2]) < EPS or abs(rb[3] - ra[2]) < EPS):
                    a['r'] = (ra[0], ra[1], min(ra[2], rb[2]), max(ra[3], rb[3]))
                else:
                    continue
                panels[j] = None
                done = False
    return [p for p in panels if p is not None]

def panels_of(F, vid):
    CEIL = getattr(F, 'ceil', L.CEIL)
    decks = getattr(F, 'decks', [])      # (v15.0: a mezzanine: its floor and the walls over it are a room of the finish)
    def on_deck(P):
        for d in decks:
            if P[2] > d['z'] and d['rect'][0] - 0.05 < P[0] < d['rect'][2] and d['rect'][1] - 0.05 < P[1] < d['rect'][3] + 0.05: return d['room']
        return ''
    boxes = [b for b in F.boxes if 'r' not in b]
    cover = [(bmin(b), bmax(b), b) for b in boxes if b['kind'] in COVER]
    xs = [r['rect'][0] for r in F.rooms] + [r['rect'][2] for r in F.rooms]
    ys = [r['rect'][1] for r in F.rooms] + [r['rect'][3] for r in F.rooms]
    foot = (min(xs), min(ys), max(xs), max(ys))
    raw = [(c['min'], c['max']) for c in F.cover if c['name'] in RAW_COVER]
    zones = ZONES.get(vid, {})
    out = []
    for b in boxes:
        if b['kind'] not in STRUCT or bname(b) in KEEP:
            continue
        mn, mx = bmin(b), bmax(b)
        for a in range(3):
            u, v = [i for i in range(3) if i != a]
            for sg in (1, -1):
                if b['kind'] in ('floor', 'ceiling') and (a != 2 or sg != (1 if b['kind'] == 'floor' else -1)):
                    continue        # a slab shows its top only, the ceiling its underside
                p = mx[a] if sg > 0 else mn[a]
                po = p + sg * 0.002
                rects = [(mn[u], mx[u], mn[v], mx[v])]
                for (omn, omx, o) in cover:
                    if o is b or not (omn[a] - 1e-6 <= po <= omx[a] + 1e-6):
                        continue
                    rects = rect_minus(rects, (omn[u], omx[u], omn[v], omx[v]))
                    if not rects:
                        break
                if not rects:
                    continue
                # cut by the rooms and the shafts
                cu = [r['rect'][0 if u == 0 else 1] for r in F.rooms] + [r['rect'][2 if u == 0 else 3] for r in F.rooms] if u < 2 else []
                cu += [z[0][u] for z in raw] + [z[1][u] for z in raw]
                cu += [c for d in decks for c in ((d['rect'][0], d['rect'][2]) if u == 0 else (d['rect'][1], d['rect'][3]))]
                rects = split_at(rects, 0, cu)
                if v == 2:
                    rects = split_at(rects, 1, [d['z'] for d in decks])
                if v < 2:
                    cv = [r['rect'][1] for r in F.rooms] + [r['rect'][3] for r in F.rooms] + [z[0][v] for z in raw] + [z[1][v] for z in raw]
                    rects = split_at(rects, 1, cv)
                for r in rects:
                    P = [0.0, 0.0, 0.0]
                    P[a], P[u], P[v] = p + sg * 0.02, (r[0] + r[1]) / 2.0, (r[2] + r[3]) / 2.0
                    is_raw = any(in_box(P, z[0], z[1], 0.001) for z in raw)
                    room = '' if is_raw else room_strict(F, P[0], P[1])
                    g = 0.305       # (the outer walls' thickness: the reveals of their windows are inside)
                    inside = foot[0] - g <= P[0] <= foot[2] + g and foot[1] - g <= P[1] <= foot[3] + g
                    if a == 2 and sg > 0:
                        cls = 'raw' if is_raw else ('floor' if room and p < 0.01 else ('gap' if inside and p < 0.01 else ('reveal' if inside else 'out')))
                    elif a == 2:
                        cls = 'raw' if is_raw else ('ceiling' if room and abs(p - CEIL) < 0.01 else ('reveal' if inside else 'out'))
                    else:
                        cls = 'raw' if is_raw else ('wall' if room else ('reveal' if inside and 0.0 <= P[2] <= CEIL else 'out'))
                    if cls == 'out' and a == 2:
                        continue
                    dk = on_deck(P) if not is_raw else ''
                    if dk and a == 2 and sg > 0 and any(abs(p - d['z']) < 1e-4 for d in decks): cls, room = 'floor', dk
                    elif dk and a != 2 and cls in ('wall', 'reveal') and P[2] > decks[0]['z']: cls, room = 'wall', dk      # (over a partition too)
                    if cls in ('reveal', 'out', 'raw', 'gap'):
                        room = '*'
                    parts = [(r, cls)]
                    if cls == 'wall':
                        for (zc, zmn, zmx) in zones.get(room, []):
                            if not (zmn[a] <= p <= zmx[a]):
                                continue
                            cut = (zmn[u], zmx[u], zmn[v], zmx[v])
                            nxt = []
                            for (rr, cc) in parts:
                                if cc != 'wall':
                                    nxt.append((rr, cc))
                                    continue
                                i0, i1, j0, j1 = max(rr[0], cut[0]), min(rr[1], cut[1]), max(rr[2], cut[2]), min(rr[3], cut[3])
                                if i1 - i0 <= EPS or j1 - j0 <= EPS:
                                    nxt.append((rr, cc))
                                    continue
                                nxt.append(((i0, i1, j0, j1), zc))
                                nxt += [(q, 'wall') for q in rect_minus([rr], cut)]
                            parts = nxt
                    for (rr, cc) in parts:
                        out.append(dict(key=(a, sg, round(p, 5), cc, room), r=rr, a=a, sg=sg, p=p, cls=cc, room=room))
    out = merge(out)
    return out

# ---------------------------------------------------------------------------------------------------------- trims

def skirting(F, vid, panels, doors):
    """runs along the foot of every wall panel of the rooms that have a skirting board"""
    runs = []
    for q in panels:
        if q['a'] == 2 or q['room'] not in SKIRT_ROOMS or q['cls'] not in ('wall', 'dado', 'apron') or q['r'][2] > 0.001:
            continue
        if q['r'][3] < SKIRT_H:       # a strip lower than the board (under a hatch, a gap)
            continue
        runs.append(dict(a=q['a'], sg=q['sg'], p=q['p'], h0=q['r'][0], h1=q['r'][1], room=q['room']))
    # join runs of one plane and room that touch
    runs.sort(key=lambda r: (r['a'], r['sg'], round(r['p'], 4), r['room'], r['h0']))
    joined = []
    for r in runs:
        j = joined[-1] if joined else None
        if j and (j['a'], j['sg'], j['room']) == (r['a'], r['sg'], r['room']) and abs(j['p'] - r['p']) < EPS and abs(j['h1'] - r['h0']) < 1e-4:
            j['h1'] = r['h1']
        else:
            joined.append(dict(r))
    # the bedroom's own skirting bar (the grey plan's: the gap under it is a shortcut) stands for the board on its wall
    bars = [(bmin(b), bmax(b)) for b in F.boxes if bname(b).startswith('skirt')]
    def at_door(run, h):
        """the run ends at the edge of a door opening: it stops short of the architrave"""
        for d in doors:
            wall_axis = 0 if d['axis'] == 'x' else 1       # the wall runs along this axis; its faces are planes of the other
            if run['a'] == wall_axis:
                continue
            if min(abs(run['p'] - d['p'][0]), abs(run['p'] - d['p'][1])) > 1e-3:
                continue
            if min(abs(h - d['a'][0]), abs(h - d['a'][1])) < 1e-3:
                return True
        return False
    out = []
    for r in joined:
        a, sg, p = r['a'], r['sg'], r['p']
        hax = 1 if a == 0 else 0
        mid = [0.0, 0.0, 0.03]
        mid[a], mid[hax] = p + sg * 0.01, (r['h0'] + r['h1']) / 2.0
        if any(in_box(mid, mn, mx, 0.02) for (mn, mx) in bars):
            continue
        h0, h1 = r['h0'], r['h1']
        # an outer corner (the run of the next wall starts where this one ends, behind this face): both grow by the thickness
        for end in (0, 1):
            h = h0 if end == 0 else h1
            if at_door(r, h):
                if end == 0: h0 += ARCH_W
                else: h1 -= ARCH_W
                continue
            for o in joined:
                if o['a'] == a or abs(o['p'] - h) > 1e-4:
                    continue
                if min(abs(o['h0'] - p), abs(o['h1'] - p)) > 1e-4:
                    continue
                span_dir = 1 if abs(o['h0'] - p) < 1e-4 else -1      # which way the other run goes from the corner, along this run's normal axis
                if span_dir != sg and (o['sg'] > 0) == (end == 1):
                    if end == 0: h0 -= SKIRT_T
                    else: h1 += SKIRT_T
                    break
        if h1 - h0 < 0.03:
            continue
        # the piece: 1 m long along its own X, +Y off the wall. yaw by the face's normal
        if a == 1:
            yaw, org = (0.0, [h0, p, 0.0]) if sg > 0 else (180.0, [h1, p, 0.0])
        else:
            yaw, org = (270.0, [p, h1, 0.0]) if sg > 0 else (90.0, [p, h0, 0.0])
        out.append(dict(m='SM_Fin_Skirting', at=org, yaw=yaw, s=[h1 - h0, 1.0, 1.0], room=r['room'], solid=1))
    return out

def door_trims(F, vid, doors):
    """frames in every opening, thresholds under them, leaves standing open where there is room for them"""
    out, notes = [], []
    solids = []
    for b in F.boxes:
        if 'r' in b or b.get('nocol') or b['kind'] in STRUCT + ('shell_in', 'decal', 'glass'):
            continue
        solids.append((bmin(b), bmax(b), b['id']))
    # the models themselves: many have no grey box (the bedside tables, the chest of drawers, the light switch ...)
    A = L.flat_art()
    for row in F.art:
        if row.get('role', 0) != 0:
            continue
        if row['n'] in A:
            b0, b1 = A[row['n']]['min'], A[row['n']]['max']
        else:
            try:
                m0, m1 = L.mesh_bbox(row['n'])          # (the manifest's frame: the importer mirrors y)
            except KeyError:
                continue
            b0, b1 = [m0[0], -m1[1], m0[2]], [m1[0], -m0[1], m1[2]]
        pts = []
        for cx in (b0[0], b1[0]):
            for cy in (b0[1], b1[1]):
                for cz in (b0[2], b1[2]):
                    pts.append([row['loc'][i] / UU + row['ax'][i] * cx * row['sc'][0] + row['ay'][i] * cy * row['sc'][1] + row['az'][i] * cz * row['sc'][2] for i in range(3)])
        solids.append(([min(q[i] for q in pts) for i in range(3)], [max(q[i] for q in pts) for i in range(3)], row['n']))
    patrol = [tuple(p) for p in F.human['patrol']]
    # where the ants' routes touch the floor, where a hatch is pulled: a leaf must not stand there
    spots = [(n['at'][0], n['at'][1], n['id']) for n in F.nodes.values() if n['at'][2] < 0.1]
    spots += [(u[0], u[1], h['id']) for h in F.hatches for u in h['use'] if u[2] < 0.1]
    def seg_dist(px, py, a, b):
        ax, ay = a; bx, by = b
        dx, dy = bx - ax, by - ay
        t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / max(dx * dx + dy * dy, 1e-9)))
        return math.hypot(px - ax - dx * t, py - ay - dy * t)
    def clear(mn, mx):
        for (smn, smx, sid) in solids:
            g = 0.12 if ('Switch' in sid or 'Outlet' in sid) else -0.005      # (a leaf must not stand in front of a switch)
            if all(mn[i] < smx[i] + g and mx[i] > smn[i] - g for i in range(3)):
                return 'занято: %s' % sid.split('#')[0]
        for i in range(16):
            px = mn[0] + (mx[0] - mn[0]) * (i % 4) / 3.0
            py = mn[1] + (mx[1] - mn[1]) * (i // 4) / 3.0
            for a, b in zip(patrol, patrol[1:]):
                if seg_dist(px, py, a, b) < 0.30:
                    return 'на пути Человека'
        for (smn, smx) in walls:
            if all(mn[i] < smx[i] - 0.003 and mx[i] > smn[i] + 0.003 for i in range(3)):
                return 'стена'
        for (omn, omx, oid) in openings:
            if oid != cur[0] and all(mn[i] < omx[i] - 0.02 and mx[i] > omn[i] + 0.02 for i in range(3)):
                return 'проём %s' % oid
        for (sx, sy, sid) in spots:
            if mn[0] - 0.08 <= sx <= mx[0] + 0.08 and mn[1] - 0.08 <= sy <= mx[1] + 0.08:
                return 'на пути муравьёв: %s' % sid
        return ''
    walls = [(bmin(b), bmax(b)) for b in F.boxes if 'r' not in b and b['kind'] in ('wall', 'shell', 'shell_in')]
    openings = []
    for d in doors:
        lo, hi = d['p'][0] - 0.35, d['p'][1] + 0.35
        if d['axis'] == 'x':
            openings.append(([d['a'][0], lo, 0.0], [d['a'][1], hi, d['h']], d['id']))
        else:
            openings.append(([lo, d['a'][0], 0.0], [hi, d['a'][1], d['h']], d['id']))
    cur = ['']
    placed = []
    for d in doors:
        if not d.get('frame'):
            continue            # (the front door: its frame and leaf are the hall set's own)
        w = d['a'][1] - d['a'][0]
        c = (d['a'][0] + d['a'][1]) / 2.0
        pm = (d['p'][0] + d['p'][1]) / 2.0
        xaxis = d['axis'] == 'x'
        at = [c, pm, 0.0] if xaxis else [pm, c, 0.0]
        fyaw = 0.0 if xaxis else 90.0
        out.append(dict(m=d['frame'], at=at, yaw=fyaw, s=[1.0, 1.0, 1.0], room=d['rooms'][1], room2=d['rooms'][0], solid=1))
        if d.get('sill', True):
            out.append(dict(m='SM_Fin_Threshold', at=at, yaw=fyaw, s=[w - 0.03, (d['p'][1] - d['p'][0]) / 0.12, 1.0], room=d['rooms'][1], solid=1))
        if not d['leaf']:
            continue
        lw = w - 0.034
        cur[0] = d['id']
        done = ''
        tried = []
        # where a leaf can stand open: off the wall beside the jamb (90 degrees), or folded back flat on the wall (180)
        # (never across the corridor: it is the Human's narrow way and the nest's door)
        for (room, fold) in [(r, f) for r in d['into'] for f in (90, 180) if not (r == 'corridor' and f == 90)]:
            side = 1 if room == d['rooms'][1] else -1         # which face the leaf hangs on: the high (+) or the low (-) one
            face = d['p'][1] if side > 0 else d['p'][0]
            for hinge_end in (1, 0):
                h = d['a'][hinge_end]
                inward = 1 if hinge_end == 0 else -1          # from the hinge toward the opening
                if fold == 90:
                    # it stands just outside the opening, in front of the architrave, 2 mm clear of it: the way stays whole
                    t0, t1 = sorted((h - inward * 0.002, h - inward * (0.002 + LEAF_T)))
                    l0, l1 = sorted((face + side * 0.014, face + side * (0.014 + lw)))
                    ux = [0.0, 1.0 * side] if xaxis else [1.0 * side, 0.0]            # +X of the leaf (its width): off the wall
                    uy = [-1.0 * inward, 0.0] if xaxis else [0.0, -1.0 * inward]      # +Y (its thickness): away from the opening
                else:
                    t0, t1 = sorted((h - inward * 0.002, h - inward * (0.002 + lw)))
                    l0, l1 = sorted((face + side * 0.014, face + side * (0.014 + LEAF_T)))
                    ux = [-1.0 * inward, 0.0] if xaxis else [0.0, -1.0 * inward]      # its width: along the wall, away from the opening
                    uy = [0.0, 1.0 * side] if xaxis else [1.0 * side, 0.0]            # its thickness: off the wall
                mn = [t0, l0, 0.0] if xaxis else [l0, t0, 0.0]
                mx = [t1, l1, 2.0] if xaxis else [l1, t1, 2.0]
                why = clear(mn, mx)
                for (omn, omx) in placed:
                    if all(mn[i] < omx[i] and mx[i] > omn[i] for i in range(3)):
                        why = 'другая дверь'
                tried.append('%s %d° %s: %s' % (room, fold, 'a1' if hinge_end else 'a0', why or 'свободно'))
                if why:
                    continue
                # the leaf's model: the hinge axis at its origin, the leaf along +X, its thickness toward +Y
                yaw = math.degrees(math.atan2(ux[1], ux[0]))
                det = ux[0] * uy[1] - ux[1] * uy[0]
                hp = [h - inward * 0.002, face + side * 0.014] if xaxis else [face + side * 0.014, h - inward * 0.002]
                out.append(dict(m=d['leaf'], at=[hp[0], hp[1], 0.0], yaw=yaw, s=[1.0, 1.0 if det > 0 else -1.0, 1.0], room=room, solid=1, door=d['id']))
                placed.append((mn, mx))
                done = '%s, %d°' % (room, fold)
                break
            if done:
                break
        notes.append('дверь %s: %s' % (d['id'], ('полотно открыто: %s' % done) if done else ('полотна нет (%s)' % '; '.join(tried))))
    return out, notes

def fixed_trims(F, vid):
    """the bedroom window in its opening, the loggia's glazing on the parapet"""
    if vid == 'B':
        return [dict(m='SM_Fin_Window120', at=[7.3, 7.04, 0.85], yaw=0.0, s=[1.0, 1.0, 1.0], room='bedroom', solid=1)], [['sillN', 'bedroom', 'sill']]
    if vid != 'A':
        return [], []
    out = [
        dict(m='SM_Fin_Window120', at=[6.6, 7.04, 0.85], yaw=0.0, s=[1.0, 1.0, 1.0], room='bedroom', solid=1),
        dict(m='SM_Fin_LoggiaFrame', at=[0.0, -1.45, 1.0], yaw=0.0, s=[1.0, 1.0, 1.0], room='loggia', solid=1),
    ]
    paint = [['skirtB', 'bedroom', 'trim'], ['sillN', 'bedroom', 'sill'], ['thrK', 'kitchen', 'thresh'], ['thrL', 'living', 'thresh']]
    return out, paint

# ---------------------------------------------------------------------------------------------------------- export

def build(vid):
    F = L.VARIANTS[vid]()
    panels = panels_of(F, vid)
    doors = DOORS.get(vid, [])
    trims = skirting(F, vid, panels, doors)
    dt, notes = door_trims(F, vid, doors)
    ft, paint = fixed_trims(F, vid)
    trims += dt + ft
    rooms = [r['id'] for r in F.rooms] + [d['room'] for d in getattr(F, 'decks', [])] + ['*']
    FINISH = dict(globals()['FINISH'], **FINISH_OF.get(vid, {}))
    # FINISH_ROOMS=kitchen,living: only these rooms are finished, the rest stand in bare plaster on a concrete floor without
    # joinery (the work went room by room; with no variable every room is finished)
    only = [s for s in os.environ.get('FINISH_ROOMS', '').split(',') if s]
    fin = dict(FINISH)
    if only:
        bare = S(WHITE_J, wall='Concrete', dado='Concrete', apron='Concrete', floor='ConcreteRaw', ceiling='Concrete')
        for r in rooms:
            if r != '*' and r not in only:
                fin[r] = [bare, bare, bare]
        trims = [t for t in trims if t['room'] in only]
        paint = [q for q in paint if q[1] in only]
    for r in rooms:
        if r not in FINISH or len(FINISH[r]) != 3:
            raise SystemExit('no three finish sets for room %s' % r)
        for s in FINISH[r]:
            for cls, ref in s.items():
                name = ref if isinstance(ref, str) else ref[0]
                if cls not in CLASSES or name not in LOOKS:
                    raise SystemExit('finish of %s: %s -> %s is not known' % (r, cls, name))
    used = {}
    P = []
    for q in panels:
        a, sg, p, r = q['a'], q['sg'], q['p'], q['r']
        u, v = [i for i in range(3) if i != a]
        c = [0.0, 0.0, 0.0]
        c[a], c[u], c[v] = p, (r[0] + r[1]) / 2.0, (r[2] + r[3]) / 2.0
        P.append([round(c[0], 4), round(c[1], 4), round(c[2], 4), a * 2 + (1 if sg > 0 else 0), round(r[1] - r[0], 4), round(r[3] - r[2], 4),
                  CLASSES.index(q['cls']), rooms.index(q['room'])])
        used[(q['room'], q['cls'])] = used.get((q['room'], q['cls']), 0.0) + (r[1] - r[0]) * (r[3] - r[2])
    for (room, cls), area in sorted(used.items()):
        if not all(cls in s for s in FINISH[room]):
            raise SystemExit('room %s has %.2f m2 of class %s and no look for it in every set' % (room, area, cls))
    for t in trims:
        t['at'] = [round(x, 4) for x in t['at']]
        t['s'] = [round(x, 4) for x in t['s']]
        t['room'] = rooms.index(t['room'])
        if 'room2' in t:
            t['room2'] = rooms.index(t['room2'])
    struct = [b for b in F.boxes if b['kind'] in STRUCT]
    # looks as a list (their order is their index); the finish as [room][set][class] -> -1 (none) | look | [look, r, g, b]
    names = list(LOOKS)
    def enc(ref):
        if ref is None:
            return -1
        if isinstance(ref, str):
            return names.index(ref)
        return [names.index(ref[0])] + [round(float(x), 4) for x in ref[1]]
    looks = [dict(LOOKS[n], name=n) for n in names]
    finish = [[[enc(s.get(c)) for c in CLASSES] for s in fin[r]] for r in rooms]
    D = dict(variant=vid, version=1, sets=3, check=dict(boxes=len(F.boxes), struct=len(struct)), keep=list(KEEP), struct=list(STRUCT),
             classes=CLASSES, rooms=rooms, looks=looks, finish=finish, panels=P, trims=trims, paint=paint)
    return D, used, notes

def write_inl():
    lab = os.path.join(ROOT, 'docs', 'level', 'lab')
    files = sorted(f for f in os.listdir(lab) if f.startswith('finish_') and f.endswith('.json'))
    out = ['// Generated by Tools/levellab/build_finish.py from docs/level/lab/finish_*.json. Do not edit by hand.',
           '// Each variant: its letter and its JSON (UTF-8 bytes); AntLabFinish.cpp parses it at run time.', '']
    entries = []
    for f in files:
        vid = f[7:-5]
        data = open(os.path.join(lab, f), 'rb').read()
        name = 'GAntLabFinishJson_%s' % vid
        out.append('static const uint8 %s[] = {' % name)
        for i in range(0, len(data), 40):
            out.append('\t' + ','.join(str(b) for b in data[i:i + 40]) + ',')
        out.append('};')
        entries.append('\t{ TEXT("%s"), %s, sizeof(%s) },' % (vid, name, name))
    out.append('struct FAntLabFinishEmbedded { const TCHAR* Id; const uint8* Data; int32 Size; };')
    out.append('static const FAntLabFinishEmbedded GAntLabFinishEmbedded[] = {')
    out += entries
    out.append('};')
    path = os.path.join(ROOT, 'Source', 'AntKitchen', 'AntLabFinishData.inl')
    with open(path, 'w', encoding='utf-8-sig', newline='\r\n') as fh:
        fh.write('\n'.join(out) + '\n')
    return path

def main(want=None):
    want = want or [a.upper() for a in sys.argv[1:]] or sorted(L.VARIANTS)
    for vid in want:
        D, used, notes = build(vid)
        jpath = os.path.join(ROOT, 'docs', 'level', 'lab', 'finish_%s.json' % vid)
        with open(jpath, 'w', encoding='utf-8', newline='\n') as fh:
            json.dump(D, fh, ensure_ascii=False, separators=(',', ':'))
        sdir = os.path.join(ROOT, 'Saved', 'levellab')
        os.makedirs(sdir, exist_ok=True)
        lines = ['finish %s: %d panels, %d trims, %d looks' % (vid, len(D['panels']), len(D['trims']), len(D['looks']))]
        for (room, cls), area in sorted(used.items()):
            lines.append('  %-9s %-8s %7.2f m2' % (room, cls, area))
        byr = {}
        for t in D['trims']:
            k = (D['rooms'][t['room']], t['m'])
            byr[k] = byr.get(k, 0) + 1
        for (room, m), n in sorted(byr.items()):
            lines.append('  %-9s %-22s x%d' % (room, m, n))
        lines += ['  ' + n for n in notes]
        text = '\n'.join(lines)
        open(os.path.join(sdir, 'finish_%s.txt' % vid), 'w', encoding='utf-8').write(text + '\n')
        try:
            print(text)
        except UnicodeEncodeError:
            print(text.encode('ascii', 'replace').decode())
        print('-> %s (%d bytes)' % (jpath, os.path.getsize(jpath)))
    print('-> %s' % write_inl())

if __name__ == '__main__':
    main()
