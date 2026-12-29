"""Rebuild the small, texture-free BurstLite material library in UE 5.9."""
import unreal as u
from pathlib import Path

root = Path(__file__).resolve().parents[1]
shaders = root / 'Plugins' / 'BurstLite' / 'MaterialSource'
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
tools = u.AssetToolsHelpers.get_asset_tools()
ml = u.MaterialEditingLibrary
mp = u.MaterialProperty
out3 = u.CustomMaterialOutputType.CMOT_FLOAT3
out1 = u.CustomMaterialOutputType.CMOT_FLOAT1

def read(file):
    return (shaders / (file + '.hlsl')).read_text(encoding='utf-8')

def node(name, x, y, **kwargs):
    obj = ml.create_material_expression(material, getattr(u, 'MaterialExpression' + name), x, y)
    if not obj:
        raise RuntimeError('Expression creation failed ' + name)
    for key, val in kwargs.items():
        obj.set_editor_property(key, val)
    return obj

def feed(src, dst, key):
    obj, pin = src if isinstance(src, tuple) else (src, '')
    if not ml.connect_material_expressions(obj, pin, dst, key):
        raise RuntimeError(f'Connection failed {obj}.{pin} -> {dst}.{key}')

def link(src, slot):
    obj, pin = src if isinstance(src, tuple) else (src, '')
    if not ml.connect_material_property(obj, pin, slot):
        raise RuntimeError(f'Failed output {obj}.{pin} -> {slot}')

def custom(label, code, x, y, args, kind=out3):
    ci = []
    for name in args:
        item = u.CustomInput()
        item.set_editor_property("input_name", name)
        ci.append(item)
    c = node('Custom', x, y, description=label, code=code, output_type=kind, inputs=ci)
    for key, src in args.items():
        feed(src, c, key)
    return c

def vertex(value, x=-480, y=0):
    n = node("VertexInterpolator", x, y)
    feed(value, n, "")
    return n

def begin(name, blend=u.BlendMode.BLEND_OPAQUE, folder='/BurstLite/Art'):
    global material
    base = root / 'Content' / 'BreakLab' if folder.startswith('/Game/') else root / 'Plugins' / 'BurstLite' / 'Content' / folder.rsplit('/',1)[1]
    if (base / (name+'.uasset')).exists():
        material = u.load_object(None, folder + '/' + name + '.' + name)
        if not material:
            raise RuntimeError('Cannot load material ' + name)
        ml.delete_all_material_expressions(material)
    else:
        material = tools.create_asset(name, folder, u.Material, u.MaterialFactoryNew())
    material.set_editor_property('two_sided', True)
    material.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property('blend_mode', blend)

def done():
    ml.recompile_material(material)
    if not assets.save_loaded_asset(material, False):
        raise RuntimeError('Cannot save ' + material.get_path_name())
    u.log('BREAKLAB_MATERIAL ' + material.get_path_name())

def scalar(name, default, y):
    return node('ScalarParameter',-1860,y,parameter_name=name,default_value=default)

def motion():
    timing = node('VectorParameter', -1960, -880, parameter_name='Clock', default_value=u.LinearColor(0,0,0,0))
    age = custom('Seconds since impact', 'return max(0.0,(GameTime-Ts.x)*Ts.y+Ts.z);',-1450,-780,
                 dict(GameTime=node('Time',-1960,-1110),Ts=timing),out1)
    attribs = {f'T{i}':node('TextureCoordinate',-1880,-480+i*210,coordinate_index=i) for i in range(4)}
    return dict(Age=age,**attribs)

begin('M_BL_Stage', folder='/Game/BreakLab')
col = node('VertexColor', -600, 0)
link(custom('Painted light', 'return Paint*(1.0 + 6.0*Boost);',-295,0,dict(Paint=col,Boost=(col,'A'))),mp.MP_EMISSIVE_COLOR)
done()

begin('M_BL_Decor', folder='/BurstLite/Examples')
material.set_editor_property('used_with_spline_meshes',True)
material.set_editor_property('used_with_instanced_static_meshes',True)
base = node('VectorParameter', -1630,-280,parameter_name='BaseColor',default_value=u.LinearColor(1,1,1,1))
vcol = node('VertexColor',-1420,-610)
detail = dict(UV=node("TextureCoordinate",-1280,710),Paint=vcol,
              NWorld=vertex(node('VertexNormalWS',-1480,180),-970,200),Base=base,
              EyeDir=node('CameraVectorWS',-870,690))
link(custom('Painted workpiece',read('Decor'),-580,110,detail),mp.MP_EMISSIVE_COLOR)
done()

