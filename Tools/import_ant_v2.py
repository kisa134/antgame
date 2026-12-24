# v15.0: the new ant (Tools/blender/ant_v2.py): SourceArt/Blender/ant_v2 -> /Game/Ant/SM_AntV2_*, its textures and MI_AntV2 in /Game/Ant/V2.
import unreal, os, glob
PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJ, "SourceArt", "Blender", "ant_v2")
EAL = unreal.EditorAssetLibrary; MEL = unreal.MaterialEditingLibrary; AT = unreal.AssetToolsHelpers.get_asset_tools()
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX false")
def task(f, dest, name, opts=None):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f, destination_path=dest, destination_name=name, automated=True, replace_existing=True, save=True).items(): t.set_editor_property(k, v)
    if opts: t.set_editor_property("options", opts)
    AT.import_asset_tasks([t]); return unreal.load_asset(dest + "/" + name)
tex = {}
for key, f, srgb, comp in (("BaseColor", "T_AntV2_BaseColor", True, unreal.TextureCompressionSettings.TC_DEFAULT), ("Normal", "T_AntV2_N", False, unreal.TextureCompressionSettings.TC_NORMALMAP), ("Roughness", "T_AntV2_Roughness", False, unreal.TextureCompressionSettings.TC_GRAYSCALE)):
    a = task(os.path.join(SRC, "tex", f + ".png"), "/Game/Ant/V2", f)
    a.set_editor_property("compression_settings", comp); a.set_editor_property("srgb", srgb)
    if key == "Normal": a.set_editor_property("flip_green_channel", True)
    EAL.save_loaded_asset(a); tex[key] = a
p = "/Game/Ant/V2/MI_AntV2"
if not EAL.does_asset_exist(p): AT.create_asset("MI_AntV2", "/Game/Ant/V2", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
mi = unreal.load_asset(p); MEL.set_material_instance_parent(mi, unreal.load_asset("/Game/Meshy/M_MeshyPBR"))
for k, a in tex.items(): MEL.set_material_instance_texture_parameter_value(mi, k, a)
blk = unreal.load_asset("/Engine/EngineResources/Black")
f = os.path.join(PROJ, "Saved", "black_g.png")
import struct, zlib
raw = b"".join(b"\0" + b"\0" * 8 for _ in range(8)); ch = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
open(f, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", 8, 8, 8, 0, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw)) + ch(b"IEND", b""))
b = task(f, "/Game/Ant/V2", "T_AntV2_NoMetal"); b.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE); b.set_editor_property("srgb", False); EAL.save_loaded_asset(b)
MEL.set_material_instance_texture_parameter_value(mi, "Metallic", b); EAL.save_loaded_asset(mi)
for fbx in sorted(glob.glob(os.path.join(SRC, "SM_AntV2_*.fbx"))):
    n = os.path.splitext(os.path.basename(fbx))[0]
    o = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items(): o.set_editor_property(k, v)
    s = o.get_editor_property("static_mesh_import_data")
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, remove_degenerates=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, build_nanite=True).items(): s.set_editor_property(k, v)
    m = task(fbx, "/Game/Ant/" + n, n, o); m.set_material(0, mi); EAL.save_loaded_asset(m); q = m.get_bounding_box()
    unreal.log_warning("ANTV2 %s tris %d (%.1f %.1f %.1f)..(%.1f %.1f %.1f)" % (n, m.get_num_triangles(0), q.min.x, q.min.y, q.min.z, q.max.x, q.max.y, q.max.z))
unreal.log_warning("ANTV2 DONE")
