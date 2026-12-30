"""Builds the whole farm map: /Game/Farm/Maps/Farm. Run again after changing farm_land.py or this file.
It starts from an empty map every time, so changes made by hand in the editor are lost: copy the map first."""
import importlib, math, os, random, struct, sys, zlib
import unreal
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import farm_land as land
importlib.reload(land)

ROOT, FAB, VRS, ANI = '/Game/Farm', '/Game/FabImports/', '/Game/VRS_LowPolyNatureEssentials/Meshes/Env/', '/Game/Animals/Meshes/SM_'
lib, mel, tools = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rnd = random.Random(21)
V, ground, noise = unreal.Vector, land.ground, land.noise


def rgb(h): return tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4))


GRASS, GRASS2, WOODS, DIRT, SAND, SOIL, MEADOW = map(rgb, ('7fae45', '93bd4f', '5f9140', 'c79a62', 'd3b97f', '7d5233', 'a5c454'))
ROCK, ROCK2, TAN, SNOW = map(rgb, ('8f8478', '7b7269', 'a99a83', 'f2f5f8'))
RED, DARKRED, TRIM, WOOD, DARKWOOD, STONE, ROOF, METAL = map(rgb, ('b8352b', '9c2a22', 'f0e6d2', '9a6a3e', '6b4526', '9d978d', '8a3b2e', 'b9c0c4'))


def mix(a, b, t): return tuple(x + (y - x) * t for x, y in zip(a, b))


# ------------------------------------------------------------ Empty map first, then our own old assets can go
os.makedirs(unreal.Paths.project_content_dir() + 'Farm/Maps', exist_ok=True)
world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
for d in ('Meshes', 'Materials'):
    if lib.does_directory_exist(f'{ROOT}/{d}'): lib.delete_directory(f'{ROOT}/{d}')


# ------------------------------------------------------------ Ground picture: paths, field, sand
def paint():
    n = 1024
    m = 2 * land.HALF / n
    near = [[9.0] * n for _ in range(n)]   # Distance to a path
    for line in land.PATHS + [land.TRAIL, land.RAMPS]:
        for p, q in zip(line, line[1:]):
            dx, dy = q[0] - p[0], q[1] - p[1]
            l2 = dx * dx + dy * dy or 1
            for i in range(max(0, int((min(p[0], q[0]) - 5 + land.HALF) / m)), min(n, int((max(p[0], q[0]) + 5 + land.HALF) / m))):
                x = (i + .5) * m - land.HALF
                for j in range(max(0, int((min(p[1], q[1]) - 5 + land.HALF) / m)), min(n, int((max(p[1], q[1]) + 5 + land.HALF) / m))):
                    y = (j + .5) * m - land.HALF
                    t = min(1, max(0, ((x - p[0]) * dx + (y - p[1]) * dy) / l2))
                    d = math.hypot(x - p[0] - dx * t, y - p[1] - dy * t)
                    if d < near[i][j]: near[i][j] = d
    rows = []
    for i in range(n - 1, -1, -1):  # North at the top
        x = (i + .5) * m - land.HALF
        row = bytearray(b'\0')
        for j in range(n):
            y = (j + .5) * m - land.HALF
            c = mix(GRASS, GRASS2, .5 + .5 * noise(x, y, 21, 20))
            c = mix(c, WOODS, .8 * land.smooth(-52, -70, y + 6 * noise(x, y, 12, 21)) * land.smooth(62, 40, x))
            c = mix(c, MEADOW, .75 * land.smooth(-42, -56, x + 6 * noise(x, y, 14, 22)) * land.smooth(-60, -50, y))
            if land.FIELD[0] <= x <= land.FIELD[1] and land.FIELD[2] <= y <= land.FIELD[3]: c = mix(SOIL, DARKWOOD, .5 + .5 * math.sin(x * math.pi / 1.3))
            if -14 < x < 17 and -21 < y < 2: c = mix(c, DIRT, .55 * land.smooth(1, .6, math.hypot((x - 5) / 12, (y + 10) / 10) + .1 * noise(x, y, 5, 23)))
            if -46 < x < 5 and 36 < y < 76: c = mix(c, SAND, land.smooth(1.42, 1.22, land.pond_at(x, y)))
            if -14 < x < 98 and 24 < y < 63: c = mix(c, SAND, land.smooth(4.6, 3.2, land.along(land.STREAM, x, y, 5)[0]))
            d = near[i][j] + .55 * noise(x, y, 3.5, 24)
            c = mix(c, DIRT, land.smooth(2.5, 1.9, d))
            f = 1 + .035 * noise(x, y, 2.2, 25)
            row += bytes(min(255, int(255 * v * f)) for v in c)
        rows.append(bytes(row))
    chunk = lambda k, d: struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d))
    path = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'T_Ground.png'
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', n, n, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(b''.join(rows), 6)) + chunk(b'IEND', b''))
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.automated, t.save, t.replace_existing = path, f'{ROOT}/Materials', True, True, True
    tools.import_asset_tasks([t])
    return unreal.load_asset(f'{ROOT}/Materials/T_Ground')


def farm_material():
    """Vertex colour alpha 1: plain colour. Alpha 0: the ground picture, brightened or darkened a little by the colour."""
    m = tools.create_asset('M_Farm', f'{ROOT}/Materials', unreal.Material, unreal.MaterialFactoryNew())
    node = lambda c, x, y: mel.create_material_expression(m, c, x, y)
    pic, vc = node(unreal.MaterialExpressionTextureSample, -900, 0), node(unreal.MaterialExpressionVertexColor, -900, 300)
    pic.texture = paint()
    two, tint, pick = node(unreal.MaterialExpressionConstant, -700, 400), node(unreal.MaterialExpressionMultiply, -500, 100), node(unreal.MaterialExpressionLinearInterpolate, -250, 100)
    bright = node(unreal.MaterialExpressionMultiply, -650, 250)
    two.r = 2
    C = mel.connect_material_expressions
    C(vc, '', bright, 'A'); C(two, '', bright, 'B')
    C(pic, 'RGB', tint, 'A'); C(bright, '', tint, 'B')
    C(tint, '', pick, 'A'); C(vc, '', pick, 'B'); C(vc, 'A', pick, 'Alpha')
    mel.connect_material_property(pick, '', unreal.MaterialProperty.MP_BASE_COLOR)
    rough, spec = node(unreal.MaterialExpressionConstant, -250, 300), node(unreal.MaterialExpressionConstant, -250, 400)
    rough.r, spec.r = .95, .1
    mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(spec, '', unreal.MaterialProperty.MP_SPECULAR)
    m.set_editor_property('used_with_instanced_static_meshes', True)
    mel.recompile_material(m); lib.save_loaded_asset(m)
    return m


