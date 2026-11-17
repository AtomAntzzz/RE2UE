"""Confirmed PRAG Env_1Layer_Dirt / Env_1Layer_Common_Dirt / Env_2Layer_Common_Dirt inputs.

Source SSA fixtures: pragmata_lymo_oracle.json. The generic LYMO path is unchanged.
Source cavity, runtime/debug colors and native lighting are not reconstructed.
"""
def ch(ref,pin):return ref[0],pin
def mask(g,a,s):return g.op('ComponentMask',inputs={'Input':a},**{c:c in s for c in 'rgba'})
def op(g,kind,a,b):return g.op(kind,inputs={'A':a,'B':b})
def c(g,x):return g.op('Constant',r=x)
def add(g,a,b):return op(g,'Add',a,b)
def sub(g,a,b):return op(g,'Subtract',a,b)
def mul(g,a,b):return op(g,'Multiply',a,b)
def sat(g,a):return g.op('Saturate',inputs={'Input':a})
def lerp(g,a,b,t):return g.op('LinearInterpolate',inputs={'A':a,'B':b,'Alpha':t})
def param(g,name,default):return g.param('Prag'+name,default)
def choose(g,a,b,greater,equal,less):
    return g.op('If',inputs={'A':a,'B':b,'A > B':greater,'A == B':equal,'A < B':less},equals_threshold=0)
def norm(g,a):return g.op('Normalize',inputs={'Input':a})
def xyz(g,xy,z):return g.op('AppendVector',inputs={'A':xy,'B':z})

def contrast(g,value,amount):
    denominator=sub(g,c(g,1),amount)
    # The two source shaders explicitly substitute .0001 only when 1-contrast=0.
    denominator=choose(g,amount,c(g,1),denominator,c(g,.00009999999747378752),denominator)
    return sat(g,op(g,'Divide',sub(g,value,mul(g,amount,c(g,.5))),denominator))

def layer_weight(g,red,wear):
    b=add(g,mul(g,param(g,'LayerMask_Brightness1',.5),c(g,2)),c(g,-.9960784316062927))
    x=add(g,add(g,red,b),mul(g,sub(g,mul(g,sat(g,mul(g,red,c(g,2))),b),b),param(g,'LayerMask_BrightnessMasking1',0)))
    wear=lerp(g,wear,sub(g,c(g,1),wear),param(g,'WearMap_Inverse1',0))
    divided=op(g,'Divide',x,sub(g,c(g,1),wear))
    positive=choose(g,x,c(g,0),divided,c(g,0),c(g,0))
    modified=choose(g,add(g,x,wear),c(g,1),c(g,1),positive,positive)
    return contrast(g,lerp(g,x,modified,param(g,'WearMap_Blend1',1)),param(g,'LayerMask_Contrast1',0))

def unique_color(g,foundation,layer,unique,weight):
    color=lerp(g,foundation,layer,weight);u=mask(g,unique,'rgb')
    def blended(name,default):return lerp(g,param(g,name,default),param(g,name+'1',default),weight)
    mixed=lerp(g,mul(g,color,u),sat(g,add(g,color,u)),blended('MaterialColor_AddBlend',0))
    mixed=lerp(g,mixed,u,blended('MaterialColor_Override',0))
    return lerp(g,color,mixed,mul(g,mask(g,unique,'a'),blended('MaterialColor_Intensity',1)))

