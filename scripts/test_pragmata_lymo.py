"""Authored material arithmetic vs independent actual-DXIL fixtures, no UE execution."""
import importlib.util,json,math,unittest
from pathlib import Path
from test_onimusha_face_graph import Graph
from test_surface_materials_v3 import NumericGraph
from test_pragmata_environment_normals import recorded_surface
import create_surface_materials_v3 as common

def evaluate(ref,values,cache=None):
    if cache is None:cache={}
    node,pin=ref;key=(id(node),pin)
    if key in cache:return cache[key]
    p=node.properties;k=node.cls
    if k=='If':
        a=evaluate(node.inputs['A'],values,cache)[0];b=evaluate(node.inputs['B'],values,cache)[0]
        out=evaluate(node.inputs['A > B' if a>b else 'A < B' if a<b else 'A == B'],values,cache)
        cache[key]=out;return out
    if k=='StaticSwitchParameter':
        out=evaluate(node.inputs['True' if values.get(p['parameter_name'],False) else 'False'],values,cache)
        cache[key]=out;return out
    inputs={name:evaluate(v,values,cache) for name,v in node.inputs.items()}
    if k=='Input':out=values[p['name']]
    elif k=='Constant':out=(p['r'],)
    elif k=='Constant3Vector':out=p['constant'][:3]
    elif k in ('ScalarParameter','VectorParameter'):
        out=values.get(p['parameter_name'],p['default_value']);out=out if isinstance(out,(tuple,list)) else (out,)
    elif k=='TextureObjectParameter':out=p['parameter_name']
    elif k=='TextureSample':out=values[inputs['Tex']](inputs['UVs'])
    elif k=='FunctionCall':
        g=NumericGraph(inputs)
        {'NormalDecode':common.build_normal_decode,'UV':common.build_uv}[p['name']](g)
        out=g.outputs[pin];pin=''
    elif k=='ComponentMask':out=tuple(x for x,c in zip(inputs['Input'],'rgba') if p[c])
    elif k=='AppendVector':out=tuple(inputs['A'])+tuple(inputs['B'])
    elif k=='Normalize':
        a=inputs['Input'];out=tuple(x/math.sqrt(sum(v*v for v in a)) for x in a)
    elif k in ('Saturate','OneMinus','Abs','SquareRoot'):
        fn={'Saturate':lambda x:max(0,min(1,x)),'OneMinus':lambda x:1-x,'Abs':abs,'SquareRoot':math.sqrt}[k];out=tuple(fn(x) for x in inputs['Input'])
    elif k=='StaticSwitchParameter':out=inputs['True'] if values.get(p['parameter_name'],False) else inputs['False']
    elif k=='If':
        a=inputs['A'][0];b=inputs['B'][0];out=inputs['A > B'] if a>b else inputs['A < B'] if a<b else inputs['A == B']
    elif k=='LinearInterpolate':
        a,b,t=inputs['A'],inputs['B'],inputs['Alpha'];n=max(len(a),len(b));a=a*n if len(a)==1 else a;b=b*n if len(b)==1 else b
        out=tuple(x+(y-x)*(t[0] if len(t)==1 else t[i]) for i,(x,y) in enumerate(zip(a,b)))
    elif k=='Power':out=(inputs['Base'][0]**inputs['Exp'][0],)
    else:
        a=inputs['A'];b=inputs.get('B',(p['const_b'],) if 'const_b' in p else None);n=max(len(a),len(b));a=a*n if len(a)==1 else a;b=b*n if len(b)==1 else b
        fn={'Add':lambda x,y:x+y,'Subtract':lambda x,y:x-y,'Multiply':lambda x,y:x*y,'Divide':lambda x,y:x/y,'Min':min,'Max':max}[k];out=tuple(fn(x,y) for x,y in zip(a,b))
    if pin:out=tuple(out['RGBA'.index(c)] for c in pin)
    cache[key]=out;return out

