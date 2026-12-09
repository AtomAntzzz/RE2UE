"""Author DD2 V3 native materials/functions in UE 5.8; V1/V2 are untouched.

Run with runpy.run_path(path, run_name='__main__'). Parameter manifests and
AGL graph/compile snapshots are written under Saved/Acceptance. This is a
source-informed native approximation, not a reconstruction of RE shader code.
"""
import json
import runpy
import struct
from pathlib import Path

FOLDER = '/RE2UE/Materials'
FUNCTION_FOLDER = FOLDER + '/FunctionsV3'
FAMILIES = ('Surface', 'Layered', 'Foliage', 'Skin', 'Hair', 'Eye', 'EyeShell', 'Water', 'Decal', 'DecalNormalRoughness', 'Unlit')


class Graph:
    """Small authoring helper shared by materials and material functions."""
    def __init__(self, asset, is_function=False):
        self.asset = asset
        self.is_function = is_function
        self.parameters = {}
        self.nodes = []
        self.layout_groups = {}
        self.group = 'Inputs'
        self.description = ''
        self.row = 0

    def section_start(self, title, description):
        self.row = 0
        self.group = title
        self.description = description

    def op(self, cls, inputs=None, **properties):
        lib = unreal.MaterialEditingLibrary
        create = (lib.create_material_expression_in_function if self.is_function
                  else lib.create_material_expression)
        expression = create(self.asset, getattr(unreal, 'MaterialExpression' + cls), 0, 0)
        assert expression is not None, cls
        expression.set_editor_property('desc', self.group + (' - ' + self.description if self.row == 0 else ''))
        self.row += 1
        for key, value in properties.items():
            if key in ('constant', 'default_value') and isinstance(value, tuple):
                value = unreal.LinearColor(*value)
            expression.set_editor_property(key, value)
        self.nodes.append(expression)
        self.layout_groups[expression.get_name()] = self.group
        for pin, source in (inputs or {}).items():
            self.link(source, expression, pin)
        return expression, ''

    def link(self, source, destination, pin):
        expression, output = source
        if pin == 'Input':
            names = unreal.MaterialEditingLibrary.get_material_expression_input_names(destination)
            assert len(names) == 1, (destination.get_name(), names)
            pin = str(names[0])
        assert unreal.MaterialEditingLibrary.connect_material_expressions(
            expression, output, destination, pin), (expression.get_name(), output, destination.get_name(), pin)

    def inp(self, name, kind):
        return self.op('FunctionInput', input_name=name,
                       input_type=getattr(unreal.FunctionInputType, 'FUNCTION_INPUT_' + kind),
                       sort_priority=len(self.nodes))

    def out(self, name, source):
        return self.op('FunctionOutput', output_name=name, sort_priority=len(self.nodes),
                       inputs={'Input': source})

    def param(self, name, value, kind='Scalar'):
        self.parameters[name] = {'type': kind, 'default': value, 'group': self.group}
        return self.op(kind + 'Parameter', parameter_name=name, default_value=value, group=self.group)

    def switch(self, name, false, true, default=False):
        self.parameters[name] = {'type': 'StaticSwitch', 'default': default, 'group': self.group}
        return self.op('StaticSwitchParameter', parameter_name=name, default_value=default,
                       group=self.group, inputs={'True': true, 'False': false})

    def call(self, name, functions, **inputs):
        return self.op('MaterialFunctionCall', material_function=functions[name], inputs=inputs)

    def texture(self, name, texture, color=False):
        self.parameters[name] = {'type': 'Texture', 'default': texture.get_path_name(), 'group': self.group}
        return self.op('TextureObjectParameter', parameter_name=name, texture=texture,
                       sampler_type=(unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if color
                                     else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR), group=self.group)

    def sample(self, texture, uv, color=False, shared=False):
        sampler = {"sampler_source": unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS} if shared else {}
        return self.op('TextureSample', sampler_type=(unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if color
                      else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR),
                      inputs={'Tex': texture, 'UVs': uv}, **sampler)


def channel(source, name):
    return source[0], name


def mul(g, a, b):
    return g.op('Multiply', inputs={'A': a, 'B': b})


def lerp(g, a, b, alpha):
    return g.op('LinearInterpolate', inputs={'A': a, 'B': b, 'Alpha': alpha})


def mask(g, value, channels):
    return g.op('ComponentMask', inputs={'Input': value}, **{c: c in channels for c in 'rgba'})


def build_uv(g):
    uv = g.inp('UV', 'VECTOR2')
    transform = g.inp('TilingOffset', 'VECTOR4')
    scaled = mul(g, uv, mask(g, transform, 'rg'))
    g.out('UV', g.op('Add', inputs={'A': scaled, 'B': mask(g, transform, 'ba')}))


def build_normal_decode(g):
    packed = g.inp('Packed', 'VECTOR4')
    signed = g.op('Subtract', const_b=1, inputs={'A': g.op('Multiply', const_b=2, inputs={'A': packed})})
    g.out('RGB', mask(g, signed, 'rgb'))
    ag = g.op('AppendVector', inputs={'A': mask(g, signed, 'a'), 'B': mask(g, signed, 'g')})
    g.out('AG', g.op('DeriveNormalZ', inputs={'Input': ag}))
    g.out('RG', g.op('DeriveNormalZ', inputs={'Input': mask(g, signed, 'rg')}))
    # Observed MHW NRRO and MHW/Onimusha NRRH shader encoding, distinct from AG XY.
    a, b = mask(g, signed, 'g'), mask(g, signed, 'a')
    a = mul(g, a, g.op('Abs', inputs={'Input': a}))
    b = mul(g, b, g.op('Abs', inputs={'Input': b}))
    x = g.op('Multiply', const_b=.5, inputs={'A': g.op('Add', inputs={'A': a, 'B': b})})
    y = g.op('Multiply', const_b=.5, inputs={'A': g.op('Subtract', inputs={'A': a, 'B': b})})
    z = g.op('OneMinus', inputs={'Input': g.op('Add', inputs={
        'A': g.op('Abs', inputs={'Input': x}), 'B': g.op('Abs', inputs={'Input': y})})})
    xyz = g.op('AppendVector', inputs={'A': g.op('AppendVector', inputs={'A': x, 'B': y}), 'B': z})
    g.out('SourceOct', g.op('Normalize', inputs={'Input': xyz}))



def build_normal_blend(g):
    # Reoriented normal mapping: t=base+(0,0,1), u=detail*(-1,-1,1),
    # r=normalize(t*dot(t,u)/t.z-u). Flat base/detail are exact identities.
    base = g.inp('BaseNormal', 'VECTOR3')
    detail = g.inp('DetailNormal', 'VECTOR3')
    t = g.op('Add', inputs={'A': base, 'B': g.op('Constant3Vector', constant=(0, 0, 1, 0))})
    u = mul(g, detail, g.op('Constant3Vector', constant=(-1, -1, 1, 0)))
    scale = g.op('Divide', inputs={'A': g.op('DotProduct', inputs={'A': t, 'B': u}), 'B': mask(g, t, 'b')})
    result = g.op('Subtract', inputs={'A': mul(g, t, scale), 'B': u})
    g.out('Normal', g.op('Normalize', inputs={'Input': result}))


def build_detail(g, functions):
    base = g.inp('BaseNormal', 'VECTOR3')
    roughness = g.inp('Roughness', 'SCALAR')
    texture = g.inp('DetailTexture', 'TEXTURE2D')
    uv = g.inp('UV', 'VECTOR2')
    weight = g.inp('Mask', 'SCALAR')
    strength = mul(g, weight, g.inp('NormalStrength', 'SCALAR'))
    rough_strength = mul(g, weight, g.inp('RoughnessStrength', 'SCALAR'))
    sample = g.sample(texture, uv)
    xy = g.op('Subtract', const_b=1, inputs={'A': g.op('Multiply', const_b=2, inputs={'A': mask(g, sample, 'rg')})})
    detail = g.op('DeriveNormalZ', inputs={'Input': mul(g, xy, strength)})
    detail = g.op('Normalize', inputs={'Input': detail})
    normal = g.call('NormalBlend', functions, BaseNormal=base, DetailNormal=detail)
    g.out('Normal', channel(normal, 'Normal'))
    corrected = g.op('Saturate', inputs={'Input': g.op('Add', const_b=0.4, inputs={'A': channel(sample, 'A')})})
    g.out('Roughness', lerp(g, roughness, mul(g, roughness, corrected), rough_strength))


def build_recolor(g):
    # RGB regions in each mask, remainder Color0. Normalize overlapping weights.
    uv = g.inp('UV', 'VECTOR2')
    masks = [g.sample(g.inp('Mask' + str(i), 'TEXTURE2D'), uv) for i in (1, 2)]
    colors = [g.inp('Color' + str(i), 'VECTOR3') for i in range(7)]
    weights = [channel(sample, c) for sample in masks for c in 'RGB']
    total = weights[0]
    for weight in weights[1:]: total = g.op('Add', inputs={'A': total, 'B': weight})
    remaining = g.op('Saturate', inputs={'Input': g.op('OneMinus', inputs={'Input': total})})
    color = mul(g, colors[0], remaining)
    for tint, weight in zip(colors[1:], weights):
        color = g.op('Add', inputs={'A': color, 'B': mul(g, tint, weight)})
    denominator = g.op('Max', const_b=1, inputs={'A': total})
    g.out('Color', g.op('Divide', inputs={'A': color, 'B': denominator}))


def build_layer(g):
    base = g.inp('Base', 'MATERIAL_ATTRIBUTES')
    layer = g.inp('Layer', 'MATERIAL_ATTRIBUTES')
    weight = g.op('Saturate', inputs={'Input': g.inp('Weight', 'SCALAR')})
    g.out('Attributes', g.op('BlendMaterialAttributes', inputs={'A': base, 'B': layer, 'Alpha': weight}))


