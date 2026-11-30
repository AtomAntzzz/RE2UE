"""Offline numeric checks of the authored native-node normal/UV functions.

These do not certify Unreal API calls or shader compilation.
"""
import importlib.util
import math
import json
from pathlib import Path
import unittest
from types import SimpleNamespace

SCRIPT = Path(__file__).with_name('create_surface_materials_v3.py')


class NumericGraph:
    def __init__(self, inputs):
        self.inputs = inputs
        self.outputs = {}

    def inp(self, name, kind):
        return self.inputs[name]

    def out(self, name, value):
        self.outputs[name] = value

    def op(self, cls, **args):
        values = args.pop('inputs', {})
        a = values.get('A', values.get('Input'))
        b = values.get('B', args.get('const_b'))
        if cls == 'ComponentMask':
            return tuple(v for v, use in zip(a, [args.get(c, False) for c in 'rgba']) if use)
        if cls == 'AppendVector':
            return tuple(a) + tuple(b)
        if cls == 'Constant3Vector':
            return args['constant'][:3]
        if cls == 'DeriveNormalZ':
            return (*a, math.sqrt(max(0, 1-sum(v*v for v in a))))
        if cls == 'Normalize':
            n = math.sqrt(sum(v*v for v in a))
            return tuple(v/n for v in a)
        if cls == 'DotProduct':
            return (sum(x*y for x,y in zip(a,b)),)
        if cls == 'Abs':
            return tuple(abs(v) for v in a)
        if cls == 'OneMinus':
            return tuple(1-v for v in a)
        a = a if isinstance(a, tuple) else (a,)
        b = b if isinstance(b, tuple) else (b,)
        n=max(len(a),len(b)); a=a*n if len(a)==1 else a; b=b*n if len(b)==1 else b
        fn={'Add':lambda x,y:x+y, 'Subtract':lambda x,y:x-y,
            'Multiply':lambda x,y:x*y, 'Divide':lambda x,y:x/y}[cls]
        return tuple(fn(x,y) for x,y in zip(a,b))


class RecordedGraph:
    """Records node links at the UE boundary; no shader/engine behavior is emulated."""
    def section_start(self, *args):
        pass

    def op(self, cls, inputs=None, **properties):
        return SimpleNamespace(cls=cls, inputs=inputs or {}, properties=properties), ''

    def param(self, name, value, kind='Scalar'):
        return self.op(kind + 'Parameter', parameter_name=name, default_value=value)

    def switch(self, name, false, true):
        return self.op('StaticSwitchParameter', inputs={'True': true, 'False': false}, parameter_name=name)

    def call(self, name, functions, **inputs):
        return self.op('FunctionCall', inputs=inputs, name=name)

    def texture(self, name, texture):
        return self.op('TextureObjectParameter', parameter_name=name)

    def sample(self, texture, uv):
        return self.op('TextureSample', inputs={'Tex': texture, 'UVs': uv})


