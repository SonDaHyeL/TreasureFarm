"""Turns the FBX / WAV packs from Fab into Unreal assets under /Game/FabImports (not committed)."""
import glob, os, re, tarfile, tempfile
import unreal

VAULT = 'C:/ProgramData/Epic/EpicGamesLauncher/VaultCache/FabLibrary/'
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def run(files, dest, options=None, rename=None):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.filename, t.destination_path, t.automated, t.save, t.replace_existing = f, dest, True, True, True
        t.destination_name = (rename or (lambda n: re.sub(r'\W', '_', n)))(os.path.splitext(os.path.basename(f))[0])
        if options: t.options = options
        tasks.append(t)
    tools.import_asset_tasks(tasks)
    return [p for t in tasks for p in t.imported_object_paths]


def fbx(combine, materials):
    o = unreal.FbxImportUI()
    o.import_mesh, o.import_as_skeletal, o.import_materials, o.import_textures = True, False, materials, False
    o.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    d = o.static_mesh_import_data
    d.combine_meshes, d.auto_generate_collision, d.generate_lightmap_u_vs = combine, True, False
    return o


def atlas_material(texture, dest, name):
    path = f'{dest}/{name}'
    if lib.does_asset_exist(path): lib.delete_asset(path)
    m = tools.create_asset(name, dest, unreal.Material, unreal.MaterialFactoryNew())
    t = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample, -400, 0)
    t.texture = texture
    mel.connect_material_property(t, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
    r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 300); r.r = .9
    mel.connect_material_property(r, '', unreal.MaterialProperty.MP_ROUGHNESS)
    m.set_editor_property('used_with_instanced_static_meshes', True)
    mel.recompile_material(m); lib.save_asset(path)
    return m


unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
for key, dest, tex in (('Low_Poly_Simple_Nature', '/Game/FabImports/Nature', 'SimpleNature_Texture_01.png'), ('Low_Poly_Medieval', '/Game/FabImports/Medieval', 'Main_texture.png')):
    root = glob.glob(VAULT + key + '*')[0].replace('\\', '/')
    texture = unreal.load_asset(run([glob.glob(f'{root}/**/{tex}', recursive=True)[0]], dest)[0])
    mat = atlas_material(texture, dest, 'M_Atlas')
    for p in run(sorted(glob.glob(f'{root}/**/*.fbx', recursive=True)), dest, fbx(True, False)):
        mesh = unreal.load_asset(p)
        if isinstance(mesh, unreal.StaticMesh):
            for i in range(len(mesh.static_materials)): mesh.set_material(i, mat)
            lib.save_loaded_asset(mesh)
# The UI sounds only come as a Unity package: an archive of <id>/pathname and <id>/asset
with tempfile.TemporaryDirectory() as out, tarfile.open(glob.glob(VAULT + 'Free_Cozy_UI*/**/*.unitypackage', recursive=True)[0]) as pack:
    for m in [m for m in pack.getmembers() if m.name.endswith('/pathname')]:
        name = os.path.basename(pack.extractfile(m).read().decode().split('\n')[0])
        if name.endswith('.wav'):
            with open(os.path.join(out, name), 'wb') as w: w.write(pack.extractfile(m.name[:-8] + 'asset').read())
    run(glob.glob(out + '/*.wav'), '/Game/FabImports/UISounds')
for p in lib.list_assets('/Game/FabImports'):
    a = unreal.load_asset(p)
    if isinstance(a, unreal.StaticMesh):
        b = a.get_bounding_box(); s = b.max - b.min
        print('IMPORTED', p.split('.')[0], int(s.x), int(s.y), int(s.z), 'minz', int(b.min.z), 'slots', len(a.static_materials))
    else: print('IMPORTED', p.split('.')[0], type(a).__name__)