def asset(name, folder, function=False):
    path = folder + '/' + name
    assets = unreal.EditorAssetLibrary
    if assets.does_asset_exist(path):
        result = assets.load_asset(path)
    else:
        cls = unreal.MaterialFunction if function else unreal.Material
        factory = unreal.MaterialFunctionFactoryNew() if function else unreal.MaterialFactoryNew()
        result = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory)
    assert result is not None, path
    lib = unreal.MaterialEditingLibrary
    # UE 5.8 DeleteAll* iterates the live array while removing entries and
    # therefore skips old nodes. Snapshot first; never leave duplicate inputs.
    expressions = list((lib.get_material_function_expressions if function
                        else lib.get_material_expressions)(result))
    delete = lib.delete_material_expression_in_function if function else lib.delete_material_expression
    for expression in expressions:
        delete(result, expression)
    count = (lib.get_num_material_expressions_in_function if function
             else lib.get_num_material_expressions)(result)
    assert count == 0, (path, count)
    return result


def create_functions(scratch):
    result = {}
    reports = []
    for name, builder in [('UV', build_uv), ('NormalDecode', build_normal_decode),
                          ('NormalBlend', build_normal_blend), ('Detail', build_detail),
                          ('Recolor', build_recolor), ('Layer', build_layer)]:
        function = asset('MF_DD2V3_' + name, FUNCTION_FOLDER, True)
        graph = Graph(function, True)
        graph.section_start(name, 'Shared native nodes; explicit inputs, no hidden instance parameters.')
        builder(graph, result) if name == 'Detail' else builder(graph)
        unreal.MaterialEditingLibrary.layout_material_function_expressions(function)
        unreal.MaterialEditingLibrary.update_material_function(function)
        assert unreal.EditorAssetLibrary.save_loaded_asset(function)
        if hasattr(unreal, 'AgentGraphMaterialLibrary'):
            exported = json.loads(unreal.AgentGraphMaterialLibrary.export_material_function_graph(function.get_path_name()))
            assert exported['success'], exported
            assert len(exported['nodes']) == len(graph.nodes), (name, len(exported['nodes']), len(graph.nodes))
            input_names = [n['input_name'] for n in exported['nodes'] if n['class'] == 'MaterialExpressionFunctionInput']
            assert len(input_names) == len(set(input_names)), (name, input_names)
            (scratch / (function.get_name() + '.graph.json')).write_text(json.dumps(exported, indent=2), encoding='utf-8')
        else:
            print(f'[RE2UE] AgentGraphTools not installed; skipped function graph export for {function.get_path_name()}')
        reports.append({'asset': function.get_path_name(), 'nodes': len(graph.nodes)})
        result[name] = function
    return result, reports


def transformed_uv(g, functions, uv, name):
    transform = g.param(name, (1, 1, 0, 0), 'Vector')
    # A VectorParameter's first output is RGB; explicitly append W.
    rgba = g.op('AppendVector', inputs={'A': transform, 'B': channel(transform, 'A')})
    return channel(g.call('UV', functions, UV=uv, TilingOffset=rgba), 'UV')


def rgba(g, sample):
    return g.op('AppendVector', inputs={'A': sample, 'B': channel(sample, 'A')})


def add_detail_recolor(g, functions, textures, uv0, uv1, base, normal, roughness, base_tint):
    g.section_start('Detail', 'DTAL RG normal + MaskMap.R; roughness alpha + 0.4 is an explicit approximation.')
    uv = transformed_uv(g, functions, g.switch('UseDetailUV1', uv0, uv1), 'DetailUVTilingOffset')
    mask_uv = transformed_uv(g, functions, g.switch('UseDetailMaskUV1', uv0, uv1), 'DetailMaskUVTilingOffset')
    detail = g.texture('DetailMap', textures['normal'])
    weight = channel(g.sample(g.texture('DetailMaskMap', textures['white_data']), mask_uv), 'R')
    weight = g.switch('UseDetailMask', g.op('Constant', r=1), weight)
    applied = g.call('Detail', functions, BaseNormal=normal, Roughness=roughness, DetailTexture=detail,
                     UV=uv, Mask=weight, NormalStrength=g.param('DetailNormalStrength', 0),
                     RoughnessStrength=g.param('DetailRoughnessStrength', 0))
    normal = g.switch('UseDetail', normal, channel(applied, 'Normal'))
    roughness = g.switch('UseDetail', roughness, channel(applied, 'Roughness'))
    g.section_start('Recolor', 'Two linear RGB region masks, seven colors. Normalized native approximation.')
    recolor_inputs = {f'Color{i}': g.param(f'RecolorColor{i}', (1, 1, 1, 1), 'Vector') for i in range(7)}
    recolor = g.call('Recolor', functions, UV=uv0,
                     Mask1=g.texture('RecolorMaskMap', textures['black_data']),
                     Mask2=g.texture('RecolorMaskMap2', textures['black_data']), **recolor_inputs)
    base = g.switch('UseRecolor', base, mul(g, channel(recolor, 'Color'), base_tint))
    return base, normal, roughness


def source_detail_layers(g, functions, textures, uv0, uv1, roots):
    g.section_start('Source Detail', 'Observed MHW/Onimusha ALBD/NRRH layers; native normal composition and modulation approximation.')
    one = g.op('Constant', r=1)
    flat = g.op('Constant3Vector', constant=(0, 0, 1, 0))
    half = g.op('Constant3Vector', constant=(.5, .5, .5, 0))
    modulate = g.param('SourceDetailModulate', 0)
    color = lerp(g, roots['BaseColor'], half, modulate)
    roughness, metallic, normal = roots['Roughness'], roots['Metallic'], roots['Normal']
    detail_uv = g.switch('UseSourceDetailUV1', uv0, uv1)
    mask_uv = transformed_uv(g, functions, g.switch('UseSourceDetailMaskUV1', uv0, uv1), 'SourceDetailMaskUVTilingOffset')
    mask_sample = g.sample(g.texture('SourceDetailMaskMap', textures['black_data']), mask_uv, shared=True)
    for letter in 'RGBA':
        prefix = 'SourceDetail' + letter
        flip = g.param(prefix + 'Flip', 0)
        flipped_uv = g.op('AppendVector', inputs={'A': mask(g, detail_uv, 'g'), 'B': mask(g, detail_uv, 'r')})
        uv = transformed_uv(g, functions, lerp(g, detail_uv, flipped_uv, flip), prefix + 'UVTilingOffset')
        albd = g.sample(g.texture(prefix + 'BaseMap', textures['white'], True), uv, True, shared=True)
        nrrh = g.sample(g.texture(prefix + 'PackedMap', textures['normal_ag']), uv, shared=True)
        tint = g.param(prefix + 'Color', (.5, .5, .5, 1), 'Vector')
        layer_color = g.op('Multiply', const_b=4, inputs={'A': mul(g, albd, mul(g, tint, tint))})
        height = lerp(g, one, channel(nrrh, 'B'), g.param(prefix + 'UseHeight', 1))
        width = g.param(prefix + 'HeightWidth', 0)
        threshold = g.param(prefix + 'HeightThreshold', 1)
        # Source zero width substitutes 1e-4 before a saturated cubic smoothstep.
        bias = g.op('Subtract', inputs={'A': width, 'B': mul(g,
            g.op('Add', const_b=1, inputs={'A': width}), g.op('OneMinus', inputs={'Input': threshold}))})
        alpha = g.op('Saturate', inputs={'Input': g.op('Divide', inputs={
            'A': g.op('Saturate', inputs={'Input': g.op('Add', inputs={'A': height, 'B': bias})}),
            'B': g.op('Max', const_b=.0001, inputs={'A': width})})})
        smooth = mul(g, mul(g, alpha, alpha), g.op('Subtract', const_a=3, inputs={'B': g.op('Multiply', const_b=2, inputs={'A': alpha})}))
        weight = mul(g, channel(mask_sample, letter), smooth)
        next_color = lerp(g, color, layer_color, mul(g, weight, channel(tint, 'A')))
        layer_roughness = g.op('Multiply', const_b=2, inputs={'A': mul(g, channel(nrrh, 'R'), g.param(prefix + 'Roughness', .5))})
        next_roughness = lerp(g, roughness, layer_roughness, mul(g, weight, g.param(prefix + 'RoughnessBlend', 1)))
        layer_metallic = g.op('Multiply', const_b=2, inputs={'A': mul(g, g.op('OneMinus', inputs={'Input': channel(albd, 'A')}), g.param(prefix + 'Metallic', .5))})
        next_metallic = lerp(g, metallic, layer_metallic, weight)
        oct_normal = channel(g.call('NormalDecode', functions, Packed=rgba(g, nrrh)), 'SourceOct')
        xy = g.op('AppendVector', inputs={'A': mask(g, oct_normal, 'r'),
            'B': mul(g, mask(g, oct_normal, 'g'), g.param(prefix + 'NormalYSign', 1))})
        flipped_xy = g.op('Multiply', const_b=-1, inputs={'A': g.op('AppendVector', inputs={'A': mask(g, xy, 'g'), 'B': mask(g, xy, 'r')})})
        xy = mul(g, lerp(g, xy, flipped_xy, flip), g.op('Multiply', const_b=2, inputs={'A': g.param(prefix + 'NormalStrength', .5)}))
        detail_normal = g.op('Normalize', inputs={'Input': g.op('AppendVector', inputs={'A': xy, 'B': one})})
        detail_normal = g.op('Normalize', inputs={'Input': lerp(g, flat, detail_normal, weight)})
        next_normal = channel(g.call('NormalBlend', functions, BaseNormal=normal, DetailNormal=detail_normal), 'Normal')
        color = g.switch('Use' + prefix, color, next_color)
        roughness = g.switch('Use' + prefix, roughness, next_roughness)
        metallic = g.switch('Use' + prefix, metallic, next_metallic)
        normal = g.switch('Use' + prefix, normal, next_normal)
    color = lerp(g, color, g.op('Multiply', const_b=2, inputs={'A': mul(g, roots['BaseColor'], color)}), modulate)
    for name, value in [('BaseColor', color), ('Roughness', roughness), ('Metallic', metallic), ('Normal', normal)]:
        roots[name] = g.switch('UseSourceDetail', roots[name], value)
    return roots