def water(name, kind, **scalars):
    m = tools.create_asset(name, f'{ROOT}/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(m, unreal.load_asset(f'/Game/SphereXWater/Materials/Presets/MI_SxWater_{kind}_ClearMountain'))
    for k, v in scalars.items(): mel.set_material_instance_scalar_parameter_value(m, k, v)
    mel.update_material_instance(m); lib.save_loaded_asset(m)
    return m


# ------------------------------------------------------------ Faceted meshes with plain colours (sizes in metres)
def linear(c): return tuple(v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4 for v in c)


class Shape:
    def __init__(self): self.p, self.n, self.uv, self.c, self.t = [], [], [], [], []

    def tri(self, a, b, c, col, alpha=1, out=None, uv=None):
        u, w = [b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)]
        n = (u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0])
        l = math.sqrt(sum(k * k for k in n))
        if l < 1e-9: return
        n = [k / l for k in n]
        if sum(p * q for p, q in zip(n, out or (0, 0, 1))) < 0: b, c, n = c, b, [-k for k in n]
        i = len(self.p)
        lin = linear(col)
        for v in (a, b, c):
            self.p.append(V(v[0] * 100, v[1] * 100, v[2] * 100)); self.n.append(V(*n)); self.c.append(unreal.LinearColor(*lin, alpha))
            self.uv.append(unreal.Vector2D((v[1] + land.HALF) / (2 * land.HALF), 1 - (v[0] + land.HALF) / (2 * land.HALF)) if not uv else unreal.Vector2D(*uv(v)))
        self.t.append(unreal.IntVector(i, i + 2, i + 1))  # Unreal faces are clockwise

    def solid(self, pts, faces, col):
        mid = [sum(p[k] for p in pts) / len(pts) for k in range(3)]
        for f in faces:
            fm = [sum(pts[i][k] for i in f) / len(f) for k in range(3)]
            for k in range(1, len(f) - 1): self.tri(pts[f[0]], pts[f[k]], pts[f[k + 1]], col, 1, [a - b for a, b in zip(fm, mid)])

    def box(self, at, size, col, roll=0, pitch=0, yaw=0):
        """Rolls around x, then pitches around y, then turns around z (degrees)."""
        pts = []
        for sx in (-.5, .5):
            for sy in (-.5, .5):
                for sz in (-.5, .5):
                    x, y, z = sx * size[0], sy * size[1], sz * size[2]
                    a = math.radians(roll); y, z = y * math.cos(a) - z * math.sin(a), y * math.sin(a) + z * math.cos(a)
                    a = math.radians(pitch); x, z = x * math.cos(a) - z * math.sin(a), x * math.sin(a) + z * math.cos(a)
                    a = math.radians(yaw); x, y = x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)
                    pts.append((at[0] + x, at[1] + y, at[2] + z))
        self.solid(pts, [(0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)], col)

    def tube(self, at, r0, r1, h, col, n=10, turn=0):
        ring = lambda r, z: [(at[0] + r * math.cos(turn + 2 * math.pi * i / n), at[1] + r * math.sin(turn + 2 * math.pi * i / n), at[2] + z) for i in range(n)]
        self.solid(ring(r0, 0) + ring(max(r1, .001), h), [tuple(range(n)), tuple(range(n, 2 * n))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], col)

    def slab(self, x0, x1, outline, col):
        """Flat outline (y, z) with thickness along x."""
        n = len(outline)
        self.solid([(x, y, z) for x in (x0, x1) for y, z in outline], [tuple(range(n)), tuple(range(n, 2 * n))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], col)

    def save(self, name, mats=None):
        b = unreal.GeometryScriptSimpleMeshBuffers()
        b.set_editor_property('vertices', self.p); b.set_editor_property('normals', self.n); b.set_editor_property('uv0', self.uv)
        b.set_editor_property('vertex_colors', self.c); b.set_editor_property('triangles', self.t)
        dm = unreal.DynamicMesh()
        unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dm, b)
        o = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
        for k, v in (('enable_recompute_normals', False), ('enable_recompute_tangents', False), ('enable_collision', True), ('enable_nanite', False)):
            try: o.set_editor_property(k, v)
            except Exception as e: unreal.log_warning(f'FARM option {k}: {e}')
        path = f'{ROOT}/Meshes/{name}'
        r = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dm, path, o)
        mesh = r[0] if isinstance(r, tuple) else r
        mesh.set_material(0, mats or FARM)
        mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        lib.save_loaded_asset(mesh)
        return mesh


FARM = farm_material()


def facet(x, y, z, nz):
    """Colour and alpha of one terrain triangle."""
    if land.pond_at(x, y) < 1.4 or land.along(land.STREAM, x, y, 5)[0] < 4: return (.715, .715, .715), 0  # Sandy banks
    j = .5 + .5 * noise(x, y, 3.1, 30)
    high = z > 17 + 5 * noise(x, y, 12, 31) and x > 104
    if high and z > 46 + 7 * noise(x, y, 16, 32) and nz > .5: return mix(SNOW, (.8, .86, .93), .5 * j), 1
    trail = min(land.along(land.TRAIL, x, y, 4)[0], land.along(land.RAMPS, x, y, 4)[0]) < 2.7 if x > 40 or y > 80 else False
    if not trail and (nz < .74 or (high and nz < .87)):
        return mix(TAN, ROCK, j) if y > 86 and x < 70 else mix(ROCK, ROCK2, j), 1
    # Linear .5 is neutral: 188/255 in sRGB
    v = .715 + .045 * noise(x * 1.3, y * 1.3, 2.3, 33)
    return (v, v, v), 0


