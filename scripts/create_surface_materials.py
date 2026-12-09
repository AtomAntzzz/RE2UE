"""Run inside UE to author the native RE2UE V2 surface parents and evidence.

V1 assets are untouched. All UObject references stay inside functions so this
script can also run in the editor's persistent Remote Execution namespace.
"""
import json
import struct
from pathlib import Path

import unreal


FOLDER = '/RE2UE/Materials'
SCALARS = {
    'UseBaseMap': 0, 'NormalPacking': 0, 'NormalRG': 0, 'UseNormalMap': 0,
    'UsePackedRoughness': 0, 'Roughness': 0.5, 'RoughnessScale': 1,
    'Metallic': 0, 'MetallicFromBase': 0,
    'UseBaseOpacity': 0, 'UsePackedOpacity': 0, 'UseMaskOpacity': 0,
    'Opacity': 1, 'UseMaskAO': 0, 'UsePackedAO': 0, 'AOIntensity': 1,
    'UseEmissiveMap': 0, 'EmissiveStrength': 0, 'UseUV1': 0, 'UseBaseUV1': 0, 'UseAOUV1': 0,
    'SubsurfaceStrength': 0, 'UseMaskTranslucency': 0, 'UsePackedTranslucency': 0,
}
VECTORS = {
    'BaseColor': (1, 1, 1, 1), 'UVTilingOffset': (1, 1, 0, 0),
    'BaseUVTilingOffset': (1, 1, 0, 0),
    'MaskOpacityChannel': (1, 0, 0, 0), 'MaskAOChannel': (0, 0, 1, 0),
    'MaskTranslucencyChannel': (0, 1, 0, 0),
    'EmissiveColor': (1, 1, 1, 1), 'SubsurfaceColor': (1, 1, 1, 1),
}


def default_texture(name, rgba, srgb, scratch):
    assets = unreal.EditorAssetLibrary
    path = FOLDER + '/' + name
    if assets.does_asset_exist(path):
        texture = assets.load_asset(path)
    else:
        tga = scratch / (name + '.tga')
        # Synthetic 4x4 BGRA, top origin. No source-game pixels in defaults.
        header = struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, 4, 4, 32, 0x28)
        tga.write_bytes(header + bytes((rgba[2], rgba[1], rgba[0], rgba[3])) * 16)
        task = unreal.AssetImportTask()
        task.filename = str(tga)
        task.destination_path = FOLDER
        task.destination_name = name
        task.automated = True
        task.save = False
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        texture = assets.load_asset(path)
        assert texture is not None, path
    texture.set_editor_property('srgb', srgb)
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7)
    assert assets.save_loaded_asset(texture), path
    return texture


