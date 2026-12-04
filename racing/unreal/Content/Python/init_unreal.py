# Kochi Rush (Unreal prototype) - creates the few materials the C++ code uses. Unreal runs this
# file when the editor starts (PythonScriptPlugin). Assets go to /Game/KochiRush/Materials and
# are only made once. Until they exist the game falls back to the engine's basic material.
import unreal

ROOT = "/Game/KochiRush/Materials"
LIB = unreal.MaterialEditingLibrary


def _param(mat, cls, name, default, x, y):
    e = LIB.create_material_expression(mat, cls, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", default)
    return e


def _new(name):
    path = ROOT + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return None, path
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    return tools.create_asset(name, ROOT, unreal.Material, unreal.MaterialFactoryNew()), path


def make_lit(name, two_sided):
    mat, path = _new(name)
    if mat is None:
        return
    base = _param(mat, unreal.MaterialExpressionVectorParameter, "BaseColor", unreal.LinearColor(0.5, 0.5, 0.5, 1.0), -500, -250)
    rough = _param(mat, unreal.MaterialExpressionScalarParameter, "Roughness", 0.5, -500, -50)
    metal = _param(mat, unreal.MaterialExpressionScalarParameter, "Metallic", 0.0, -500, 50)
    spec = _param(mat, unreal.MaterialExpressionScalarParameter, "Specular", 0.5, -500, 150)
    emit = _param(mat, unreal.MaterialExpressionVectorParameter, "Emissive", unreal.LinearColor(0.0, 0.0, 0.0, 1.0), -500, 250)
    LIB.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    LIB.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    LIB.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    LIB.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    LIB.connect_material_property(emit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if two_sided:
        mat.set_editor_property("two_sided", True)
    LIB.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)


def make_smoke(name):
    mat, path = _new(name)
    if mat is None:
        return
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    color = _param(mat, unreal.MaterialExpressionVectorParameter, "Color", unreal.LinearColor(0.85, 0.85, 0.85, 1.0), -500, -100)
    opacity = _param(mat, unreal.MaterialExpressionScalarParameter, "Opacity", 0.4, -500, 100)
    # soft edges: fade where the sphere surface turns away from the camera
    fres = LIB.create_material_expression(mat, unreal.MaterialExpressionFresnel, -700, 250)
    fres.set_editor_property("exponent", 1.5)
    inv = LIB.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -500, 250)
    mul = LIB.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, 150)
    LIB.connect_material_expressions(fres, "", inv, "")
    LIB.connect_material_expressions(opacity, "", mul, "A")
    LIB.connect_material_expressions(inv, "", mul, "B")
    LIB.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    LIB.connect_material_property(mul, "", unreal.MaterialProperty.MP_OPACITY)
    LIB.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)


_handle = None


def _run(_delta):
    # runs once, on the first editor tick, when the asset tools are ready
    global _handle
    unreal.unregister_slate_post_tick_callback(_handle)
    try:
        make_lit("M_KR_Opaque", False)
        make_lit("M_KR_TwoSided", True)
        make_smoke("M_KR_Translucent")
        unreal.log("Kochi Rush: materials ready in " + ROOT)
    except Exception as e:  # keep the editor usable if an API differs between versions
        unreal.log_error("Kochi Rush: could not create materials: %s" % e)


_handle = unreal.register_slate_post_tick_callback(_run)