def terrain():
    size, H, C = 40, land.HALF, land.CELL
    out = []
    for a in range(0, land.N, size):
        for b in range(0, land.N, size):
            s = Shape()
            for i in range(a, a + size):
                for j in range(b, b + size):
                    q = [(p * C - H, r * C - H, land._grid[p][r]) for p, r in ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))]
                    for t in ((0, 1, 2), (0, 2, 3)) if land.flipped(i, j) else ((0, 1, 3), (1, 2, 3)):
                        A, B, D = (q[k] for k in t)
                        ux, uy, uz, wx, wy, wz = B[0] - A[0], B[1] - A[1], B[2] - A[2], D[0] - A[0], D[1] - A[1], D[2] - A[2]
                        nx, ny, nz = uy * wz - uz * wy, uz * wx - ux * wz, ux * wy - uy * wx
                        col, al = facet((A[0] + B[0] + D[0]) / 3, (A[1] + B[1] + D[1]) / 3, (A[2] + B[2] + D[2]) / 3, abs(nz) / math.sqrt(nx * nx + ny * ny + nz * nz))
                        s.tri(A, B, D, col, al)
            out.append(s.save(f'SM_Land_{a // size}_{b // size}'))
    # The land beyond, only to look at
    s, C, E, I = Shape(), 24, 960, 216
    g = {}
    for i in range(-E, E + 1, C):
        for j in range(-E, E + 1, C): g[i, j] = land.height(i, j) - (5 if max(abs(i), abs(j)) <= 240 else 0) + max(0, math.hypot(i, j) - 420) * .06
    for i in range(-E, E, C):
        for j in range(-E, E, C):
            if -I <= i < I and -I <= j < I: continue
            q = [(p, r, g[p, r]) for p, r in ((i, j), (i + C, j), (i + C, j + C), (i, j + C))]
            for t in ((0, 1, 2), (0, 2, 3)):
                A, B, D = (q[k] for k in t)
                x, y, z = (A[0] + B[0] + D[0]) / 3, (A[1] + B[1] + D[1]) / 3, (A[2] + B[2] + D[2]) / 3
                k = .5 + .5 * noise(x, y, 60, 34)
                col = mix(SNOW, (.8, .86, .93), k) if z > 62 + 12 * noise(x, y, 40, 35) else mix(ROCK, ROCK2, k) if z > 42 and x > 100 else mix(GRASS, WOODS, k)
                s.tri(A, B, D, col)
    s.save('SM_Land_Far')
    return out


# ------------------------------------------------------------ Buildings
def barn():
    s = Shape()
    s.box((0, 0, .02), (14, 12, .1), WOOD)
    s.box((7, 0, 2.2), (.3, 12, 4.4), RED)
    for y in (-6, 6): s.box((0, y, 2.2), (14, .3, 4.4), RED)
    for y in (-4.35, 4.35): s.box((-7, y, 2.2), (.3, 3.3, 4.4), RED)
    s.box((-7, 0, 4.1), (.3, 5.4, .6), RED)
    gable = [(-6.1, 4.3), (-4.6, 7.2), (0, 9.1), (4.6, 7.2), (6.1, 4.3)]
    for x in (-7.15, 6.85): s.slab(x, x + .3, gable, RED)
    # Barn roof with two pitches, white edges
    for a, b in (((6.6, 4.0), (4.6, 7.35)), ((4.75, 7.25), (0, 9.3))):
        for k in (-1, 1):
            my, mz, ln = (a[0] + b[0]) / 2 * k, (a[1] + b[1]) / 2 + .1, math.dist(a, b)
            ang = math.degrees(math.atan2(b[1] - a[1], (b[0] - a[0]) * k))
            s.box((0, my, mz), (15.6, ln + .1, .22), ROOF, roll=ang)
            for x in (-7.8, 7.8): s.box((x, my, mz), (.16, ln + .1, .36), TRIM, roll=ang)
    # Trim: corners, door frame, loft hatch with a cross
    for y in (-6, 6): s.box((-7.05, y, 2.2), (.36, .34, 4.4), TRIM)
    for y in (-2.85, 2.85): s.box((-7.1, y, 2), (.36, .3, 4), TRIM)
    s.box((-7.1, 0, 4.0), (.36, 6, .3), TRIM); s.box((-7.12, 0, 4.4), (.3, 12.2, .22), TRIM)
    s.box((-7.18, 0, 6.3), (.14, 2.2, 2.2), DARKRED)
    for y in (-1.15, 1.15): s.box((-7.24, y, 6.3), (.14, .18, 2.4), TRIM)
    for z in (5.2, 7.4): s.box((-7.24, 0, z), (.14, 2.4, .18), TRIM)
    for a in (45, -45): s.box((-7.24, 0, 6.3), (.1, .16, 3.0), TRIM, roll=a)
    for y in (-6.17, 6.17):
        for x in (-3.5, 0, 3.5):
            s.box((x, y, 2.6), (1.3, .12, 1.3), rgb('5d7f95'))
            for d in (-.7, .7): s.box((x + d, y, 2.6), (.14, .2, 1.5), TRIM)
            for d in (-.7, .7): s.box((x, y, 2.6 + d), (1.5, .2, .14), TRIM)
    s.save('SM_Barn')
    s = Shape()
    for k in (-1, 1):
        s.box((0, 1.34 * k, 1.9), (.2, 2.6, 3.75), rgb('c84a3c'))
        for z in (.15, 3.65): s.box((-.12, 1.34 * k, z), (.1, 2.6, .22), TRIM)
        for y in (.15, 2.53): s.box((-.12, y * k, 1.9), (.1, .22, 3.7), TRIM)
        s.box((-.13, 1.34 * k, 1.9), (.08, .2, 4.1), TRIM, roll=33 * k)
    s.box((-.2, 0, 1.75), (.16, .4, .5), rgb('f0b429'))
    s.save('SM_BarnDoor')


def mill():
    s = Shape()
    s.tube((0, 0, -1.5), 3.4, 3.4, 2.1, STONE, 8, .39)
    s.tube((0, 0, .5), 3.0, 1.9, 9.5, TRIM, 8, .39)
    s.tube((0, 0, 4.1), 3.7, 3.7, .24, WOOD, 8, .39)
    for i in range(8):
        a = .39 + i * math.pi / 4
        s.box((3.5 * math.cos(a), 3.5 * math.sin(a), 4.75), (.14, .14, 1.1), DARKWOOD)
    s.tube((0, 0, 9.9), 2.5, .02, 3.0, RED, 8, .39)
    s.box((-2.95, 0, 1.7), (.3, 1.3, 2.4), DARKWOOD); s.box((-2.45, 0, 6.6), (.3, .9, 1.1), rgb('5d7f95'))
    s.box((-2.9, 0, 8.7), (2.2, .4, .4), DARKWOOD)
    s.save('SM_Mill')
    s = Shape()
    s.box((0, 0, 0), (.5, .7, .7), DARKWOOD)
    for i in range(4):
        a = math.radians(90 * i)
        put = lambda y, z: (0, y * math.cos(a) - z * math.sin(a), y * math.sin(a) + z * math.cos(a))
        s.box(put(0, 3.2), (.16, .2, 6.4), DARKWOOD, roll=90 * i)
        s.box(put(.75, 3.7), (.06, 1.2, 4.9), TRIM, roll=90 * i)
        s.box(put(1.35, 3.7), (.12, .1, 4.9), WOOD, roll=90 * i)
        for z in (1.3, 2.5, 3.7, 4.9, 6.1): s.box(put(.7, z), (.12, 1.4, .1), WOOD, roll=90 * i)
    s.save('SM_MillBlades')


