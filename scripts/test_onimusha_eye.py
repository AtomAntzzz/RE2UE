"""Authored neutral PL_Eye inputs compared with independent shader slices."""
import json
from pathlib import Path
import unittest
from test_onimusha_face_graph import Graph,evaluate
from test_surface_materials_v3 import NumericGraph
import create_surface_materials_v3 as material

class OnimushaEyeTests(unittest.TestCase):
    def setUp(self):
        self.data=json.loads(Path(__file__).with_name('onimusha_eye_oracle.json').read_text(encoding='utf8'))

    def test_neutral_color_128_source_vectors(self):
        self.assertTrue(hasattr(material,'onimusha_eye_color'),'Exact neutral PL_Eye color is not implemented')
        g=Graph();color=material.onimusha_eye_color(g,g.op('Input',name='sample'),g.op('Input',name='tint'))
        for case in self.data['colors']:
            result=evaluate(color,dict(sample=case['sample'],tint=case['baseTint'],OnimushaEyeColor=case['iris'],OnimushaEyeBaseBlendMode=case['blendMode']))
            for actual,expected in zip(result,case['color']):self.assertAlmostEqual(actual,expected,places=12)

    def test_source_normals_match_existing_oct_decoder(self):
        for case in self.data['normals']:
            g=NumericGraph({'Packed':tuple(case['packed'])});material.build_normal_decode(g)
            for actual,expected in zip(g.outputs['SourceOct'],case['normal']):self.assertAlmostEqual(actual,expected,places=12)

    def test_secondary_coordinates_use_vertex_color_not_uv1(self):
        self.assertTrue(hasattr(material,'onimusha_eye_uv'))
        g=Graph();uv=material.onimusha_eye_uv(g,g.op('Input',name='uv0'),g.op('Input',name='color'))
        values=dict(uv0=(.2,.4),color=(.8,.1,.9,1),OnimushaEyeSecondaryUVBlend=.25)
        for actual,expected in zip(evaluate(uv,values),(.35,.325)):
            self.assertAlmostEqual(actual,expected,places=12)
        for case in self.data['uvs']:
            values=dict(uv0=case['uv0'],color=case['color'],OnimushaEyeSecondaryUVBlend=case['blend'])
            for actual,expected in zip(evaluate(uv,values),case['expected']):
                self.assertAlmostEqual(actual,expected,places=12)

    def test_alpha_masks_tint_instead_of_removing_sclera_color(self):
        self.assertTrue(hasattr(material,'onimusha_eye_color'),'Exact neutral PL_Eye color is not implemented')
        g=Graph();color=material.onimusha_eye_color(g,g.op('Input',name='sample'),g.op('Input',name='tint'))
        values=dict(sample=(.4,.5,.6,1),tint=(1,1,1,1),OnimushaEyeColor=(0,0,0,1))
        self.assertEqual(evaluate(color,values),(.4,.5,.6))
        values['sample']=(.4,.5,.6,0)
        self.assertEqual(evaluate(color,values),(0,0,0))

if __name__=='__main__':unittest.main()