begin('M_BL_Pane', u.BlendMode.BLEND_TRANSLUCENT)
uv = node('TextureCoordinate',-1090,-350)
view = node('CameraVectorWS',-1090,-100)
args = dict(UV=uv,ViewRay=view)
link(custom('Rolled glass', read('Pane') + '\nreturn glass;',-510,-350,args), mp.MP_EMISSIVE_COLOR)
link(custom('Frost and reflection',read('Pane')+'\nreturn cover;',-510,80,args,out1),mp.MP_OPACITY)
done()

for flying in (False, True):
    begin('M_BL_Flight' if flying else 'M_BL_Glaze')
    paint = node('VertexColor', -1190, 790)
    loc = node('PreSkinnedPosition',-1810,560)
    nrm = node('VertexNormalWS',-1790,1030)
    if flying:
        move = motion()
        spin = read('Spin')
        rot = custom('Tumbling normal',spin+'\nreturn turnN;',-930,240,dict(**move,Initial=nrm))
        up = node('VectorParameter',-1790,1330,parameter_name='WorldUp',default_value=u.LinearColor(0,0,1,0))
        disp = custom('One flight, two contacts, settle',read('Flight'),-920,-550,
                      dict(**move,LocalP=loc,UpBasis=up,Depth=scalar('Depth',0,1590),Life=scalar('Life',2.2,1780)))
        link(disp,mp.MP_WORLD_POSITION_OFFSET)
    else:
        rot = nrm
    args = dict(Paint=paint,Layer=(paint,'A'),LocalP=vertex(loc,-492,760),Height=scalar('Height',132,1940),
                NWorld=vertex(rot,-490,450),EyeDir=node('CameraVectorWS',-875,1120))
    shade = custom('Enamel, cut edges and reflected light', read('Surface'),-210,350,args)
    link(shade,mp.MP_EMISSIVE_COLOR)
    done()

begin('M_BL_Fragments')
move = motion()
paint = node('VertexColor', -920, 1100)
nrm = node('VertexNormalWS',-1660,470)
rot = custom('Object normal',read('Spin')+'\nreturn turnN;',-1020,120,dict(**move,Initial=nrm))
up = node('VectorParameter',-1760,1240,parameter_name='WorldUp',default_value=u.LinearColor(0,0,1,0))
loc = node('PreSkinnedPosition',-1820,795)
disp = custom('Object flight',read('Flight'),-910,-560,
              dict(**move,LocalP=loc,UpBasis=up,Depth=scalar('Depth',0,1510),Life=scalar('Life',2.2,1740)))
link(disp,mp.MP_WORLD_POSITION_OFFSET)
args = dict(Paint=paint,Layer=(paint,'A'),Relative=move['T0'],PD=move['T1'],
            NWorld=vertex(rot,-560,290),EyeDir=node('CameraVectorWS',-910,800))
link(custom('Tint and cut faces','float DepthCoord=PD.x;\n'+read('Fragments'),-280,160,args),
     mp.MP_EMISSIVE_COLOR)
done()

begin('M_BL_Crystal', u.BlendMode.BLEND_TRANSLUCENT)
move = motion()
paint = node('VertexColor', -920, 1100)
nrm = node('VertexNormalWS',-1660,470)
rot = custom('Tumbling normal',read('Spin')+'\nreturn turnN;',-1020,120,dict(**move,Initial=nrm))
up = node('VectorParameter',-1760,1240,parameter_name='WorldUp',default_value=u.LinearColor(0,0,1,0))
loc = node('PreSkinnedPosition',-1820,795)
disp = custom('Flight',read('Flight'),-910,-560,
              dict(**move,LocalP=loc,UpBasis=up,Depth=scalar('Depth',0,1510),Life=scalar('Life',2.2,1740)))
link(disp,mp.MP_WORLD_POSITION_OFFSET)
args = dict(Paint=paint,Layer=(paint,'A'),Relative=move['T0'],PDepth=move['T1'],
            NWorld=vertex(rot,-560,290),EyeDir=node('CameraVectorWS',-910,800))
glass = "float Pz=PDepth.x;\n" + read("Crystal")
link(custom('Cut surfaces',glass+'\nreturn crystal;',-280,160,args),mp.MP_EMISSIVE_COLOR)
link(custom('Edge transmission',glass+'\nreturn coverage;',-280,655,args,out1),mp.MP_OPACITY)
done()

begin('M_BL_Flare', u.BlendMode.BLEND_ADDITIVE)
move = motion()
paint = node('VertexColor',-1730,620)
link(custom('Short expansion',read('Flare'),-800,-530,move),mp.MP_WORLD_POSITION_OFFSET)
fade = custom('Flash, dust and velocity strokes',read('Glow'),-960,90,dict(**move,Paint=paint,Intensity=(paint,'A')))
link(vertex(fade,-380,105),mp.MP_EMISSIVE_COLOR)
done()
u.log("BREAKLAB_ASSETS_OK")