def small_things():
    s = Shape()  # Silo
    s.tube((0, 0, 0), 2.1, 2.1, 6, METAL, 12)
    for z in (.1, 1.9, 3.7, 5.5): s.tube((0, 0, z), 2.17, 2.17, .16, rgb('98a1a6'), 12)
    s.tube((0, 0, 6), 2.25, 2.25, .1, rgb('98a1a6'), 12); s.tube((0, 0, 5.9), .01, .01, .05, METAL, 6)
    for z in range(1, 12): s.box((-2.2, 0, z * .5), (.08, .5, .06), DARKWOOD)
    s.save('SM_Silo')
    s = Shape()  # Water tower
    for x in (-1.15, 1.15):
        for y in (-1.15, 1.15): s.box((x, y, 1.6), (.26, .26, 3.6), DARKWOOD)
    for z in (1.0, 2.5):
        for k in (-1.15, 1.15): s.box((k, 0, z), (.14, 2.4, .16), WOOD); s.box((0, k, z), (2.4, .14, .16), WOOD)
    s.tube((0, 0, 3.3), 1.95, 1.95, 2.2, WOOD, 12)
    for z in (3.5, 5.1): s.tube((0, 0, z), 2.02, 2.02, .16, METAL, 12)
    s.save('SM_WaterTower')
    s = Shape()  # Stack of straw bales, the first ledge is higher than any jump
    straw = (rgb('e2bd4c'), rgb('d6ab3e'), rgb('ecca60'))
    for z0, half, nz, h in ((0, 3, 2, 1.3), (2.6, 2, 2, .85), (4.3, 1.1, 2, .85)):
        n = max(1, round(half * 2 / 2))
        for k in range(nz):
            for i in range(n):
                for j in range(n * 2):
                    w, d = half * 2 / n, half / n
                    x, y = -half + (i + .5) * w, -half + (j + .5) * d
                    if k % 2: x, y, w, d = y, x, d, w
                    s.box((x, y, z0 + (k + .5) * h), (w - .05, d - .05, h - .03), rnd.choice(straw))
    s.save('SM_HayTower')
    s = Shape()  # Fence, 3 m
    for x in (-1.45, 0): s.box((x, 0, .45), (.17, .17, 1.35), DARKWOOD)
    for z in (.45, .85): s.box((0, .02, z), (3.05, .08, .17), WOOD)
    s.save('SM_Fence')
    s = Shape()  # Bridge along y
    n = 21
    arc = lambda t: 1.0 * (1 - (2 * t - 1) ** 2)
    for i in range(n):
        t, t2 = i / n, (i + 1) / n
        y, y2, z, z2 = -5.25 + 10.5 * t, -5.25 + 10.5 * t2, arc(t), arc(t2)
        s.box((0, (y + y2) / 2, (z + z2) / 2), (3.4, 10.5 / n * 1.1, .14), WOOD if i % 2 else mix(WOOD, DARKWOOD, .3), roll=math.degrees(math.atan2(z2 - z, y2 - y)))
        if i % 5 == 0:
            for x in (-1.65, 1.65): s.box((x, y + .25, z + .45), (.16, .16, 1.3), DARKWOOD)
        for x in (-1.65, 1.65): s.box((x, (y + y2) / 2, (z + z2) / 2 + 1.0), (.12, 10.5 / n * 1.12, .12), DARKWOOD, roll=math.degrees(math.atan2(z2 - z, y2 - y)))
    s.save('SM_Bridge')
    s = Shape()  # Dock along x
    for i in range(12): s.box((-2.75 + i * .5, 0, .5), (.46, 2.2, .1), WOOD if i % 2 else mix(WOOD, DARKWOOD, .3))
    for x in (-2.7, 0, 2.7):
        for y in (-1.05, 1.05): s.box((x, y, .1), (.2, .2, 1.9), DARKWOOD)
    s.save('SM_Dock')
    s = Shape()  # Stone gate
    for y in (-2.1, 2.1):
        s.box((0, y, 1.0), (1.5, 1.5, 2.8), STONE, yaw=4 * y); s.box((0, y, 3.2), (1.3, 1.3, 1.9), mix(STONE, TAN, .5), yaw=-5 * y)
    s.box((0, 0, 4.6), (1.6, 6.6, 1.0), STONE, roll=1.5); s.box((.1, 0, 5.25), (1.1, 4.4, .4), mix(STONE, WOODS, .5))
    s.save('SM_StoneGate')
    s = Shape()  # Stone step
    s.box((0, 0, 0), (1.0, 4.0, .5), mix(TAN, STONE, .5))
    s.save('SM_Step')
    s = Shape()  # Signpost
    s.box((0, 0, 1.1), (.16, .16, 2.4), DARKWOOD)
    s.box((0, .35, 1.9), (.08, 1.2, .3), WOOD); s.box((0, -.3, 1.5), (.08, 1.1, .3), mix(WOOD, TRIM, .25))
    s.save('SM_Sign')


def ribbon(name, line, half, mat):
    """Water surface that follows a stream."""
    s = Shape()
    for a, b in zip(line, line[1:]):
        def side(p, k):
            i = line.index(p)
            q, r = line[max(0, i - 1)], line[min(len(line) - 1, i + 1)]
            l = math.dist(q[:2], r[:2])
            return (p[0] - (r[1] - q[1]) / l * half * k, p[1] + (r[0] - q[0]) / l * half * k, p[2])
        for k in (-1, -.5, 0, .5):
            A, B, C, D = side(a, k), side(b, k), side(b, k + .5), side(a, k + .5)
            s.tri(A, B, C, (1, 1, 1)); s.tri(A, C, D, (1, 1, 1))
    return s.save(name, mat)


# ------------------------------------------------------------ Placing things
count = {}


