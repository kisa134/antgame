# v15.15: SourceArt/Home -> /Game/Home: the models of the lived-in flat, their pictures, four small materials and an instance per slot.
# Run: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<path>/home_import.py" -unattended -nosplash -AllowCommandletRendering
import unreal, os, glob
MEL, EAL, AT = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools()
PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); SRC = os.path.join(PROJ, "SourceArt", "Home"); DST = "/Game/Home"
MP = unreal.MaterialProperty

def task(f, name, opts=None):
    t = unreal.AssetImportTask()
    for k, v in (("filename", f), ("destination_path", DST), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", True)): t.set_editor_property(k, v)
    if opts: t.set_editor_property("options", opts)
    AT.import_asset_tasks([t]); return unreal.load_asset(DST + "/" + name)

tex = {}
for f in sorted(glob.glob(os.path.join(SRC, "T_H*.png"))):
    n = os.path.basename(f)[:-4]; tex[n] = task(f, n)

def material(name, kind):
    p = DST + "/" + name
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    m = AT.create_asset(name, DST, unreal.Material, unreal.MaterialFactoryNew())
    def ex(c, x, y): return MEL.create_material_expression(m, c, x, y)
    def par(n, v, x, y): e = ex(unreal.MaterialExpressionScalarParameter, x, y); e.set_editor_property("parameter_name", n); e.set_editor_property("default_value", v); return e
    uv = ex(unreal.MaterialExpressionTextureCoordinate, -1100, 0); sc = par("Tile", 1.0, -1100, 120); mu = ex(unreal.MaterialExpressionMultiply, -900, 0)
    MEL.connect_material_expressions(uv, "", mu, "A"); MEL.connect_material_expressions(sc, "", mu, "B")
    t = ex(unreal.MaterialExpressionTextureSampleParameter2D, -700, 0); t.set_editor_property("parameter_name", "C"); t.set_editor_property("texture", tex["T_HD_Water"] if kind == "decal" else tex["T_HM_Lace"] if kind == "lace" else tex["T_HM_Paint"])
    MEL.connect_material_expressions(mu, "", t, "UVs")
    ti = ex(unreal.MaterialExpressionVectorParameter, -700, 260); ti.set_editor_property("parameter_name", "Tint"); ti.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    c = ex(unreal.MaterialExpressionMultiply, -400, 0); MEL.connect_material_expressions(t, "RGB", c, "A"); MEL.connect_material_expressions(ti, "", c, "B")
    MEL.connect_material_property(c, "", MP.MP_BASE_COLOR)
    r = par("Rough", 0.8, -400, 200); MEL.connect_material_property(r, "", MP.MP_ROUGHNESS)
    if kind == "decal":
        m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT); m.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
        s = par("Strength", 1.0, -400, 320); o = ex(unreal.MaterialExpressionMultiply, -200, 300); MEL.connect_material_expressions(t, "A", o, "A"); MEL.connect_material_expressions(s, "", o, "B"); MEL.connect_material_property(o, "", MP.MP_OPACITY)
    else:
        MEL.connect_material_property(par("Metal", 0.0, -400, 400), "", MP.MP_METALLIC)
        MEL.connect_material_property(par("Spec", 0.4, -400, 500), "", MP.MP_SPECULAR)
    if kind in ("two", "lace"):
        m.set_editor_property("two_sided", True); m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        tr = par("Through", 0.35, -400, 620); sb = ex(unreal.MaterialExpressionMultiply, -200, 600); MEL.connect_material_expressions(c, "", sb, "A"); MEL.connect_material_expressions(tr, "", sb, "B"); MEL.connect_material_property(sb, "", MP.MP_SUBSURFACE_COLOR)
    if kind in ("lace", "cut"):
        m.set_editor_property("two_sided", True); m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED); m.set_editor_property("dither_opacity_mask", True); MEL.connect_material_property(t, "A", MP.MP_OPACITY_MASK)
    MEL.recompile_material(m); EAL.save_loaded_asset(m); return m

