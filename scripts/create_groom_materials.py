"""Generate the five source-informed native strand hair materials in UE 5.8."""
import json
from pathlib import Path
import unreal as u


ROOT = "/RE2UE/Materials"
FAMILIES = ("Regolith", "RandomColor", "ColorMap", "GradientTexture", "Emissive")
lib = u.MaterialEditingLibrary


def build(family):
    name = "M_REGroom" + family
    path = ROOT + "/" + name
    mat = u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else (
        u.AssetToolsHelpers.get_asset_tools().create_asset(name, ROOT, u.Material, u.MaterialFactoryNew()))
    lib.delete_all_material_expressions(mat)
    mat.set_editor_property("shading_model", u.MaterialShadingModel.MSM_HAIR)
    mat.set_editor_property("used_with_hair_strands", True)
    mat.set_editor_property("use_material_attributes", True)

    def node(cls, **properties):
        expression = lib.create_material_expression(mat, getattr(u, "MaterialExpression" + cls))
        for prop, value in properties.items():
            expression.set_editor_property(prop, value)
        return expression

    def wire(source, dest, pin):
        expression, output = source
        assert lib.connect_material_expressions(expression, output, dest, pin), (family, output, pin, list(lib.get_material_expression_input_names(dest)))

    attributes = node("MakeMaterialAttributes")

    def output(source, pin):
        wire(source, attributes, pin)

    def scalar(key, default=0.0):
        return node("ScalarParameter", parameter_name=key, default_value=default), ""

    def color(key, default=1.0):
        return node("VectorParameter", parameter_name=key, default_value=u.LinearColor(default, default, default, 1.0)), ""

    def math(label, code, inputs, scalar_output=False):
        pins = []
        for key in inputs:
            pin = u.CustomInput()
            pin.set_editor_property("input_name", key)
            pins.append(pin)
        expr = node("Custom", description=label, code=code,
                    output_type=u.CustomMaterialOutputType.CMOT_FLOAT1 if scalar_output else u.CustomMaterialOutputType.CMOT_FLOAT3,
                    inputs=pins)
        for key, value in inputs.items():
            wire(value, expr, key)
        return expr, ""

    hair = node("HairAttributes")
    along, seed, root_uv = (hair, "U"), (hair, "Seed"), (hair, "Root UV")
    white = u.load_asset(ROOT + "/T_SurfaceV3_white")
    white_data = u.load_asset(ROOT + "/T_SurfaceV3_white_data")

    def sample(slot, coord, linear=False):
        tex = node("TextureSampleParameter2D", parameter_name=slot, texture=white_data if linear else white,
                   sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR if linear else u.MaterialSamplerType.SAMPLERTYPE_COLOR)
        wire(coord, tex, "UVs")
        return tex, "RGB"

    if family == "ColorMap":
        base = sample("ColorMap", root_uv)
    else:
        inputs = {"Along": along, "Seed": seed}
        if family == "Regolith":
            inputs.update({key: color(key) for key in ("ColorA", "ColorB", "ColorC")})
            inputs["ColorPoint"] = color("ColorPoint")
            choice = "float3 col = Along < ColorPoint.r ? ColorA : (Along < ColorPoint.g ? ColorB : ColorC);"
        else:
            if family == "RandomColor":
                inputs.update({key: color(key) for key in ("ColorA", "ColorB", "ColorC")})
            else:
                uv = node("AppendVector")
                wire(along, uv, "A")
                wire((node("Constant", r=0.5), ""), uv, "B")
                for letter in "ABC":
                    inputs["Color" + letter] = sample("ColorGradient_" + letter, (uv, ""))
            inputs.update({k: scalar(k, 1.0) for k in ("ColorA_Weight", "ColorB_Weight", "ColorC_Weight")})
            inputs["RandomColor_Offset"] = scalar("RandomColor_Offset")
            choice = """
float threshold = frac(Seed + RandomColor_Offset) * (ColorA_Weight + ColorB_Weight + ColorC_Weight);
float3 col = threshold < ColorA_Weight ? ColorA : (threshold < ColorA_Weight + ColorB_Weight ? ColorB : ColorC);
"""
        if family != "RandomColor":
            for channel in ("Hue", "Saturate", "Value"):
                for suffix in ("_Random", "_Offset"):
                    key = channel + suffix
                    inputs[key] = scalar(key)
            choice += """
float jitter = 2 * Seed - 1;
float4 k = float4(0, -1./3., 2./3., -1);
float4 p = lerp(float4(col.bg,k.wz), float4(col.gb,k.xy), step(col.b,col.g));
float4 q = lerp(float4(p.xyw,col.r), float4(col.r,p.yzx), step(p.x,col.r));
float d = q.x - min(q.w, q.y);
float3 hsv = float3(abs(q.z + (q.w-q.y)/(6*d+1e-8)), d/(q.x+1e-8), q.x);
hsv.x = frac(hsv.x + Hue_Offset + Hue_Random * jitter);
hsv.y = saturate(hsv.y + Saturate_Offset + Saturate_Random * jitter);
hsv.z = max(0, hsv.z + Value_Offset + Value_Random * jitter);
col = hsv.z * lerp(1, saturate(abs(frac(hsv.x + float3(0,2./3.,1./3.))*6-3)-1), hsv.y);
"""
        if family in ("GradientTexture", "Emissive"):
            inputs.update({"ColorMap": sample("ColorMap", root_uv), "Use_ColorMap": scalar("Use_ColorMap"),
                           "TransColorMaskMap": sample("TransColorMaskMap", root_uv, True),
                           "TransColor1": color("TransColor1"), "TransColor2": color("TransColor2"),
                           "TransColor_Rate": scalar("TransColor_Rate"), "TransColor_Blur": scalar("TransColor_Blur", .5),
                           "TransColorCurve": scalar("TransColorCurve", 1.)})
            choice += """
col = lerp(col, ColorMap, saturate(Use_ColorMap));
float t = pow(saturate(Along), max(0.001, TransColorCurve));
float mask = smoothstep(0.5 - max(0.001, TransColor_Blur), 0.5 + max(0.001, TransColor_Blur), TransColorMaskMap.r);
col = lerp(col, lerp(TransColor1, TransColor2, t), saturate(TransColor_Rate * mask));
"""
        base = math("Source strand palette", choice + "\nreturn col;", inputs)

    pigment = node("HairColor")
    wire(scalar("Melanin", .25), pigment, "Melanin")
    wire(scalar("MelaninRedness", .5), pigment, "Redness")
    wire(base, pigment, "DyeColor")
    mix = node("LinearInterpolate")
    wire((pigment, ""), mix, "A")
    wire(base, mix, "B")
    wire(scalar("AlbedoBlendRate", 1), mix, "Alpha")
    output((mix, ""), "BaseColor")
    output(math("Strand roughness", "return saturate(Roughness + (s - 0.5)*RandomRoughness);",
                {"Roughness": scalar("Roughness", .5), "RandomRoughness": scalar("RandomRoughness"), "s": seed}, True),
           "Roughness")
    # Hair's Backlit input is the engine's MP_CustomData0 material property.
    output(scalar("BackScatterScale", 1), "ClearCoat")
    if family == "Emissive":
        output(math("Tip emission", "return Emissive_Color * Emissive_Intensity * pow(saturate(Along), max(0.001, Emissiive_TipPower));",
                    {"Along": along, "Emissive_Color": color("Emissive_Color"),
                     "Emissive_Intensity": scalar("Emissive_Intensity"), "Emissiive_TipPower": scalar("Emissiive_TipPower", 1)}),
               "EmissiveColor")
    assert lib.connect_material_property(attributes, "", u.MaterialProperty.MP_MATERIAL_ATTRIBUTES)
    lib.layout_material_expressions(mat)
    lib.recompile_material(mat)
    assert u.EditorAssetLibrary.save_loaded_asset(mat, False)
    if hasattr(u, "AgentGraphMaterialLibrary"):
        errors = json.loads(u.AgentGraphMaterialLibrary.get_material_compile_errors(path))
        assert errors["success"] and not errors["total_error_count"], errors
        return errors
    print(f"[RE2UE] AgentGraphTools not installed; skipped compile error dump for {path}")
    return {"skipped": True, "asset": path}


if __name__ == "__main__":
    report = {family: build(family) for family in FAMILIES}
    Path(u.Paths.project_saved_dir(), "GroomMaterialCompile.json").write_text(json.dumps(report, indent=2))
