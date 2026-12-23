"""Read-only Unreal Python commandlet check for the exhibition map."""

import unreal


def validate():
    world = unreal.EditorLoadingAndSavingUtils.load_map("/Game/GameplayAbilitySystem/Lv_SampleBuild")
    if not world:
        raise RuntimeError("Could not load Lv_SampleBuild")

    mode = world.get_world_settings().get_editor_property("default_game_mode")
    if not mode:
        raise RuntimeError("No explicit GameMode override. Check the global GameMode.")
    defaults = unreal.get_default_object(mode)
    controller = defaults.get_editor_property("player_controller_class")
    unreal.log(f"SampleBuildLAN mode={mode} controller={controller}")
    if not isinstance(defaults, unreal.MultiGameMode) or not controller or not isinstance(
        unreal.get_default_object(controller), unreal.BasePlayerController
    ):
        raise RuntimeError("Expected a MultiGameMode and BasePlayerController")

    def actors(actor_class):
        return unreal.GameplayStatics.get_all_actors_of_class(world, actor_class)

    entries = actors(unreal.SWLevelEntryPoint)
    roles = []
    for entry in entries:
        role = entry.get_editor_property("entry_role")
        roles.append(role)
        unreal.log(f"SampleBuildLAN entry={role} location={entry.get_actor_location()}")
    starts = actors(unreal.PlayerStart)
    for start in starts:
        tag = start.get_editor_property("player_start_tag")
        unreal.log(f"SampleBuildLAN start={tag} location={start.get_actor_location()}")
    ships = [ship for ship in actors(unreal.KelvinShip) if not ship.actor_has_tag("Enemy")]
    unreal.log(f"SampleBuildLAN player_ships={len(ships)} starts={len(starts)}")
    role_type = unreal.SWLevelEntryRole
    if len(roles) != 3 or any(role not in roles for role in (role_type.HOST, role_type.GUEST, role_type.SHIP)):
        raise RuntimeError("Expected exactly one Host, Guest and Ship entry")
    if len(ships) != 1 or len(starts) < 2:
        raise RuntimeError("Expected one player ship and at least two PlayerStarts")
    unreal.log("SampleBuildLAN validation passed")


validate()
