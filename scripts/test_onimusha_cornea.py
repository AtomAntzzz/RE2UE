"""Exact primary-alpha source slices, without a whole-cornea shading claim."""
import json
from pathlib import Path
import unittest
from test_onimusha_face_graph import Graph, evaluate
from test_surface_materials_v3 import NumericGraph
import create_surface_materials_v3 as material


class OnimushaCorneaTests(unittest.TestCase):
    def setUp(self):
        self.data = json.loads(Path(__file__).with_name('onimusha_cornea_oracle.json').read_text(encoding='utf8'))

    def test_primary_opacity_144_source_vectors(self):
        self.assertTrue(hasattr(material, 'onimusha_cornea_opacity'))
        g = Graph()
        alpha = material.onimusha_cornea_opacity(g, g.op('Input', name='primary'))
        for case in self.data['alphas']:
            values = dict(primary=(case['primary'],), OnimushaCorneaAlphaAdjust=case['adjust'], OnimushaCorneaBaseAlpha=case['baseAlpha'])
            self.assertAlmostEqual(evaluate(alpha, values)[0], case['expected'], places=12)

    def test_source_normals_match_oct_decoder(self):
        for case in self.data['normals']:
            g = NumericGraph({'Packed': tuple(case['packed'])})
            material.build_normal_decode(g)
            for actual, expected in zip(g.outputs['SourceOct'], case['normal']):
                self.assertAlmostEqual(actual, expected, places=12)


if __name__ == '__main__':
    unittest.main()