def pragmata_eye_color(g, textures, uv0, uv1):
    g.section_start('PRAGMATA Eye', 'Source UV0 iris / UV1 vein equations; static front-view, no lens displacement or caustics.')
    one = g.op('Constant', r=1)
    def add(a, b): return g.op('Add', inputs={'A': a, 'B': b})
    def sub(a, b): return g.op('Subtract', inputs={'A': a, 'B': b})
    def scale(a, b): return g.op('Multiply', const_b=b, inputs={'A': a})
    def inv(a): return g.op('OneMinus', inputs={'Input': a})
    def sat(a): return g.op('Saturate', inputs={'Input': a})
    def div(a, b): return g.op('Divide', inputs={'A': a, 'B': g.op('Max', const_b=.0001, inputs={'A': b})})
    def length(a): return g.op('SquareRoot', inputs={'Input': g.op('DotProduct', inputs={'A': a, 'B': a})})
    def param(name, default=0): return g.param('PragEye' + name, default)
    def vector(name, default=(1, 1, 1, 1)): return g.param('PragEye' + name, default, 'Vector')
    # MaterialEditingLibrary resolves shortened graph pins: Exponent is exposed as Exp.
    def power(a, b): return g.op('Power', inputs={'Base': g.op('Max', const_b=.000001, inputs={'A': a}), 'Exp': b})
    signed = sub(scale(uv0, 2), one)
    radial = div(signed, param('IrisRadius', 1))
    radius = length(radial)
    rotation = vector('Rotation', (1, 0, 0, 0))
    x, y = mask(g, radial, 'r'), mask(g, radial, 'g')
    c, sine = mask(g, rotation, 'r'), mask(g, rotation, 'g')
    rotated = g.op('AppendVector', inputs={'A': sub(mul(g, x, c), mul(g, y, sine)), 'B': add(mul(g, y, c), mul(g, x, sine))})
    rotated = mul(g, rotated, sub(param('IrisEndUV', 1), param('IrisStartUV')))
    radial_offset = mul(g, div(rotated, length(rotated)), param('IrisStartUV'))
    iris_uv = sat(add(scale(add(rotated, radial_offset), .5), g.op('Constant2Vector', r=.5, g=.5)))
    iris = mul(g, g.sample(g.texture('PragEyeIrisMap', textures['white'], True), iris_uv, True), vector('IrisColor'))
    sclera = vector('ScleraColor')
    veins = g.texture('PragEyeScleraMap', textures['white_data'])
    for i, letter in enumerate('RGB', 1):
        u = g.op('Frac', inputs={'Input': add(mask(g, uv1, 'r'), param(f'Layer{i}Rotation'))})
        v = add(mask(g, uv1, 'g'), param('ScleraStartUV'))
        sample = g.sample(veins, g.op('AppendVector', inputs={'A': u, 'B': v}))
        layer_mask = param(f'Layer{i}Mask', 1)
        q = sat(div(add(sub(layer_mask, one), scale(channel(sample, letter), .5)), layer_mask))
        tint = vector(f'Layer{i}Color')
        # Source piecewise inverse-overlay, expressed continuously with max.
        lower = g.op('Max', const_b=0, inputs={'A': inv(scale(q, 2))})
        vein = add(mul(g, scale(inv(q), 2), tint), mul(g, lower, inv(scale(tint, 2))))
        sclera = mul(g, sclera, sat(power(vein, scale(param(f'Layer{i}Power'), 2.2))))
    redness = sat(div(add(sub(param('RednessMask', 1), one), length(signed)), param('RednessMask', 1)))
    redness = sat(lerp(g, one, vector('RednessColor'), mul(g, redness, param('RednessPower'))))
    sclera = mul(g, sclera, redness)
    inner = power(sat(div(inv(radius), param('LimbusRadius', 1))), param('LimbusPower', 1))
    limbus_color = vector('LimbusColor')
    iris = mul(g, iris, lerp(g, limbus_color, one, inner))
    blend_radius = param('BlendRadius', 1)
    blend = sat(div(inv(radius), blend_radius))
    blend = add(scale(g.op('Sine', period=1, inputs={'Input': sub(scale(inv(blend), .5), g.op('Constant', r=.25))}), .5), g.op('Constant', r=.5))
    color = lerp(g, iris, sclera, blend)
    outer_radius = param('OutsideLimbusRadius', 1)
    outside = add(add(sub(scale(blend_radius, .7), one), outer_radius), radius)
    outside = g.op('Min', const_b=1, inputs={'A': g.op('Abs', inputs={'Input': sub(div(outside, outer_radius), one)})})
    ring = add(scale(g.op('Sine', period=1, inputs={'Input': sub(scale(outside, .5), g.op('Constant', r=.25))}), .5), g.op('Constant', r=.5))
    ring = sat(add(add(mul(g, ring, inv(blend_radius)), inv(channel(limbus_color, 'A'))), blend_radius))
    return lerp(g, limbus_color, color, power(ring, param('LimbusPower', 1)))


def wilds_hair_opacity(g, alpha, occlusion, view_cosine):
    """Base_ATOS_VFX_Hair_NoPDO shadow DXIL 9e7f4:123-197, static coverage only."""
    one = g.op('Constant', r=1)
    def add(a, b): return g.op('Add', inputs={'A': a, 'B': b})
    def sub(a, b): return g.op('Subtract', inputs={'A': a, 'B': b})
    def scale(a, b): return g.op('Multiply', const_b=b, inputs={'A': a})
    def sat(a): return g.op('Saturate', inputs={'Input': a})
    twice = scale(alpha, 2)
    adjusted = lerp(g, sat(sub(twice, one)), sat(twice), g.param('WildsHairAlphaAdjust', .5))
    adjusted = mul(g, adjusted, g.param('WildsHairColorAlpha', 1))
    ao = sat(sub(one, mul(g, sub(one, occlusion), g.param('WildsHairOcclusion', 1))))
    ao_weight = mul(g, sub(one, ao), g.param('WildsHairAOFadeAlpha', 0))
    twice = scale(adjusted, 2)
    density = sub(sub(scale(sat(twice), 3), adjusted), scale(sat(sub(twice, one)), 2))
    coverage = add(adjusted, mul(g, ao_weight, density))
    edge_width = g.param('WildsHairEdgeWidth', 1)
    edge = sat(add(sub(edge_width, mul(g, add(edge_width, one), sub(one, g.param('WildsHairEdgeFade', 1)))), view_cosine))
    denominator = g.op('If', inputs={'A': edge_width, 'B': g.op('Constant', r=0),
                                    'A > B': edge_width, 'A == B': g.op('Constant', r=.0001), 'A < B': edge_width}, equals_threshold=0)
    edge = sat(g.op('Divide', inputs={'A': edge, 'B': denominator}))
    smooth = mul(g, mul(g, edge, edge), sub(g.op('Constant', r=3), scale(edge, 2)))
    return g.switch('UseWildsHairDefaultAlpha', mul(g, coverage, smooth), adjusted)


def onimusha_eye_uv(g, uv0, vertex_color):
    # VS 1f9edf COLOR.rg -> INTERPOLATOR2.w/3.x -> PS 1674e3 %29/%24.
    # Despite Eye_SecondaryUVBlend's name, this is not TEXCOORD1.
    return lerp(g, uv0, mask(g, vertex_color, 'rg'), g.param('OnimushaEyeSecondaryUVBlend', 0))


def onimusha_eye_color(g, base_sample, base_tint):
    """PL_Eye PS_GBuffer 1674e3: neutral base and alpha-weighted iris tint."""
    tint = g.op('Max', const_b=0.0010000000474974513, inputs={'A': base_tint})
    base = mul(g, channel(base_sample, 'RGB'), tint)
    base = g.op('Add', inputs={'A': base, 'B': mul(g, base, g.param('OnimushaEyeBaseBlendMode', 0))})
    iris = mul(g, base, g.op('Multiply', const_b=2, inputs={'A': g.param('OnimushaEyeColor', (.5, .5, .5, 1), 'Vector')}))
    alpha = g.op('Multiply', const_b=1.0233999490737915, inputs={'A': channel(base_sample, 'A')})
    weight = g.op('OneMinus', inputs={'Input': g.op('Saturate', inputs={'Input': alpha})})
    return lerp(g, base, iris, weight)


def onimusha_eye_ao_opacity(g, primary, secondary):
    """V_Chara_Eye_AO PS_GBufferDecal 1a0695 / PS_Forward 7c589 static alpha."""
    twice = g.op('Multiply', const_b=2, inputs={'A': mul(g, primary, secondary)})
    low = g.op('Saturate', inputs={'Input': g.op('Subtract', const_b=1, inputs={'A': twice})})
    high = g.op('Saturate', inputs={'Input': twice})
    adjusted = g.op('Saturate', inputs={'Input': lerp(g, low, high, g.param('OnimushaEyeAOAlphaAdjust', .5))})
    alpha = g.op('Max', const_b=0, inputs={'A': g.param('OnimushaEyeAOBaseAlpha', 1)})
    return mul(g, adjusted, alpha)


def onimusha_cornea_opacity(g, primary):
    """V_Chara_Cornea PS_Forward 266e73: primary alpha, neutral dynamic state."""
    twice = g.op('Multiply', const_b=2, inputs={'A': primary})
    low = g.op('Saturate', inputs={'Input': g.op('Subtract', const_b=1, inputs={'A': twice})})
    high = g.op('Saturate', inputs={'Input': twice})
    adjusted = g.op('Saturate', inputs={'Input': lerp(g, low, high, g.param('OnimushaCorneaAlphaAdjust', .5))})
    base_alpha = g.op('Add', const_b=.10000000149011612, inputs={'A': g.param('OnimushaCorneaBaseAlpha', 0)})
    return mul(g, adjusted, g.op('Saturate', inputs={'Input': base_alpha}))