class GraphMathTests(unittest.TestCase):
    def setUp(self):
        self.assertTrue(SCRIPT.exists(), 'V3 authoring script is missing')
        spec=importlib.util.spec_from_file_location('v3',SCRIPT)
        self.module=importlib.util.module_from_spec(spec); spec.loader.exec_module(self.module)

    def test_recolor_keeps_global_tint_once_without_multiplying_base_texture(self):
        g = RecordedGraph()
        uv0 = g.op('UV0'); uv1 = g.op('UV1')
        base = g.op('AlreadyTintedBase'); tint = g.op('GlobalBaseTint')
        normal = g.op('Normal'); roughness = g.op('Roughness')
        result, _, _ = self.module.add_detail_recolor(
            g, {}, {'normal': 1, 'white_data': 2, 'black_data': 3},
            uv0, uv1, base, normal, roughness, tint)
        selected = result[0].inputs['True'][0]
        self.assertEqual(selected.cls, 'Multiply')
        self.assertEqual(selected.inputs['B'], tint)
        self.assertEqual(selected.inputs['A'][1], 'Color')
        self.assertEqual(result[0].inputs['False'], base)

    def test_rebuilding_existing_assets_removes_every_old_expression(self):
        for is_function in (True, False):
            with self.subTest(is_function=is_function):
                nodes = ['old0', 'old1', 'old2', 'old3']
                existing = object()

                def buggy_engine_delete_all(asset):
                    for node in nodes:
                        nodes.remove(node)

                lib = SimpleNamespace(
                    delete_all_material_expressions_in_function=buggy_engine_delete_all,
                    delete_all_material_expressions=buggy_engine_delete_all,
                    delete_material_expression_in_function=lambda asset, node: nodes.remove(node),
                    delete_material_expression=lambda asset, node: nodes.remove(node),
                    get_material_function_expressions=lambda asset: list(nodes),
                    get_material_expressions=lambda asset: list(nodes),
                    get_num_material_expressions_in_function=lambda asset: len(nodes),
                    get_num_material_expressions=lambda asset: len(nodes))
                self.module.unreal = SimpleNamespace(
                    EditorAssetLibrary=SimpleNamespace(does_asset_exist=lambda path: True,
                                                       load_asset=lambda path: existing),
                    MaterialEditingLibrary=lib)
                self.module.asset('Test', '/Test', is_function)
                self.assertEqual(nodes, [], 'Old expressions must not survive a rebuild')

    def test_static_switch_uses_unreal_true_false_pin_contract(self):
        # UE 5.8 GetInputName returns True/False, not the C++ A/B fields.
        graph = SimpleNamespace(parameters={}, group='UV',
                                op=lambda cls, **kwargs: kwargs['inputs'])
        inputs = self.module.Graph.switch(graph, 'UseUV1', 'uv0', 'uv1')
        self.assertEqual(inputs, {'True': 'uv1', 'False': 'uv0'})

    def test_normal_channel_decoders_keep_ag_and_rg_distinct(self):
        g=NumericGraph({'Packed':(0.75,0.5,1.0,0.25)})
        self.module.build_normal_decode(g)
        self.assertEqual(g.outputs['RGB'],(0.5,0.0,1.0))
        self.assertAlmostEqual(g.outputs['AG'][0],-0.5)
        self.assertAlmostEqual(g.outputs['RG'][0],0.5)
        self.assertAlmostEqual(g.outputs['AG'][2],math.sqrt(0.75))

    def test_flat_detail_is_identity_and_blended_normal_is_unit(self):
        for base,detail in [((0.6,0,0.8),(0,0,1)),((0,0,1),(0.6,0,0.8)),((0.6,0,0.8),(0,0.6,0.8))]:
            g=NumericGraph({'BaseNormal':base,'DetailNormal':detail})
            self.module.build_normal_blend(g)
            result=g.outputs['Normal']
            self.assertAlmostEqual(sum(v*v for v in result),1)
            if detail==(0,0,1): self.assertEqual(result,base)
            if base==(0,0,1): self.assertEqual(result,detail)

    def test_source_octahedral_normal_has_observed_axis_and_signed_square_values(self):
        # Independently verified MMTR NRRH samples: G/A carry rotated signed-square coordinates.
        for green,alpha,expected in [(.5,.5,(0,0,1)),(1,1,(1,0,0)),(1,0,(0,1,0)),
                                     (0,0,(-1,0,0)),(.75,.25,(0,1/math.sqrt(10),3/math.sqrt(10)))]:
            g=NumericGraph({'Packed':(.4,green,.8,alpha)})
            self.module.build_normal_decode(g)
            for actual,want in zip(g.outputs['SourceOct'],expected):self.assertAlmostEqual(actual,want)

    def test_wilds_hair_coverage_retains_alpha_one_threshold(self):
        # Source DXIL coverage can exceed one after AO shaping; lowering clip=1 is incorrect.
        g = RecordedGraph()
        def evaluate(ref, params):
            node, _ = ref
            args = node.properties
            inputs = {name: evaluate(value, params) for name, value in node.inputs.items()}
            kind = node.cls
            if kind == 'Constant': return args['r']
            if kind == 'ScalarParameter': return params.get(args['parameter_name'], args['default_value'])
            if kind == 'StaticSwitchParameter': return inputs['True' if params.get(args['parameter_name'], False) else 'False']
            if kind == 'Saturate': return max(0, min(1, inputs['Input']))
            if kind == 'LinearInterpolate': return inputs['A'] * (1-inputs['Alpha']) + inputs['B'] * inputs['Alpha']
            if kind == 'If': return inputs['A > B' if inputs['A'] > inputs['B'] else 'A < B' if inputs['A'] < inputs['B'] else 'A == B']
            a = inputs['A']; b = inputs.get('B', args.get('const_b'))
            return {'Add': lambda: a+b, 'Subtract': lambda: a-b, 'Multiply': lambda: a*b, 'Divide': lambda: a/b}[kind]()
        inputs = {key: g.param(key, value) for key, value in [('Alpha', .4), ('AO', 0), ('Facing', 1)]}
        result = self.module.wilds_hair_opacity(g, inputs['Alpha'], inputs['AO'], inputs['Facing'])
        settings = {'WildsHairAlphaAdjust': .5, 'WildsHairAOFadeAlpha': 1, 'WildsHairEdgeFade': .7}
        self.assertAlmostEqual(evaluate(result, settings), 2.4)
        self.assertAlmostEqual(evaluate(result, {**settings, 'AO': 1}), .4)
        self.assertAlmostEqual(evaluate(result, {**settings, 'UseWildsHairDefaultAlpha': True}), .4)
        self.assertAlmostEqual(evaluate(result, {**settings, 'Facing': 0}), .8448)
        self.assertAlmostEqual(evaluate(result, {**settings, 'WildsHairEdgeWidth': 0}), 2.4)
        self.assertEqual(evaluate(result, {**settings, 'Alpha': 0}), 0)

    def test_uv_offset_uses_z_w_without_losing_fourth_component(self):
        g=NumericGraph({'UV':(0.25,0.75),'TilingOffset':(2,3,0.1,0.2)})
        self.module.build_uv(g)
        self.assertAlmostEqual(g.outputs['UV'][0],0.6)
        self.assertAlmostEqual(g.outputs['UV'][1],2.45)

    def test_eye_refraction_graph_exposes_iris_mask_distance_and_refract_params(self):
        g = RecordedGraph()
        uv = g.op('UV0')
        radius = g.param('EyeIrisUVRadius', 0.24)
        limbus = g.param('EyeLimbusWidth', 0.03)
        self.module.unreal = SimpleNamespace(
            MaterialVectorCoordTransformSource=SimpleNamespace(TRANSFORMSOURCE_WORLD=0),
            MaterialVectorCoordTransform=SimpleNamespace(TRANSFORM_TANGENT=1))
        iris_mask, iris_dist, refracted_uv, centered = self.module.eye_iris_mask_and_refraction(g, uv, radius, limbus)
        self.assertEqual(iris_mask[0].cls, 'OneMinus')
        self.assertEqual(iris_dist[0].cls, 'Saturate')
        self.assertEqual(refracted_uv[0].cls, 'Add')
        self.assertEqual(centered[0].cls, 'Subtract')


if __name__=='__main__': unittest.main()