def put(mesh, x, y, z=None, yaw=0, scale=1, name=None, folder='Props', solid=True, tags=(), rot=None, movable=False, shadow=True):
    m = mesh if isinstance(mesh, unreal.StaticMesh) else unreal.load_asset(mesh)
    if not m: unreal.log_error(f'FARM missing mesh {mesh}'); return None
    z = ground(x, y) if z is None else z
    a = actors.spawn_actor_from_object(m, V(x * 100, y * 100, z * 100), rot or unreal.Rotator(0, 0, yaw))
    a.set_actor_scale3d(V(*scale) if isinstance(scale, tuple) else V(scale, scale, scale))
    c = a.static_mesh_component
    if movable: c.set_mobility(unreal.ComponentMobility.MOVABLE)
    if not solid: c.set_collision_profile_name('NoCollision')
    if not shadow: c.set_editor_property('cast_shadow', False)
    a.set_folder_path(folder)
    a.set_actor_label(name or m.get_name())
    if tags: a.set_editor_property('tags', [unreal.Name(t) for t in tags])
    count[folder] = count.get(folder, 0) + 1
    return a


many = {}


def scatter(mesh, x, y, yaw=0, scale=1.0, sink=0.0, group='Plants', tilt=(0, 0), z=None):
    many.setdefault((mesh, group), []).append(unreal.Transform(V(x * 100, y * 100, ((ground(x, y) if z is None else z) - sink) * 100), unreal.Rotator(tilt[0], tilt[1], yaw), V(scale, scale, scale) if not isinstance(scale, tuple) else V(*scale)))


def plant_all():
    for (mesh, group), list_ in many.items():
        m = unreal.load_asset(mesh)
        if not m: unreal.log_error(f'FARM missing mesh {mesh}'); continue
        a = actors.spawn_actor_from_class(unreal.FarmScatter, V(0, 0, 0))
        c = a.get_editor_property('instances')
        c.set_static_mesh(m)
        if group in ('Grass', 'Flowers', 'Plants'):
            c.set_collision_profile_name('NoCollision')
            c.set_cull_distances(7000, 11000)
            if group != 'Plants': c.set_editor_property('cast_shadow', False)
        c.set_collision_response_to_channel(unreal.CollisionChannel.ECC_CAMERA, unreal.CollisionResponseType.ECR_IGNORE)
        c.add_instances(list_, False, True)
        a.set_folder_path(group); a.set_actor_label(f'{group}_{m.get_name()}')
        count[group] = count.get(group, 0) + len(list_)


def fence(line, folder='Fences'):
    for a, b in zip(line, line[1:]):
        l = math.dist(a, b)
        n = max(1, round(l / 3))
        for i in range(n):
            t, t2 = i / n, (i + 1) / n
            x, y, x2, y2 = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[0] + (b[0] - a[0]) * t2, a[1] + (b[1] - a[1]) * t2)
            z, z2 = ground(x, y), ground(x2, y2)
            flat = math.hypot(x2 - x, y2 - y)
            scatter(f'{ROOT}/Meshes/SM_Fence', (x + x2) / 2, (y + y2) / 2, math.degrees(math.atan2(y2 - y, x2 - x)), (math.hypot(flat, z2 - z) / 3, 1, 1), group=folder, tilt=(0, math.degrees(math.atan2(z2 - z, flat))), z=(z + z2) / 2)


def free(x, y, path=3.5):
    """Open ground: nothing built, no path, no water."""
    for bx in (land.PASTURE, land.FIELD, (-16, 38, -21, 8), (-4, 5, 23, 33)):
        if bx[0] - 1.5 < x < bx[1] + 1.5 and bx[2] - 1.5 < y < bx[3] + 1.5: return False
    for (cx, cy), r in ((land.MILL, 13), (land.GATE, 9), (land.LOOKOUT, 9), (land.CLEARING, 11), (land.START, 6), ((46, -35), 8), ((-50, 38), 5), ((45, 50), 8)):
        if math.hypot(x - cx, y - cy) < r: return False
    return not land.wet(x, y) and land.path_distance(x, y, path + 1) > path


def random_spots(n, box, ok, gap=0):
    out, tries = [], 0
    while len(out) < n and tries < n * 30:
        tries += 1
        x, y = rnd.uniform(*box[:2]), rnd.uniform(*box[2:])
        if ok(x, y) and (not gap or all(abs(x - p) > gap or abs(y - q) > gap for p, q in out)): out.append((x, y))
    return out


