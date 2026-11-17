"""Observed V_Chara_PL_Face neutral inputs. Native Skin lighting remains approximate.

Source: MMTR.260605155 PS_GBuffer 0x182b9e; shader SHA and independent
SSA vectors are in onimusha_face_oracle.json. No runtime expression/state driver.
SourceCavity is returned for diagnostics only: it is NOT a native AO substitute.
"""

def _channel(ref, pin):
    return ref[0], pin

def _mask(g, ref, channels):
    return g.op('ComponentMask', inputs={'Input': ref}, **{c:c in channels for c in 'rgba'})

def _mul(g,a,b):
    return g.op('Multiply',inputs={'A':a,'B':b})

def _add(g,a,b):
    return g.op('Add',inputs={'A':a,'B':b})

def _sub(g,a,b):
    return g.op('Subtract',inputs={'A':a,'B':b})

def _sat(g,x):
    return g.op('Saturate',inputs={'Input':x})

def _lerp(g,a,b,t):
    return g.op('LinearInterpolate',inputs={'A':a,'B':b,'Alpha':t})

def _smooth(g,t):
    return _mul(g,_mul(g,t,t),g.op('Subtract',inputs={'A':g.op('Constant',r=3),'B':g.op('Multiply',const_b=2,inputs={'A':t})}))

def micro_skin(g,functions,color,normal,roughness,cavity,micro,mask,distance_squared_m,camera_vector_ts):
    """Source micro arithmetic; caller provides distance in square metres and view in tangent space."""
    param=lambda name,value:g.param('FaceMicroSkin_'+name,value)
    decoded=g.call('NormalDecode',functions,Packed=micro)
    detail=_mask(g,_channel(decoded,'SourceOct'),'rg')
    strength=param('NormalScale',.4)
    added=g.op('Normalize',inputs={'Input':_add(g,normal,g.op('AppendVector',inputs={'A':_mul(g,detail,strength),'B':g.op('Constant',r=0)}))})
    start=param('FadeStart',1);end=param('FadeEnd',10)
    start2=_mul(g,start,start);end2=_mul(g,end,end)
    # Exact source equal-endpoint branch, not a generic divide fallback.
    adjusted=g.op('If',inputs={'A':start2,'B':end2,'A > B':start2,'A == B':g.op('Add',const_b=.0001,inputs={'A':end2}),'A < B':start2},equals_threshold=0)
    t=_sat(g,g.op('Divide',inputs={'A':_sub(g,distance_squared_m,end2),'B':_sub(g,adjusted,end2)}))
    fade_min=param('FadeMin',0)
    fade=_lerp(g,fade_min,g.op('Constant',r=1),_smooth(g,t))
    blend=_mul(g,_mul(g,fade,param('BlendRate',1)),mask)
    result_normal=_lerp(g,normal,added,blend)
    view=g.op('DotProduct',inputs={'A':g.op('Normalize',inputs={'Input':result_normal}),'B':g.op('Normalize',inputs={'Input':camera_vector_ts})})
    v=_smooth(g,_sat(g,g.op('Multiply',const_b=3.3333332538604736,inputs={'A':g.op('Subtract',const_b=.10000000149011612,inputs={'A':view})})))
    loss=_mul(g,_mul(g,_mul(g,g.op('OneMinus',inputs={'Input':_mask(g,micro,'b')}),blend),v),param('CavityScale',.3))
    cavity_color=g.param('FaceMicroSkin_CavityColor',(.34117648,.03529412,.01176471,1),'Vector')
    result_color=_lerp(g,color,_mask(g,cavity_color,'rgb'),_mul(g,loss,param('CavityColorScale',.18)))
    q=g.op('Add',const_b=.5,inputs={'A':_mul(g,_mul(g,_mul(g,g.op('Subtract',const_b=.5,inputs={'A':_mask(g,micro,'r')}),param('RoughnessScale',.1)),blend),v)})
    twice=g.op('Multiply',const_b=2,inputs={'A':q})
    result_rough=_sat(g,_add(g,_mul(g,_sat(g,twice),roughness),_mul(g,_sat(g,g.op('Subtract',const_b=1,inputs={'A':twice})),g.op('OneMinus',inputs={'Input':roughness}))))
    micro_cavity=g.op('OneMinus',inputs={'Input':loss})
    def enabled(value, original):
        return g.op('If',inputs={'A':blend,'B':g.op('Constant',r=0),'A > B':value,'A == B':original,'A < B':original},equals_threshold=0)
    return dict(Normal=enabled(result_normal,normal),BaseColor=enabled(result_color,color),
                Roughness=enabled(result_rough,roughness),MicroCavity=micro_cavity,
                Cavity=enabled(g.op('Min',inputs={'A':micro_cavity,'B':cavity}),cavity),Blend=blend)

