# KAN-45: the finish sets of the flat «Двушка» (wallpaper, paint, wall and floor tiles, laminate, linoleum, lining, brick),
# made by the SAME conveyor as the kitchen's own surface sets (KAN-24, Tools/blender/make_own_textures.py): its bake scene,
# its wrap-around maths and its C / N / R packing are used as they are; only the shader and the table of sets are ours.
#   The shader: SourceArt/Blender/textures_own/flat_finish.osl  (Mat = set index, seamless)
#   Output:     SourceArt/Blender/textures_own/T_M4_Ff<Set>_{C,N,R}   (imported by Tools/map4/import_own_textures.py, M4_TEX=Ff)
# Nothing is downloaded or read from outside the project.
# Run: "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P Tools/blender/make_flat_finish.py -- [Set ...]
import os, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "make_own_textures.py")
code = open(SRC, encoding="utf-8").read().rsplit("\nmain()", 1)[0]      # the conveyor without its own run
own = {"__file__": SRC, "__name__": "make_own_textures"}
exec(compile(code, SRC, "exec"), own)

own["OSL"] = os.path.join(own["OWN"], "flat_finish.osl")

# name: (Mat index in flat_finish.osl, size, colour mode). "keep": the shader's own colours.
SETS = {
    "FfWpSprig": (0, 2048, "keep"), "FfWpStripe": (1, 2048, "keep"), "FfWpDamask": (2, 2048, "keep"), "FfWpLinen": (3, 2048, "keep"),
    "FfWpFloral": (4, 2048, "keep"), "FfWpDiamond": (5, 2048, "keep"), "FfWpDots": (6, 2048, "keep"), "FfWpLeaf": (7, 2048, "keep"),
    "FfWpGeo": (8, 2048, "keep"), "FfWallPaint": (9, 1024, "keep"), "FfWhitewash": (10, 1024, "keep"), "FfCeilPanel": (11, 1024, "keep"),
    "FfTileSq10": (12, 2048, "keep"), "FfTileSubway": (13, 2048, "keep"), "FfTileMosaic": (14, 2048, "keep"), "FfTileRect": (15, 2048, "keep"),
    "FfTileSq20": (16, 2048, "keep"), "FfTileBeige": (17, 2048, "keep"), "FfFloorTile30": (18, 2048, "keep"), "FfFloorChecker": (19, 2048, "keep"),
    "FfFloorHex": (20, 2048, "keep"), "FfLam3Strip": (21, 2048, "keep"), "FfLamPlank": (22, 2048, "keep"), "FfDeckPaint": (23, 2048, "keep"),
    "FfLinoGeo": (24, 2048, "keep"), "FfLinoChip": (25, 1024, "keep"), "FfLining": (26, 2048, "keep"), "FfBrickPaint": (27, 2048, "keep"),
    "FfDWall": (28, 512, "nonly"), "FfDGlaze": (29, 512, "nonly"), "FfDWood": (30, 512, "nonly"), "FfDLino": (31, 512, "nonly"),
}
# set: (colour mean: not used, AO mean, roughness mean, normal xy std (encoded))
CAL = {
    "FfWpSprig": (None, None, 0.61, 0.030), "FfWpStripe": (None, None, 0.86, 0.040), "FfWpDamask": (None, None, 0.80, 0.036),
    "FfWpLinen": (None, None, 0.90, 0.050), "FfWpFloral": (None, None, 0.89, 0.030), "FfWpDiamond": (None, None, 0.87, 0.032),
    "FfWpDots": (None, None, 0.89, 0.036), "FfWpLeaf": (None, None, 0.80, 0.036), "FfWpGeo": (None, None, 0.86, 0.030),
    "FfWallPaint": (None, None, 0.86, 0.034), "FfWhitewash": (None, None, 0.95, 0.030), "FfCeilPanel": (None, 0.99, 0.26, 0.022),
    "FfTileSq10": (None, 0.985, 0.17, 0.030), "FfTileSubway": (None, 0.985, 0.17, 0.034), "FfTileMosaic": (None, 0.96, 0.27, 0.060),
    "FfTileRect": (None, 0.99, 0.16, 0.020), "FfTileSq20": (None, 0.99, 0.34, 0.026), "FfTileBeige": (None, 0.99, 0.16, 0.014),
    "FfFloorTile30": (None, 0.985, 0.62, 0.022), "FfFloorChecker": (None, 0.985, 0.63, 0.024), "FfFloorHex": (None, 0.97, 0.45, 0.046),
    "FfLam3Strip": (None, 0.99, 0.37, 0.018), "FfLamPlank": (None, 0.99, 0.40, 0.016), "FfDeckPaint": (None, 0.96, 0.46, 0.038),
    "FfLinoGeo": (None, None, 0.50, 0.016), "FfLinoChip": (None, None, 0.48, 0.016), "FfLining": (None, 0.97, 0.36, 0.036),
    "FfBrickPaint": (None, 0.93, 0.66, 0.070),
    "FfDWall": (None, None, None, 0.150), "FfDGlaze": (None, None, None, 0.060), "FfDWood": (None, None, None, 0.150), "FfDLino": (None, None, None, 0.120),
}
own["SETS"], own["CAL"], own["GREY"], own["PRINT"] = SETS, CAL, {}, {}


def main():
    want = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    bad = [w for w in want if w not in SETS]
    if bad:
        raise SystemExit("unknown sets: %s" % bad)
    S = own["scene"]()
    t0 = time.time()
    n = 0
    for name in SETS:
        if want and name not in want:
            continue
        own["make"](S, name)
        n += 1
    own["log"]("FLATFINISH DONE", n, "%.0fs" % (time.time() - t0))


main()
