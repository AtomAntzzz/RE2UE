"""Actual authored nodes vs independent source-DXIL numeric fixtures; no UE/GPU claim."""
import importlib.util
import json
import math
from pathlib import Path
import unittest
from test_surface_materials_v3 import RecordedGraph, NumericGraph
import create_surface_materials_v3 as common

class Graph(RecordedGraph):
    def texture(self,name,texture,color=False):
        return self.op('TextureObjectParameter',parameter_name=name,color=color)
    def sample(self,texture,uv,color=False,shared=False):
        return self.op('TextureSample',inputs={'Tex':texture,'UVs':uv},color=color)

def evaluate(ref, values, cache=None):
    if cache is None: cache={}
    node,pin=ref;key=(id(node),pin)
    if key in cache:return cache[key]
    p=node.properties;k=node.cls
    inputs={name:evaluate(v,values,cache) for name,v in node.inputs.items()}
    if k=='Input':out=values[p['name']]
    elif k=='Constant':out=(p['r'],)
    elif k=='Constant3Vector':out=p['constant'][:3]
    elif k in ('ScalarParameter','VectorParameter'):
        out=values.get(p['parameter_name'],p['default_value']);out=out if isinstance(out,(tuple,list)) else (out,)
    elif k=='TextureObjectParameter':out=p['parameter_name']
    elif k=='TextureSample':out=values[inputs['Tex']](inputs['UVs'])
    elif k=='FunctionCall':
        assert p['name']=='NormalDecode';g=NumericGraph({'Packed':inputs['Packed']});common.build_normal_decode(g);out=g.outputs[pin];pin=''
    elif k=='ComponentMask':out=tuple(x for x,c in zip(inputs['Input'],'rgba') if p[c])
    elif k=='AppendVector':out=tuple(inputs['A'])+tuple(inputs['B'])
    elif k=='DotProduct':out=(sum(a*b for a,b in zip(inputs['A'],inputs['B'])),)
    elif k=='Normalize':
        a=inputs['Input'];out=tuple(x/math.sqrt(sum(v*v for v in a)) for x in a)
    elif k in ('Saturate','OneMinus','Abs'):
        fn={'Saturate':lambda x:max(0,min(1,x)),'OneMinus':lambda x:1-x,'Abs':abs}[k];out=tuple(fn(x) for x in inputs['Input'])
    elif k=='StaticSwitchParameter':out=inputs['True'] if values.get(p['parameter_name'],False) else inputs['False']
    elif k=='If':
        a=inputs['A'][0];b=inputs['B'][0];out=inputs['A > B'] if a>b else inputs['A < B'] if a<b else inputs['A == B']
    elif k=='LinearInterpolate':
        a,b,t=inputs['A'],inputs['B'],inputs['Alpha'];out=tuple(x+(y-x)*(t[0] if len(t)==1 else t[i]) for i,(x,y) in enumerate(zip(a,b)))
    else:
        a=inputs['A'];b=inputs.get('B',(p['const_b'],) if 'const_b' in p else None);n=max(len(a),len(b));a=a*n if len(a)==1 else a;b=b*n if len(b)==1 else b
        fn={'Add':lambda x,y:x+y,'Subtract':lambda x,y:x-y,'Multiply':lambda x,y:x*y,'Divide':lambda x,y:x/y,'Min':min,'Max':max}[k];out=tuple(fn(x,y) for x,y in zip(a,b))
    if pin:out=tuple(out['RGBA'.index(c)] for c in pin)
    cache[key]=out;return out