class PragLymoTests(unittest.TestCase):
    def setUp(self):
        path=Path(__file__).with_name('pragmata_lymo_graph.py')
        self.assertTrue(path.exists(),'The proven PRAG LYMO source arithmetic is absent')
        spec=importlib.util.spec_from_file_location('lymo',path);self.m=importlib.util.module_from_spec(spec);spec.loader.exec_module(self.m)
        self.fixture=json.loads(Path(__file__).with_name('pragmata_lymo_oracle.json').read_text(encoding='utf8'))

    def test_192_actual_dxil_cases(self):
        for c in self.fixture['cases']:
            g=Graph();inp=lambda name:g.op('Input',name=name)
            values={'Prag'+k:(v[0] if len(v)==1 else tuple(v)) for k,v in c['parameters'].items()}
            if c['kind']=='dirt':
                out=self.m.dirt_inputs(g,*[inp(x) for x in ('color','metal','rough','blue','wear')])
                values.update({k:(tuple(c[k]) if isinstance(c[k],list) else (c[k],)) for k in ('color','metal','rough','blue','wear')})
                actual=[x for key in ('BaseColor','Metallic','Roughness','DirtWeight') for x in evaluate(out[key],values)]
            else:
                weight=self.m.layer_weight(g,inp('red'),inp('wear'))
                color=self.m.unique_color(g,inp('foundation'),inp('layer'),inp('unique'),weight)
                values.update({k:(tuple(c[k]) if isinstance(c[k],list) else (c[k],)) for k in ('red','wear','foundation','layer','unique')})
                self.assertAlmostEqual(evaluate(weight,values)[0],c['weight'],delta=1e-7)
                actual=list(evaluate(color,values))
            with self.subTest(kind=c['kind'],shader=c.get('shader')):
                for a,b in zip(actual,c['expected']):self.assertAlmostEqual(a,b,delta=1e-7)

    def test_32_complete_two_layer_source_slices(self):
        for case in self.fixture['completeCases']:
            g=Graph();inp=lambda name:g.op('Input',name=name)
            out=self.m.build_inputs(g,{},dict(white=1,normal_ag=2),inp('uv0'),inp('uv1'))
            values={'Prag'+k:(v[0] if len(v)==1 else tuple(v)) for k,v in case['parameters'].items()}
            values.update(PragLymoTwoLayer=True,UseLayer=True,uv0=(.2,.3),uv1=(.7,.8))
            slots={'LayerFoundationBaseMap':'foundation','LayerFoundationPackedMap':'foundationPacked','LayerBaseMap':'layer','LayerPackedMap':'layerPacked',
                   'BaseMap':'unique','PackedMap':'uniquePacked','LayerMaskMap':'lymo','PragWearMap':'wear','PragDirtMap':'dirt'}
            for slot,key in slots.items():values[slot]=lambda uv,key=key:tuple(case['textures'][key])
            actual=[x for key in ('BaseColor','Metallic','Roughness','Normal') for x in evaluate(out[key],values)]
            for a,b in zip(actual,case['expected']):self.assertAlmostEqual(a,b,delta=2e-6)

    def test_48_common_single_source_slices_and_real_zero_intensity(self):
        for case in self.fixture['commonSingle']['cases']:
            g=Graph();inp=lambda name:g.op('Input',name=name)
            out=self.m.build_inputs(g,{},dict(white=1,normal_ag=2),inp('uv0'),inp('uv1'))
            values={'Prag'+k:(v[0] if len(v)==1 else tuple(v)) for k,v in case['parameters'].items()}
            values.update(PragLymoCommonSingle=True,PragLymoTwoLayer=False,UseLayer=False,uv0=(.2,.3),uv1=(.7,.8))
            slots={'LayerFoundationBaseMap':'foundation','LayerFoundationPackedMap':'foundationPacked',
                   'BaseMap':'unique','PackedMap':'uniquePacked','LayerMaskMap':'lymo','PragDirtMap':'dirt'}
            for slot,key in slots.items():values[slot]=lambda uv,key=key:tuple(case['textures'][key])
            actual=[x for key in ('BaseColor','Metallic','Roughness','Normal') for x in evaluate(out[key],values)]
            with self.subTest(material=case['material']):
                for a,b in zip(actual,case['expected']):self.assertAlmostEqual(a,b,delta=2e-6)

    def test_common_single_missing_inputs_and_uv_domains(self):
        case=self.fixture['commonSingle']['cases'][0]
        g=Graph();inp=lambda name:g.op('Input',name=name)
        out=self.m.build_inputs(g,{},dict(white=1,normal_ag=2),inp('uv0'),inp('uv1'))
        values={'Prag'+k:(v[0] if len(v)==1 else tuple(v)) for k,v in case['parameters'].items()}
        values.update(PragLymoCommonSingle=True,UseLayer=False,uv0=(.2,.3),uv1=(.7,.8),
                      PragFoundationUV=0,PragUniqueUV=1,PragMaskUV=1,PragOcclusionUV=0,PragDirtUV=1,
                      PragFoundationUVTilingOffset=(4,4,0,0),PragUniqueUVTilingOffset=(2,3,.1,.2),PragDirtUVTilingOffset=(15,15,0,0))
        slots={'LayerFoundationBaseMap':'foundation','LayerFoundationPackedMap':'foundationPacked',
               'BaseMap':'unique','PackedMap':'uniquePacked','LayerMaskMap':'lymo','PragDirtMap':'dirt'}
        seen={}
        def sample(slot,key):
            def read(uv):seen.setdefault(slot,set()).add(tuple(round(x,6) for x in uv));return tuple(case['textures'][key])
            return read
        for slot,key in slots.items():values[slot]=sample(slot,key)
        for root in out.values():evaluate(root,values)
        self.assertEqual(seen['LayerFoundationBaseMap'],{(.8,1.2)})
        self.assertEqual(seen['LayerFoundationPackedMap'],{(.8,1.2)})
        self.assertEqual(seen['PackedMap'],{(.2,.3)})
        self.assertEqual(seen['BaseMap'],{(1.5,2.6)})
        self.assertEqual(seen['LayerMaskMap'],{(.2,.3),(.7,.8)})
        self.assertEqual(seen['PragDirtMap'],{(10.5,12)})
        for slot,flag,neutral in [('LayerFoundationBaseMap','PragFoundationBaseAvailable',(1,1,1,1)),
                                  ('LayerFoundationPackedMap','PragFoundationPackedAvailable',(1,.5,1,.5)),
                                  ('PackedMap','PragUniqueNormalAvailable',(1,.5,1,.5))]:
            actual={**values,flag:0,slot:lambda uv:(128/255,128/255,1,128/255)}
            expected={**values,slot:lambda uv,neutral=neutral:neutral}
            for root in out.values():
                for a,b in zip(evaluate(root,actual),evaluate(root,expected)):self.assertAlmostEqual(a,b,delta=1e-8)
        # Missing/zero-intensity unique color must not replace the foundation.
        zero={**values,'PragMaterialColor_Intensity':0,'BaseMap':lambda uv:(1,1,1,1)}
        other={**zero,'BaseMap':lambda uv:(.1,.8,.2,.6)}
        self.assertEqual(evaluate(out['BaseColor'],zero),evaluate(out['BaseColor'],other))
        flat={**values,'PragFoundationPackedAvailable':0,'PragUniqueNormalAvailable':0}
        self.assertEqual(evaluate(out['Normal'],flat),(0,0,1))

    def test_complete_graph_uses_separate_source_uvs(self):
        g=Graph();inp=lambda name:g.op('Input',name=name)
        out=self.m.build_inputs(g,{},dict(white=1,normal_ag=2),inp('uv0'),inp('uv1'))
        seen={}
        def sample(name):
            def read(uv):seen.setdefault(name,set()).add(tuple(round(x,6) for x in uv));return (.4,.5,.7,.5)
            return read
        names=['LayerFoundationBaseMap','LayerFoundationPackedMap','LayerBaseMap','LayerPackedMap','BaseMap','PackedMap','LayerMaskMap','PragWearMap','PragDirtMap']
        values={name:sample(name) for name in names}
        values.update(PragLymoTwoLayer=True,UseLayer=True,uv0=(.2,.3),uv1=(.7,.8),
            PragFoundationUV=0,PragLayerUV=0,PragMaskUV=1,PragOcclusionUV=0,PragUniqueUV=1,PragWearUV=1,PragDirtUV=1,
            PragFoundationUVTilingOffset=(5,5,0,0),PragLayerUVTilingOffset=(4,4,0,0),
            PragWearUVTilingOffset=(2,2,.1,.2),PragDirtUVTilingOffset=(6,6,0,0),PragUniqueUVTilingOffset=(1,1,.1,0))
        for root in out.values():evaluate(root,values)
        self.assertEqual(seen['LayerFoundationBaseMap'],{(1,1.5)})
        self.assertEqual(seen['LayerBaseMap'],{(.8,1.2)})
        self.assertEqual(seen['PackedMap'],{(.2,.3)})
        self.assertEqual(seen['BaseMap'],{(.8,.8)})
        self.assertEqual(seen['LayerMaskMap'],{(.2,.3),(.7,.8)})
        self.assertEqual(seen['PragWearMap'],{(1.5,1.8)})
        self.assertEqual(seen['PragDirtMap'],{(4.2,4.8)})

    def test_missing_dirt_does_not_modify_available_surface(self):
        g=Graph();inp=lambda name:g.op('Input',name=name)
        out=self.m.dirt_inputs(g,*[inp(x) for x in ('color','metal','rough','blue','wear')])
        values=dict(color=(.3,.4,.5),metal=(.8,),rough=(.7,),blue=(1,),wear=(.8,),PragDirtAvailable=0)
        for output,input_name in [('BaseColor','color'),('Metallic','metal'),('Roughness','rough')]:
            self.assertEqual(evaluate(out[output],values),values[input_name])

    def test_actual_layered_generator_selects_five_source_roots(self):
        graph=recorded_surface('Layered')
        switches=[n for n in graph.nodes if n.cls=='StaticSwitchParameter' and n.properties['parameter_name']=='UsePragLymo']
        self.assertEqual(len(switches),5)
        # The inactive branch retains the already authored generic graph.
        self.assertEqual(sum(n.inputs['False'][0].cls=='BreakMaterialAttributes' for n in switches),4)
        self.assertEqual(sum(n.inputs['False'][0].cls=='Normalize' for n in switches),1)

    def test_missing_single_input_retains_other_layers_and_has_exact_neutral_normal(self):
        case=self.fixture['completeCases'][9]
        g=Graph();inp=lambda name:g.op('Input',name=name)
        out=self.m.build_inputs(g,{},dict(white=1,normal_ag=2),inp('uv0'),inp('uv1'))
        values={'Prag'+k:(v[0] if len(v)==1 else tuple(v)) for k,v in case['parameters'].items()}
        values.update(PragLymoTwoLayer=True,UseLayer=True,uv0=(.2,.3),uv1=(.7,.8))
        slots={'LayerFoundationBaseMap':'foundation','LayerFoundationPackedMap':'foundationPacked','LayerBaseMap':'layer','LayerPackedMap':'layerPacked',
               'BaseMap':'unique','PackedMap':'uniquePacked','LayerMaskMap':'lymo','PragWearMap':'wear','PragDirtMap':'dirt'}
        for slot,key in slots.items():values[slot]=lambda uv,key=key:tuple(case['textures'][key])
        # The real generated neutral texture is 128/255, not exactly .5. A
        # missing packed source must select an exact neutral value explicitly.
        generated_neutral=(128/255,128/255,1,128/255)
        for slot,flag,neutral in [('LayerFoundationBaseMap','PragFoundationBaseAvailable',(1,1,1,1)),
                                  ('LayerFoundationPackedMap','PragFoundationPackedAvailable',(1,.5,1,.5)),
                                  ('PackedMap','PragUniqueNormalAvailable',(1,.5,1,.5))]:
            with self.subTest(slot=slot):
                actual_values={**values,flag:0,slot:lambda uv:generated_neutral}
                reference={**values,slot:lambda uv,neutral=neutral:neutral}
                for name in out:
                    actual=evaluate(out[name],actual_values);expected=evaluate(out[name],reference)
                    for a,b in zip(actual,expected):self.assertAlmostEqual(a,b,delta=1e-8)
        # With the foundation and extra-layer XY disabled, a missing unique
        # PackedMap must deliver exactly the flat tangent normal to the output.
        flat={**values,'PragUniqueNormalAvailable':0,'PragFoundationPackedAvailable':0,'UseLayer':False,
              'PackedMap':lambda uv:generated_neutral,'LayerFoundationPackedMap':lambda uv:generated_neutral}
        self.assertEqual(evaluate(out['Normal'],flat),(0,0,1))

if __name__=='__main__':unittest.main()