# ------------------------------------------------------------ Build
def build():
    for i, m in enumerate(terrain()): put(m, 0, 0, 0, name=f'Land_{i:02}', folder='Land', tags=('Ground',))
    put(f'{ROOT}/Meshes/SM_Land_Far', 0, 0, 0, name='Land_Far', folder='Land', solid=False, shadow=False)
    barn(); mill(); small_things()
    M = f'{ROOT}/Meshes/'
    F = land.FARM

    # Farmyard. FarmStory.cpp puts the stage and the bell in front of the barn, so move them together
    put(M + 'SM_Barn', 25, -10, F, name='Barn', folder='Farm')
    put(M + 'SM_BarnDoor', 18, -10, F, name='BarnDoor', folder='Farm', tags=('BarnDoor',), movable=True)
    put(M + 'SM_Silo', 31, 3, F, name='Silo', folder='Farm')
    put(M + 'SM_HayTower', 0, 28, F, yaw=12, name='HayTower', folder='Farm')
    put(M + 'SM_WaterTower', -50, 38, name='WaterTower', folder='Farm')
    put(FAB + 'Medieval/House_03_2', 46, -36, F, 200, 1.9, 'FarmHouse', 'Farm')
    put(FAB + 'Medieval/House_01_2', 80, -73, None, 235, 1.7, 'MillerHouse', 'Farm')
    put(FAB + 'Medieval/Well', 41, -24, F, 40, 1.25, folder='Farm')
    put(FAB + 'Medieval/Cart', 12, 8, F, 70, 1.8, folder='Farm')
    put(ANI + 'Chicken_Coop_01', 8, 19, F, 90, 1.1, folder='Farm')
    put(ANI + 'Dray_01', 10, 27, F, 100, folder='Farm')
    put(ANI + 'Drinker_01', -30, -42, F + .3, 0, folder='Farm'); put(ANI + 'Feeder_01', -17, -43, F, 0, folder='Farm')
    put(FAB + 'Medieval/Firewood_03', 43, -29, F, 20, 1.6, folder='Farm'); put(FAB + 'Medieval/Axe_Log', 40, -31, F, 60, 1.2, folder='Farm')
    for x, y, yaw in ((15, -19.5, 10), (12.5, -20.5, 60), (-4, 23, 30), (-8, 11, 80), (-14, -44, 0), (34, -20, 20), (-9, -8, 100)): put(ANI + 'Hay_01', x, y, F, yaw, folder='Farm')
    for x, y, yaw in ((14, -1.5, 25), (3, 23, 80), (-31, -23, 10), (35, 9, 0), (26, -19, 5)): put(ANI + 'Hay_02', x, y, F, yaw, folder='Farm')
    for x, y in ((17, -17.2), (16.2, -17.9), (33.6, .2), (43.4, -33), (68, -80), (68.6, -79)): put(ANI + 'Barrel_01', x, y, None, x * 9, 1.1, folder='Farm')
    for i, x in enumerate([land.FIELD[0] + 1.6 + 2.6 * k for k in range(10)]):
        for j in range(9):
            y = land.FIELD[2] + 1.8 + j * 2.7
            if (i + j) % 2: put(ANI + 'Pumpkin_01', x, y, F, rnd.uniform(0, 360), rnd.uniform(1.2, 1.9), folder='Field', solid=False)
            else: scatter(VRS + 'Plants/Ferns/SM_FernDClusterVariantB', x, y, rnd.uniform(0, 360), rnd.uniform(.6, .9))

    # Fences
    a, b, c, d = land.PASTURE
    fence([(-21, d), (b, d), (b, c), (a, c), (a, d), (-25.4, d)])
    a, b, c, d = land.FIELD
    fence([(a - .5, c + 10), (a - .5, c - .5), (b + .5, c - .5), (b + .5, d + .5), (a - .5, d + .5), (a - .5, c + 14)])
    ring = lambda cx, cy, r, a0, a1, n: [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]
    fence(ring(land.MILL[0], land.MILL[1], 10, -60, 120, 9))
    fence(ring(land.LOOKOUT[0], land.LOOKOUT[1], 7.5, 140, 330, 8))
    fence([(-118, -9), (-108, -12), (-99, -14)]); fence([(-104, 8), (-95, 5), (-86, 3)])

    # Windmill
    z = min(ground(land.MILL[0] + dx, land.MILL[1] + dy) for dx in (-3, 3) for dy in (-3, 3)) + .3
    put(M + 'SM_Mill', *land.MILL, z, name='Windmill', folder='Farm')
    put(M + 'SM_MillBlades', land.MILL[0] - 4.1, land.MILL[1], z + 8.7, name='WindmillBlades', folder='Farm', solid=False, tags=('Blades',), movable=True)

    # Water
    lake = water('MI_Pond', 'Lake', WaveHeight=1, DepthRange=110, FoamDistance=14, Reflection=.45)
    run = water('MI_Stream', 'Lake', WaveHeight=0, DepthRange=120, FoamDistance=16, FlowSpeed=70, Reflection=.4)
    p = put('/Game/SphereXWater/Meshes/SM_SxWater_Plane' if lib.does_asset_exist('/Game/SphereXWater/Meshes/SM_SxWater_Plane') else find('SM_SxWater_Plane'), land.POND[0], land.POND[1], land.POND_LEVEL, 0, (1.25, .95, 1), 'Pond', 'Water', False, shadow=False)
    p.static_mesh_component.set_material(0, lake)
    line = land.STREAM + [(-14, 57, .88)]
    put(ribbon('SM_Stream', line, 3.6, run), 0, 0, 0, name='Stream', folder='Water', solid=False, shadow=False)
    put(ribbon('SM_StreamTop', land.UPPER, 2.6, run), 0, 0, 0, name='StreamTop', folder='Water', solid=False, shadow=False)
    pool = Shape()
    for i in range(16):
        A, B = (2 * math.pi * k / 16 for k in (i, i + 1))
        for r0, r1 in ((0, 4.5), (4.5, 9)):
            q = [(93 + r * math.cos(t), 30 + r * math.sin(t), land.POOL_LEVEL + .01) for r, t in ((r0, A), (r1, A), (r1, B), (r0, B))]
            pool.tri(q[0], q[1], q[2], (1, 1, 1)); pool.tri(q[0], q[2], q[3], (1, 1, 1))
    put(pool.save('SM_Pool', lake), 0, 0, 0, name='Pool', folder='Water', solid=False, shadow=False)
    put(find('SM_SxWater_FallSheet'), 99.7, 30, land.UPPER[-1][2] + .05, 180, (1.6, 5.8 / size('SM_SxWater_FallSheet').y, (land.UPPER[-1][2] - land.POOL_LEVEL + .4) / size('SM_SxWater_FallSheet').z), 'Waterfall', 'Water', False, shadow=False, rot=unreal.Rotator(0, 7, 180))
    put(find('SM_SxWater_Splash'), 97.6, 30, land.POOL_LEVEL + .05, 180, 5.8 / size('SM_SxWater_Splash').y, 'Splash', 'Water', False, shadow=False)
    put(M + 'SM_Bridge', 45, 51, 1.75, name='Bridge', folder='Farm')
    put(M + 'SM_Dock', -10, 47.5, land.POND_LEVEL, yaw=140, name='Dock', folder='Farm')
    for i in range(46):
        a = i * 2 * math.pi / 46 + rnd.uniform(-.06, .06)
        if -1.35 < a - math.pi * 2 * (a > math.pi) < -.35 or i % 9 < 2: continue
        k = rnd.uniform(.88, 1.02)
        put(ANI + ('Reed_01' if i % 2 else 'Reed_02'), land.POND[0] + land.POND[2] * math.cos(a) * k, land.POND[1] + land.POND[3] * math.sin(a) * k, None, i * 47, rnd.uniform(.7, 1.05), folder='Water', solid=False)
    for i in range(26):
        a, k = rnd.uniform(0, 2 * math.pi), rnd.uniform(.4, .85)
        put(ANI + 'Water_Lilly_01', land.POND[0] + land.POND[2] * math.cos(a) * k, land.POND[1] + land.POND[3] * math.sin(a) * k, land.POND_LEVEL + .03, i * 71, rnd.uniform(.8, 1.5), folder='Water', solid=False)

    # Terraces: gate and stone steps on the last ramp
    put(M + 'SM_StoneGate', *land.GATE, yaw=90, name='StoneGate', folder='Rocks')
    for line, first, last in ((land.RAMPS, 7.9, 14.1), (land.RAMPS, 14.6, 20.8)):
        walked = 0
        for p, q in zip(line, line[1:]):
            l = math.dist(p[:2], q[:2])
            while walked < l:
                t = walked / l
                x, y = p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t
                g = ground(x, y)
                if first < g < last: scatter(M + 'SM_Step', x, y, math.degrees(math.atan2(q[1] - p[1], q[0] - p[0])), (1, .85, 1), .12, 'Rocks')
                walked += 1.0
            walked -= l
    for x, y, yaw in ((44, 63.5, 60), (-42.5, 7.5, 200), (2, 8, 100), (1, 81, 20)): put(M + 'SM_Sign', x, y, None, yaw, folder='Farm')

    # Rocks
    big = [FAB + 'Nature/Rock_05', VRS + 'Rocks/SM_RockBigC']
    stone = lambda x, y, s, k=0: scatter(big[k % 2], x, y, rnd.uniform(0, 360), s, .25 * s, 'Rocks', (rnd.uniform(-8, 8), rnd.uniform(-8, 8)))
    for x, y, s in ((97, 24.4, 1.5), (97, 36, 1.7), (95.5, 39.5, 1.3), (94, 20.5, 1.5), (86, 21, 1.0), (89, 40.5, 1.2), (104, 35, 1.3), (104, 25, 1.4), (84, 27, .6), (-119, 8, 1.5), (-122, 11, .9), (-115, -10, 1.1), (-100, 12, 1.3), (52, 60, 1.1), (38, 58, .9)): stone(x, y, s, int(x))
    for x, y in random_spots(46, (-10, 90, 42, 66), lambda x, y: 3.4 < land.along(land.STREAM, x, y, 6)[0] < 5 and math.hypot(x - 45, y - 50) > 7): stone(x, y, rnd.uniform(.25, .6), rnd.randrange(2))
    for x, y in random_spots(26, (-60, 55, 90, 150), lambda x, y: free(x, y, 4) and land.slope(x, y) < .6): stone(x, y, rnd.uniform(.5, 1.6), rnd.randrange(2))
    for x, y in random_spots(60, (95, 200, -150, 160), lambda x, y: free(x, y, 5) and math.hypot(x, y) < 200 and land.slope(x, y) < .65): stone(x, y, rnd.uniform(.8, 2.6), rnd.randrange(2))
    for x, y in random_spots(40, (-170, 90, -160, 150), lambda x, y: free(x, y, 4) and math.hypot(x, y) < 190 and land.slope(x, y) < .7): stone(x, y, rnd.uniform(.4, 1.5), rnd.randrange(2))

    # Trees
    T = {'round': FAB + 'Nature/Tree_03', 'pine': VRS + 'Trees/Pines/SM_PineVariantAGrowingB', 'fir': FAB + 'Nature/Tree_05', 'fir2': FAB + 'Nature/Tree_02', 'leaf': VRS + 'Trees/GenericTrees/SM_GenericTreeD', 'leaf2': VRS + 'Trees/GenericTrees/SM_GenericTreeB', 'oak': VRS + 'Trees/Oak/SM_OakAdultD'}
    tree = lambda x, y, kind, s: scatter(T[kind], x, y, rnd.uniform(0, 360), s, .1, 'Trees')
    woods = random_spots(300, (-85, 45, -165, -55), lambda x, y: free(x, y, 4.2) and y < -58 + 7 * noise(x, y, 15, 40) and math.hypot(x, y) < 185 and land.slope(x, y) < .8, 4.4)
    for i, (x, y) in enumerate(woods): tree(x, y, ('round', 'pine', 'leaf2', 'fir2', 'round', 'pine', 'leaf')[i % 7], rnd.uniform(1.0, 1.55))
    rim = random_spots(620, (-235, 160, -235, 235), lambda x, y: 158 < math.hypot(x, y) < 236 and land.slope(x, y) < .85 and free(x, y) and ground(x, y) < 50, 4.6)
    for i, (x, y) in enumerate(rim): tree(x, y, ('pine', 'round', 'fir2', 'leaf2', 'pine')[i % 5], rnd.uniform(1.2, 1.9))
    for i, (x, y) in enumerate(random_spots(120, (92, 190, -170, 170), lambda x, y: free(x, y, 5) and ground(x, y) < 42 and land.slope(x, y) < .95, 5)): tree(x, y, ('pine', 'fir2', 'fir')[i % 3], rnd.uniform(1.0, 1.7))
    for i, (x, y) in enumerate(random_spots(34, (-60, 60, 84, 165), lambda x, y: free(x, y, 5) and land.slope(x, y) < .3, 6)): tree(x, y, ('pine', 'fir2', 'round')[i % 3], rnd.uniform(.9, 1.4))
    for i, (x, y) in enumerate(random_spots(46, (-150, 92, -58, 90), lambda x, y: free(x, y, 6) and math.hypot(x - 10, y) > 62 and math.hypot(x + 72, y + 26) > 26 and math.hypot(x + 75, y - 46) > 27 and math.hypot(x - 75, y + 85) > 26 and not (-140 < x < -55 and abs(y) < 20), 9)): tree(x, y, ('round', 'leaf', 'leaf2', 'pine')[i % 4], rnd.uniform(1.0, 1.5))
    for x, y, s in ((-17, 25, .8), (52, -14, .75), (-40, 12, .7), (-76, -34, .85)): tree(x, y, 'oak', s)
    put(VRS + 'Trees/WeepingWillow/SM_WillowTreeAdultA', -38, 71, None, 40, .8, folder='Trees'); put(VRS + 'Trees/WeepingWillow/SM_WillowTreeAdultA', 0, 68, None, 170, .7, folder='Trees')
    tree(99.5, 67.5, 'pine', 1.2)
    for i in range(5):
        for j in range(5):
            x, y = -93 + i * 8.5 + rnd.uniform(-1, 1), 30 + j * 8.5 + rnd.uniform(-1, 1)
            if land.path_distance(x, y, 5) > 3 and not land.wet(x, y): put(ANI + ('Farm_Tree_02' if (i + j) % 4 else 'Farm_Tree_03'), x, y, ground(x, y) - .1, rnd.uniform(0, 360), rnd.uniform(1, 1.2), folder='Trees')

    # Forest clearing
    cx, cy = land.CLEARING
    for x, y, yaw in ((4, 3.5, 40), (-4.5, 3, 120), (0, -6, 5)): put(VRS + 'Trees/TreeLogs/SM_TreeLogOakB', cx + x, cy + y, None, yaw, .8, folder='Forest')
    put(FAB + 'Medieval/Bonfire', cx, cy, None, folder='Forest')
    put(VRS + 'Trees/TreeStumps/SM_TreeStumpNormalC', cx + 6.5, cy - 3, None, 30, 1.2, folder='Forest'); put(ANI + 'Log_03', cx - 8, cy - 4, None, 70, 1.3, folder='Forest')
    shroom = [VRS + 'Mushrooms/FlyAgaric/SM_FlyAgaricBAdultVariantB', FAB + 'Nature/Mushroom_01', FAB + 'Nature/Mushroom_02', VRS + 'Mushrooms/Porcini/SM_PorcinigBAdultVariantD']
    for x, y in random_spots(130, (-80, 45, -160, -58), lambda x, y: land.path_distance(x, y, 4) > 2.6): scatter(rnd.choice(shroom), x, y, rnd.uniform(0, 360), rnd.uniform(1.2, 2.6))
    for x, y in random_spots(26, (-124, -100, -13, 13), lambda x, y: land.path_distance(x, y, 4) > 2.4): scatter(rnd.choice(shroom[:2]), x, y, rnd.uniform(0, 360), rnd.uniform(1.4, 2.6))
    for x, y in random_spots(240, (-85, 45, -165, -56), lambda x, y: land.path_distance(x, y, 4) > 2.6): scatter(VRS + ('Plants/Ferns/SM_FernBClusterVariantA' if rnd.random() < .5 else 'Plants/Ferns/SM_FernDClusterVariantB'), x, y, rnd.uniform(0, 360), rnd.uniform(.6, 1.1))

    # Bushes, flowers, grass
    for x, y in random_spots(260, (-170, 100, -160, 160), lambda x, y: free(x, y, 3.4) and land.slope(x, y) < .8): scatter(rnd.choice((VRS + 'Bushes/SM_BushA', VRS + 'Bushes/SM_Bush8', FAB + 'Nature/Bush_03')), x, y, rnd.uniform(0, 360), rnd.uniform(.7, 1.4), .1)
    flowers = [FAB + 'Nature/Flowers_01', FAB + 'Nature/Flowers_02', VRS + 'Plants/Daisies/SM_DaisyB', VRS + 'Plants/Dandelions/SM_DandelionBLeaves', VRS + 'Plants/Bluebells/SM_BluebellBLeaves']
    def flower(x, y):  # Patches of one kind
        k = int((noise(x, y, 9, 50) + 1) * 2.49) if rnd.random() < .7 else rnd.randrange(5)
        scatter(flowers[k], x, y, rnd.uniform(0, 360), rnd.uniform(1.4, 2.2) * (1.6 if k == 2 else 1), group='Flowers')
    for x, y in random_spots(1500, (-104, -44, -54, 6), lambda x, y: free(x, y, 2.5) and math.hypot(x + 74, y + 24) < 31 + 5 * noise(x, y, 10, 51)): flower(x, y)
    for x, y in random_spots(260, (-128, -92, -20, 20), lambda x, y: land.path_distance(x, y, 4) > 2.4): flower(x, y)
    for x, y in random_spots(900, (-150, 95, -150, 150), lambda x, y: free(x, y, 2.6) and land.slope(x, y) < .7 and noise(x, y, 16, 52) > .1): flower(x, y)
    blades = [FAB + 'Nature/Grass_01', VRS + 'GrassLumps/SM_GrassLumpD', VRS + 'GrassLumps/SM_GrassLumpLargeFTall']
    for x, y in random_spots(9000, (-165, 100, -160, 160), lambda x, y: free(x, y, 2.4) and land.slope(x, y) < .8 and noise(x, y, 8, 53) > -.35):
        k = rnd.choices((0, 1, 2), (5, 3, 2))[0]
        scatter(blades[k], x, y, rnd.uniform(0, 360), rnd.uniform(1.0, 1.7) if k != 2 else rnd.uniform(.6, 1), group='Grass')
    plant_all()

    # An unseen wall keeps every animal in this valley
    for i in range(48):
        a = 2 * math.pi * i / 48
        w = put('/Engine/BasicShapes/Cube', 205 * math.cos(a), 205 * math.sin(a), 60, math.degrees(a), (.5, 27.5, 160), folder='Wall', name=f'Wall_{i:02}', shadow=False)
        w.static_mesh_component.set_collision_profile_name('InvisibleWall')
        w.set_actor_hidden_in_game(True)
    light()