class FaceTests(unittest.TestCase):
    def setUp(self):
        path=Path(__file__).with_name('onimusha_face_graph.py')
        self.assertTrue(path.exists(),'Independent PL_Face graph is not implemented')
        spec=importlib.util.spec_from_file_location('face',path);self.m=importlib.util.module_from_spec(spec);spec.loader.exec_module(self.m)
    def test_micro_matches_64_original_dxil_cases(self):
        fixture=json.loads(Path(__file__).with_name('onimusha_face_oracle.json').read_text());cases=fixture['cases']
        for c in cases:
            with self.subTest(case=c['case']):
                c={**c,'parameters':{**fixture['parameters'],**c['parameters']}}
                g=Graph();inp=lambda name:g.op('Input',name=name)
                out=self.m.micro_skin(g,{},*[inp(x) for x in ('color','normal','roughness','cavity','micro','mask','distanceSquared','view')])
                values={k:tuple(c[k]) for k in ('color','normal','micro')};values.update({k:(c[k],) for k in ('roughness','cavity','mask')});values['distanceSquared']=(c['distanceMeters']**2,)
                # Source view factor is injected independently from the normal and tests math, not world transform API.
                n=c['ssa'][:3];length=math.sqrt(sum(x*x for x in n));n=[x/length for x in n];t=(-n[1],n[0],0);length=math.sqrt(sum(x*x for x in t));t=[x/length for x in t];v=c['viewCosine'];values['view']=tuple(v*a+math.sqrt(1-v*v)*b for a,b in zip(n,t))
                values.update({'Face'+k:v for k,v in c['parameters'].items()});values['FaceMicroSkin_CavityColor']=tuple(c['parameters']['MicroSkin_CavityColor_'+str(i)] for i in range(3))+(1,)
                names=('Normal','BaseColor','Roughness','MicroCavity','Cavity','Blend')
                actual=[v for name in names for v in evaluate(out[name],values)]
                for a,b in zip(actual,c['ssa']):self.assertAlmostEqual(a,b,delta=1e-6)
    def test_negative_micro_blend_uses_source_disabled_branch(self):
        g=Graph();inp=lambda name:g.op('Input',name=name)
        out=self.m.micro_skin(g,{},*[inp(x) for x in ('color','normal','roughness','cavity','micro','mask','distanceSquared','view')])
        values={'color':(.7,.4,.2),'normal':(.1,.2,.9),'roughness':(.8,),'cavity':(.6,),
                'micro':(.9,.9,.1,.3),'mask':(1,),'distanceSquared':(0,),'view':(0,0,1),'FaceMicroSkin_BlendRate':-1}
        for name,key in [('BaseColor','color'),('Normal','normal'),('Roughness','roughness'),('Cavity','cavity')]:
            self.assertEqual(evaluate(out[name],values),values[key])

    def test_nonzero_base_modes_match_source_dxil_arithmetic(self):
        fixture=json.loads(Path(__file__).with_name('onimusha_face_oracle.json').read_text())
        g=Graph();inp=lambda name:g.op('Input',name=name)
        out=self.m.build_face_inputs(g,{},dict(white=1,normal=2,white_data=3,normal_ag=4),inp('uv'),inp('viewTS'),inp('distanceSquared'))
        for c in fixture['baseBlendCases']:
            values={'UseBaseMap':True,'UseNormalMap':True,'UseFaceRCTO':True,'uv':(.4,.8),'viewTS':(0,0,1),'distanceSquared':(400,),
                    'FaceBaseColor_BlendMode':c['mode'],'FaceBaseColor':c['tint'],
                    'BaseMap':lambda uv:tuple(c['base'])+(1,),
                    'PackedMap':lambda uv:(.4980392158,.4980392158,.9980392158,1),
                    'MaskMap':lambda uv:(.8,.2,.3,.7),'FaceMicroMap':lambda uv:(.9,.5,.1,.5),
                    'FaceMicroMaskMap':lambda uv:(1,1,1,1),'FaceSweatMap':lambda uv:(0,0,0,0)}
            with self.subTest(mode=c['mode']):
                for actual,expected in zip(evaluate(out['BaseColor'],values),c['expected']):
                    self.assertAlmostEqual(actual,expected,delta=1e-8)

    def test_missing_core_inputs_keep_other_source_channels(self):
        g=Graph();inp=lambda name:g.op('Input',name=name)
        out=self.m.build_face_inputs(g,{},dict(white=1,normal=2,white_data=3,normal_ag=4),inp('uv'),inp('viewTS'),inp('distanceSquared'))
        values={'UseBaseMap':True,'UseNormalMap':True,'UseFaceRCTO':True,
                'uv':(.4,.8),'viewTS':(0,0,1),'distanceSquared':(400,),
                'BaseMap':lambda uv:(.6,.4,.2,0),'PackedMap':lambda uv:(.7,.55,.9,1),
                'MaskMap':lambda uv:(.8,.2,.3,.7),'FaceMicroMap':lambda uv:(.9,.5,.1,.5),
                'FaceMicroMaskMap':lambda uv:(1,1,1,1),'FaceSweatMap':lambda uv:(0,0,0,0)}
        normal=evaluate(out['Normal'],values)
        values['UseBaseMap']=False
        self.assertEqual(evaluate(out['Normal'],values),normal)
        self.assertEqual(evaluate(out['Metallic'],values),(0,))
        self.assertEqual(evaluate(out['BaseColor'],values),(1,1,1))
        values['UseFaceRCTO']=False
        self.assertEqual(evaluate(out['Normal'],values),normal)
        self.assertEqual(evaluate(out['AmbientOcclusion'],values),(1,))
        self.assertEqual(evaluate(out['Roughness'],values),(1,))
        values['UseNormalMap']=False
        self.assertEqual(evaluate(out['Normal'],values),(0,0,1))

    def test_static_face_samples_atlas_separately_and_preserves_ao(self):
        g=Graph();uv=g.op('Input',name='uv');view=g.op('Input',name='viewTS');dist=g.op('Input',name='distanceSquared')
        out=self.m.build_face_inputs(g,{},dict(white=1,normal=2,white_data=3,normal_ag=4),uv,view,dist)
        sampled={}
        def tex(name,value):
            def read(uv):sampled[name]=uv;return value
            return read
        values={'UseBaseMap':True,'UseNormalMap':True,'UseFaceRCTO':True,'uv':(.4,.8),'viewTS':(0,0,1),'distanceSquared':(400,),
            'BaseMap':tex('base',(.6,.4,.2,1)),'PackedMap':tex('normal',(.4980392158,.4980392158,.9980392158,1)),
            'MaskMap':tex('rcto',(.8,.2,.3,.7)),'FaceMicroMap':tex('micro',(.9,.5,.1,.5)),
            'FaceMicroMaskMap':tex('mask',(1,1,1,1)),'FaceSweatMap':tex('sweat',(0,0,0,0))}
        self.assertAlmostEqual(evaluate(out['AmbientOcclusion'],values)[0],.7)
        self.assertAlmostEqual(evaluate(out['SourceCavity'],values)[0],.2)
        self.assertEqual(evaluate(out['BaseColor'],values),(.6,.4,.2))
        self.assertAlmostEqual(evaluate(out['Roughness'],values)[0],.8)
        self.assertEqual(sampled['base'],(.2,.4));self.assertEqual(sampled['normal'],(.2,.4));self.assertEqual(sampled['rcto'],(.4,.8))
        values['FaceSweatMap']=tex('sweat',(1,0,0,0));self.assertAlmostEqual(evaluate(out['Roughness'],values)[0],.2)
        values['BaseMap']=tex('base',(.6,.4,.2,0));self.assertAlmostEqual(evaluate(out['Metallic'],values)[0],1);self.assertAlmostEqual(evaluate(out['Roughness'],values)[0],.8)

if __name__=='__main__':unittest.main()
