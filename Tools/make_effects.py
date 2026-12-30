"""Makes the materials the effects need: a soft cartoon cloud for dust and a glow for fire, windows and stars."""
import unreal
lib, mel, tools = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty
PATH = '/Game/Farm/Effects'


def make(name, fill):
    if lib.does_asset_exist(f'{PATH}/{name}'): unreal.log(f'FARM {name} is there already'); return
    m = tools.create_asset(name, PATH, unreal.Material, unreal.MaterialFactoryNew())
    ok = fill(m, lambda c, y: mel.create_material_expression(m, c, -500, y))
    mel.recompile_material(m)
    unreal.log(f'FARM {name} connected {ok} saved {lib.save_asset(f"{PATH}/{name}")}')


def colour(node, y, value):
    c = node(unreal.MaterialExpressionVectorParameter, y)
    c.set_editor_property('parameter_name', 'Color')
    c.set_editor_property('default_value', value)
    return c


def puff(m, node):
    """Lit like the ground it rises from, and see-through."""
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property('tangent_space_normal', False)
    color = colour(node, 0, unreal.LinearColor(.7, .5, .3, 1))
    alpha = node(unreal.MaterialExpressionScalarParameter, 250)
    alpha.set_editor_property('parameter_name', 'Opacity')
    alpha.set_editor_property('default_value', .6)
    dither = node(unreal.MaterialExpressionMaterialFunctionCall, 400)
    dither.set_material_function(unreal.load_asset('/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA'))
    up = node(unreal.MaterialExpressionConstant3Vector, 550)
    up.set_editor_property('constant', unreal.LinearColor(0, 0, 1, 0))
    rough = node(unreal.MaterialExpressionConstant, 700)
    rough.set_editor_property('r', 1.0)
    return [mel.connect_material_property(color, '', P.MP_BASE_COLOR),
            mel.connect_material_expressions(alpha, '', dither, mel.get_material_expression_input_names(dither)[0]),
            mel.connect_material_property(dither, '', P.MP_OPACITY_MASK),
            mel.connect_material_property(up, '', P.MP_NORMAL),
            mel.connect_material_property(rough, '', P.MP_ROUGHNESS)]


def glow(m, node):
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    return [mel.connect_material_property(colour(node, 0, unreal.LinearColor(3, 1.6, .4, 1)), '', P.MP_EMISSIVE_COLOR)]


make('M_Puff', puff)
make('M_Glow', glow)
