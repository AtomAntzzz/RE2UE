"""Eye shell node arithmetic regression. Does not certify UE compilation/rendering."""
import importlib.util
from pathlib import Path
import unittest
from test_surface_materials_v3 import RecordedGraph

SPEC = importlib.util.spec_from_file_location('eyeshell_material', Path(__file__).with_name('create_surface_materials_v3.py'))
MATERIAL = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MATERIAL)

# Actual Extra03 EyeShell_Mat fields (float32 values); shader SHA/source instructions in acceptance evidence.
SOURCE = {
    'OcclusionStrength': .5,
    'TopOutlineArea': .699999988079071, 'TopOutlineSmooth': 1.3799999952316284,
    'TopFillArea': .9700000286102295, 'TopFillSmooth': .8999999761581421,
    'BottomOutlineArea': .3499999940395355, 'BottomOutlineSmooth': 1.9199999570846558,
    'BottomFillArea': 1.7000000476837158, 'BottomFillSmooth': 1.7799999713897705,
    'InnerOutlineArea': .6100000143051147, 'InnerOutlineSmooth': 1.5399999618530273,
    'InnerFillArea': .75, 'InnerFillSmooth': 1.3200000524520874,
    'OuterOutlineArea': .7099999785423279, 'OuterOutlineSmooth': 2.9200000762939453,
    'OuterFillArea': 1.059999942779541, 'OuterFillSmooth': 1.4199999570846558,
}


def evaluate(ref, params):
    node, channel = ref
    args = node.properties
    inputs = {name: evaluate(value, params) for name, value in node.inputs.items()}
    kind = node.cls
    if kind == 'UV0': return params['UV0']
    if kind == 'Constant': return args['r']
    if kind == 'ScalarParameter': return params.get(args['parameter_name'], args['default_value'])
    if kind == 'ComponentMask': return inputs['Input'][0 if args['r'] else 1]
    if kind == 'Saturate': return max(0, min(1, inputs['Input']))
    if kind == 'OneMinus': return 1-inputs['Input']
    a = inputs['A']; b = inputs.get('B', args.get('const_b'))
    return {'Add': lambda: a+b, 'Subtract': lambda: a-b, 'Multiply': lambda: a*b,
            'Divide': lambda: a/b, 'Min': lambda: min(a,b), 'Max': lambda: max(a,b)}[kind]()


class EyeShellTests(unittest.TestCase):
    def setUp(self):
        self.graph = RecordedGraph()
        self.opacity = MATERIAL.eyeshell_opacity(self.graph, self.graph.op('UV0'))
        self.params = {'EyeShell'+name: value for name, value in SOURCE.items()}

    def test_recorded_source_dxil_samples(self):
        # Independent execution of original PS_EyeballPostProcess SSA %290-339, %435-438, %498.
        for uv, opacity in [((0,0),0), ((.5,.5),.07527439011758774), ((1,1),0),
                            ((0,.5),0), ((.5,0),0), ((.5,1),0),
                            ((1,.5),.29025146938333524), ((.25,.75),.010075462564654636)]:
            with self.subTest(uv=uv):
                self.assertAlmostEqual(evaluate(self.opacity, {**self.params,'UV0':uv}), opacity, places=12)

    def test_zero_source_occlusion_does_not_hide_eyeball(self):
        for uv in [(0,0),(.5,.5),(1,.5),(.25,.75)]:
            self.assertEqual(evaluate(self.opacity, {**self.params,'UV0':uv,'EyeShellOcclusionStrength':0}), 0)

    def test_nine_uses_and_two_specialized_parents(self):
        self.assertCountEqual(MATERIAL.FAMILIES, (
            'Surface', 'Layered', 'Foliage', 'Skin', 'Hair', 'Eye', 'Water', 'Decal', 'Unlit',
            'EyeShell', 'DecalNormalRoughness'))



if __name__ == '__main__': unittest.main()
