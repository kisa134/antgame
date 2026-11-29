# KAN-45: brings the finish of the flat «Двушка» into the project, with the importers the kitchen's own sets and props use:
#   1. the texture sets  SourceArt/Blender/textures_own/T_M4_Ff*  -> /Game/Map4/Textures   (Tools/map4/import_own_textures.py)
#   2. the joinery       SourceArt/Map4/props/SM_Fin_*            -> /Game/Map4/Props      (Tools/map4/import_m4_props.py)
#   3. /Game/Map4/Materials/M_M4_W: M_M4 with the picture laid UPRIGHT on walls (u along the wall, v up, on both wall
#      directions; M_M4 turns it by 90 degrees between the two). It is built by the code of Tools/map4/make_m4_materials.py
#      itself - the same graph, the same state layer (AntState: wet, dirt, char ...) - only the three projections differ.
#      No other material is touched.
#   FLATFIN_ONLY=tex,props,mat limits the steps.
# Run: UnrealEditor-Cmd.exe AntKitchen.uproject -run=pythonscript -script=Tools/map4/import_flat_finish.py
import unreal, os, glob

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
HERE = os.path.join(PROJ, "Tools", "map4")
only = [s for s in os.environ.get("FLATFIN_ONLY", "tex,props,mat").split(",") if s]


def run(script, cut=None, env=None):
    for k, v in (env or {}).items():
        os.environ[k] = v
    src = open(os.path.join(HERE, script), encoding="utf-8").read()
    if cut:
        src = src[:src.index(cut)]
    ns = {"__file__": os.path.join(HERE, script), "__name__": "flat_finish_import"}
    exec(compile(src, script, "exec"), ns)
    return ns


if "tex" in only:
    own = os.path.join(PROJ, "SourceArt", "Blender", "textures_own")
    sets = sorted({os.path.basename(f)[5:-6] for f in glob.glob(os.path.join(own, "T_M4_Ff*"))})
    unreal.log("FLATFIN texture sets: %s" % ",".join(sets))
    run("import_own_textures.py", env={"M4_TEX": ",".join(sets)})

if "props" in only:
    props = sorted(os.path.basename(d) for d in glob.glob(os.path.join(PROJ, "SourceArt", "Map4", "props", "SM_Fin_*")))
    unreal.log("FLATFIN props: %s" % ",".join(props))
    run("import_m4_props.py", env={"M4_PROPS": ",".join(props)})

if "mat" in only:
    ns = run("make_m4_materials.py", cut="\nONLY_FX = ", env={"M4_ONLY_MATS": "1"})   # its definitions only: nothing is built yet
    W_HEAD_W = r"""
float3 bw = pow(abs(N), 6.0);
bw /= max(bw.x + bw.y + bw.z, 1e-4);
float2 uvX = float2(W.y, -W.z) / S, uvY = float2(W.x, -W.z) / S, uvZ = W.xy / S;
"""
    assert ns["W_HEAD"] in ns["COLOR"] and ns["W_HEAD"] in ns["ORM"]
    ns["COLOR"] = ns["COLOR"].replace(ns["W_HEAD"], W_HEAD_W)
    ns["ORM"] = ns["ORM"].replace(ns["W_HEAD"], W_HEAD_W)
    # the normal: the same whiteout blend, the tangent frames of the upright projections (u = +Y or +X, v = -Z)
    ns["NORMAL"] = W_HEAD_W + r"""
float2 dX = float2(W.y, -W.z) / DS, dY = float2(W.x, -W.z) / DS, dZ = W.xy / DS;
float3 tX, tY, tZ;
tX.xy = (Texture2DSample(TN, TNSampler, uvX).xy * 2.0 - 1.0) * NStr + (Texture2DSample(TD, TDSampler, dX).xy * 2.0 - 1.0) * DStr;
tY.xy = (Texture2DSample(TN, TNSampler, uvY).xy * 2.0 - 1.0) * NStr + (Texture2DSample(TD, TDSampler, dY).xy * 2.0 - 1.0) * DStr;
tZ.xy = (Texture2DSample(TN, TNSampler, uvZ).xy * 2.0 - 1.0) * NStr + (Texture2DSample(TD, TDSampler, dZ).xy * 2.0 - 1.0) * DStr;
tX.z = sqrt(saturate(1.0 - dot(tX.xy, tX.xy)));
tY.z = sqrt(saturate(1.0 - dot(tY.xy, tY.xy)));
tZ.z = sqrt(saturate(1.0 - dot(tZ.xy, tZ.xy)));
float3 nX = float3(abs(tX.z) * N.x, N.y + tX.x, N.z - tX.y);
float3 nY = float3(N.x + tY.x, abs(tY.z) * N.y, N.z - tY.y);
float3 nZ = float3(tZ.xy + N.xy, abs(tZ.z) * N.z);
return normalize(nX * bw.x + nY * bw.y + nZ * bw.z);
"""
    ns["build_m4"]("M_M4_W")

unreal.log("FLATFIN_IMPORT_DONE")
