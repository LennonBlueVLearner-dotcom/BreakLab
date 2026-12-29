"""Author the two standalone sample static meshes using editor-only mesh descriptions."""
import unreal as u
if not u.LabMode.bake_demo_models():
    raise RuntimeError("Could not save the workpiece meshes")
for name in ("SM_SealedChest", "SM_JadeWheel"):
    item = u.load_asset("/BurstLite/Examples/"+name)
    if not item or not item.get_editor_property("allow_cpu_access"):
        raise RuntimeError("Expected a CPU readable Static Mesh "+name)
    u.log("BREAKLAB_EXAMPLE " + item.get_path_name())
u.log("BREAKLAB_ASSETS_OK")