M = {"one": material("M_Home", "one"), "two": material("M_HomeCloth", "two"), "lace": material("M_HomeLace", "lace"), "cut": material("M_HomeCut", "cut"), "decal": material("M_HomeDecal", "decal")}
# slot: (material, picture, tint, roughness, metal, tile, through)
L = {
    "HM_Carpet": ("two", "Carpet", (.80, .78, .76), .97, 0, 1, .02), "HM_Lace": ("lace", "Lace", (1, .99, .95), .9, 0, 1, .9), "HM_Paint": ("one", "Paint", (.92, .90, .82), .42, 0, .45, 0),
    "HM_Steel": ("one", "Plain", (.55, .55, .56), .35, 1, 1, 0), "HM_Rust": ("one", "Rust", (1, 1, 1), .85, 0, 1, 0), "HM_YellowPaint": ("one", "Paint", (.86, .62, .14), .45, 0, 1, 0),
    "HM_RedPlastic": ("one", "Plain", (.55, .05, .04), .4, 0, 1, 0), "HM_BluePlastic": ("one", "Plain", (.06, .18, .50), .4, 0, 1, 0), "HM_PlasticOld": ("one", "Plain", (.80, .74, .60), .45, 0, 1, 0),
    "HM_MeterGrey": ("one", "Paint", (.52, .53, .52), .5, 0, 1, 0), "HM_Glass": ("one", "Plain", (.05, .06, .07), .08, 0, 1, 0), "HM_Rubber": ("one", "Plain", (.03, .03, .035), .6, 0, 1, 0),
    "HM_CordBrown": ("one", "Plain", (.12, .07, .04), .7, 0, 1, 0), "HM_Cord": ("one", "Plain", (.82, .80, .74), .6, 0, 1, 0), "HM_Twine": ("one", "Plain", (.52, .38, .20), .95, 0, 1, 0),
    "HM_Shade": ("two", "Linen", (.95, .42, .13), .9, 0, .5, .9), "HM_Fringe": ("one", "Plain", (.72, .40, .13), .8, 0, 1, 0), "HM_Towel": ("two", "Towel", (1, 1, 1), .95, 0, 1, .3),
    "HM_Floral": ("two", "Floral", (.92, .92, .92), .92, 0, 1, .15), "HM_Linen": ("two", "Linen", (.95, .95, .93), .92, 0, 1, .4), "HM_Leather": ("one", "Leather", (1, 1, 1), .55, 0, 1, 0),
    "HM_LeatherDark": ("one", "Leather", (.35, .30, .28), .55, 0, 1, 0), "HM_Cardboard": ("one", "Cardboard", (1, 1, 1), .92, 0, 1, 0), "HM_Tape": ("one", "Plain", (.62, .47, .25), .3, 0, 1, 0),
    "HM_Crystal": ("one", "Plain", (.62, .70, .74), .04, .35, 1, 0),
    "HM_Doily": ("cut", "Doily", (.95, .93, .88), .95, 0, 1, 0), "HM_Porcelain": ("one", "Plain", (.92, .91, .88), .12, 0, 1, 0), "HM_Runner": ("one", "Runner", (1, 1, 1), .97, 0, 1, 0),
    "HM_RagRug": ("one", "RagRug", (1, 1, 1), .97, 0, 1, 0), "HM_Bag": ("two", "Bag", (.95, .95, .95), .25, 0, 1, .5), "HM_Onion": ("one", "Onion", (1, 1, 1), .35, 0, 1, 0),
}
def inst(name, parent, C, tint=None, **k):
    p = DST + "/" + name
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    mi = AT.create_asset(name, DST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()); MEL.set_material_instance_parent(mi, parent)
    MEL.set_material_instance_texture_parameter_value(mi, "C", C)
    if tint: MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
    for a, b in k.items(): MEL.set_material_instance_scalar_parameter_value(mi, a, b)
    EAL.save_loaded_asset(mi); return mi
MI = {s: inst("MI_" + s, M[d[0]], tex["T_HM_" + d[1]], d[2], Rough=d[3], Metal=d[4], Tile=d[5], Through=d[6]) for s, d in L.items()}
for n in ("Water", "Hand", "Soot", "Scuff", "Base", "Mold", "Crack", "Seam"): inst("MI_HD_" + n, M["decal"], tex["T_HD_" + n], Rough=.9, Strength={"Crack": .55, "Water": .8}.get(n, 1.0))

for f in sorted(glob.glob(os.path.join(SRC, "SM_H[MP]_*.fbx"))):
    n = os.path.basename(f)[:-4]; o = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)): o.set_editor_property(k, v)
    sm = o.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False)): sm.set_editor_property(k, v)
    mesh = task(f, n, o)
    slots = mesh.get_editor_property("static_materials")
    for i, s in enumerate(slots):
        key = str(s.get_editor_property("material_slot_name")); mi = MI.get(key) or MI.get(str(s.get_editor_property("imported_material_slot_name")))
        if mi: mesh.set_material(i, mi)
        else: unreal.log_warning("HOMEIMP no look for %s in %s" % (key, n))
    b = mesh.get_editor_property("body_setup"); b.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    if n.startswith("SM_HP_"): mesh.set_editor_property("allow_cpu_access", True)   # (it is cut into pieces when it breaks)
    EAL.save_loaded_asset(mesh); bb = mesh.get_bounding_box(); unreal.log("HOMEIMP %s slots %d box %s %s" % (n, len(slots), bb.min, bb.max))
unreal.log("HOMEIMP DONE")