def find(name):
    return next(p.split('.')[0] for p in lib.list_assets('/Game/SphereXWater') if p.endswith('.' + name))


def size(name):
    b = unreal.load_asset(find(name)).get_bounding_box()
    unreal.log(f'FARM {name} {b}')
    return V((b.max.x - b.min.x) / 100, (b.max.y - b.min.y) / 100, (b.max.z - b.min.z) / 100)


def light():
    spawn = lambda c, z=300, rot=unreal.Rotator(0, 0, 0): actors.spawn_actor_from_class(c, V(0, 0, z), rot)
    sun = spawn(unreal.DirectionalLight, 5000, unreal.Rotator(0, -42, 35))
    c = sun.get_component_by_class(unreal.DirectionalLightComponent)
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    for k, v in (('intensity', 4.0), ('light_color', unreal.Color(r=255, g=246, b=227, a=255)), ('atmosphere_sun_light', True), ('dynamic_shadow_distance_movable_light', 16000.0)): c.set_editor_property(k, v)
    sky = spawn(unreal.SkyLight, 5000).get_component_by_class(unreal.SkyLightComponent)
    sky.set_mobility(unreal.ComponentMobility.MOVABLE)
    for k, v in (('real_time_capture', True), ('intensity', .4)): sky.set_editor_property(k, v)
    spawn(unreal.SkyAtmosphere)
    fog = spawn(unreal.ExponentialHeightFog).get_component_by_class(unreal.ExponentialHeightFogComponent)
    for k, v in (('fog_density', .006), ('fog_inscattering_luminance', unreal.LinearColor(.42, .62, .85))):
        try: fog.set_editor_property(k, v)
        except Exception as e: unreal.log_warning(f'FARM fog {k}: {e}')
    dome = put('/Engine/EngineSky/SM_SkySphere', 0, 0, 0, 0, 400, 'SkyDome', 'Light', False, shadow=False)
    dome.static_mesh_component.set_material(0, unreal.load_asset('/Game/RabbitHoleStudio/StylizedSkies/Materials/MI_Sky_ClearNoon'))
    x, y = land.START
    actors.spawn_actor_from_class(unreal.PlayerStart, V(x * 100, y * 100, ground(x, y) * 100 + 100))


build()
ok = unreal.EditorLoadingAndSavingUtils.save_map(world, f'{ROOT}/Maps/Farm')
unreal.log(f'FARM saved {ok} {count}')
