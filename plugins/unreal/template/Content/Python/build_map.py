"""Builds the main map from code, so that the map can be read, changed and made again as text.
Run: katana game script . Content/Python/build_map.py --editor"""
import unreal

MAP = "/Game/Maps/Main"

levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    levels.load_level(MAP)
    for actor in actors.get_all_level_actors():
        actors.destroy_actor(actor)
else:
    levels.new_level(MAP)


def spawn(kind, label, location=(0, 0, 0), rotation=(0, 0, 0)):
    """rotation: pitch, yaw, roll in degrees."""
    actor = actors.spawn_actor_from_class(kind, unreal.Vector(*location))
    actor.set_actor_rotation(unreal.Rotator(pitch=rotation[0], yaw=rotation[1], roll=rotation[2]), False)
    actor.set_actor_label(label)
    return actor


floor = spawn(unreal.StaticMeshActor, "Floor")
floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane.Plane"))
floor.set_actor_scale3d(unreal.Vector(4.0, 6.4, 1.0))        # the engine's plane is 100 by 100

spawn(unreal.load_class(None, "/Script/@@NAME@@.GameBoard"), "GameBoard")
spawn(unreal.PlayerStart, "PlayerStart", (0, 0, 100))

camera = spawn(unreal.CameraActor, "Camera", (0, 0, 600), (-90, 0, 0))
camera.set_editor_property("auto_activate_for_player", unreal.AutoReceiveInput.PLAYER0)

sun = spawn(unreal.DirectionalLight, "Sun", (0, 0, 500), (-50, 30, 0))
sun.light_component.set_intensity(0.5)

if not levels.save_current_level():
    raise RuntimeError("the map was not saved: " + MAP)
unreal.log("map built: %s, %d actors" % (MAP, len(actors.get_all_level_actors())))