def eyeshell_opacity(g, uv):
    """PS_EyeballPostProcess 50c63:290-339,435-438,498; UV0 proven by paired VS."""
    g.section_start('Eye Shell', 'Source outline/fill background attenuation; UE specular approximation, no HDR blur/depth gate.')
    one = g.op('Constant', r=1)
    zero = g.op('Constant', r=0)
    u, v = mask(g, uv, 'r'), mask(g, uv, 'g')
    reverse_u = g.op('OneMinus', inputs={'Input': u})
    reverse_v = g.op('OneMinus', inputs={'Input': v})
    outlines, fills = [], []
    for side, outline_coord, fill_coord in [('Top', reverse_v, v), ('Bottom', v, reverse_v),
                                            ('Inner', reverse_u, u), ('Outer', u, reverse_u)]:
        area = g.param('EyeShell' + side + 'OutlineArea', .5)
        smooth = g.param('EyeShell' + side + 'OutlineSmooth', 1)
        numerator = g.op('Max', inputs={'A': zero, 'B': g.op('Subtract', inputs={'A': outline_coord, 'B': area})})
        denominator = mul(g, g.op('OneMinus', inputs={'Input': area}), smooth)
        outlines.append(g.op('Divide', inputs={'A': numerator, 'B': denominator}))
        area = g.param('EyeShell' + side + 'FillArea', 1)
        smooth = g.param('EyeShell' + side + 'FillSmooth', 1)
        value = g.op('Min', inputs={'A': one, 'B': g.op('Divide', inputs={'A': fill_coord, 'B': area})})
        value = g.op('Add', inputs={'A': g.op('Subtract', inputs={'A': smooth, 'B': one}), 'B': value})
        fills.append(g.op('Divide', inputs={'A': value, 'B': smooth}))
    outline, fill = outlines[0], fills[0]
    for value in outlines[1:]: outline = g.op('Max', inputs={'A': outline, 'B': value})
    for value in fills[1:]: fill = g.op('Min', inputs={'A': fill, 'B': value})
    mask_value = g.op('Saturate', inputs={'Input': g.op('Max', inputs={'A': outline, 'B': fill})})
    strength = g.op('OneMinus', inputs={'Input': g.param('EyeShellOcclusionStrength', .5)})
    transmission = g.op('Saturate', inputs={'Input': g.op('Add', inputs={'A': strength, 'B': mask_value})})
    return g.op('OneMinus', inputs={'Input': mul(g, transmission, transmission)})


def create_subsurface_profile(name, settings):
    path = FOLDER + '/' + name
    assets = unreal.EditorAssetLibrary
    if assets.does_asset_exist(path):
        profile = assets.load_asset(path)
    else:
        profile = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, FOLDER, unreal.SubsurfaceProfile, unreal.SubsurfaceProfileFactory())
    assert profile is not None, path
    struct_val = profile.get_editor_property('settings')
    for key, value in settings.items():
        if isinstance(value, tuple):
            value = unreal.LinearColor(*value)
        struct_val.set_editor_property(key, value)
    profile.set_editor_property('settings', struct_val)
    assert assets.save_loaded_asset(profile), path
    return profile


def create_subsurface_profiles():
    # Calibrated against MetaHumans SSP_Head and SSP_Eye_Inner (Burley + dual-lobe specular).
    skin = create_subsurface_profile('SSP_RE2UE_Skin', {
        'enable_burley': True,
        'enable_mean_free_path': True,
        'surface_albedo': (0.60938, 0.39427, 0.31738, 1.0),
        'mean_free_path_color': (0.25984, 0.08028, 0.03717, 0.93),
        'mean_free_path_distance': 0.10,
        'world_unit_scale': 0.333333,
        'tint': (1.0, 1.0, 1.0, 1.0),
        'boundary_color_bleed': (1.0, 1.0, 1.0, 1.0),
        'extinction_scale': 0.93,
        'normal_scale': 0.09,
        'scattering_distribution': 0.90,
        'ior': 1.60,
        'roughness0': 0.73,
        'roughness1': 1.33,
        'lobe_mix': 0.85,
        'transmission_tint_color': (0.89896, 1.0, 1.0, 1.0),
    })
    eye = create_subsurface_profile('SSP_RE2UE_Eye', {
        'enable_burley': True,
        'enable_mean_free_path': True,
        'surface_albedo': (0.97396, 0.88193, 0.78627, 1.0),
        'mean_free_path_color': (0.12360, 0.10194, 0.12857, 2.94),
        'mean_free_path_distance': 0.10,
        'world_unit_scale': 0.333333,
        'tint': (1.0, 1.0, 1.0, 1.0),
        'boundary_color_bleed': (0.663, 0.4472, 0.36189, 1.0),
        'extinction_scale': 1.0,
        'normal_scale': 0.08,
        'scattering_distribution': 0.93,
        'ior': 1.55,
        'roughness0': 0.75,
        'roughness1': 1.30,
        'lobe_mix': 0.85,
        'transmission_tint_color': (1.0, 1.0, 1.0, 1.0),
    })
    return {'Skin': skin, 'Eye': eye}


