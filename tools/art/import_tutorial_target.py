"""Headless editor import of the tutorial's target (tools/build-tutorial-target.sh): SourceArt/Generated/T_TutorialTarget.png ->
/Game/Tutorial/T_TutorialTarget + M_TutorialTarget (cut out by the picture's alpha, plain wood seen from behind; /Game/Tutorial is in
DirectoriesToAlwaysCook because C++ loads it by name)."""
import os
import unreal

DEST = "/Game/Tutorial"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary

t = unreal.AssetImportTask()
t.filename = os.path.join(unreal.Paths.project_dir(), "SourceArt", "Generated", "T_TutorialTarget.png")
t.destination_path = DEST
t.destination_name = "T_TutorialTarget"
t.replace_existing = t.automated = t.save = True
tools = unreal.AssetToolsHelpers.get_asset_tools()
tools.import_asset_tasks([t])
tex = unreal.load_asset(DEST + "/T_TutorialTarget")
tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
EAL.save_loaded_asset(tex)

path = DEST + "/M_TutorialTarget"
if EAL.does_asset_exist(path):
	EAL.delete_asset(path)
m = tools.create_asset("M_TutorialTarget", DEST, unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
m.set_editor_property("two_sided", True)
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
pic = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSample, -700, 0)
pic.set_editor_property("texture", tex)
side = MEL.create_material_expression(m, unreal.MaterialExpressionTwoSidedSign, -700, 300)
front = MEL.create_material_expression(m, unreal.MaterialExpressionSaturate, -500, 300)
MEL.connect_material_expressions(side, "", front, "")
wood = MEL.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -700, 400)
wood.set_editor_property("constant", unreal.LinearColor(0.42, 0.25, 0.11, 1))
mix = MEL.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -300, 0)
MEL.connect_material_expressions(wood, "", mix, "A")
MEL.connect_material_expressions(pic, "RGB", mix, "B")
MEL.connect_material_expressions(front, "", mix, "Alpha")
glow = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -300, 200)
glow.set_editor_property("parameter_name", "Brightness")
glow.set_editor_property("default_value", 1.0)
out = MEL.create_material_expression(m, unreal.MaterialExpressionMultiply, -100, 0)
MEL.connect_material_expressions(mix, "", out, "A")
MEL.connect_material_expressions(glow, "", out, "B")
MEL.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.connect_material_property(pic, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
MEL.recompile_material(m)
EAL.save_loaded_asset(m)
unreal.log("[import_tutorial_target] DONE")
unreal.SystemLibrary.quit_editor()
