"""Run once inside G004 to author plugin mother materials using native UE APIs."""
import json
import struct
from pathlib import Path
import unreal

lib = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
folder = '/RE2UE/Materials'
scratch = Path(unreal.Paths.project_plugins_dir())/'RE2UE/Saved/Authoring'
scratch.mkdir(parents=True, exist_ok=True)

def default_texture(name, rgba):
    path = folder+'/'+name
    if assets.does_asset_exist(path):
        return assets.load_asset(path)
    tga = scratch/(name+'.tga')
    # Top-origin 4x4 BGRA, neutral packed data; no game pixels in plugin defaults.
    tga.write_bytes(struct.pack('<BBBHHBHHHHBB',0,0,2,0,0,0,0,0,4,4,32,0x28)+bytes((rgba[2],rgba[1],rgba[0],rgba[3]))*16)
    task=unreal.AssetImportTask()
    task.filename=str(tga); task.destination_path=folder; task.destination_name=name
    task.automated=True; task.save=False
    tools.import_asset_tasks([task])
    texture=assets.load_asset(path)
    texture.set_editor_property('srgb',False)
    texture.set_editor_property('compression_settings',unreal.TextureCompressionSettings.TC_BC7)
    assets.save_loaded_asset(texture)
    return texture

defaults={'NRMR':default_texture('T_DefaultNRMR',(128,128,255,128)),
          'NRRA':default_texture('T_DefaultNRRA',(128,128,255,128))}
report=[]
for packing in ('NRMR','NRRA'):
    name='M_DD2BasicV1_'+packing
    path=folder+'/'+name
    mat=assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name,folder,unreal.Material,unreal.MaterialFactoryNew())
    lib.delete_all_material_expressions(mat)
    mat.set_editor_property('tangent_space_normal',True)
    mat.set_editor_property('blend_mode',unreal.BlendMode.BLEND_OPAQUE)
    nodes={}; links=[]
    def node(key, cls, **properties):
        obj=lib.create_material_expression(mat,cls,0,0)
        for prop,value in properties.items(): obj.set_editor_property(prop,value)
        nodes[key]=obj
        return obj
    def link(src,out,dst,pin):
        if pin in ('Input','VectorInput','InXY'):
            names=lib.get_material_expression_input_names(nodes[dst])
            assert len(names)==1,(dst,names)
            pin=str(names[0])
        assert lib.connect_material_expressions(nodes[src],out,nodes[dst],pin),(src,out,dst,pin)
        links.append((src,out,dst,pin))
    def root(src,out,prop):
        assert lib.connect_material_property(nodes[src],out,prop),(src,out,prop)
    node('uv0',unreal.MaterialExpressionTextureCoordinate,coordinate_index=0)
    node('uv1',unreal.MaterialExpressionTextureCoordinate,coordinate_index=1)
    node('secondary',unreal.MaterialExpressionScalarParameter,parameter_name='UseUV1',default_value=0)
    node('uvselect',unreal.MaterialExpressionLinearInterpolate)
    link('uv0','','uvselect','A'); link('uv1','','uvselect','B'); link('secondary','','uvselect','Alpha')
    node('tiling',unreal.MaterialExpressionVectorParameter,parameter_name='UVTilingOffset',default_value=unreal.LinearColor(1,1,0,0))
    node('scale',unreal.MaterialExpressionComponentMask,r=True,g=True,b=False,a=False)
    node('offset',unreal.MaterialExpressionAppendVector)
    link('tiling','','scale','Input'); link('tiling','B','offset','A'); link('tiling','A','offset','B')
    node('uvmul',unreal.MaterialExpressionMultiply); node('uvadd',unreal.MaterialExpressionAdd)
    link('uvselect','','uvmul','A'); link('scale','','uvmul','B'); link('uvmul','','uvadd','A'); link('offset','','uvadd','B')
    node('base',unreal.MaterialExpressionTextureSampleParameter2D,parameter_name='BaseMap',texture=assets.load_asset('/Engine/EngineResources/DefaultTexture'),sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    node('packed',unreal.MaterialExpressionTextureSampleParameter2D,parameter_name='PackedMap',texture=defaults[packing],sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    link('uvadd','','base','UVs'); link('uvadd','','packed','UVs')
    node('tint',unreal.MaterialExpressionVectorParameter,parameter_name='BaseColor',default_value=unreal.LinearColor(1,1,1,1))
    node('color',unreal.MaterialExpressionMultiply)
    link('base','RGB','color','A'); link('tint','','color','B'); root('color','',unreal.MaterialProperty.MP_BASE_COLOR)
    node('metal',unreal.MaterialExpressionOneMinus); link('base','A','metal','Input'); root('metal','',unreal.MaterialProperty.MP_METALLIC)
    node('roughscale',unreal.MaterialExpressionScalarParameter,parameter_name='RoughnessScale',default_value=1)
    node('rough',unreal.MaterialExpressionMultiply); node('roughsat',unreal.MaterialExpressionSaturate)
    link('packed','R' if packing=='NRRA' else 'A','rough','A'); link('roughscale','','rough','B')
    link('rough','','roughsat','Input'); root('roughsat','',unreal.MaterialProperty.MP_ROUGHNESS)
    if packing=='NRRA':
        node('xy',unreal.MaterialExpressionAppendVector)
        link('packed','A','xy','A'); link('packed','G','xy','B')
        packed_src,packed_pin='xy',''
    else: packed_src,packed_pin='packed','RGB'
    node('normalmul',unreal.MaterialExpressionMultiply,const_b=2)
    node('normalsub',unreal.MaterialExpressionSubtract,const_b=1)
    link(packed_src,packed_pin,'normalmul','A'); link('normalmul','','normalsub','A')
    if packing=='NRRA':
        node('normalz',unreal.MaterialExpressionDeriveNormalZ)
        link('normalsub','','normalz','InXY'); normal_src='normalz'
        root('packed','B',unreal.MaterialProperty.MP_OPACITY_MASK)
    else: normal_src='normalsub'
    node('normal',unreal.MaterialExpressionNormalize)
    link(normal_src,'','normal','VectorInput'); root('normal','',unreal.MaterialProperty.MP_NORMAL)
    layout = json.loads(unreal.AgentGraphLayoutLibrary.layout_asset(mat.get_path_name()))
    assert layout['success'], layout
    lib.recompile_material(mat)
    assert assets.save_loaded_asset(mat)
    report.append({'asset':path,'nodes':len(nodes),'links':len(links)})
(scratch/'materials.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