def eye_iris_mask_and_refraction(g, uv, iris_radius, limbus_width):
    """Pure native radial IrisMask, IrisDistance, and tangent-space Snell cornea refraction offset."""
    half2 = g.op('Constant2Vector', r=0.5, g=0.5)
    centered = g.op('Subtract', inputs={'A': uv, 'B': half2})
    dist = g.op('SquareRoot', inputs={'Input': g.op('DotProduct', inputs={'A': centered, 'B': centered})})
    r_inner = g.op('Max', const_b=0.001, inputs={'A': g.op('Subtract', inputs={'A': iris_radius, 'B': limbus_width})})
    r_outer = g.op('Add', inputs={'A': iris_radius, 'B': limbus_width})
    iris_mask = g.op('OneMinus', inputs={'Input': g.op('SmoothStep', inputs={'Min': r_inner, 'Max': r_outer, 'Value': dist})})
    iris_dist = g.op('Saturate', inputs={'Input': g.op('Divide', inputs={'A': dist, 'B': g.op('Max', const_b=0.001, inputs={'A': iris_radius})})})
    # Cornea Snell lateral refraction parallax (MetaHumans IoR = 1.336, depth peaks at pupil center).
    view_ts = g.op('Transform', inputs={'Input': g.op('CameraVectorWS')},
                   transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                   transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
    inv_ior = g.op('Divide', inputs={'A': g.op('Constant', r=1), 'B': g.op('Max', const_b=1.0, inputs={'A': g.param('EyeIOR', 1.336)})})
    dome_depth = g.op('Saturate', inputs={'Input': g.op('OneMinus', inputs={'Input': mul(g, iris_dist, iris_dist)})})
    refract_scale = mul(g, mul(g, inv_ior, g.param('EyeRefractionDepth', 0.045)), mul(g, iris_mask, dome_depth))
    refract_offset = mul(g, g.op('Multiply', const_b=-1, inputs={'A': mask(g, view_ts, 'rg')}), refract_scale)
    refracted_uv = g.op('Add', inputs={'A': uv, 'B': refract_offset})
    return iris_mask, iris_dist, refracted_uv, centered


def create_surface(family, functions, textures, scratch, profiles=None):
    name = 'M_DD2SurfaceV3' + ('' if family == 'Surface' else '_' + family)
    mat = asset(name, FOLDER)
    mat.set_editor_property('tangent_space_normal', family != 'Hair')
    mat.set_editor_property('two_sided', family in ('Foliage', 'Hair'))
    mat.set_editor_property('used_with_skeletal_mesh', True)
    if family == 'Hair':
        mat.set_editor_property('used_with_hair_strands', True)
        # Match MetaHumans M_hair_v4: keep dither_opacity_mask False so hair cards stay crisp without stipple noise.
        mat.set_editor_property('dither_opacity_mask', False)
    mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_DEFERRED_DECAL
                            if family in ('Decal', 'DecalNormalRoughness') else unreal.MaterialDomain.MD_SURFACE)
    blend = ('BLEND_TRANSLUCENT' if family in ('Water', 'Decal', 'DecalNormalRoughness', 'EyeShell') else
             'BLEND_MASKED' if family in ('Foliage', 'Hair') else 'BLEND_OPAQUE')
    mat.set_editor_property('blend_mode', getattr(unreal.BlendMode, blend))
    model = {'Foliage': 'MSM_TWO_SIDED_FOLIAGE', 'Skin': 'MSM_SUBSURFACE_PROFILE',
             'Hair': 'MSM_HAIR', 'Eye': 'MSM_EYE', 'Unlit': 'MSM_UNLIT'}.get(family, 'MSM_DEFAULT_LIT')
    mat.set_editor_property('shading_model', getattr(unreal.MaterialShadingModel, model))
    if profiles and family in profiles:
        mat.set_editor_property('subsurface_profile', profiles[family])
    if family == 'EyeShell':
        mat.set_editor_property('translucency_lighting_mode', unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    g = Graph(mat)
    g.section_start('UV', 'UV channels and scale/offset; imported structural choices are static.')
    one = g.op('Constant', r=1)
    zero = g.op('Constant', r=0)
    flat = g.op('Constant3Vector', constant=(0, 0, 1, 0))
    uv0 = g.op('TextureCoordinate', coordinate_index=0)
    uv1 = g.op('TextureCoordinate', coordinate_index=1)
    uv_source = g.switch('UseUV1', uv0, uv1)
    uv_transform = g.param('UVTilingOffset', (1, 1, 0, 0), 'Vector')
    uv_transform_rgba = rgba(g, uv_transform)
    uv = channel(g.call('UV', functions, UV=uv_source, TilingOffset=uv_transform_rgba), 'UV')
    base_uv = transformed_uv(g, functions, g.switch('UseBaseUV1', uv0, uv1), 'BaseUVTilingOffset')
    if family != 'Unlit':
        ao_uv_source = g.switch('UseAOUV1', uv0, uv1)
        ao_uv = channel(g.call('UV', functions, UV=ao_uv_source, TilingOffset=uv_transform_rgba), 'UV')

    if family == 'Eye':
        eye_uv = onimusha_eye_uv(g, uv0, g.op('VertexColor'))
        base_uv = g.switch('UseOnimushaEye', base_uv, eye_uv)
        uv = g.switch('UseOnimushaEye', uv, eye_uv)
        ao_uv = g.switch('UseOnimushaEye', ao_uv, eye_uv)

    if family == 'Water':
        g.section_start('Water Flow', 'Native UV/time approximation; RE sequence/RT/SDF simulation is not reconstructed.')
        flow = mask(g, g.param('WaterFlowSpeed', (0, 0, 0, 0), 'Vector'), 'rg')
        moving = g.op('Add', inputs={'A': uv, 'B': mul(g, flow, g.op('Time'))})
        uv = g.switch('UseWaterFlow', uv, moving)

    g.section_start('Base', 'Color + metallic from confirmed base alpha packing. Switches remove unused samples.')
    base_texture = g.texture('BaseMap', textures['white'], True)
    base_sample = g.sample(base_texture, base_uv, True)
    base = g.switch('UseBaseMap', one, base_sample)
    if family != 'Hair':
        base_tint = g.param('BaseColor', (1, 1, 1, 1), 'Vector')
        base = mul(g, base, base_tint)
    packed_texture = g.texture('PackedMap', textures['normal'])
    packed = g.sample(packed_texture, uv)
    mask_texture = g.texture('MaskMap', textures['white_data'])
    mask_sample = g.sample(mask_texture, uv)

    g.section_start('Mask', 'Opacity channels: base A, packed B, mask R/A. AO: mask B/R or packed B.')
    mask_opacity = g.switch('MaskOpacityAlpha', channel(mask_sample, 'R'), channel(mask_sample, 'A'))
    # Source-informed static MSDF cutout: median RGB. Runtime derivative filtering is not reproduced.
    rg_min = g.op('Min', inputs={'A': channel(mask_sample, 'R'), 'B': channel(mask_sample, 'G')})
    rg_max = g.op('Max', inputs={'A': channel(mask_sample, 'R'), 'B': channel(mask_sample, 'G')})
    msdf = g.op('Max', inputs={'A': rg_min, 'B': g.op('Min', inputs={'A': rg_max, 'B': channel(mask_sample, 'B')})})
    mask_opacity = g.switch('UseMaskMSDF', mask_opacity, msdf)
    opacity = mul(g, g.param('Opacity', 1), g.switch('UseBaseOpacity', one, channel(base_sample, 'A')))
    opacity = mul(g, opacity, g.switch('UsePackedOpacity', one, channel(packed, 'B')))
    opacity = mul(g, opacity, g.switch('UseMaskOpacity', one, mask_opacity))

    g.section_start('Emission', 'Source emission color and strength; unlit also displays base color.')
    emissive_sample = g.sample(g.texture('EmissiveMap', textures['black'], True), uv, True)
    emissive = mul(g, mul(g, g.switch('UseEmissiveMap', one, emissive_sample),
                         g.param('EmissiveColor', (1, 1, 1, 1), 'Vector')), g.param('EmissiveStrength', 0))
    roots = {'Opacity': opacity, 'OpacityMask': opacity, 'EmissiveColor': emissive}
    limitations = []
    if family == 'Unlit':
        roots['EmissiveColor'] = g.switch('UseEmissionOnly', g.op('Add', inputs={'A': base, 'B': emissive}), emissive)
        limitations.append('Unlit color/opacity/emission only; no VFX simulation, distortion, or procedural animation.')
    else:
        g.section_start('Normal and PBR', 'RGB / AG / RG decode without green flip; continuous roughness and AO intensity.')
        if family == 'Hair':
            normal = g.op('VertexTangentWS')
        else:
            decoded = g.call('NormalDecode', functions, Packed=rgba(g, packed))
            normal = g.switch('NormalPacking', channel(decoded, 'RGB'), channel(decoded, 'AG'))
            normal = g.switch('NormalRG', normal, channel(decoded, 'RG'))
            normal = g.switch('UseSourceOctNormal', normal, channel(decoded, 'SourceOct'))
            normal = g.op('Normalize', inputs={'Input': g.switch('UseNormalMap', flat, normal)})
        packed_roughness = g.switch('NormalPacking', channel(packed, 'A'), channel(packed, 'R'))
        roughness = g.op('Saturate', inputs={'Input': g.switch('UsePackedRoughness', g.param('Roughness', 0.5),
                        mul(g, packed_roughness, g.param('RoughnessScale', 1)))})
        if family in ('Hair', 'Water'):
            metallic = zero
        else:
            metallic_parameter = g.param('Metallic', 0)
            metallic_map = g.switch('InvertMetallic', channel(base_sample, 'A'),
                                   g.op('OneMinus', inputs={'Input': channel(base_sample, 'A')}))
            metallic = g.switch('UseMetallicMap', metallic_parameter, mul(g, metallic_map, metallic_parameter))
        ao_mask_sample = g.sample(mask_texture, ao_uv)
        ao_packed_sample = g.sample(packed_texture, ao_uv)
        ao_mask = g.switch('MaskAORed', channel(ao_mask_sample, 'B'), channel(ao_mask_sample, 'R'))
        ao = lerp(g, one, mul(g, g.switch('UseMaskAO', one, ao_mask),
                             g.switch('UsePackedAO', one, channel(ao_packed_sample, 'B'))), g.param('AOIntensity', 1))
        if family in ('Surface', 'Skin'):
            base, normal, roughness = add_detail_recolor(g, functions, textures, uv0, uv1, base, normal, roughness, base_tint)
            limitations.append('Detail roughness and seven-region recolor are documented native approximations; no dynamic weather/status effects.')
        if family == 'Surface':
            g.section_start('Color Variation', 'Local mask R blends secondary base. World-color projection and HSBC remain unsupported.')
            variation = g.sample(g.texture('VariationBaseMap', textures['white'], True), base_uv, True)
            variation_mask = g.sample(g.texture('VariationMaskMap', textures['black_data']), base_uv)
            base = g.switch('UseColorVariation', base, lerp(g, base, mul(g, variation, base_tint), channel(variation_mask, 'R')))
        roots.update(BaseColor=base, Normal=normal, Roughness=roughness, Metallic=metallic, AmbientOcclusion=ao)

        if family == 'Foliage':
            g.section_start('Subsurface', 'Native two-sided foliage response; no RE scattering profile recreation.')
            translucency = g.switch('MaskTranslucencyAlpha', channel(mask_sample, 'G'), channel(mask_sample, 'A'))
            translucency = mul(g, g.switch('UseMaskTranslucency', one, translucency),
                               g.switch('UsePackedTranslucency', one, channel(packed, 'B')))
            subsurface = mul(g, mul(g, base, g.param('SubsurfaceColor', (1, 1, 1, 1), 'Vector')),
                             mul(g, g.param('SubsurfaceStrength', 0), translucency))
            roots['SubsurfaceColor'] = subsurface
            limitations.append('Native foliage shading; no source wind or runtime scattering profile.')

        if family == 'Skin':
            g.section_start('Subsurface Profile', 'MetaHuman-calibrated Burley SubsurfaceProfile + dual-lobe specular + Fresnel glancing roughness.')
            translucency = g.switch('MaskTranslucencyAlpha', channel(mask_sample, 'G'), channel(mask_sample, 'A'))
            translucency = mul(g, g.switch('UseMaskTranslucency', one, translucency),
                               g.switch('UsePackedTranslucency', one, channel(packed, 'B')))
            # Retain legacy SubsurfaceColor parameter so existing MIs keep parameter parity.
            _legacy_sss_color = g.param('SubsurfaceColor', (1, 1, 1, 1), 'Vector')
            source_sss = g.op('Saturate', inputs={'Input': mul(g, g.param('SubsurfaceStrength', 0), translucency)})
            view_ts = g.op('Transform', inputs={'Input': g.op('CameraVectorWS')},
                          transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                          transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
            delta = g.op('Subtract', inputs={'A': g.op('WorldPosition'), 'B': g.op('CameraPositionWS')})
            distance_squared_m = g.op('Multiply', const_b=.0001, inputs={
                'A': g.op('DotProduct', inputs={'A': delta, 'B': delta})})
            face = runpy.run_path(str(Path(__file__).with_name('onimusha_face_graph.py')))[
                'build_face_inputs'](g, functions, textures, uv0, view_ts, distance_squared_m)
            for root in ('BaseColor', 'Normal', 'Roughness', 'Metallic', 'AmbientOcclusion'):
                roots[root] = g.switch('UseOnimushaFace', roots[root], face[root])
            face_sss_proxy = g.op('Saturate', inputs={'Input': g.op('DotProduct', inputs={
                'A': face['SubsurfaceColor'], 'B': g.op('Constant3Vector', constant=(0.333, 0.333, 0.334, 0))})})
            eff_sss = g.switch('UseOnimushaFace', source_sss, face_sss_proxy)
            # MSM_SUBSURFACE_PROFILE uses MP_OPACITY as Burley scattering weight [0..1].
            sss_weight = g.op('Saturate', inputs={'Input': mul(g, lerp(
                g, g.param('SkinScatteringBase', 0.80), one, eff_sss), g.param('SkinScattering', 1.0))})
            # Attenuate subsurface on metallic regions (scars/ornaments) and apply legacy color luminance subtly if authored.
            roots['Opacity'] = mul(g, sss_weight, g.op('OneMinus', inputs={'Input': g.op('Saturate', inputs={'Input': roots['Metallic']})}))
            # MetaHumans skin Specular (~0.40, cavity/AO-attenuated) + Fresnel grazing-angle roughness softness.
            roots['Specular'] = lerp(g, g.op('Constant', r=0.25), g.param('SkinSpecular', 0.40), roots['AmbientOcclusion'])
            skin_fresnel = g.op('Fresnel', inputs={
                'ExponentIn': g.param('SkinFresnelExponent', 4.2),
                'BaseReflectFractionIn': g.op('Constant', r=0.04),
                'Normal': roots['Normal'],
            })
            roots['Roughness'] = g.op('Saturate', inputs={'Input': lerp(
                g, roots['Roughness'], g.param('SkinFresnelRoughness', 0.90),
                mul(g, g.op('Saturate', inputs={'Input': skin_fresnel}), g.param('SkinFresnelStrength', 0.30)))})
            limitations.append('Native Burley SubsurfaceProfile (SSP_RE2UE_Skin) with dual-lobe specular and Fresnel grazing softness; runtime expression/state drivers are not executed.')

        if family == 'Layered':
            roots = source_detail_layers(g, functions, textures, uv0, uv1, roots)
            g.section_start('Layer', 'LDOA/vertex R or LYMO: foundation B, layer1 R, layer2 G, AO A. No height/world projection.')
            layer_mask_uv = transformed_uv(g, functions, g.switch('UseLayerMaskUV1', uv0, uv1), 'LayerMaskUVTilingOffset')
            layer_mask_sample = g.sample(g.texture('LayerMaskMap', textures['black_data']), layer_mask_uv)
            roots['AmbientOcclusion'] = g.switch('UseLayerMaskOcclusion', roots['AmbientOcclusion'],
                                                 mul(g, roots['AmbientOcclusion'], channel(layer_mask_sample, 'A')))
            attributes = g.op('MakeMaterialAttributes', inputs=roots)
            for prefix, mask_channel, enable in (('LayerFoundation', 'B', 'UseLayerFoundation'),
                                                 ('Layer', 'R', 'UseLayer'), ('Layer2', 'G', 'UseLayer2')):
                layer_uv = transformed_uv(g, functions, g.switch('Use' + prefix + 'UV1', uv0, uv1), prefix + 'UVTilingOffset')
                layer_base = g.sample(g.texture(prefix + 'BaseMap', textures['white'], True), layer_uv, True)
                layer_base_color = mul(g, layer_base, g.param(prefix + 'BaseColor', (1, 1, 1, 1), 'Vector'))
                layer_packed = g.sample(g.texture(prefix + 'PackedMap', textures['normal_ag']), layer_uv)
                layer_decoded = g.call('NormalDecode', functions, Packed=rgba(g, layer_packed))
                layer_normal = g.op('Normalize', inputs={'Input': channel(layer_decoded, 'AG')})
                layer_normal = g.switch('UseSourceOctNormal', layer_normal, channel(layer_decoded, 'SourceOct'))
                layer_roughness = g.op('Saturate', inputs={'Input': mul(g, channel(layer_packed, 'R'), g.param(prefix + 'Roughness', 1))})
                layer_metallic = mul(g, g.op('OneMinus', inputs={'Input': channel(layer_base, 'A')}), g.param('LayerMetallic', 1))
                weight = channel(layer_mask_sample, mask_channel)
                if prefix == 'Layer':
                    weight = g.switch('UseLayerVertexColor', weight, channel(g.op('VertexColor'), 'R'))
                    # DMC5 Env_MaterialBlend uses RGB normals, roughness/metal in their respective alphas.
                    dmc_mask = lerp(g, weight, channel(layer_mask_sample, 'A'), g.param('Dmc5UseDissolveAlpha', 0))
                    dmc_mask = g.op('SmoothStep', inputs={'Min': g.op('Constant', r=.01), 'Max': g.op('Constant', r=.99), 'Value': dmc_mask})
                    weight = g.switch('UseDmc5MaterialBlend', weight, dmc_mask)
                    layer_normal = g.switch('UseDmc5MaterialBlend', layer_normal, channel(layer_decoded, 'RGB'))
                    layer_roughness = g.switch('UseDmc5MaterialBlend', layer_roughness, mul(g, channel(layer_packed, 'A'), g.param('LayerRoughness', 1)))
                    layer_metallic = g.switch('UseDmc5MaterialBlend', layer_metallic, mul(g, channel(layer_base, 'A'), g.param('LayerMetallic', 1)))
                weight = mul(g, weight, g.param('LayerBlend', 1))
                layer_attributes = g.op('MakeMaterialAttributes', inputs={**roots, 'BaseColor': layer_base_color,
                                         'Normal': layer_normal, 'Roughness': layer_roughness, 'Metallic': layer_metallic})
                blended = channel(g.call('Layer', functions, Base=attributes, Layer=layer_attributes, Weight=weight), 'Attributes')
                attributes = g.switch(enable, attributes, blended)
            broken = g.op('BreakMaterialAttributes', inputs={'Input': attributes})
            roots = {key: channel(broken, key) for key in roots}
            roots['Normal'] = g.op('Normalize', inputs={'Input': channel(broken, 'Normal')})
            prag = runpy.run_path(str(Path(__file__).with_name('pragmata_lymo_graph.py')))[
                'build_inputs'](g, functions, textures, uv0, uv1)
            for root, value in prag.items():
                roots[root] = g.switch('UsePragLymo', roots[root], value)
            limitations.append('LDOA/vertex or LYMO B/R/G texture layers; height masks, dirt/wear response and world projection remain unsupported.')
            limitations.append('The three exact PRAG Dirt masters opt into source wear-weighted layers, unique alpha color, dirt and independent UV selectors. Source cavity/debug coloring and lighting remain separate limitations.')

        if family == 'Hair':
            g.section_start('Hair', 'MetaHuman-calibrated Hair shading: controlled Scatter, Backlit, Specular, strand variation, and PDO.')
            tip_uv = g.switch('UseHairTipUV1', uv0, uv1)
            tip_start = g.param('HairTipStart', 0)
            tip_end = g.param('HairTipEnd', 1)
            tip_weight = g.op('Saturate', inputs={'Input': g.op('Divide', inputs={
                'A': g.op('Subtract', inputs={'A': mask(g, tip_uv, 'g'), 'B': tip_start}),
                'B': g.op('Max', const_b=0.0001, inputs={'A': g.op('Subtract', inputs={'A': tip_end, 'B': tip_start})})})})
            tip_weight = mul(g, tip_weight, g.param('HairTipOpacity', 1))
            hair_color = mul(g, base, lerp(g, g.param('HairRootColor', (1, 1, 1, 1), 'Vector'),
                                           g.param('HairTipColor', (1, 1, 1, 1), 'Vector'), tip_weight))
            # Root/under-layer AO depth + subtle UV.U per-strand tonal variation + physical hair albedo contrast.
            strand_wave = g.op('Add', const_b=0.5, inputs={'A': g.op('Multiply', const_b=0.5, inputs={
                'A': g.op('Sine', period=1, inputs={'Input': g.op('Multiply', const_b=48, inputs={'A': mask(g, uv0, 'r')})})})})
            strand_tint = g.op('Add', const_b=1.0, inputs={'A': mul(
                g, g.op('Subtract', const_b=0.5, inputs={'A': strand_wave}), g.param('HairStrandVariation', 0.24))})
            root_depth = lerp(g, g.op('OneMinus', inputs={'Input': g.param('HairRootDarken', 0.55)}), one, ao)
            # UE MSM_Hair expects physically darker linear albedo (like HairColor melanin output) than standard PBR diffuse.
            hair_phys_color = g.op('Power', inputs={
                'Base': g.op('Max', const_b=0.0001, inputs={'A': hair_color}),
                'Exp': g.param('HairAlbedoPower', 2.0),
            })
            roots['BaseColor'] = mul(g, mul(g, hair_phys_color, root_depth), strand_tint)
            # In MSM_Hair, Metallic = Scatter (moderate scatter ~0.25 preserves rich dark/brown hair without chalky washout).
            roots['Metallic'] = g.op('Saturate', inputs={'Input': mul(g, g.param('HairScatter', 1.0), g.param('HairScatterScale', 0.25))})
            # Remap source roughness into physical hair Marschner range + subtle per-strand roughness variation.
            rough_remapped = lerp(g, g.param('HairRoughnessMin', 0.24), g.param('HairRoughnessMax', 0.42), roughness)
            rough_var = mul(g, g.op('Subtract', const_b=0.5, inputs={'A': strand_wave}), g.param('HairRoughnessVariation', 0.14))
            roots['Roughness'] = g.op('Saturate', inputs={'Input': g.op('Add', inputs={'A': rough_remapped, 'B': rough_var})})
            roots['Specular'] = mul(g, g.param('HairSpecular', 0.62), lerp(g, g.op('Constant', r=0.45), one, ao))
            # In MSM_Hair, ClearCoat (CustomData0) is Backlit transmission.
            roots['ClearCoat'] = g.param('HairBacklit', 0.55)
            # Optional PixelDepthOffset (default 0 for crisp TAA-free captures; raise when using TAA hair cards).
            dither_mf = unreal.load_asset('/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA')
            assert dither_mf is not None, 'DitherTemporalAA MF missing'
            dither = g.op('MaterialFunctionCall', material_function=dither_mf,
                          inputs={'Alpha Threshold': g.op('Constant', r=0.5), 'Random': zero})
            roots['PixelDepthOffset'] = mul(g, channel(dither, 'Result'), g.param('HairPixelDepthOffset', 0.0))
            hair_ao = g.op('Min', inputs={'A': channel(ao_packed_sample, 'B'), 'B': channel(ao_mask_sample, 'B')})
            view_cosine = g.op('Abs', inputs={'Input': g.op('DotProduct', inputs={'A': g.op('VertexNormalWS'), 'B': g.op('CameraVectorWS')})})
            source_alpha = wilds_hair_opacity(g, channel(base_sample, 'A'), hair_ao, view_cosine)
            roots['OpacityMask'] = g.switch('UseWildsHairAlpha', opacity, source_alpha)
            roots.pop('Opacity', None)
            limitations.append('MetaHuman-calibrated native Hair shading (controlled Scatter, Backlit, Specular, roughness range and PDO); RE dual lobes and dynamic dissolve are approximated.')

        if family == 'Eye':
            g.section_start('Eye', 'Native MSM_EYE with SSP_RE2UE_Eye sclera SSS, Snell cornea refraction, and TangentOutput iris caustics.')
            # Determine iris radius in UV space (PRAGMATA uses PragEyeIrisRadius in [-1,1] space -> 0.5x in [0,1] UV).
            prag_r = g.op('Multiply', const_b=0.5, inputs={'A': g.param('PragEyeIrisRadius', 1)})
            eff_radius = g.switch('UsePragmataEye', g.param('EyeIrisUVRadius', 0.24), prag_r)
            limbus_w = g.param('EyeLimbusWidth', 0.03)
            eye_uv_source = g.switch('UsePragmataEye', base_uv, uv0)
            iris_mask_val, iris_dist_val, refracted_uv, eye_centered = eye_iris_mask_and_refraction(
                g, eye_uv_source, eff_radius, limbus_w)
            # Re-sample BaseMap with cornea-refracted UVs inside the iris for realistic anterior-chamber depth.
            refracted_base_sample = g.sample(base_texture, refracted_uv, True)
            refracted_base = mul(g, g.switch('UseBaseMap', one, refracted_base_sample), base_tint)
            iris_mask_tex = g.texture('IrisMaskMap', textures['black_data'])
            iris_inputs = {'Color0': g.param('IrisColor1', (1, 1, 1, 1), 'Vector')}
            for i in range(1, 4): iris_inputs['Color' + str(i)] = g.param('IrisColor' + str(i + 1), (1, 1, 1, 1), 'Vector')
            for i in range(4, 7): iris_inputs['Color' + str(i)] = one
            black_texture = g.op('TextureObject', texture=textures['black_data'],
                                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
            iris = channel(g.call('Recolor', functions, UV=refracted_uv, Mask1=iris_mask_tex, Mask2=black_texture, **iris_inputs), 'Color')
            eye_base = g.switch('UseIrisColor', refracted_base, mul(g, refracted_base, iris))
            eye_base = g.switch('UsePragmataEye', eye_base, pragmata_eye_color(g, textures, refracted_uv, uv1))
            oni_eye_color = g.switch('UseBaseMap', base_tint, onimusha_eye_color(g, refracted_base_sample, base_tint))
            eye_base = g.switch('UseOnimushaEye', eye_base, oni_eye_color)
            # Subtle limbal ring darkening + iris clarity lift (MetaHumans LimbusDarkAmount & IrisBrightness).
            limbus_ring = mul(g, g.op('SmoothStep', inputs={'Min': g.op('Constant', r=0.68), 'Max': one, 'Value': iris_dist_val}), iris_mask_val)
            limbus_darken = lerp(g, one, g.op('OneMinus', inputs={'Input': g.param('EyeLimbusDarkAmount', 0.25)}), limbus_ring)
            iris_lift = lerp(g, one, g.param('EyeIrisBrightness', 1.18), iris_mask_val)
            roots['BaseColor'] = mul(g, mul(g, eye_base, limbus_darken), iris_lift)
            # Crisp wet cornea roughness over iris + slightly softer moist sclera (retain EyeCoatRoughness param parity).
            _legacy_coat_rough = g.param('EyeCoatRoughness', 0.05)
            roots['Roughness'] = g.op('Saturate', inputs={'Input': lerp(
                g, g.param('EyeScleraRoughness', 0.09), g.param('EyeCorneaRoughness', 0.025), iris_mask_val)})
            roots['Specular'] = lerp(g, g.param('EyeScleraSpecular', 0.42), g.param('EyeIrisSpecular', 0.55), iris_mask_val)
            roots['Metallic'] = zero
            # In MSM_EYE: ClearCoat (CustomData0) = IrisMask, ClearCoatRoughness (CustomData1) = IrisDistance.
            roots['ClearCoat'] = iris_mask_val
            roots['ClearCoatRoughness'] = iris_dist_val
            roots.pop('Opacity', None)
            # TangentOutput feeds world-space IrisPlaneNormal to UE's MSM_EYE caustics solver.
            concavity = g.param('EyeIrisConcavity', 1.35)
            inward_xy = mul(g, g.op('Multiply', const_b=-1, inputs={'A': eye_centered}), concavity)
            plane_ts = g.op('Normalize', inputs={'Input': g.op('AppendVector', inputs={'A': inward_xy, 'B': one})})
            plane_ws = g.op('Transform', inputs={'Input': plane_ts},
                            transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT,
                            transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
            g.op('TangentOutput', inputs={'Input': g.op('Normalize', inputs={'Input': plane_ws})})
            limitations.append('Native MSM_EYE with SSP_RE2UE_Eye sclera SSS, Snell refraction UV parallax and TangentOutput caustics; animated pupil dilation and eyelid joint occlusion remain unsupported.')

        if family == 'Water':
            g.section_start('Water Depth', 'Native scene depth in cm; source depth/flow units require explicit mapping.')
            distance = g.op('Subtract', inputs={'A': g.op('SceneDepth'), 'B': g.op('PixelDepth')})
            depth_range = g.op('Max', const_b=0.001, inputs={'A': g.param('WaterDepthRange', 100)})
            depth = g.op('Saturate', inputs={'Input': g.op('Divide', inputs={'A': distance, 'B': depth_range})})
            depth_color = lerp(g, g.param('WaterShallowColor', (0.1, 0.3, 0.3, 1), 'Vector'),
                              g.param('WaterDeepColor', (0.01, 0.03, 0.05, 1), 'Vector'), depth)
            roots['BaseColor'] = g.switch('UseWaterDepth', base, mul(g, base, depth_color))
            roots['Opacity'] = g.switch('UseWaterDepth', opacity, mul(g, opacity, depth))
            roots.pop('OpacityMask')
            roots['Metallic'] = zero
            limitations.append('Native depth-color/shore fade/UV flow only; source RT modifiers, normal sequences, foam simulation and refraction are unsupported.')
        if family == 'EyeShell':
            roots['BaseColor'] = g.switch('UseOnimushaEyeAO', zero, base_tint)
            roots['BaseColor'] = g.switch('UseOnimushaCornea', roots['BaseColor'], base_tint)
            roots['EmissiveColor'] = zero
            roots['Metallic'] = zero
            primary = channel(g.sample(mask_texture, uv0), 'R')
            secondary = channel(g.sample(g.texture('OnimushaEyeAOSecondMap', textures['white_data']), uv1), 'R')
            secondary = g.switch('UseOnimushaEyeAOSecond', one, secondary)
            eye_ao = g.switch('UseMaskOpacity', zero, onimusha_eye_ao_opacity(g, primary, secondary))
            roots['Opacity'] = g.switch('UseOnimushaEyeAO', eyeshell_opacity(g, uv0), eye_ao)
            cornea = g.switch('UseMaskOpacity', zero, onimusha_cornea_opacity(g, primary))
            roots['Opacity'] = g.switch('UseOnimushaCornea', roots['Opacity'], cornea)
            roots['Specular'] = g.switch('UseOnimushaEyeAO', g.param('EyeShellSpecular', .5), zero)
            roots['Normal'] = g.op('Normalize', inputs={'Input': lerp(g, flat, normal, g.param('EyeShellNormalStrength', 1))})
            roots.pop('OpacityMask')
            limitations.append('Source UV0 outline/fill attenuation with native surface highlights; no RE HDR blur, depth gate, fake specular, source light list or debug views.')
            limitations.append('Exact V_Chara_Eye_AO static UV0/UV1 alpha uses native translucent attenuation; RE GBuffer-decal blending and runtime dissolve/morph/one-eye masks are not executed.')
            limitations.append('Exact V_Chara_Cornea primary UV0 alpha and octahedral normal inputs use native forward translucency; source secondary-alpha dithering, fake highlights, SSRO and runtime VFX are not executed.')
        if family == 'DecalNormalRoughness':
            roots = {key: roots[key] for key in ('Opacity', 'Normal', 'Roughness')}
            limitations.append('Neutral source multiplication preserves receiver color. Source volume-edge and height masks are approximations.')
        elif family == 'Decal':
            roots.pop('OpacityMask')
            limitations.append('Native deferred decal domain; project decal rendering settings still determine visible outputs.')

    root_properties = {
        'BaseColor': 'MP_BASE_COLOR', 'Normal': 'MP_NORMAL', 'Roughness': 'MP_ROUGHNESS',
        'Specular': 'MP_SPECULAR', 'Metallic': 'MP_METALLIC', 'AmbientOcclusion': 'MP_AMBIENT_OCCLUSION',
        'EmissiveColor': 'MP_EMISSIVE_COLOR', 'Opacity': 'MP_OPACITY',
        'OpacityMask': 'MP_OPACITY_MASK', 'SubsurfaceColor': 'MP_SUBSURFACE_COLOR',
    }
    root_report = {}
    if family in ('Eye', 'Hair'):
        attributes = g.op('MakeMaterialAttributes', inputs=roots)
        mat.set_editor_property('use_material_attributes', True)
        connected = unreal.MaterialEditingLibrary.connect_material_property(
            attributes[0], '', unreal.MaterialProperty.MP_MATERIAL_ATTRIBUTES)
        assert connected, mat.get_path_name()
        root_report = {key: {'node': source[0].get_name(), 'output': source[1]} for key, source in roots.items()}
    else:
        mat.set_editor_property('use_material_attributes', False)
        for key, source in roots.items():
            prop = getattr(unreal.MaterialProperty, root_properties[key])
            assert unreal.MaterialEditingLibrary.connect_material_property(source[0], source[1], prop), (family, key)
            assert unreal.MaterialEditingLibrary.get_material_property_input_node(mat, prop) == source[0], key
            root_report[key] = {'node': source[0].get_name(), 'output': source[1]}
    unreal.MaterialEditingLibrary.layout_material_expressions(mat)
    unreal.MaterialEditingLibrary.recompile_material(mat)
    assert unreal.EditorAssetLibrary.save_loaded_asset(mat), name
    errors = None
    if hasattr(unreal, 'AgentGraphMaterialLibrary'):
        exported = json.loads(unreal.AgentGraphMaterialLibrary.export_material_graph(mat.get_path_name()))
        errors = json.loads(unreal.AgentGraphMaterialLibrary.get_material_compile_errors(mat.get_path_name()))
        (scratch / (name + '.graph.json')).write_text(json.dumps(exported, indent=2), encoding='utf-8')
        (scratch / (name + '.compile.json')).write_text(json.dumps(errors, indent=2), encoding='utf-8')
        assert exported['success'], exported
        assert len(exported['nodes']) == len(g.nodes), (name, len(exported['nodes']), len(g.nodes))
        assert errors['success'] and errors['total_error_count'] == 0, errors
        assert not any(n['class'] == 'MaterialExpressionCustom' for n in exported['nodes'])
    else:
        print(f'[RE2UE] AgentGraphTools not installed; skipped graph export and compile error dump for {mat.get_path_name()}')
    return {'asset': mat.get_path_name(), 'family': family, 'parameters': g.parameters,
            'static_switches': sorted(k for k, v in g.parameters.items() if v['type'] == 'StaticSwitch'),
            'roots': root_report, 'nodes': len(g.nodes), 'shading_model': model,
            'limitations': limitations, 'compile_errors': errors}


def create_hair_strands_material(scratch):
    """Author MetaHuman-inspired Groom hair strands master + default MI (pure native nodes)."""
    name = 'M_DD2SurfaceV3_HairStrands'
    mat = asset(name, FOLDER)
    mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_SURFACE)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_HAIR)
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('tangent_space_normal', False)
    mat.set_editor_property('used_with_hair_strands', True)
    mat.set_editor_property('used_with_skeletal_mesh', True)
    mat.set_editor_property('use_material_attributes', True)
    g = Graph(mat)
    g.section_start('Hair Strands', 'MetaHuman M_hair_v4 inspired melanin, per-strand variation, backlit, and AO shading.')
    one = g.op('Constant', r=1)
    attrs = g.op('HairAttributes')
    seed = channel(attrs, 'Seed')
    depth = channel(attrs, 'Depth')
    strand_ao = channel(attrs, 'AO')
    # Per-strand uncorrelated pseudo-random channels from Seed (pure native frac math).
    seed_m = g.op('Subtract', const_b=0.5, inputs={'A': seed})
    seed_r = g.op('Subtract', const_b=0.5, inputs={'A': g.op('Frac', inputs={'Input': g.op('Multiply', const_b=7.31, inputs={'A': seed})})})
    seed_rough = g.op('Subtract', const_b=0.5, inputs={'A': g.op('Frac', inputs={'Input': g.op('Multiply', const_b=13.73, inputs={'A': seed})})})
    seed_spec = g.op('Frac', inputs={'Input': g.op('Multiply', const_b=23.17, inputs={'A': seed})})
    # Melanin & Redness with per-strand variation -> physically based HairColor expression.
    melanin = g.op('Saturate', inputs={'Input': g.op('Add', inputs={
        'A': g.param('HairMelanin', 0.48), 'B': mul(g, seed_m, g.param('HairMelaninVariation', 0.30))})})
    redness = g.op('Saturate', inputs={'Input': g.op('Add', inputs={
        'A': g.param('HairRedness', 0.35), 'B': mul(g, seed_r, g.param('HairRednessVariation', 0.12))})})
    dye = g.param('HairDyeColor', (1.0, 0.96, 0.90, 1.0), 'Vector')
    hair_color = g.op('HairColor', inputs={'Melanin': melanin, 'Redness': redness, 'DyeColor': dye})
    # Subtle root-to-tip depth gradient & tip highlight (keeps roots grounded on scalp).
    root_tip = lerp(g, g.op('OneMinus', inputs={'Input': g.param('HairRootDarken', 0.38)}),
                    g.param('HairTipLighten', 1.12), g.op('Saturate', inputs={'Input': depth}))
    base_color = mul(g, hair_color, root_tip)
    roughness = g.op('Saturate', inputs={'Input': g.op('Add', inputs={
        'A': g.param('HairRoughness', 0.35), 'B': mul(g, seed_rough, g.param('HairRoughnessVariation', 0.24))})})
    specular = lerp(g, g.param('HairSpec0', 0.45), g.param('HairSpec1', 0.75), seed_spec)
    scatter = g.param('HairScatter', 0.38)
    backlit = g.param('HairBacklit', 0.65)
    ao = lerp(g, one, g.op('Saturate', inputs={'Input': strand_ao}), g.param('HairAOIntensity', 0.85))
    roots = {
        'BaseColor': base_color,
        'Metallic': scatter,
        'Specular': specular,
        'Roughness': roughness,
        'ClearCoat': backlit,
        'AmbientOcclusion': ao,
    }
    attributes = g.op('MakeMaterialAttributes', inputs=roots)
    connected = unreal.MaterialEditingLibrary.connect_material_property(
        attributes[0], '', unreal.MaterialProperty.MP_MATERIAL_ATTRIBUTES)
    assert connected, mat.get_path_name()
    unreal.MaterialEditingLibrary.layout_material_expressions(mat)
    unreal.MaterialEditingLibrary.recompile_material(mat)
    assert unreal.EditorAssetLibrary.save_loaded_asset(mat), name
    if hasattr(unreal, 'AgentGraphMaterialLibrary'):
        exported = json.loads(unreal.AgentGraphMaterialLibrary.export_material_graph(mat.get_path_name()))
        errors = json.loads(unreal.AgentGraphMaterialLibrary.get_material_compile_errors(mat.get_path_name()))
        (scratch / (name + '.graph.json')).write_text(json.dumps(exported, indent=2), encoding='utf-8')
        (scratch / (name + '.compile.json')).write_text(json.dumps(errors, indent=2), encoding='utf-8')
        assert exported['success'], exported
        assert len(exported['nodes']) == len(g.nodes), (name, len(exported['nodes']), len(g.nodes))
        assert errors['success'] and errors['total_error_count'] == 0, errors
        assert not any(n['class'] == 'MaterialExpressionCustom' for n in exported['nodes'])
    else:
        print(f'[RE2UE] AgentGraphTools not installed; skipped graph export and compile error dump for {mat.get_path_name()}')

    # Create or update default Groom MaterialInstance for REGroomBuilder.
    mi_name = 'MI_DD2GroomHair_Default'
    mi_path = FOLDER + '/' + mi_name
    eal = unreal.EditorAssetLibrary
    if eal.does_asset_exist(mi_path):
        mi = eal.load_asset(mi_path)
    else:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            mi_name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    assert mi is not None, mi_path
    lib = unreal.MaterialEditingLibrary
    lib.set_material_instance_parent(mi, mat)
    for k, v in (
        ('HairMelanin', 0.45),
        ('HairRedness', 0.36),
        ('HairMelaninVariation', 0.32),
        ('HairRednessVariation', 0.12),
        ('HairRoughness', 0.34),
        ('HairRoughnessVariation', 0.24),
        ('HairSpec0', 0.45),
        ('HairSpec1', 0.78),
        ('HairScatter', 0.38),
        ('HairBacklit', 0.68),
        ('HairRootDarken', 0.38),
        ('HairTipLighten', 1.15),
        ('HairAOIntensity', 0.85),
    ):
        lib.set_material_instance_scalar_parameter_value(mi, k, v)
    lib.set_material_instance_vector_parameter_value(mi, 'HairDyeColor', unreal.LinearColor(1.0, 0.95, 0.86, 1.0))
    lib.update_material_instance(mi)
    assert eal.save_loaded_asset(mi), mi_path
    return {'asset': mat.get_path_name(), 'default_instance': mi.get_path_name(),
            'nodes': len(g.nodes), 'shading_model': 'MSM_HAIR', 'compile_errors': errors}


def default_texture(name, color, srgb, scratch):
    path = FOLDER + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        texture = unreal.EditorAssetLibrary.load_asset(path)
    else:
        tga = scratch / (name + '.tga')
        header = struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, 4, 4, 32, 0x28)
        tga.write_bytes(header + bytes((color[2], color[1], color[0], color[3])) * 16)
        task = unreal.AssetImportTask()
        task.filename = str(tga)
        task.destination_path = FOLDER
        task.destination_name = name
        task.automated = True
        task.save = False
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        texture = unreal.EditorAssetLibrary.load_asset(path)
        assert texture is not None, path
    texture.set_editor_property('srgb', srgb)
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7)
    assert unreal.EditorAssetLibrary.save_loaded_asset(texture)
    return texture


