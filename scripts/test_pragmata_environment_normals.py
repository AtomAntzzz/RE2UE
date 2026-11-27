"""Record actual authoring nodes up to the UE connection boundary; no UE calls.

Source values come from the observed PRAG Env_* PS_GBuffer signed-square
G/A decode. Graph links and decoder arithmetic are checked separately.
"""
import ast
import importlib.util
import math
from pathlib import Path
import unittest
from test_surface_materials_v3 import NumericGraph, RecordedGraph

SCRIPT = Path(__file__).with_name('create_surface_materials_v3.py')
SPEC = importlib.util.spec_from_file_location('prag_normals', SCRIPT)
MATERIAL = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MATERIAL)


class SurfaceGraph(RecordedGraph):
    def __init__(self):
        self.nodes = []

    def op(self, cls, inputs=None, **properties):
        ref = super().op(cls, inputs, **properties)
        self.nodes.append(ref[0])
        return ref

    def texture(self, name, texture, color=False):
        return self.op('TextureObjectParameter', parameter_name=name)

    def sample(self, texture, uv, color=False, shared=False):
        return self.op('TextureSample', inputs={'Tex': texture, 'UVs': uv})


def recorded_surface(family):
    # Execute the real node-building statements. Exclude only asset creation and
    # the final UE property connections/compilation/save, which require Editor.
    function = next(n for n in ast.parse(SCRIPT.read_text(encoding='utf8')).body
                    if isinstance(n, ast.FunctionDef) and n.name == 'create_surface')
    def assignment(node, name):
        return isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == name for t in node.targets)
    start = next(i for i, n in enumerate(function.body) if assignment(n, 'g'))
    end = next(i for i, n in enumerate(function.body) if assignment(n, 'root_properties'))
    graph = SurfaceGraph()
    namespace = {**MATERIAL.__dict__, 'Graph': lambda mat: graph, 'mat': None,
                 'family': family, 'functions': {},
                 'textures': {k: k for k in ['white', 'white_data', 'normal', 'normal_ag', 'black', 'black_data']}}
    exec(compile(ast.Module(body=function.body[start:end], type_ignores=[]), str(SCRIPT), 'exec'), namespace)
    return graph


def selected_decode(ref, switches):
    node, output = ref
    if node.cls == 'StaticSwitchParameter':
        enabled = switches[node.properties['parameter_name']]
        return selected_decode(node.inputs['True' if enabled else 'False'], switches)
    if node.cls == 'Normalize':
        return selected_decode(node.inputs['Input'], switches)
    assert node.cls == 'FunctionCall' and node.properties['name'] == 'NormalDecode'
    return output


class PragmataEnvironmentNormalTests(unittest.TestCase):
    def test_all_three_lymo_layer_normals_follow_source_decode_switch(self):
        graph = recorded_surface('Layered')
        normals = [n.inputs['Normal'] for n in graph.nodes if n.cls == 'MakeMaterialAttributes'][1:]
        self.assertEqual(len(normals), 3)  # foundation, layer1, layer2
        for source_oct, dmc5_blend, expected in (
            (True, False, ['SourceOct', 'SourceOct', 'SourceOct']),
            (False, False, ['AG', 'AG', 'AG']),
            (False, True, ['AG', 'RGB', 'AG']),
        ):
            with self.subTest(source_oct=source_oct, dmc5_blend=dmc5_blend):
                switches = {'UseSourceOctNormal': source_oct, 'UseDmc5MaterialBlend': dmc5_blend}
                self.assertEqual([selected_decode(normal, switches) for normal in normals], expected)

    def test_observed_source_values_keep_rotated_signed_square_axes(self):
        # Independent closed form of PS_GBuffer G/A SSA; unequal/signed pairs
        # distinguish the source encoding from a conventional AG normal.
        for green, alpha in [(0,0), (1,0), (.25,.75), (104/255,151/255), (149/255,102/255)]:
            packed = (.4,green,.8,alpha)
            graph = NumericGraph({'Packed':packed})
            MATERIAL.build_normal_decode(graph)
            p = math.copysign((2*green-1)**2, 2*green-1)
            q = math.copysign((2*alpha-1)**2, 2*alpha-1)
            x,y = (p+q)/2,(p-q)/2
            expected = (x,y,1-abs(x)-abs(y))
            length = math.sqrt(sum(v*v for v in expected))
            for actual, value in zip(graph.outputs['SourceOct'], expected):
                self.assertAlmostEqual(actual, value/length, places=12)


if __name__ == '__main__':
    unittest.main()