def dirt_inputs(g,color,metal,rough,blue,wear):
    enabled=param(g,'Dirt_Enable',1);brightness=param(g,'DirtMask_Brightness',.44)
    wear=choose(g,mul(g,enabled,brightness),c(g,0),wear,c(g,0),c(g,0))
    wear=lerp(g,wear,sub(g,c(g,1),wear),param(g,'DirtWearMap_Inverse',0))
    control=param(g,'DirtColorControl',.5)
    exponent=g.op('Power',inputs={'Base':c(g,2),'Exp':mul(g,g.op('Abs',inputs={'Input':sub(g,control,c(g,.5))}),c(g,20))})
    inverse=op(g,'Max',op(g,'Divide',c(g,1),exponent),c(g,.0000009999999974752427))
    power=choose(g,control,c(g,.5),exponent,exponent,g.op('SquareRoot',inputs={'Input':inverse}))
    gradient=g.op('Power',inputs={'Base':op(g,'Max',wear,c(g,.0000009999999974752427)),'Exp':power})
    colors=[mask(g,g.param('PragDirtColor'+str(i),(1,1,1,1),'Vector'),'rgb') for i in (1,2,3)]
    low=lerp(g,colors[0],colors[1],mul(g,gradient,c(g,2)))
    high=lerp(g,colors[1],colors[2],sub(g,mul(g,gradient,c(g,2)),c(g,1)))
    dirt=choose(g,gradient,c(g,.5),high,high,low)
    mask_value=sat(g,add(g,add(g,mul(g,enabled,blue),c(g,-.9960784316062927)),mul(g,brightness,c(g,2))))
    twice=mul(g,mask_value,c(g,2))
    combined=add(g,mul(g,sat(g,twice),wear),mul(g,sat(g,sub(g,twice,c(g,1))),sub(g,c(g,1),wear)))
    weight=mul(g,contrast(g,combined,param(g,'DirtMask_Contrast',0)),param(g,'DirtAvailable',1))
    mixed=lerp(g,mul(g,color,dirt),add(g,color,dirt),param(g,'DirtColor_AddBlend',0))
    mixed=lerp(g,mixed,dirt,param(g,'DirtColor_Override',1))
    return dict(BaseColor=lerp(g,color,mixed,weight),Metallic=lerp(g,metal,mul(g,metal,param(g,'Dirt_Metallic',0)),weight),
                Roughness=lerp(g,rough,mul(g,rough,param(g,'Dirt_Roughness',2)),weight),DirtWeight=weight)

