"""Eye shadow alpha nodes vs independent two-pass source values; no render claim."""
import json
from pathlib import Path
import unittest
from test_onimusha_face_graph import Graph, evaluate
import create_surface_materials_v3 as material

class OnimushaEyeAOTests(unittest.TestCase):
    def setUp(self):
        self.assertTrue(hasattr(material, 'onimusha_eye_ao_opacity'), 'Exact eye-shadow alpha graph is not implemented')
        self.g = Graph()
        self.opacity = material.onimusha_eye_ao_opacity(self.g, self.g.op('Input', name='primary'), self.g.op('Input', name='second'))

    def test_source_forward_and_gbuffer_decal_216_cases(self):
        data = json.loads(Path(__file__).with_name('onimusha_eye_ao_oracle.json').read_text(encoding='utf8'))
        for case in data['cases']:
            values = dict(primary=(case['primary'],), second=(case['second'],),
                          OnimushaEyeAOAlphaAdjust=case['adjust'], OnimushaEyeAOBaseAlpha=case['baseAlpha'])
            self.assertAlmostEqual(evaluate(self.opacity, values)[0], case['opacity'], places=12)

    def test_actual_neutral_values_preserve_soft_alpha(self):
        for alpha in [0, .01, .1, .5, .99, 1]:
            self.assertAlmostEqual(evaluate(self.opacity, dict(primary=(alpha,), second=(1,)))[0], alpha, places=12)

    def test_zero_second_alpha_and_base_alpha_remain_zero(self):
        for values in [dict(primary=(1,), second=(0,)), dict(primary=(1,), second=(1,), OnimushaEyeAOBaseAlpha=0)]:
            self.assertEqual(evaluate(self.opacity, values)[0], 0)

if __name__ == '__main__': unittest.main()
