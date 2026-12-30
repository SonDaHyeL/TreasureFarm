"""Turns the parts of the Creative Characters pack from Fab into skeletal meshes on one skeleton, under /Game/FabImports/People (not committed)."""
import glob, os, re
import unreal

VAULT = 'C:/ProgramData/Epic/EpicGamesLauncher/VaultCache/FabLibrary/'
DEST = '/Game/FabImports/People'
tools, lib, mel = unreal.AssetToolsHelpers.get_asset_tools(), unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
root = glob.glob(VAULT + 'Creative_Characters*/fbx/source_extracted/Separate_assets_fbx_extracted/*')[0].replace('\\', '/')


def run(file, options=None):
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.automated, t.save, t.replace_existing = file, DEST, True, True, True
    t.destination_name = re.sub(r'\W', '_', os.path.splitext(os.path.basename(file))[0])
    if options: t.options = options
    tools.import_asset_tasks([t])
    return [unreal.load_asset(p) for p in t.imported_object_paths]


def material(texture):
    path = f'{DEST}/M_People'
    if lib.does_asset_exist(path): lib.delete_asset(path)
    m = tools.create_asset('M_People', DEST, unreal.Material, unreal.MaterialFactoryNew())
    t = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -400, 0)
    t.texture = texture
    c = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, 150)
    c.set_editor_property('parameter_name', 'Tint')
    c.set_editor_property('default_value', unreal.LinearColor(1, 1, 1, 1))
    x = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -200, 0)
    mel.connect_material_expressions(t, 'RGB', x, 'A')
    mel.connect_material_expressions(c, '', x, 'B')
    mel.connect_material_property(x, '', unreal.MaterialProperty.MP_BASE_COLOR)
    r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 300); r.r = .85
    mel.connect_material_property(r, '', unreal.MaterialProperty.MP_ROUGHNESS)
    m.set_editor_property('used_with_skeletal_mesh', True)
    mel.recompile_material(m); lib.save_asset(path)
    return m


look = material(run(root + '/Textures_4.png')[0])
skeleton = None
for f in sorted(glob.glob(root + '/*.fbx')):  # Body_010 comes first and brings the skeleton
    o = unreal.FbxImportUI()
    o.import_mesh, o.import_as_skeletal, o.import_materials, o.import_textures, o.import_animations = True, True, False, False, False
    o.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    o.create_physics_asset, o.skeleton = False, skeleton
    for a in run(f, o):
        if not isinstance(a, unreal.SkeletalMesh): continue
        skeleton = skeleton or a.skeleton
        mats = a.materials
        for i in range(len(mats)): mats[i] = unreal.SkeletalMaterial(look, mats[i].material_slot_name)
        a.set_editor_property('materials', mats)
        lib.save_loaded_asset(a)
        b = a.get_bounds(); c, e = b.origin, b.box_extent
        unreal.log(f'FARM {a.get_name()} mid {c.x:.0f} {c.y:.0f} {c.z:.0f} half {e.x:.0f} {e.y:.0f} {e.z:.0f} skeleton {a.skeleton == skeleton} slots {len(mats)}')
lib.save_loaded_asset(skeleton)
