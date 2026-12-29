"""Create or validate the drag-and-drop Blueprint classes in the plugin content folder."""
from pathlib import Path
import unreal as u

asset = u.get_editor_subsystem(u.EditorAssetSubsystem)
actor = u.get_editor_subsystem(u.EditorActorSubsystem)
tools = u.AssetToolsHelpers.get_asset_tools()
root = Path(__file__).resolve().parents[1]
directory = root / 'Plugins' / 'BurstLite' / 'Content' / 'Examples'
output = '/BurstLite/Examples'

def require(result, message):
    if not result:
        raise RuntimeError(message)
    return result

for name, parent, width, height in (
        ('BP_BurstWindow', u.BurstLiteProp, 164., 142.),
        ('BP_BurstVase', u.BurstLiteVase, 92., 132.)):
    path = output + '/' + name
    if not (directory / (name + '.uasset')).exists():
        factory = u.BlueprintFactory()
        factory.set_editor_property("parent_class", parent.static_class())
        bp = require(tools.create_asset(name, output, u.Blueprint, factory), 'Create ' + name)
        u.BlueprintEditorLibrary.compile_blueprint(bp)
        require(asset.save_loaded_asset(bp, False), 'Save ' + name)
    cls = require(u.load_class(None, path + '.' + name + '_C'), 'Class ' + name)
    default = u.get_default_object(cls)
    require(isinstance(default, parent), 'Wrong parent for ' + name)
    require(default.get_editor_property('width') == width, 'Width ' + name)
    require(default.get_editor_property('height') == height, 'Height ' + name)
    require(default.get_editor_property('break_on_damage'), 'Damage trigger ' + name)
    obj = require(actor.spawn_actor_from_class(cls, u.Vector(0,0,0)), 'Place ' + name)
    try:
        surface = obj.get_editor_property('surface')
        require(surface.get_num_sections() == 1, 'Construction surface ' + name)
        require(surface.get_material(0), 'Missing material ' + name)
        require(obj.get_editor_property('hit_proxy').get_unscaled_box_extent().z > 50., 'Box ' + name)
        require(obj.aim_ray(u.Vector(-260,0,52),u.Vector(1,0,0)) is not None, 'Aim ' + name)
        u.log('BREAKLAB_BLUEPRINT ' + name + '  ' + surface.get_material(0).get_name())
    finally:
        actor.destroy_actor(obj)

name = "BP_BurstAny"
path = output + "/" + name
model = require(u.load_asset(output + "/SM_SealedChest"), "Chest mesh")
if not (directory / (name+".uasset")).exists():
    factory = u.BlueprintFactory()
    factory.set_editor_property("parent_class", u.Actor.static_class())
    bp = require(tools.create_asset(name, output, u.Blueprint, factory), 'Create ' + name)
    subsystem = u.get_engine_subsystem(u.SubobjectDataSubsystem)
    lib = u.SubobjectDataBlueprintFunctionLibrary
    top = subsystem.k2_gather_subobject_data_for_blueprint(bp)[0]

    def component(kind, label):
        params = u.AddNewSubobjectParams(parent_handle=top, new_class=kind.static_class(),blueprint_context=bp)
        handle, error = subsystem.add_new_subobject(params=params)
        require(lib.is_handle_valid(handle), str(error))
        require(subsystem.rename_subobject(handle,u.Text(label)), 'Name ' + label)
        return require(lib.get_object_for_blueprint(lib.get_data(handle),bp), 'Template ' + label)

    mesh = component(u.StaticMeshComponent,'SubjectMesh')
    mesh.set_static_mesh(model)
    mesh.set_collision_profile_name('BlockAllDynamic')
    fx = component(u.BurstLiteComponent,'Fracture')
    fx.set_editor_property('break_on_damage',True)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    require(asset.save_loaded_asset(bp, False), 'Save ' + name)
cls = require(u.load_class(None,path + "." + name + "_C"), 'Class ' + name)
obj = require(actor.spawn_actor_from_class(cls,u.Vector(0,0,0)), 'Place ' + name)
try:
    mesh = require(obj.get_component_by_class(u.StaticMeshComponent.static_class()), 'Unmodified mesh component')
    fx = require(obj.get_component_by_class(u.BurstLiteComponent.static_class()), 'Fracture component')
    require(mesh.get_editor_property('static_mesh') == model, 'Assigned chest')
    require(fx.get_editor_property('break_on_damage'), 'Damage binding')
    stored = fx.get_editor_property('baked_mesh_count')
    require(stored == 1, 'Persistent static mesh snapshot ' + str(stored))
    swap = require(u.load_asset(output+'/SM_JadeWheel'), 'Wheel')
    require(mesh.set_static_mesh(swap), 'Replace mesh')
    fx.bake_sources()
    require(fx.get_editor_property('baked_mesh_count') == 1, 'Capture replacement')
    require(mesh.get_editor_property('static_mesh') == swap, 'Original component preserved')
    u.log('BREAKLAB_BLUEPRINT BP_BurstAny swap=OK snapshots=' + str(stored))
finally:
    actor.destroy_actor(obj)
u.log("BREAKLAB_ASSETS_OK")
