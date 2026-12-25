# -*- coding: utf-8 -*-
"""v15.17: the organs and the new tools (metres; origin in the middle of the bottom). blender -b --factory-startup -P Tools/flesh/gore_build.py -> SourceArt/Home/SM_HP_Org*.fbx, SM_HP_Saw/Cleaver/Hammer.fbx"""
import os
H = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "levellab", "home_build.py")
src = open(H, encoding="utf-8").read().split("# ---- the wool carpet")[0].replace("os.path.abspath(__file__)", repr(os.path.abspath(H)))
exec(src)

def lump(o, m, c, fn, nu=36, nv=24):
    """a closed ball bent by fn(unit direction) -> radius vector"""
    def f(u, v):
        a, b = 2 * PI * u, PI * v; d = Vector((S(b) * C(a), S(b) * S(a), C(b))); p = fn(d, a, b); return (c[0] + p[0], c[1] + p[1], c[2] + p[2])
    o.sheet(f, nu, nv, m, 3, 2)
wob = lambda d, k: S(d.x * 5 * k + 1.3) * S(d.y * 4 * k + .4) * .5 + S(d.z * 7 * k + d.x * 3) * .3

# the heart: a cone of muscle, two bumps on top, the vessels
o = Obj("SM_HP_OrgHeart")
def heart(d, a, b):
    r = .043 * (1 + .10 * wob(d, 1)); z = d.z * (.062 if d.z < 0 else .040); k = 1 - .45 * max(0, -d.z) ** 1.5; return (d.x * r * k + .012 * max(0, -d.z), d.y * r * .85 * k, z)
lump(o, "HM_OrgHeart", (0, 0, .07), heart)
o.ball((.020, .0, .100), (.022, .020, .018), "HM_OrgHeart", 18, 12, .1); o.ball((-.022, .004, .100), (.020, .018, .017), "HM_OrgHeart", 18, 12, .1)
o.tube([(.004, 0, .095), (.006, .002, .125), (-.004, .004, .143), (-.022, .006, .146)], [.013, .012, .011, .010], "HM_OrgVessel", 14)
o.tube([(-.012, -.010, .095), (-.016, -.014, .122), (-.028, -.022, .134)], [.010, .009, .008], "HM_OrgVessel", 12)
for k in range(5):
    a = k * 1.3 + .4; o.tube([(.040 * C(a) * (1 - t * .5) + .010 * t, .035 * S(a) * (1 - t * .5), .10 - t * .075) for t in (0, .25, .5, .75, 1)], [.0028, .0026, .0022, .0016, .0008], "HM_OrgFat", 6)
o.prop()
# the liver: a wedge, thick on one side
o = Obj("SM_HP_OrgLiver")
def liver(d, a, b): t = (d.x + 1) / 2; return (d.x * .125, d.y * (.055 + .035 * t) * (1 + .08 * wob(d, 1)), d.z * (.016 + .034 * t) * (1 + .10 * wob(d, 1.3)) + .012 * d.x * d.x - .012 * max(0, 1 - abs(d.x + .1) * 6))
lump(o, "HM_OrgLiver", (0, 0, .05), liver, 48, 28)
o.ball((.02, .045, .022), (.030, .016, .014), "HM_OrgGall", 18, 12, .1)
o.prop()
# the stomach: a bent sack with both its ends
o = Obj("SM_HP_OrgStomach")
P_ = [(-.075, .035, .055), (-.05, .02, .060), (-.02, .0, .055), (.015, -.012, .050), (.050, -.006, .047), (.078, .014, .047), (.092, .036, .050), (.100, .060, .052)]
o.tube(P_, [.010, .030, .043, .044, .036, .024, .013, .010], "HM_OrgStomach", 28); o.tube([(-.055, .025, .085), (-.060, .035, .110), (-.066, .040, .135)], [.013, .010, .010], "HM_OrgStomach", 14)
o.prop()
# a lung (the other one is its mirror)
o = Obj("SM_HP_OrgLung")
def lung(d, a, b): k = 1 - .50 * max(0, d.z) ** 1.6; return (d.x * .045 * k * (1 + .05 * wob(d, 1.4)), d.y * .068 * k * (1 + .06 * wob(d, 1.2)), d.z * (.125 if d.z > 0 else .095) - .012 * max(0, 1 - abs(d.z - d.y * .5 + .1) * 9))
lump(o, "HM_OrgLung", (0, 0, .10), lung, 40, 32); o.tube([(-.035, 0, .125), (-.060, 0, .138), (-.075, 0, .150)], [.011, .009, .008], "HM_OrgVessel", 12)
o.prop()
o = Obj("SM_HP_OrgKidney")
def kid(d, a, b): return (d.x * .028 - .016 * (d.z * d.z) * (1 if d.x < 0 else .6) + (.012 if d.x < 0 else 0) * (1 - abs(d.z)) * 1.2, d.y * .022, d.z * .055)
lump(o, "HM_OrgKidney", (0, 0, .055), kid, 28, 24); o.tube([(-.012, 0, .055), (-.035, .002, .050), (-.050, .004, .036)], [.006, .005, .004], "HM_OrgVessel", 10)
o.prop()
o = Obj("SM_HP_OrgBrain")
def brain(d, a, b):
    g = abs(S(d.x * 17 + S(d.y * 13) * 1.9 + S(d.z * 15) * 1.7)) ** .5; split = max(0, 1 - abs(d.x) * 11) * max(0, d.z + .3); k = 1 + .075 * g - .16 * split; return (d.x * .062 * k, d.y * .078 * k, d.z * (.058 if d.z > 0 else .038) * k)