def build_face_inputs(g,functions,textures,uv0,camera_vector_ts,distance_squared_m):
    """Return native roots plus SourceCavity diagnostics; integration selects with one static switch."""
    g.section_start('Onimusha Face','Source neutral atlas, RGB normal, RCTO, MicroSkin and static sweat. Cavity/scattering lighting is not reconstructed.')
    atlas=g.op('Multiply',const_b=.5,inputs={'A':uv0})
    base=g.sample(g.texture('BaseMap',textures['white'],True),atlas,True)
    packed=g.sample(g.texture('PackedMap',textures['normal']),atlas)
    rcto_sample=g.sample(g.texture('MaskMap',textures['white_data']),uv0)
    one=g.op('Constant',r=1)
    white=g.op('Constant3Vector',constant=(1,1,1,1))
    rcto=g.switch('UseFaceRCTO',g.op('AppendVector',inputs={'A':white,'B':one}),
                  g.op('AppendVector',inputs={'A':_channel(rcto_sample,'RGB'),'B':_channel(rcto_sample,'A')}))
    color=_mul(g,g.switch('UseBaseMap',white,_channel(base,'RGB')),g.op('Max',const_b=.001,inputs={'A':_mask(g,g.param('FaceBaseColor',(1,1,1,1),'Vector'),'rgb')}))
    # PS_GBuffer cb41.w (byte668), %2165/%2170 same tinted RGB; %2176=mode*%2170+%2165.
    color=_mul(g,color,g.op('Add',const_b=1,inputs={'A':g.param('FaceBaseColor_BlendMode',0)}))
    normal=g.op('Subtract',const_b=.9960784316062927,inputs={'A':g.op('Multiply',const_b=2,inputs={'A':_channel(packed,'RGB')})})
    normal=g.switch('UseNormalMap',g.op('Constant3Vector',constant=(0,0,1,0)),normal)
    metallic=_mul(g,g.param('FaceMetalScale',1),g.op('OneMinus',inputs={'Input':_sat(g,g.op('Multiply',const_b=1.0233999490737915,inputs={'A':_channel(base,'A')}))}))
    metallic=g.switch('UseBaseMap',g.op('Constant',r=0),metallic)
    micro_uv=_mul(g,uv0,g.param('FaceMicroSkin_Tiling',65))
    micro_sample=g.sample(g.texture('FaceMicroMap',textures['normal_ag']),micro_uv)
    micro=g.op('AppendVector',inputs={'A':_channel(micro_sample,'RGB'),'B':_channel(micro_sample,'A')})
    mask=g.sample(g.texture('FaceMicroMaskMap',textures['white_data']),uv0)
    result=micro_skin(g,functions,color,normal,_mask(g,rcto,'r'),_mask(g,rcto,'g'),micro,_channel(mask,'R'),distance_squared_m,camera_vector_ts)
    roughness=_mul(g,result['Roughness'],g.param('FaceRoughnessScale',1))
    sweat_uv=_mul(g,uv0,g.param('FaceSweat_Tiling',1))
    sweat=g.sample(g.texture('FaceSweatMap',textures['white_data']),sweat_uv)
    adjust=g.param('FaceSweat_MaskAdjust',0);one=g.op('Constant',r=1)
    endpoint=g.op('If',inputs={'A':adjust,'B':one,'A > B':one,'A == B':g.op('Add',const_b=.0001,inputs={'A':adjust}),'A < B':one},equals_threshold=0)
    sweat_t=_smooth(g,_sat(g,g.op('Divide',inputs={'A':_sub(g,_channel(sweat,'R'),adjust),'B':_sub(g,endpoint,adjust)})))
    sweat_weight=_mul(g,_mul(g,g.param('FaceSweat_Volume',1),g.op('OneMinus',inputs={'Input':_mul(g,g.op('OneMinus',inputs={'Input':g.param('FaceSweat_Use_OnMetal',0)}),metallic)})),sweat_t)
    roughness=_lerp(g,roughness,g.param('FaceSweat_Roughness',.2),sweat_weight)
    ao=_lerp(g,one,_mask(g,rcto,'a'),g.param('FaceOcclusionScale',1))
    ao=g.op('If',inputs={'A':g.param('FaceUseAOSecondaryUV',0),'B':g.op('Constant',r=0),'A > B':one,'A == B':ao,'A < B':ao},equals_threshold=0)
    translucent=_mul(g,_mask(g,rcto,'b'),g.param('FaceTranslucentScale',.2))
    return dict(BaseColor=result['BaseColor'],Normal=g.switch('UseNormalMap',g.op('Constant3Vector',constant=(0,0,1,0)),g.op('Normalize',inputs={'Input':result['Normal']})),Roughness=roughness,Metallic=metallic,AmbientOcclusion=ao,
                SubsurfaceColor=_mul(g,result['BaseColor'],_mul(g,translucent,g.param('FaceSSSScale',.5))),SourceCavity=result['Cavity'])