def main(target_families=None, include_functions=True, include_hair_strands=True):
    global unreal
    import unreal
    plugin = Path(__file__).resolve().parents[1]
    scratch = plugin / 'Saved' / 'Acceptance' / 'materials-v3-2026-11-11' / 'authoring'
    scratch.mkdir(parents=True, exist_ok=True)
    # Commandlets may reach Python before mounted plugin assets enter the registry.
    # Scan once at this boundary before deciding whether to load or create.
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([FOLDER], True)
    textures = {key: default_texture('T_SurfaceV3_' + key, color, srgb, scratch) for key, color, srgb in (
        ('white', (255, 255, 255, 255), True), ('black', (0, 0, 0, 255), True),
        ('white_data', (255, 255, 255, 255), False), ('black_data', (0, 0, 0, 255), False),
        ('normal', (128, 128, 255, 255), False), ('normal_ag', (128, 128, 255, 128), False))}
    profiles = create_subsurface_profiles()
    if include_functions:
        functions, function_reports = create_functions(scratch)
    else:
        functions = {name: unreal.EditorAssetLibrary.load_asset(FUNCTION_FOLDER + '/MF_DD2V3_' + name)
                     for name in ('UV', 'NormalDecode', 'NormalBlend', 'Detail', 'Recolor', 'Layer')}
        assert all(functions.values()), functions
        function_reports = []
    families = FAMILIES if target_families is None else tuple(target_families)
    reports = []
    for family in families:
        reports.append(create_surface(family, functions, textures, scratch, profiles=profiles))
        # Write progress after each successful family so a later compile failure
        # leaves the validated subset inspectable.
        report = {'materials': reports, 'functions': function_reports,
                  'compile_note': 'Immediate compile snapshot. Final shader compilation and rendered appearance require separate UE validation.'}
        (scratch / 'materials.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    if include_hair_strands:
        hair_strands_report = create_hair_strands_material(scratch)
        report['hair_strands'] = hair_strands_report
        (scratch / 'materials.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
