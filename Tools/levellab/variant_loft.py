# -*- coding: utf-8 -*-
"""Variant B «Лофт» (v15.0): one tall room, 8.4 x 6.9 m and 4.3 m high, with a mezzanine over the bathroom and the hall.
The colony starts UP on the mezzanine and sees the whole flat below: the way goes down by the light string, the stairs, the
monstera or the shaft inside the vent block. Everything that is furniture stands on the same groups as in variant A, so the
gadgets (range, sink, fridge, TV ...) work without code of their own. New models: Tools/blender/hero_loft.py (SM_B2_*).
Called by build_lab.py: make(L) with L = the names of build_lab."""
import math

CEIL_B = 4.3
DECK = 2.55          # the mezzanine's floor
DECK_B = 2.40        # its underside
DX, DY = 4.2, 3.1    # its free edges: x = 4.2 (the stairs), y = 3.1 (over the kitchen)

def make(L):
    F = L.Flat('B', 'Лофт')
    F.area_note = 'лофт 58 м², потолок 4.3 м: кухня, гостиная с окном во всю стену, спальный угол, ванная, прихожая, антресоль над ними'
    F.ceil = CEIL_B
    F.decks = [dict(z=DECK, room='mezz', rect=(0.0, DY, DX, 6.9))]
    F.entries = [('по полу под скатерть', ('lMid', 'lClothF')), ('трос с лампочками', ('strMid', 'cake')), ('гирлянда со стеллажа', ('lShelfTop', 'cake'))]
    T, O = 0.12, 0.3
    WALLH = DECK_B
    CL, TOP, FURN, FURN2, GLASS, OUTW, SHELL = L.CLIMB, L.TOP, L.FURN, L.FURN2, L.GLASS, L.OUTW, L.SHELL
    F.room('kitchen', 'Кухня', (0.0, 0.0, 3.0, 3.6), 'плита с духовкой', 'жар и холод: конфорки и батарея жгут', '#cfc6b4')
    F.room('living', 'Гостиная', (3.0, 0.0, 8.42, 3.72), 'праздничный стол с тортом', 'ткань и провода: скатерть, гирлянда, трос с лампочками', '#c9c2b8')
    F.room('bath', 'Ванная', (0.0, 3.72, 2.6, 6.9), 'ванна с водой', 'вода и пар', '#b9c9cf')
    F.room('hall', 'Прихожая', (2.72, 3.72, 4.2, 6.9), 'лестница на антресоль', 'обувь, пальто и ступени как скалы', '#c8bfae')
    F.room('bedroom', 'Спальный угол', (4.2, 3.72, 8.42, 6.9), 'кровать с одеялом', 'мягкое и игрушки', '#c7c0c9')

    # ---- shell of the building
    F.box('slab', (-O, -O, -0.12), (8.42 + O, 6.9 + O, 0.0), 'floor', '#a7a39b', room='')
    F.box('ceiling', (-O, -O, CEIL_B), (8.42 + O, 6.9 + O, CEIL_B + 0.1), 'ceiling', '#e9e7e2', room='', tag='ceiling')
    F.wall('outN', (-O, 6.9, 0), (8.42 + O, 6.9 + O, CEIL_B), [(3.08, 4.22, 0.0, 2.18), (6.7, 7.9, 0.85, 2.3)], OUTW)
    F.box('doorBack', (3.08, 7.0, 0.0), (4.22, 6.9 + O, 2.18), 'wall', '#2c2a28')
    F.box('glassN', (6.7, 7.02, 0.85), (7.9, 7.06, 2.3), 'glass', GLASS)
    F.box('sillN', (6.7, 6.7, 0.82), (7.9, 6.9, 0.85), 'top', TOP, art='bsill')
    F.box('frontdoor', (3.2, 6.88, 0.0), (4.1, 6.9, 2.05), 'furn', '#6d5a48', art='frontdoor')
    F.wall('outW', (-O, -O, 0), (0.0, 6.9, CEIL_B), [], OUTW)
    F.wall('outE', (8.42, -O, 0), (8.42 + O, 6.9, CEIL_B), [], OUTW)
    WX0, WX1, WZ0, WZ1 = 4.2, 7.8, 0.45, 3.85          # the big window
    F.wall('outS', (0.0, -O, 0), (8.42, 0.0, CEIL_B), [(0.8, 1.8, 0.88, 2.4), (WX0, WX1, WZ0, WZ1)], OUTW)
    F.box('glassK', (0.8, -0.17, 0.88), (1.8, -0.13, 2.4), 'glass', GLASS, art='kwin')
    F.box('glassL', (WX0, -0.17, WZ0), (WX1, -0.13, WZ1), 'glass', GLASS)

    # ---- partitions: all of them end under the mezzanine
    F.wall('wKB', (0.6, 3.6, 0), (2.72, 3.6 + T, WALLH), [(0.95, 1.25, 0.0, 0.08)])                         # kitchen | bath (+ the gap behind the sink)
    F.wall('wBH', (2.6, 3.72, 0), (2.72, 6.9, WALLH), [(4.2, 5.0, 0.0, 2.0)])                                 # bath | hall
    F.wall('wTV', (3.0, 0.0, 0), (3.12, 2.75, WALLH), [(1.6, 2.0, 0.0, 0.05)])                                # the TV wall: open above and at its north end
    # ---- the mezzanine: the deck round the vent block
    F.slab('mezz', (0.0, DY, DECK_B), (DX, 6.9, DECK), [(0.0, 0.6, 3.0, 4.4)], 'wall', OUTW, axis=2)

    # ---- the vent block: the nest at its foot, a door into the kitchen, one on the mezzanine, a grille into the bath
    F.shell('vent', (0.0, 3.0, 0.0), (0.6, 4.4, CEIL_B), 0.06, {
        'S': [(0.18, 0.42, 0.0, 0.07)],
        'E': [(3.72, 4.08, DECK, DECK + 0.12)],
        'N': [(0.2, 0.4, 2.0, 2.14)],
    }, SHELL)
    F.box('nestbed', (0.08, 3.08, 0.0), (0.52, 3.6, 0.03), 'decal', L.NEST, collide=False)
    F.box('nestmound', (0.15, 3.15, 0.0), (0.45, 3.45, 0.06), 'decal', L.NEST, collide=False)
    F.cover.append(dict(min=[0.06, 3.06, 0.0], max=[0.54, 4.34, CEIL_B], name='в вентблоке'))
    F.nest = dict(main=[0.3, 2.82, 0.0], second=[0.95, 3.9, DECK], radius=0.3, spawn=[2.98, 3.42, DECK], spawn_r=0.14,
                  note='гнездо в основании вентблока; второй вход наверху, на антресоли', rival=[4.72, 6.5, 0.0])
    F.box('rivalbed', (4.44, 6.22, 0.0), (5.0, 6.78, 0.02), 'decal', '#7a2e22', collide=False)

    # ---- kitchen (as in A)
    B = F.box
    B('kCabW', (0.0, 1.2, 0.0), (0.6, 3.0, 0.81), 'furn', FURN, art='drawers')
    B('kTopW', (0.0, 1.2, 0.81), (0.62, 3.0, 0.85), 'top', TOP, art='ktopw')
    B('kettle', (0.1, 2.1, 0.85), (0.32, 2.32, 1.1), 'furn', FURN2, art='kettle')
    B('kCable', (0.62, 2.2, 0.0), (0.64, 2.24, 0.85), 'climb', CL, climb=True, art='kcord')
    B('fridge', (0.0, 0.45, 0.0), (0.62, 1.15, 1.85), 'furn', '#d9dcdf', art='fridge')
    B('sinkL', (0.84, 3.0, 0.0), (0.86, 3.4, 0.81), 'furn', FURN, art='sink')
    B('sinkR', (1.42, 3.0, 0.0), (1.44, 3.6, 0.81), 'furn', FURN, art='sink')
    B('sinkD', (0.86, 3.0, 0.03), (1.42, 3.02, 0.81), 'furn', FURN2, art='sink')
    F.slab('sinkT', (0.84, 3.0, 0.81), (1.44, 3.6, 0.85), [(0.884, 1.396, 3.094, 3.544)], 'top', TOP, axis=2, art='ksinktop')
    F.cover.append(dict(min=[0.86, 3.02, 0.0], max=[1.42, 3.6, 0.81], name='под мойкой'))
    B('stove', (1.44, 3.0, 0.0), (2.04, 3.6, 0.85), 'furn', '#7d8186', art='range')
    B('towel', (1.6, 2.97, 0.0), (1.88, 3.0, 0.85), 'climb', CL, climb=True, art='towel')
    B('wcabN', (0.84, 3.28, 1.45), (2.04, 3.6, 2.15), 'furn', FURN, art='wcabn0')
    B('wcabW', (0.0, 1.2, 1.45), (0.33, 3.0, 2.15), 'furn', FURN, art='wcabw0')
    B('hoodCable', (2.04, 3.55, 0.85), (2.06, 3.6, 2.15), 'climb', CL, climb=True, art='hoodcord')
    B('kTable', (1.4, 1.0, 0.72), (2.4, 1.8, 0.75), 'top', TOP, art='ktable')
    for (lx, ly) in ((1.43, 1.03), (2.33, 1.03), (1.43, 1.73), (2.33, 1.73)):
        B('kLeg', (lx, ly, 0.0), (lx + 0.04, ly + 0.04, 0.72), 'furn', FURN, art='ktable')
    B('kCloth', (1.6, 0.98, 0.0), (2.2, 1.0, 0.75), 'climb', CL, climb=True, art='kcloth')
    for cy in (0.55, 1.85):
        B('kChair', (1.62, cy, 0.42), (2.02, cy + 0.4, 0.45), 'furn', FURN2, art='kchair0' if cy < 1.0 else 'kchair1')
    B('kSill', (0.8, 0.0, 0.85), (1.8, 0.25, 0.88), 'top', TOP, art='ksill')
    B('kCurt', (0.52, 0.13, 0.0), (0.80, 0.155, 2.40), 'climb', CL, climb=True, tag='proxy', art='kcurt')
    B('kRod', (0.42, 0.125, 2.398), (2.78, 0.159, 2.432), 'climb', CL, climb=True, art='krod')
    B('radiator', (0.9, 0.04, 0.12), (1.7, 0.12, 0.7), 'climb', '#c9c9c9', climb=True, art='kradiator')
    F.zone('hot', (1.48, 3.04, 0.85), (2.0, 3.56, 0.95), 'конфорки (включены): горячо', temp=75, rate=14)
    F.zone('hot', (0.88, 0.0, 0.1), (1.72, 0.2, 0.75), 'батарея', temp=48, rate=6)
    F.zone('cold', (0.8, 0.0, 0.88), (1.8, 0.25, 1.0), 'подоконник: из окна дует', temp=6, rate=5)
    B('hotplate', (1.52, 3.08, 0.85), (1.96, 3.52, 0.852), 'decal', L.HOT, collide=False, art='range')

    # ---- living room
    B('tvStand', (3.12, 1.0, 0.0), (3.6, 2.6, 0.5), 'furn', FURN, art='tvstand')
    B('tv', (3.15, 1.3, 0.5), (3.25, 2.3, 1.2), 'furn', '#2a2c30', art='tv')
    B('tvCable', (3.6, 1.75, 0.0), (3.62, 1.79, 0.5), 'climb', CL, climb=True, art='tvcable')
    B('shelf', (5.0, 3.25, 0.0), (6.6, 3.6, 2.0), 'furn', FURN, art='bookshelf')
    B('fTable', (5.0, 1.2, 0.72), (6.6, 2.4, 0.75), 'top', TOP, art='ftable')
    for (lx, ly) in ((5.03, 1.23), (6.53, 1.23), (5.03, 2.33), (6.53, 2.33)):
        B('fLeg', (lx, ly, 0.0), (lx + 0.04, ly + 0.04, 0.72), 'furn', FURN, art='ftable')
    B('fCloth', (5.0, 1.18, 0.0), (6.6, 1.2, 0.75), 'climb', CL, climb=True, art='fcloth')
    F.beam('garland1', (6.4, 3.27, 2.0), (6.2, 2.39, 0.75), 0.03, 0.01, 'climb', CL, art='garland1')
    B('sofaBase', (7.5, 0.8, 0.12), (8.42, 2.9, 0.45), 'furn', FURN2, art='sofa')
    B('sofaBack', (8.2, 0.8, 0.45), (8.42, 2.9, 0.85), 'furn', FURN2, art='sofa')
    B('blanket', (7.48, 1.5, 0.0), (7.5, 2.0, 0.45), 'climb', CL, climb=True, art='blanket')
    F.cover.append(dict(min=[7.5, 0.8, 0.0], max=[8.42, 2.9, 0.12], name='под диваном'))
    # the new things of the loft: grey stand-ins under the models of hero_loft.py
    F.beam('string1', (4.2, 3.35, 3.5), (5.95, 1.8, 2.95), 0.03, 0.01, 'climb', CL, art='lightstring')
    F.beam('string2', (5.95, 1.8, 2.95), (7.7, 0.06, 3.95), 0.03, 0.01, 'climb', CL, art='lightstring')
    B('stringDrop', (5.935, 1.785, 0.76), (5.965, 1.815, 2.95), 'climb', CL, climb=True, art='lightstring')
    n = 11
    for k in range(n):                                       # the stairs: up from the south, the last tread is the deck
        y0 = 3.92 + k * 0.22
        z1 = DECK * (k + 1) / (n + 1.0)
        B('tread', (4.24, y0, z1 - 0.04), (4.94, y0 + 0.25, z1), 'climb', CL, climb=True, art='stairs')
    B('railS', (0.62, DY - 0.03, DECK + 0.86), (DX, DY + 0.01, DECK + 0.90), 'climb', CL, climb=True, art='mezzrail')
    B('railE', (DX - 0.01, DY, DECK + 0.86), (DX + 0.03, 6.02, DECK + 0.90), 'climb', CL, climb=True, art='mezzrail')
    B('post', (4.08, 3.12, 0.0), (4.18, 3.22, DECK_B), 'climb', CL, climb=True, art='mezzrail')
    B('pot', (7.72, 3.12, 0.0), (8.12, 3.52, 0.36), 'climb', CL, climb=True, art='monstera')
    B('trunk', (7.89, 3.29, 0.36), (7.95, 3.35, 2.1), 'climb', CL, climb=True, art='monstera')
    B('bike', (5.30, 3.80, 0.0), (7.0, 3.94, 0.95), 'climb', CL, climb=True, art='bike')

    # ---- the sleeping corner
    B('bed', (6.4, 4.2, 0.25), (8.42, 5.8, 0.55), 'furn', FURN2, art='bed')
    B('duvet', (6.38, 4.3, 0.0), (6.4, 5.7, 0.55), 'climb', CL, climb=True, art='duvet')
    B('headboard', (8.3, 4.2, 0.55), (8.42, 5.8, 1.1), 'climb', CL, climb=True, art='bed')
    F.cover.append(dict(min=[6.4, 4.2, 0.0], max=[8.42, 5.8, 0.25], name='под кроватью'))
    B('wardrobe', (5.2, 6.3, 0.0), (6.4, 6.9, 2.2), 'furn', FURN, art='wardrobe')
    B('toybox', (5.35, 4.62, 0.0), (5.95, 5.07, 0.4), 'furn', '#9a8fb0', art='toybox')
    B('bear', (7.0, 6.2, 0.0), (7.3, 6.5, 0.3), 'climb', CL, climb=True, art='bear')
    F.zone('soft', (6.4, 4.2, 0.55), (8.3, 5.8, 0.7), 'мягкое')

    # ---- bath
    B('washer', (0.0, 5.5, 0.0), (0.6, 6.1, 0.85), 'furn', '#dcdfe2', art='washer')
    B('hose', (0.6, 5.7, 0.0), (0.62, 5.74, 0.85), 'climb', CL, climb=True, art='washer')
    B('bSink', (2.27, 5.3, 0.0), (2.6, 5.8, 0.85), 'furn', '#dcdfe2', art='bsink')
    B('bTowel', (0.15, 4.4, 0.4), (0.45, 4.43, 2.0), 'climb', CL, climb=True, art='btowel')
    B('bTowelLow', (0.15, 4.43, 0.0), (0.45, 4.45, 0.42), 'climb', CL, climb=True, art='btowel')
    B('tubFloor', (0.0, 6.2, 0.0), (1.74, 6.9, 0.1), 'furn', '#e3e6e8', art='tub')
    B('tubS', (0.0, 6.2, 0.1), (1.74, 6.26, 0.55), 'furn', '#e3e6e8', art='tub')
    B('water', (0.06, 6.26, 0.38), (1.68, 6.9, 0.384), 'decal', L.WATER, collide=False, tag='fluid')
    B('mat', (0.6, 6.18, 0.0), (1.0, 6.2, 0.55), 'climb', CL, climb=True, art='mat')
    B('toilet', (2.0, 6.3, 0.0), (2.5, 6.9, 0.8), 'furn', '#e3e6e8', art='toilet')
    F.zone('wet', (0.06, 6.26, 0.1), (1.68, 6.9, 0.42), 'вода в ванне')
    F.zone('steam', (0.0, 6.2, 0.55), (1.74, 6.9, 1.6), 'пар над ванной', temp=36, rate=3)
    F.zone('wet', (0.9, 5.7, 0.0), (1.6, 6.18, 0.03), 'лужа у ванны')
    B('puddle', (0.9, 5.7, 0.0), (1.6, 6.18, 0.005), 'decal', L.WATER, collide=False)

    # ---- hall
    B('shoeRack', (3.88, 5.45, 0.0), (4.2, 6.35, 0.58), 'furn', FURN, art='shoerack')
    B('coat', (2.98, 5.75, 0.05), (3.02, 6.05, 1.78), 'climb', CL, climb=True, art='coat')
    B('hatShelf', (2.72, 5.3, 1.75), (3.0, 6.4, 1.78), 'top', TOP, art='hatshelf')

    # ================= the models
    G, Hm = F.group, F.hero
    K = L.kitchen_art()[0]
    G('sink', [13, 14, 15, 16, 22, 23, 24, 25, 176, 177], (-4203, 3036, 0), (-2797, 4850, 1710), (0.84, 3.0, 0.0), (1.44, 3.6, 0.85))
    RANGE = ((-1491, 2880, 0), (-9, 5008, 1740), (1.44, 3.0, 0.0), (2.04, 3.6, 0.85))
    G('range', list(range(52, 65)) + [157], *RANGE)
    G('towel', [163], *RANGE)
    G('wcabn0', [27, 31, 35], (-7002, 4300, 3000), (-5748, 5000, 4406), (0.84, 3.28, 1.45), (1.44, 3.6, 2.15))
    G('wcabn1', [28, 32, 36], (-5752, 4300, 3000), (-4498, 5000, 4406), (1.44, 3.28, 1.45), (2.04, 3.6, 2.15))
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
    G('bin', [81, 82, 83], (5335, -2390, 0), (6665, -800, 1640), (2.52, 0.30, 0.0), (2.98, 0.68, 0.48), yaw=270)
    G('kwin', [89], (-1650, -5150, 2200), (1650, -5026, 4309), (0.8, -0.2, 0.88), (1.8, -0.08, 2.4))
    G('ksill', [91], (-1650, -5005, 2120), (1650, -4815, 2196), (0.8, 0.0, 0.85), (1.8, 0.25, 0.88))
    G('kradiator', [299], (-692, -4995, -4), (692, -4767, 1402), (0.9, 0.02, 0.12), (1.7, 0.14, 0.70))
    F.place('klamp', 'SM_K_CeilingLamp', (1.5, 1.6, CEIL_B - 0.1316))
    G('wire', [], (3100, 4780, 0), (3650, 5000, 800), (0.0, 0.08, 0.0), (0.116, 0.37, 0.42), yaw=90)
    G('fan', [], (120, 3020, 1710), (880, 3780, 2500), (0.22, 1.78, 0.85), (0.50, 2.06, 1.141), yaw=90)
    Hm('kcord', 'SM_FK_KettleCord', (0.62, 2.22), yaw=270, by='origin')
    Hm('hoodcord', 'SM_FK_HoodCord', (2.05, 3.6), yaw=180, by='origin')
    Hm('kcloth', 'SM_FK_Oilcloth', (1.9, 1.0), yaw=180, by='origin')
    Hm('ksinktop', 'SM_FK_SinkWorktop', (1.14, 3.6), yaw=180, by='origin')
    x, x0, x1, zt = 0.66, 0.422, 2.778, 2.415
    F.fit('kcurt', 'SM_V3_CurtainPanel', (x - 0.147, 0.100, 0.018), (x + 0.147, 0.184, zt - 0.017))
    F.fit('krod', 'SM_V3_CurtainRod', (x0, 0.125, zt - 0.017), (x1, 0.159, zt + 0.017))
    for bx in (x0 + 0.06, x1 - 0.06):
        F.place('krod', 'SM_V3_RodBracket', (bx, 0.0, zt))
    for k in range(6):
        F.place('krod', 'SM_V3_CurtainRing', (x - 0.11 + 0.044 * k, 0.142, zt))
    # living room
    G('tvstand', [194, 195, 196, 198], (10395, -8996, 0), (15905, -7704, 1102), (3.12, 1.0, 0.0), (3.6, 2.6, 0.5), yaw=270)
    G('tv', [197], (11193, -8909, 1099), (15107, -8491, 3303), (3.14, 1.3, 0.5), (3.26, 2.3, 1.2), yaw=270)
    G('bookshelf', sorted(k for k, r in K.items() if r['n'].startswith('SM_L_Book') and 19100 <= r['loc'][0] <= 20250 and -7150 <= r['loc'][1] <= -1850),
      (19206, -7103, 0), (20194, -1897, 4655), (5.0, 3.25, 0.0), (6.6, 3.6, 2.0), yaw=90)
    G('ftable', [77], (-1704, -1792, 0), (2704, 792, 1406), (5.0, 1.2, 0.0), (6.6, 2.4, 0.75), index={'SM_K_Table': 1})
    SOFA = ((9776, -324, 0), (17224, 1424, 2109), (7.5, 0.8, 0.0), (8.42, 2.9, 0.85))
    G('sofa', list(range(178, 187)), *SOFA, yaw=270)
    G('blanket', [488], (12138, -324, 0), (18094, 1424, 2109), (7.5, 0.8, 0.0), (8.42, 2.9, 0.85), yaw=270)
    F.fit('carpet', 'SM_L_Carpet', (4.2, 0.9, 0.0), (6.6, 2.7, 0.012))
    G('armchair', [295], (8295, -6902, 0), (10005, -4698, 1900), (3.14, 0.10, 0.0), (3.72, 0.85, 0.75))
    F.place('llamp', 'SM_L_CeilingLamp', (5.77, 1.8, CEIL_B - 0.1316))
    Hm('fcloth', 'SM_FL_Tablecloth', (5.8, 1.8), yaw=0, by='origin')
    Hm('garland1', 'SM_FL_GarlandA', (6.2, 2.39), yaw=0, by='origin')
    Hm('tvcable', 'SM_FL_TVCable', (3.6, 1.77), yaw=270, by='origin')
    # sleeping corner
    Hm('bed', 'SM_B_Bed', (8.42, 5.0), yaw=90, parts={'SM_B_Duvet': 'duvet'})
    Hm('nightstand0', 'SM_B_Nightstand', (8.42, 3.957), yaw=90)
    Hm('nightstand1', 'SM_B_Nightstand', (8.42, 6.08), yaw=90)
    Hm('wardrobe', 'SM_B_Wardrobe', (5.8, 6.9), yaw=180)
    Hm('bear', 'SM_B_Bear', (7.15, 6.35), yaw=180, by='mid')
    Hm('bsill', 'SM_B_WindowSill', (7.3, 6.9), yaw=180, by='origin', z=0.82)
    G('toybox', [602, 603, 604, 605], (8306, 520, 0), (9854, 1427, 780), (5.25, 4.6, 0.0), (5.25 + 1548 / L.UU, 4.6 + 907 / L.UU, 780 / L.UU), yaw=180)
    # bath
    Hm('tub', 'SM_Bath_Tub', (0.87, 6.9), yaw=180, parts={'SM_Bath_Mat': 'mat'})
    Hm('washer', 'SM_Bath_Washer', (0.0, 5.8), yaw=270)
    Hm('bsink', 'SM_Bath_Sink', (2.6, 5.55), yaw=90)
    Hm('bcabinet', 'SM_Bath_Cabinet', (2.6, 5.55), yaw=90, by='origin')
    Hm('towelrail', 'SM_Bath_TowelRail', (0.3, 4.4), yaw=0, by='origin', parts={'SM_Bath_Towel': 'btowel'})
    Hm('toilet', 'SM_Bath_Toilet', (2.22, 6.6), yaw=180, by='origin')
    # hall
    Hm('frontdoor', 'SM_Hall_EntryDoor_Frame', (3.65, 6.9), yaw=180, by='origin')
    Hm('doormat', 'SM_Hall_DoorMat', (3.65, 6.62), yaw=0, by='mid')
    Hm('hatshelf', 'SM_Hall_CoatRack', (2.72, 5.85), yaw=270, by='origin', parts={'SM_Hall_Coat': 'coat', 'SM_Hall_Jacket': 'coat'})
    Hm('shoerack', 'SM_L_ShoeRack', (4.2, 5.9), yaw=90)
    Hm('boot', 'SM_Hall_Boot', (3.80, 5.7), yaw=180, by='origin')
    # up on the mezzanine: the study
    Hm('dresser', 'SM_B_Dresser', (1.75, 6.9), yaw=180, z=DECK)
    Hm('blocks', 'SM_B_Blocks', (3.45, 4.6), yaw=0, by='origin', z=DECK)
    for i, h in enumerate((0.13, 0.26, 0.4)):
        B('block', (3.4, 4.6 + 0.1 * i, DECK), (3.5, 4.7 + 0.1 * i, DECK + h), 'climb', CL, climb=True, art='blocks')
    for gid, at, z in (('gbox1', (0.36, 6.55), DECK), ('gbox2', (0.36, 6.55), DECK + 0.4)):
        Hm(gid, 'SM_G_Carton1' if gid == 'gbox1' else 'SM_G_Carton2', at, yaw=90, by='mid', z=z)
    B('box1', (0.1, 6.3, DECK), (0.6, 6.8, DECK + 0.4), 'climb', CL, climb=True, art='gbox1')
    B('dresserB', (1.35, 6.45, DECK), (2.15, 6.9, DECK + 0.8), 'furn', FURN, art='dresser')

    # the loft's own set (hero_loft.py): each stands by its origin
    A = L.flat_art()
    for gid, name, at, yaw, z in (('mezzrail', 'SM_B2_MezzRail', (DX, DY), 0, 0.0), ('stairs', 'SM_B2_Stairs', (4.59, 3.92), 0, 0.0),
                                  ('bigwin', 'SM_B2_BigWindow', (6.0, -0.15), 0, 0.45), ('lightstring', 'SM_B2_LightString', (5.95, 1.8), 0, 0.0),
                                  ('monstera', 'SM_B2_Monstera', (7.92, 3.32), 0, 0.0), ('bike', 'SM_B2_Bike', (6.15, 3.87), 0, 0.0),
                                  ('telescope', 'SM_B2_Telescope', (3.55, 3.75), 0, DECK)):
        if name in A:
            Hm(gid, name, at, yaw=yaw, by='origin', z=z)
        else:
            F.notes.append('no model yet: ' + name)
    F.climb_art = ['kradiator', 'bed', 'bear', 'sofa', 'carpet', 'armchair', 'duvet', 'mat', 'btowel', 'coat', 'washer', 'shoerack', 'blocks', 'boot',
                   'towel', 'kcord', 'hoodcord', 'kcloth', 'krod', 'fcloth', 'garland1', 'blanket', 'tvcable', 'gbox1', 'gbox2',
                   'mezzrail', 'stairs', 'bigwin', 'lightstring', 'monstera', 'bike', 'telescope']
    F.ghost_art = ['kcurt']

    # ---- pictures: A's list, without what hung on walls that are not here
    n0 = len(F.art)
    L.flat_media(F)
    drop = {'liv_photo0', 'liv_photo1', 'cor_pic', 'cor_router', 'bed_poster0', 'bed_poster1', 'bed_draw0', 'bed_draw1', 'bed_sticker0', 'bed_sticker1', 'bed_mag',
            'wc_pic', 'log_box0', 'log_box1', 'log_box2', 'kit_print', 'hall_pic'}
    F.media[:] = [m for m in F.media if m['id'] not in drop]
    keep = F.art[:n0] + [a for a in F.art[n0:] if a['g'][2:] not in drop]
    F.art[:] = keep
    F.boxes[:] = [b for b in F.boxes if not b['id'].startswith('router')]

    import flat_props as FP
    save = (FP.SURFACES, FP.FLOOR, FP.DOORS)
    FP.SURFACES = [s for s in FP.SURFACES if s[0] in ('ktable', 'ksill', 'tvstand', 'ftable', 'sofa', 'washer')] + [
        ('deck1', 0.75, 3.9, 5.0, 6.2, DECK, ['SM_L_ToyTrain', 'SM_L_TrainTrack', 'SM_L_ToyArch', 'SM_V31_BoardBooks', 'SM_V3_GiftBox', 'SM_K_TennisBall', 'SM_L_ToyCar', 'SM_L_YarnBall']),
        ('dresser', 1.40, 2.10, 6.50, 6.86, L.hero_top('SM_B_Dresser', (1.75, 6.9), 180)[2] + DECK + 0.004, ['SM_V3_JamJar', 'SM_K_JarJam', 'SM_V3_PickleJar'])]
    FP.FLOOR = {'kitchen': FP.FLOOR['kitchen'], 'living': ['SM_L_ToyCar', 'SM_L_Sock', 'SM_L_Coin', 'SM_L_SodaCan', 'SM_V3_GiftBox', 'SM_L_PowerStrip', 'SM_K_TennisBall'],
                'bedroom': ['SM_K_CarTrack', 'SM_L_Sock', 'SM_V3_KidDrawing', 'SM_L_Coin'], 'hall': ['SM_V3_ColaBottle', 'SM_K_GroceryBag'], 'bath': ['SM_K_PaperTowel']}
    FP.DOORS = [(2.66, 4.6), (3.65, 6.9), (3.06, 3.2), (4.59, 3.8), (0.3, 2.82), (3.6, 3.7)]
    try:
        FP.flat_props(F, L.mesh_bbox)
    finally:
        FP.SURFACES, FP.FLOOR, FP.DOORS = save

    F.pets = dict(
        cat=[dict(at=[2.9, 5.0, DECK], do=0, time=55, high=1, yaw=180), dict(at=[7.95, 2.5, 0.45], do=2, time=25, high=1, yaw=180),
             dict(at=[1.3, 0.125, 0.88], do=2, time=25, high=1, yaw=0), dict(at=[4.6, 1.3, 0.0], do=2, time=12), dict(at=[5.8, 5.6, 0.0], do=0, time=30)],
        dog=[dict(at=[2.72, 1.4, 0.0], do=0, time=50), dict(at=[2.35, 0.8, 0.0], do=1, time=8), dict(at=[3.4, 5.2, 0.0], do=1, time=6),
             dict(at=[7.2, 2.6, 0.0], do=2, time=12), dict(at=[6.0, 5.6, 0.0], do=0, time=45), dict(at=[0.95, 1.9, 0.0], do=1, time=7)])
    F.basin('worktop', (0.80, 2.90), (2.14, 3.62), 0.85, (1.14, 3.04), 70, 640, 20)
    F.basin('floor', (-0.02, -0.02), (8.44, 6.92), 0.0, (1.5, 2.3), 45, 40, 30)
    F.basin('tub', (-0.02, 6.08), (1.76, 6.92), 0.55, (0.87, 6.23), 70, 900, 20, fill=0.38)
    F.hatch('vent', 'Решётка вентиляции в ванной', (0.19, 4.4, 1.99), (0.41, 4.42, 2.15), 2, [(0.3, 4.5, 2.0), (0.3, 4.3, 2.0)], 'вентблок -> ванная')
    F.hatch('riser', 'Лючок за мойкой', (0.94, 3.72, 0.0), (1.26, 3.74, 0.09), 2, [(1.1, 3.82, 0.0), (1.1, 3.5, 0.0)], 'под мойкой -> ванная')
    F.hatch('skirt', 'Плинтус за телевизором', (2.98, 1.58, 0.0), (3.0, 2.02, 0.07), 1, [(2.88, 1.8, 0.0), (3.2, 1.8, 0.0)], 'кухня <-> гостиная')
    F.human = dict(spawn=[3.55, 5.9], patrol=[[3.4, 5.4], [3.45, 4.0], [2.2, 4.6], [3.45, 4.0], [2.4, 2.6], [1.1, 1.9], [2.5, 2.3], [3.4, 3.2], [4.4, 2.9], [4.5, 0.7], [6.9, 0.5],
                                                        [7.1, 3.0], [5.2, 4.3], [6.0, 5.8], [5.2, 4.3], [4.4, 3.4]])

    # ================= the route graph
    N, E, C = F.node, F.edge, F.chain
    for nid, at, name in (('nest', (0.3, 2.82, 0), 'Гнездо (кухня)'), ('nest2', (0.95, 3.9, DECK), 'Гнездо (антресоль)'),
            ('kMid', (1.5, 2.3, 0), 'Кухня, середина'), ('kTowel', (1.74, 2.9, 0), 'У плиты'), ('kWork', (1.74, 3.25, 0.85), 'Столешница'), ('kCabTop', (1.5, 3.45, 2.15), 'Верх шкафчиков'),
            ('kSink', (1.13, 2.9, 0), 'Перед мойкой'), ('kSinkIn', (1.1, 3.35, 0), 'Под мойкой'), ('kCableF', (0.7, 2.22, 0), 'Шнур чайника'), ('kWorkW', (0.3, 2.0, 0.85), 'Столешница у окна'),
            ('kTableF', (1.9, 0.9, 0), 'Под клеёнкой'), ('kTable', (1.9, 1.4, 0.75), 'Обеденный стол'), ('kCurtF', (0.9, 0.35, 0), 'Штора'), ('kSill', (1.3, 0.15, 0.88), 'Подоконник кухни'),
            ('kGap', (3.06, 3.2, 0), 'Проход из кухни'), ('kTv', (2.85, 1.8, 0), 'Плинтус (кухня)'),
            ('mMid', (2.3, 4.2, DECK), 'Антресоль, середина'), ('mRail', (4.1, 3.3, DECK), 'Край антресоли'), ('mRailTop', (4.2, 3.35, 3.45), 'Перила'), ('mStair', (4.3, 6.35, DECK), 'Верх лестницы'),
            ('mPlay', (2.6, 5.6, DECK), 'Игрушки на антресоли'), ('mDress', (1.75, 6.65, DECK + 0.8), 'Комод на антресоли'), ('mScope', (3.55, 3.95, DECK), 'Телескоп'),
            ('strMid', (5.95, 1.8, 2.95), 'Трос над столом'), ('strWin', (7.7, 0.1, 3.9), 'Трос у окна'), ('cake', (5.8, 1.8, 0.75), 'Праздничный стол'),
            ('lDoor', (4.0, 3.0, 0), 'Гостиная, вход'), ('lMid', (4.6, 2.0, 0), 'Гостиная, середина'), ('lTvF', (3.75, 1.77, 0), 'Кабель ТВ'), ('lTv', (3.4, 1.8, 0.5), 'Тумба ТВ'),
            ('lTvS', (3.2, 1.8, 0), 'Плинтус (гостиная)'), ('lClothF', (5.8, 1.05, 0), 'Под скатертью'), ('lShelfF', (4.9, 3.1, 0), 'У стеллажа'), ('lShelfTop', (5.8, 3.42, 2.0), 'Верх стеллажа'),
            ('lWinF', (6.0, 0.35, 0), 'У большого окна'), ('lSofaF', (7.3, 1.75, 0), 'У дивана'), ('lSofa', (7.9, 1.6, 0.45), 'Диван'), ('lUnderSofa', (7.95, 2.3, 0), 'Под диваном'),
            ('lPot', (7.6, 3.2, 0), 'Монстера'), ('lLeaf', (7.92, 3.32, 1.7), 'Лист монстеры'),
            ('hMid', (3.45, 4.5, 0), 'Прихожая'), ('hDoor', (3.45, 6.2, 0), 'У входной двери'), ('hCoat', (3.1, 5.6, 0), 'Пальто'), ('hShelf', (2.86, 5.85, 1.78), 'Полка для шапок'),
            ('sBot', (4.59, 3.8, 0), 'Низ лестницы'), ('sMid', (4.59, 5.1, 1.25), 'Лестница'),
            ('bMid', (5.4, 5.4, 0), 'Спальный угол'), ('bDuvet', (6.3, 5.0, 0), 'Одеяло'), ('bBed', (7.4, 5.0, 0.55), 'Кровать'), ('bHead', (8.36, 5.0, 1.1), 'Изголовье'), ('bUnder', (7.3, 4.6, 0), 'Под кроватью'), ('bBike', (5.9, 4.0, 0), 'Велосипед'),
            ('tDoor', (2.4, 4.6, 0), 'Дверь ванной'), ('tMid', (1.5, 5.0, 0), 'Ванная'), ('tHose', (0.7, 5.72, 0), 'Шланг стиралки'), ('tWasher', (0.3, 5.8, 0.85), 'Стиральная машина'), ('tMat', (0.8, 6.1, 0), 'Коврик'), ('tRim', (1.0, 6.23, 0.55), 'Край ванны'),
            ('tTowel', (0.3, 4.6, 0), 'Полотенце'), ('tPipe', (1.1, 3.85, 0), 'Лючок (ванная)')):
        N(nid, at, name)
    for nid, at, name in (('nestIn', (0.3, 3.4, 0), 'Вентблок, низ'), ('shaftUp', (0.3, 3.9, DECK), 'Вентблок, верх'), ('grille', (0.3, 4.38, 2.0), 'Решётка')):
        N(nid, at, name, hole=True)
    E('nest', 'nestIn', 'cover'); E('nestIn', 'shaftUp', 'wall'); E('shaftUp', 'nest2', 'wall'); E('shaftUp', 'grille', 'wall', gate='vent'); E('grille', 'tTowel', 'climb')
    E('nest', 'kMid', 'floor'); E('kMid', 'kTowel', 'floor'); C(['kTowel', 'kWork', 'kCabTop'], 'climb'); E('kCabTop', 'mMid', 'climb')
    E('kMid', 'kSink', 'floor'); E('kSink', 'kSinkIn', 'cover'); E('kSinkIn', 'tPipe', 'wall', gate='riser'); E('tPipe', 'tMid', 'floor')
    E('nest', 'kCableF', 'floor'); E('kCableF', 'kWorkW', 'climb'); E('kMid', 'kTableF', 'floor'); E('kTableF', 'kTable', 'climb'); E('kMid', 'kCurtF', 'floor'); E('kCurtF', 'kSill', 'climb')
    E('kMid', 'kGap', 'floor'); E('kGap', 'lDoor', 'floor'); E('kGap', 'hMid', 'floor'); E('kMid', 'kTv', 'floor'); E('kTv', 'lTvS', 'wall', gate='skirt'); E('lTvS', 'lTvF', 'cover')
    E('nest2', 'mMid', 'floor'); E('mMid', 'mRail', 'floor'); E('mRail', 'mRailTop', 'climb'); E('mRailTop', 'strMid', 'high'); E('strMid', 'cake', 'high'); E('strMid', 'strWin', 'high'); E('strWin', 'lWinF', 'climb')
    E('mMid', 'mPlay', 'floor'); E('mPlay', 'mDress', 'climb'); E('mPlay', 'mStair', 'floor'); E('mRail', 'mScope', 'floor'); E('mStair', 'sMid', 'climb'); E('sMid', 'sBot', 'climb')
    E('sBot', 'lDoor', 'floor'); E('sBot', 'hMid', 'floor'); E('sBot', 'bMid', 'floor')
    E('lDoor', 'lMid', 'floor'); E('lMid', 'lTvF', 'floor'); E('lTvF', 'lTv', 'climb'); E('lMid', 'lClothF', 'floor'); E('lClothF', 'cake', 'climb')
    E('lDoor', 'lShelfF', 'floor'); E('lShelfF', 'lShelfTop', 'climb'); E('lShelfTop', 'cake', 'high'); E('lMid', 'lWinF', 'floor'); E('lWinF', 'lSofaF', 'floor')
    E('lMid', 'lSofaF', 'floor'); E('lSofaF', 'lSofa', 'climb'); E('lSofaF', 'lUnderSofa', 'cover'); E('lSofaF', 'lPot', 'floor'); E('lPot', 'lLeaf', 'climb')
    E('hMid', 'hDoor', 'floor'); E('hDoor', 'hCoat', 'floor'); E('hCoat', 'hShelf', 'climb'); E('hMid', 'tDoor', 'floor')
    E('bMid', 'bDuvet', 'floor'); E('bDuvet', 'bBed', 'climb'); E('bBed', 'bHead', 'climb'); E('bMid', 'bUnder', 'cover'); E('bMid', 'bBike', 'floor'); E('bBike', 'lPot', 'floor')
    E('tDoor', 'tMid', 'floor'); E('tMid', 'tHose', 'floor'); E('tHose', 'tWasher', 'climb'); E('tMid', 'tMat', 'floor'); E('tMat', 'tRim', 'climb'); E('tMid', 'tTowel', 'floor')

    # ---- food: the same counts as in A (38 + 3 heavy + the cake)
    for at, tier, node, what in (((0.9, 2.45, 0), 0, 'kMid', 'крошки у гнезда'), ((1.6, 2.6, 0), 0, 'kMid', 'крошки'), ((1.9, 1.4, 0), 1, 'kTableF', 'под столом'), ((1.1, 3.35, 0), 1, 'kSinkIn', 'под мойкой'),
            ((0.35, 2.8, 0.85), 1, 'kWork', 'у мойки'), ((2.0, 3.06, 0.85), 2, 'kWork', 'у плиты'), ((1.65, 1.3, 0.75), 2, 'kTable', 'на столе'), ((1.05, 0.13, 0.88), 2, 'kSill', 'на подоконнике'),
            ((1.2, 3.45, 2.15), 3, 'kCabTop', 'на шкафчиках'), ((0.3, 1.75, 0.85), 1, 'kWorkW', 'на столешнице'),
            ((1.5, 4.0, DECK), 0, 'mMid', 'крошки на антресоли'), ((2.9, 4.4, DECK), 0, 'mMid', 'крошки на антресоли'), ((3.7, 5.2, DECK), 1, 'mPlay', 'у игрушек'), ((1.2, 5.6, DECK), 1, 'mPlay', 'у игрушек'),
            ((3.9, 3.5, DECK), 1, 'mRail', 'у перил'), ((2.4, 6.6, DECK), 2, 'mDress', 'у комода'),
            ((3.4, 4.6, 0), 0, 'hMid', 'в прихожей'), ((3.4, 5.9, 0), 1, 'hDoor', 'у двери'), ((2.86, 5.6, 1.78), 3, 'hShelf', 'на полке для шапок'), ((4.59, 5.12, 1.28), 2, 'sMid', 'на ступеньке'),
            ((1.6, 5.3, 0), 1, 'tMid', 'в ванной'), ((0.3, 5.8, 0.85), 2, 'tWasher', 'на стиралке'), ((1.2, 6.23, 0.55), 2, 'tRim', 'на краю ванны'),
            ((3.9, 2.95, 0), 1, 'lDoor', 'у входа в гостиную'), ((4.7, 2.6, 0), 1, 'lMid', 'на ковре'), ((7.95, 2.3, 0), 2, 'lUnderSofa', 'под диваном'), ((3.35, 2.2, 0.5), 2, 'lTv', 'на тумбе'),
            ((7.9, 1.3, 0.41), 2, 'lSofa', 'на диване'), ((6.0, 3.42, 2.0), 3, 'lShelfTop', 'на стеллаже'), ((5.3, 1.5, 0.75), 2, 'cake', 'на праздничном столе'), ((6.3, 2.1, 0.75), 3, 'cake', 'на праздничном столе'),
            ((6.6, 0.5, 0), 1, 'lWinF', 'у окна'), ((5.1, 3.95, 0), 1, 'sBot', 'у велосипеда'), ((5.6, 5.7, 0), 1, 'bMid', 'в спальном углу'),
            ((7.4, 5.3, 0.63), 2, 'bBed', 'на кровати'), ((8.36, 4.6, 1.1), 3, 'bHead', 'на изголовье'), ((7.2, 5.0, 0), 2, 'bUnder', 'под кроватью'), ((7.6, 3.15, 0), 1, 'lPot', 'у монстеры')):
        F.add_food(at, tier, node, what=what)
    F.add_food((1.9, 1.5, 0.75), 3, 'kTable', heavy=True, what='батон на столе (тяжёлое)')
    F.add_food((7.6, 4.9, 0.63), 3, 'bBed', heavy=True, what='бутерброд ребёнка (тяжёлое)')
    F.add_food((3.0, 5.9, DECK), 3, 'mPlay', heavy=True, what='печенье на антресоли (тяжёлое)')
    F.cake = dict(at=[5.8, 1.8, 0.75], node='cake', where='на праздничном столе под тросом')
    return F
