"""Create the AQUARIA M0 startup map: /Game/Aquaria/Maps/L_Aquarium.

A neutral presentation space only: sun, sky light, atmosphere, placeholder floor, player start.
The aquarium tank, fish and filter arrive with the first vertical slice (M2).

Never overwrites an existing map. Run headless from the repo root:
    powershell -ExecutionPolicy Bypass -File Scripts/RunEditorScript.ps1 -Script Scripts/Editor/CreateStartupMap.py
The log ends with "[AQUARIA] CreateStartupMap OK" (also when the map already exists) or
"[AQUARIA] CreateStartupMap FAILED"; the runner exits 1 unless the OK line is there.
"""

import unreal

MAP_PATH = "/Game/Aquaria/Maps/L_Aquarium"
MOVABLE = unreal.ComponentMobility.MOVABLE


def _spawn(actors, actor_class, location, rotation=None, label=None):
    actor = actors.spawn_actor_from_class(actor_class, location, rotation or unreal.Rotator(0.0, 0.0, 0.0))
    if actor is None:
        raise RuntimeError(f"Failed to spawn {actor_class.__name__}")
    if label:
        actor.set_actor_label(label)
    return actor


def create_startup_map():
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        unreal.log_warning(f"[AQUARIA] {MAP_PATH} already exists; leaving it unchanged.")
        return True

    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    if not levels.new_level(MAP_PATH):
        unreal.log_error(f"[AQUARIA] Could not create level {MAP_PATH}")
        return False

    # Lights are movable: the project disables static lighting, so no lightmap build is needed.
    sun = _spawn(actors, unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 600.0),
                 unreal.Rotator(roll=0.0, pitch=-45.0, yaw=-30.0), "Sun")
    sun.root_component.set_mobility(MOVABLE)

    sky_light = _spawn(actors, unreal.SkyLight, unreal.Vector(0.0, 0.0, 400.0), label="SkyLight")
    sky_light.root_component.set_mobility(MOVABLE)
    sky_light.root_component.set_editor_property("real_time_capture", True)

    _spawn(actors, unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0), label="SkyAtmosphere")

    floor = _spawn(actors, unreal.StaticMeshActor, unreal.Vector(0.0, 0.0, 0.0), label="Floor_Placeholder")
    floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane"))
    floor.set_actor_scale3d(unreal.Vector(20.0, 20.0, 1.0))  # Plane is 1 m; this gives a 20 m x 20 m floor.

    _spawn(actors, unreal.PlayerStart, unreal.Vector(-400.0, 0.0, 150.0), label="PlayerStart")

    if not levels.save_current_level():
        unreal.log_error(f"[AQUARIA] Could not save level {MAP_PATH}")
        return False

    unreal.log(f"[AQUARIA] Startup map created: {MAP_PATH}")
    return True


try:
    if create_startup_map():
        unreal.log("[AQUARIA] CreateStartupMap OK")
    else:
        unreal.log_error("[AQUARIA] CreateStartupMap FAILED")
except Exception as error:  # Log and still quit so a headless run never hangs.
    unreal.log_error(f"[AQUARIA] CreateStartupMap FAILED: {error}")
finally:
    unreal.SystemLibrary.quit_editor()