def build_inputs(g,functions,textures,uv0,uv1):
    g.section_start('PRAG Source LYMO','Exact three observed Env master paths: source wear, unique alpha color and dirt. No source cavity-to-AO substitution.')
    def uv(name,selector):
        selected=lerp(g,uv0,uv1,param(g,selector,0))
        transform=g.param(name,(1,1,0,0),'Vector')
        rgba=xyz(g,mask(g,transform,'rgb'),ch(transform,'A'))
        return ch(g.call('UV',functions,UV=selected,TilingOffset=rgba),'UV')
    def sample(name,coord,color=False):return g.sample(g.texture(name,textures['white'] if color else textures['normal_ag'],color),coord,color,shared=True)
    def packed_rgba(value):return xyz(g,ch(value,'RGB'),ch(value,'A'))
    two=lambda a,b:g.switch('PragLymoTwoLayer',a,b)
    common_single=lambda a,b:g.switch('PragLymoCommonSingle',a,b)
    base_uv=uv('PragFoundationUVTilingOffset','FoundationUV')
    single_base=sample('BaseMap',base_uv,True);double_base=sample('LayerFoundationBaseMap',base_uv,True)
    single_normal=sample('PackedMap',base_uv);double_normal=sample('LayerFoundationPackedMap',base_uv)
    packed=common_single(two(packed_rgba(single_normal),packed_rgba(double_normal)),packed_rgba(double_normal))
    # Switch results have no named texture-channel outputs; use explicit masks.
    base_rgba=common_single(two(packed_rgba(single_base),packed_rgba(double_base)),packed_rgba(double_base))
    white=xyz(g,g.op('Constant3Vector',constant=(1,1,1,1)),c(g,1))
    neutral_packed=xyz(g,g.op('Constant3Vector',constant=(1,.5,1,1)),c(g,.5))
    # Missing ALBD keeps the constant tint and dielectric alpha. Missing NRRC
    # keeps the roughness multiplier and exact flat SourceOct normal. Do not
    # rely on the quantized 128/255 placeholder being exactly .5.
    base_rgba=lerp(g,white,base_rgba,param(g,'FoundationBaseAvailable',1))
    packed=lerp(g,neutral_packed,packed,param(g,'FoundationPackedAvailable',1))
    color=mul(g,mask(g,base_rgba,'rgb'),mask(g,g.param('PragBaseColor',(1,1,1,1),'Vector'),'rgb'))
    rough=mul(g,mask(g,packed,'r'),param(g,'Roughness',1));alpha=mask(g,base_rgba,'a')
    normal=ch(g.call('NormalDecode',functions,Packed=packed),'SourceOct')
    layer_uv=uv('PragLayerUVTilingOffset','LayerUV')
    layer_base=sample('LayerBaseMap',layer_uv,True);layer_packed=sample('LayerPackedMap',layer_uv)
    layer_color=mul(g,ch(layer_base,'RGB'),mask(g,g.param('PragBaseColor1',(1,1,1,1),'Vector'),'rgb'))
    layer_normal=ch(g.call('NormalDecode',functions,Packed=packed_rgba(layer_packed)),'SourceOct')
    mask_uv=lerp(g,uv0,uv1,param(g,'MaskUV',1));ao_uv=lerp(g,uv0,uv1,param(g,'OcclusionUV',1))
    lymo=sample('LayerMaskMap',mask_uv);ao_sample=sample('LayerMaskMap',ao_uv)
    wear=sample('PragWearMap',uv('PragWearUVTilingOffset','WearUV'))
    weight=layer_weight(g,ch(lymo,'R'),ch(wear,'R'))
    weight=mul(g,weight,param(g,'MaskAvailable',1))
    weight=g.switch('UseLayer',c(g,0),weight)
    unique=sample('BaseMap',uv('PragUniqueUVTilingOffset','UniqueUV'),True)
    combined_color=unique_color(g,color,layer_color,packed_rgba(unique),weight)
    # Common single has a unique alpha overlay but no LYMO-R extra layer.
    common_color=unique_color(g,color,color,packed_rgba(unique),c(g,0))
    color=common_single(two(color,combined_color),common_color)
    alpha=two(alpha,lerp(g,alpha,ch(layer_base,'A'),weight))
    rough=two(rough,lerp(g,rough,mul(g,ch(layer_packed,'R'),param(g,'Roughness1',1)),weight))
    # PS_GBuffer1548–1577: wear XY, then additive-vs-linear layer normal XY.
    wear_xy=sat(g,mul(g,sub(g,mul(g,mask(g,packed_rgba(wear),'gb'),c(g,1.25)),c(g,.6225489974021912)),sub(g,mul(g,param(g,'WearMap_NormalIntensity1',.5),c(g,4)),c(g,2))))
    modified=norm(g,xyz(g,add(g,mask(g,layer_normal,'rg'),wear_xy),mask(g,layer_normal,'b')))
    layer_xy=lerp(g,mask(g,layer_normal,'rg'),mask(g,modified,'rg'),param(g,'WearMap_Normal_BlendMode1',0))
    sum_normal=norm(g,xyz(g,add(g,mask(g,normal,'rg'),mul(g,layer_xy,weight)),mask(g,normal,'b')))
    linear_xy=lerp(g,mask(g,normal,'rg'),layer_xy,weight)
    xy=lerp(g,mask(g,sum_normal,'rg'),linear_xy,param(g,'NormalBlend_Balance1',1))
    unique_packed=sample('PackedMap',uv0)
    unique_normal=ch(g.call('NormalDecode',functions,Packed=packed_rgba(unique_packed)),'SourceOct')
    unique_normal=lerp(g,g.op('Constant3Vector',constant=(0,0,1,0)),unique_normal,param(g,'UniqueNormalAvailable',1))
    combined_normal=norm(g,xyz(g,add(g,mask(g,unique_normal,'rg'),xy),mask(g,unique_normal,'b')))
    # Common-single PS_GBuffer699..705: add foundation XY to the unique
    # normal, retain unique Z, then normalize. No wear or layer balance.
    common_normal=norm(g,xyz(g,add(g,mask(g,unique_normal,'rg'),mask(g,normal,'rg')),mask(g,unique_normal,'b')))
    normal=common_single(two(normal,combined_normal),common_normal)
    metal=sat(g,sub(g,mul(g,sub(g,c(g,1),alpha),c(g,1.0870000123977661)),c(g,.08699999749660492)))
    dirt_wear=sample('PragDirtMap',uv('PragDirtUVTilingOffset','DirtUV'))
    result=dirt_inputs(g,color,metal,rough,ch(lymo,'B'),ch(dirt_wear,'R'))
    # Missing LYMO disables only its driven effects, never inserts a false mask.
    available=param(g,'MaskAvailable',1)
    result={k:lerp(g,original,result[k],available) for k,original in (('BaseColor',color),('Metallic',metal),('Roughness',rough))}
    result['Normal']=norm(g,normal)
    result['AmbientOcclusion']=lerp(g,c(g,1),ch(ao_sample,'A'),available)
    return result
