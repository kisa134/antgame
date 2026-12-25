# v15.13: /Game/Look/M_BodyLens, the wide cheap lens of the "real" picture (AntLook.cpp): a barrel, soft corners.
# Run: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<path>/make_lens.py" -unattended -nosplash -AllowCommandletRendering
import unreal
MEL, EAL, AT = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools()
P = "/Game/Look/M_BodyLens"
if EAL.does_asset_exist(P): EAL.delete_asset(P)
m = AT.create_asset("M_BodyLens", "/Game/Look", unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
for loc in ("BL_SCENE_COLOR_AFTER_TONEMAPPING", "BL_AFTER_TONEMAPPING"):
    if hasattr(unreal.BlendableLocation, loc): m.set_editor_property("blendable_location", getattr(unreal.BlendableLocation, loc)); unreal.log("ANTLOOK at " + loc); break
uv = MEL.create_material_expression(m, unreal.MaterialExpressionScreenPosition, -1100, 0)
def warp(k, y):
    c = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -800, y)
    # the edges are pulled in, the middle stays; scaled so that the corners never show anything outside the picture
    c.set_editor_property("code", "float2 p=UV-.5; float r=dot(p,p); float k=%f; return .5+p*(1+k*r)/(1+k*.5);" % k)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    i = unreal.CustomInput(); i.set_editor_property("input_name", "UV"); c.set_editor_property("inputs", [i])
    if not MEL.connect_material_expressions(uv, "ViewportUV", c, "UV"): MEL.connect_material_expressions(uv, "", c, "UV")
    s = MEL.create_material_expression(m, unreal.MaterialExpressionSceneTexture, -500, y)
    s.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0); s.set_editor_property("filtered", True)
    ok = MEL.connect_material_expressions(c, "", s, "UVs") or MEL.connect_material_expressions(c, "", s, "Coordinates")
    unreal.log("ANTLOOK uv linked %s" % ok)
    k3 = MEL.create_material_expression(m, unreal.MaterialExpressionComponentMask, -250, y)
    for n, v in zip("rgba", (True, True, True, False)): k3.set_editor_property(n, v)
    MEL.connect_material_expressions(s, "Color", k3, "")
    return k3
MEL.connect_material_property(warp(0.34, 0), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(m); EAL.save_loaded_asset(m); unreal.log("ANTLOOK lens made")