def create_surface(name, shading_model, textures, scratch):
    lib = unreal.MaterialEditingLibrary
    assets = unreal.EditorAssetLibrary
    path = FOLDER + '/' + name
    mat = assets.load_asset(path) if assets.does_asset_exist(path) else (
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, FOLDER, unreal.Material, unreal.MaterialFactoryNew()))
    assert mat is not None, path
    for expression in list(lib.get_material_expressions(mat)):
        lib.delete_material_expression(mat, expression)
    assert not lib.get_material_expressions(mat), path
    mat.set_editor_property('tangent_space_normal', True)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property('shading_model', shading_model)
    mat.set_editor_property('two_sided', False)
    mat.set_editor_property('used_with_skeletal_mesh', True)
    nodes = {}
    links = []

    def node(key, cls, **properties):
        expression = lib.create_material_expression(mat, cls, 0, 0)
        for prop, value in properties.items():
            expression.set_editor_property(prop, value)
        nodes[key] = expression

    def link(src, output, dst, pin):
        if pin == 'Input':
            names = lib.get_material_expression_input_names(nodes[dst])
            assert len(names) == 1, (dst, names)
            pin = str(names[0])
        assert lib.connect_material_expressions(nodes[src], output, nodes[dst], pin), (
            src, output, dst, pin)
        links.append((src, output, dst, pin))

    def multiply(key, left, right):
        node(key, unreal.MaterialExpressionMultiply)
        link(left, '', key, 'A')
        link(right, '', key, 'B')

    def select(key, left, right, alpha, right_output=''):
        node(key, unreal.MaterialExpressionLinearInterpolate)
        link(left, '', key, 'A')
        link(right, right_output, key, 'B')
        link(alpha, '', key, 'Alpha')

    for parameter, value in SCALARS.items():
        node(parameter, unreal.MaterialExpressionScalarParameter,
             parameter_name=parameter, default_value=value)
    for parameter, value in VECTORS.items():
        node(parameter, unreal.MaterialExpressionVectorParameter,
             parameter_name=parameter, default_value=unreal.LinearColor(*value))
    node('one', unreal.MaterialExpressionConstant, r=1)
    node('flat_normal', unreal.MaterialExpressionConstant3Vector,
         constant=unreal.LinearColor(0, 0, 1, 0))
    node('uv0', unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    node('uv1', unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    select('uv_select', 'uv0', 'uv1', 'UseUV1')
    select('base_uv_select', 'uv0', 'uv1', 'UseBaseUV1')
    select('ao_uv_select', 'uv_select', 'uv1', 'UseAOUV1')
    node('uv_scale', unreal.MaterialExpressionComponentMask, r=True, g=True, b=False, a=False)
    link('UVTilingOffset', '', 'uv_scale', 'Input')
    node('uv_offset', unreal.MaterialExpressionAppendVector)
    link('UVTilingOffset', 'B', 'uv_offset', 'A')
    link('UVTilingOffset', 'A', 'uv_offset', 'B')
    for prefix, source in (('uv', 'uv_select'), ('ao_uv', 'ao_uv_select')):
        multiply(prefix + '_scaled', source, 'uv_scale')
        node(prefix, unreal.MaterialExpressionAdd)
        link(prefix + '_scaled', '', prefix, 'A')
        link('uv_offset', '', prefix, 'B')

    node('base_uv_scale', unreal.MaterialExpressionComponentMask, r=True, g=True, b=False, a=False)
    link('BaseUVTilingOffset', '', 'base_uv_scale', 'Input')
    node('base_uv_offset', unreal.MaterialExpressionAppendVector)
    link('BaseUVTilingOffset', 'B', 'base_uv_offset', 'A')
    link('BaseUVTilingOffset', 'A', 'base_uv_offset', 'B')
    multiply('base_uv_scaled', 'base_uv_select', 'base_uv_scale')
    node('base_uv', unreal.MaterialExpressionAdd)
    link('base_uv_scaled', '', 'base_uv', 'A')
    link('base_uv_offset', '', 'base_uv', 'B')

    for key, parameter, uv in (
            ('base', 'BaseMap', 'base_uv'), ('packed', 'PackedMap', 'uv'),
            ('mask', 'MaskMap', 'uv'), ('emissive', 'EmissiveMap', 'uv'),
            ('mask_ao', 'MaskMap', 'ao_uv'), ('packed_ao', 'PackedMap', 'ao_uv')):
        sampler = (unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
                   if parameter in ('BaseMap', 'EmissiveMap')
                   else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        node(key, unreal.MaterialExpressionTextureSampleParameter2D,
             parameter_name=parameter, texture=textures[parameter], sampler_type=sampler)
        link(uv, '', key, 'UVs')

    select('base_sample', 'one', 'base', 'UseBaseMap', 'RGB')
    multiply('base_color', 'base_sample', 'BaseColor')

    # Native RGB, AG and Stitch_NAM RG decoders; no green-channel flip.
    node('normal_ag', unreal.MaterialExpressionAppendVector)
    link('packed', 'A', 'normal_ag', 'A')
    link('packed', 'G', 'normal_ag', 'B')
    for prefix, source, output in (('rgb', 'packed', 'RGB'), ('ag', 'normal_ag', '')):
        node(prefix + '_double', unreal.MaterialExpressionMultiply, const_b=2)
        link(source, output, prefix + '_double', 'A')
        node(prefix + '_signed', unreal.MaterialExpressionSubtract, const_b=1)
        link(prefix + '_double', '', prefix + '_signed', 'A')
    node('ag_normal', unreal.MaterialExpressionDeriveNormalZ)
    link('ag_signed', '', 'ag_normal', 'Input')
    node('rg_signed', unreal.MaterialExpressionComponentMask, r=True, g=True, b=False, a=False)
    link('rgb_signed', '', 'rg_signed', 'Input')
    node('rg_normal', unreal.MaterialExpressionDeriveNormalZ)
    link('rg_signed', '', 'rg_normal', 'Input')
    select('normal_decode', 'rgb_signed', 'ag_normal', 'NormalPacking')
    select('normal_rg_select', 'normal_decode', 'rg_normal', 'NormalRG')
    select('normal_select', 'flat_normal', 'normal_rg_select', 'UseNormalMap')
    node('normal', unreal.MaterialExpressionNormalize)
    link('normal_select', '', 'normal', 'Input')

    node('packed_roughness', unreal.MaterialExpressionLinearInterpolate)
    link('packed', 'A', 'packed_roughness', 'A')
    link('packed', 'R', 'packed_roughness', 'B')
    link('NormalPacking', '', 'packed_roughness', 'Alpha')
    multiply('roughness_scaled', 'packed_roughness', 'RoughnessScale')
    select('roughness_select', 'Roughness', 'roughness_scaled', 'UsePackedRoughness')
    node('roughness', unreal.MaterialExpressionSaturate)
    link('roughness_select', '', 'roughness', 'Input')

    # MetallicFromBase is a discrete importer value: 0=scalar, 1=1-A, 2=A.
    node('base_dielectric', unreal.MaterialExpressionOneMinus)
    link('base', 'A', 'base_dielectric', 'Input')
    node('metal_mode_minus_one', unreal.MaterialExpressionSubtract, const_b=1)
    link('MetallicFromBase', '', 'metal_mode_minus_one', 'A')
    node('metal_direct', unreal.MaterialExpressionSaturate)
    link('metal_mode_minus_one', '', 'metal_direct', 'Input')
    node('metal_from_map', unreal.MaterialExpressionSaturate)
    link('MetallicFromBase', '', 'metal_from_map', 'Input')
    select('base_metallic', 'base_dielectric', 'base', 'metal_direct', 'A')
    multiply('base_metallic_scaled', 'base_metallic', 'Metallic')
    select('metallic', 'Metallic', 'base_metallic_scaled', 'metal_from_map')

    # Vector parameters' first output is RGB. Append A explicitly for RGBA dots.
    for key, source in (('mask_rgba', 'mask'), ('mask_ao_rgba', 'mask_ao'),
                        ('opacity_channel_rgba', 'MaskOpacityChannel'),
                        ('ao_channel_rgba', 'MaskAOChannel'),
                        ('translucency_channel_rgba', 'MaskTranslucencyChannel')):
        node(key, unreal.MaterialExpressionAppendVector)
        link(source, '', key, 'A')
        link(source, 'A', key, 'B')
    for key, source, channel in (
            ('mask_opacity', 'mask_rgba', 'opacity_channel_rgba'),
            ('mask_occlusion', 'mask_ao_rgba', 'ao_channel_rgba'),
            ('mask_translucency', 'mask_rgba', 'translucency_channel_rgba')):
        node(key, unreal.MaterialExpressionDotProduct)
        link(source, '', key, 'A')
        link(channel, '', key, 'B')

    select('base_opacity', 'one', 'base', 'UseBaseOpacity', 'A')
    select('packed_opacity', 'one', 'packed', 'UsePackedOpacity', 'B')
    select('mask_opacity_select', 'one', 'mask_opacity', 'UseMaskOpacity')
    multiply('opacity_base', 'Opacity', 'base_opacity')
    multiply('opacity_packed', 'opacity_base', 'packed_opacity')
    multiply('opacity', 'opacity_packed', 'mask_opacity_select')

    select('mask_ao_select', 'one', 'mask_occlusion', 'UseMaskAO')
    select('packed_ao_select', 'one', 'packed_ao', 'UsePackedAO', 'B')
    multiply('ao_combined', 'mask_ao_select', 'packed_ao_select')
    select('ao', 'one', 'ao_combined', 'AOIntensity')

    select('emissive_sample', 'one', 'emissive', 'UseEmissiveMap', 'RGB')
    multiply('emissive_color', 'emissive_sample', 'EmissiveColor')
    multiply('emissive_output', 'emissive_color', 'EmissiveStrength')

    select('translucency', 'one', 'mask_translucency', 'UseMaskTranslucency')
    select('packed_translucency', 'one', 'packed', 'UsePackedTranslucency', 'B')
    multiply('subsurface_color', 'base_color', 'SubsurfaceColor')
    multiply('subsurface_strength', 'subsurface_color', 'SubsurfaceStrength')
    multiply('subsurface_mask', 'subsurface_strength', 'translucency')
    multiply('subsurface', 'subsurface_mask', 'packed_translucency')

    roots = {
        'base_color': unreal.MaterialProperty.MP_BASE_COLOR,
        'normal': unreal.MaterialProperty.MP_NORMAL,
        'roughness': unreal.MaterialProperty.MP_ROUGHNESS,
        'metallic': unreal.MaterialProperty.MP_METALLIC,
        'opacity': unreal.MaterialProperty.MP_OPACITY,
        'opacity_mask': unreal.MaterialProperty.MP_OPACITY_MASK,
        'ao': unreal.MaterialProperty.MP_AMBIENT_OCCLUSION,
        'emissive_output': unreal.MaterialProperty.MP_EMISSIVE_COLOR,
        'subsurface': unreal.MaterialProperty.MP_SUBSURFACE_COLOR,
    }
    root_report = {}
    for key, prop in roots.items():
        source = nodes['opacity' if key == 'opacity_mask' else key]
        assert lib.connect_material_property(source, '', prop), (key, prop)
        assert lib.get_material_property_input_node(mat, prop) == source, key
        root_report[key] = source.get_name()
    lib.layout_material_expressions(mat)
    lib.recompile_material(mat)
    assert assets.save_loaded_asset(mat), path

    shading_model = str(mat.get_editor_property('shading_model'))
    errors = None
    if hasattr(unreal, 'AgentGraphMaterialLibrary'):
        graph = json.loads(unreal.AgentGraphMaterialLibrary.export_material_graph(path))
        errors = json.loads(unreal.AgentGraphMaterialLibrary.get_material_compile_errors(path))
        (scratch / (name + '.graph.json')).write_text(json.dumps(graph, indent=2), encoding='utf-8')
        (scratch / (name + '.compile.json')).write_text(json.dumps(errors, indent=2), encoding='utf-8')
        assert graph['success'], graph
        assert errors['success'], errors
        assert errors['total_error_count'] == 0, errors
        assert not any(n['class'] == 'MaterialExpressionCustom' for n in graph['nodes'])
        shading_model = graph['shading_model']
    else:
        print(f'[RE2UE] AgentGraphTools not installed; skipped graph export and compile error dump for {path}')
    return {
        'asset': path, 'nodes': len(nodes), 'links': len(links), 'roots': root_report,
        'shading_model': shading_model, 'tangent_space_normal': True,
        'used_with_skeletal_mesh': bool(mat.get_editor_property('used_with_skeletal_mesh')),
        'compile_errors': errors,
    }


def main():
    scratch = (Path(unreal.Paths.project_plugins_dir()) / 'RE2UE' / 'Saved'
               / 'Acceptance' / 'materials-2026-11-04' / 'authoring')
    scratch.mkdir(parents=True, exist_ok=True)
    textures = {
        'BaseMap': default_texture('T_SurfaceV2_White', (255, 255, 255, 255), True, scratch),
        'PackedMap': default_texture('T_SurfaceV2_Normal', (128, 128, 255, 255), False, scratch),
        'MaskMap': default_texture('T_SurfaceV2_Mask', (255, 255, 255, 255), False, scratch),
        'EmissiveMap': default_texture('T_SurfaceV2_Black', (0, 0, 0, 255), True, scratch),
    }
    reports = []
    for name, model in (
            ('M_DD2SurfaceV2', unreal.MaterialShadingModel.MSM_DEFAULT_LIT),
            ('M_DD2SurfaceV2_Subsurface', unreal.MaterialShadingModel.MSM_SUBSURFACE),
            ('M_DD2SurfaceV2_Foliage', unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)):
        reports.append(create_surface(name, model, textures, scratch))
    report = {
        'materials': reports,
        'parameters': {'scalar': SCALARS, 'vector': VECTORS,
                       'texture': {key: value.get_path_name() for key, value in textures.items()}},
        'instance_overrides': ['blend_mode', 'two_sided', 'opacity_mask_clip_value'],
        'compile_note': 'Compile errors are an immediate snapshot after recompile/save; '
                        'GetMaterialCompileErrors does not certify all shader jobs finished.',
    }
    (scratch / 'materials.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps(report))


main()