lump(o, "HM_OrgBrain", (0, 0, .045), brain, 110, 70); o.ball((0, .052, .014), (.034, .022, .018), "HM_OrgBrain", 40, 24, .05); o.tube([(0, .030, .015), (0, .036, -.02)], [.012, .008], "HM_OrgVessel", 12)
o.prop()

# ---- tools: the blade towards -x, the grip at +x
def plate(o, pts, y, m):
    mi = o.mat(m)
    A = [o.v((p[0], -y, p[1])) for p in pts]; B = [o.v((p[0], y, p[1])) for p in pts]; n = len(pts)
    uv = [(p[0] * 4, p[1] * 4) for p in pts]
    o.face(A, uv, mi, False); o.face(B[::-1], uv[::-1], mi, False)
    for i in range(n): j = (i + 1) % n; o.face([A[i], B[i], B[j], A[j]], [(0, 0), (0, .02), (1, .02), (1, 0)], mi, False)
o = Obj("SM_HP_Saw")
teeth = []
N = 58
for i in range(N): x = -.36 + .36 * i / N; teeth += [(x, .0), (x + .36 / N * .5, -.006)]
# the plate as quads (a concave polygon does not fill well): the back and the teeth apart
for i in range(12):
    x0, x1 = -.36 + .03 * i, -.36 + .03 * (i + 1); z = lambda x: .055 + .065 * (x + .36) / .36
    plate(o, [(x0, 0), (x1, 0), (x1, z(x1)), (x0, z(x0))], .0007, "HM_Steel")
for i in range(N): x = -.36 + .36 * i / N; plate(o, [(x, 0), (x + .0031, -.006), (x + .36 / N, 0)], .0009, "HM_Steel")
o.tube([(.0, 0, .010), (.0, 0, .115), (.030, 0, .130), (.060, 0, .122), (.095, 0, .085), (.100, 0, .035), (.070, 0, .004), (.030, 0, -.004)], .0135, "HM_ToolWood", 14, loop=True)
o.tube([(.052, 0, .122), (.060, 0, .06), (.052, 0, .0)], [.013, .016, .014], "HM_ToolWood", 14)
for z in (.035, .075, .10): o.tube([(-.012, -.006, z), (-.012, .006, z)], .005, "HM_Steel", 10)
o.prop()
o = Obj("SM_HP_Cleaver")
for i in range(10):
    x0, x1 = -.185 + .0185 * i, -.185 + .0185 * (i + 1); lo = lambda x: -.004 * (1 - ((x + .0925) / .0925) ** 2)
    plate(o, [(x0, lo(x0) + .012), (x1, lo(x1) + .012), (x1, .092), (x0, .092)], .0022, "HM_Steel"); plate(o, [(x0, lo(x0)), (x1, lo(x1)), (x1, lo(x1) + .012), (x0, lo(x0) + .012)], .0009, "HM_Steel")
o.box((-.004, -.010, .052), (.016, .010, .094), "HM_Steel", .003)
o.tube([(.012, 0, .074), (.05, 0, .076), (.09, 0, .073), (.13, 0, .070), (.145, 0, .068)], [.012, .0145, .0135, .016, .011], "HM_ToolWood", 16)
for x in (.035, .075, .115): o.tube([(x, -.0155, .074), (x, .0155, .074)], .0035, "HM_Steel", 10)
o.prop()
o = Obj("SM_HP_Hammer")
o.tube([(.17, 0, .0), (.10, 0, .0), (.0, 0, .0), (-.10, 0, .0), (-.145, 0, .0)], [.013, .0155, .0125, .010, .0095], "HM_ToolWood", 16)
o.box((-.160, -.013, -.018), (-.128, .013, .020), "HM_Steel", .004)
o.tube([(-.144, 0, .018), (-.144, 0, .040), (-.144, 0, .046), (-.144, 0, .060)], [.010, .010, .0155, .0155], "HM_Steel", 18)
o.tube([(-.144, 0, -.016), (-.146, 0, -.036), (-.150, 0, -.062)], [.011, .009, .003], "HM_Steel", 14)
o.prop()
print("GORE DONE")
