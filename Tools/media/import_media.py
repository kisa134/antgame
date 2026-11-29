# KAN-46. Imports the flat's pictures and small screens (Tools/media/make_media.py -> SourceArt/Media/tex) into /Game/Media/Textures.
# Run: UnrealEditor-Cmd.exe AntKitchen.uproject -run=pythonscript -script=Tools/media/import_media.py
import unreal, os, glob
PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
DEST = "/Game/Media/Textures"

n = 0
for f in sorted(glob.glob(os.path.join(PROJ, "SourceArt", "Media", "tex", "T_Media_*.png"))):
    name = os.path.splitext(os.path.basename(f))[0]
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", f)
    t.set_editor_property("destination_path", DEST)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    AT.import_asset_tasks([t])
    a = unreal.load_asset(DEST + "/" + name)
    if not a:
        unreal.log_warning("MEDIAIMP failed " + f); continue
    a.set_editor_property("srgb", True)
    a.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    EAL.save_asset(a.get_path_name()); n += 1
unreal.log("MEDIAIMP textures %d" % n)
