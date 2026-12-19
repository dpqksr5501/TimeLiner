"""Run with -ExecutePythonScript on LV_ET. This records observations, not a pass verdict."""
import math
import time
import traceback

import unreal


levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
game = unreal.GameplayStatics
worlds = unreal.SWAudioAuthoringLibrary
start = time.monotonic()
phase = "editor"
departed = None
last_report = -1.0
closest = math.inf
arrived = False
control = "-SWDeckIdleControl" in unreal.SystemLibrary.get_command_line()
force_replay = "-SWDeckForceReplay" in unreal.SystemLibrary.get_command_line()
stopped = set()


def log(text):
    unreal.log("[DeckContactPIE] " + text)


def finish(result):
    global phase
    log(result)
    phase = "closing"
    if levels.is_in_play_in_editor():
        levels.editor_request_end_play()


def board_server_player(pawn):
    # This diagnostic needs a single-process PIE server. Match the possessed
    # pawn by replicated player ID, never by the order of controller creation.
    player_id = pawn.get_controller().get_editor_property("player_state").get_editor_property("player_id")
    candidates = []
    for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
        if not game.get_game_mode(world):
            continue
        for pc in game.get_all_actors_of_class(world, unreal.PlayerController):
            state = pc.get_editor_property("player_state")
            if state and state.get_editor_property("player_id") == player_id:
                candidates.append(pc)
    if len(candidates) != 1 or not isinstance(candidates[0].get_controlled_pawn(), unreal.BasePlayer):
        raise RuntimeError("Expected one matching PIE server player")
    log(f"server fixture controller={candidates[0].get_path_name()} id={player_id}")
    candidates[0].call_method("ServerEnemyShipDebugTeleport", args=("DebugShip_M_1", "DebugArrival"))


def observe():
    global phase, departed, last_report, closest, arrived
    for world in worlds.get_audio_pie_worlds():
        pawn = game.get_player_pawn(world, 0)
        if not isinstance(pawn, unreal.BasePlayer) or not pawn.is_locally_controlled():
            continue
        if not pawn.get_name().startswith("BP_Player_Woman_"):
            continue
        now = game.get_time_seconds(world)
        if now < 5.0:
            continue
        if phase == "spawn":
            log(f"world={world.get_path_name()} player={pawn.get_name()} t={now:.3f}")
            if game.get_game_mode(world) is None:
                board_server_player(pawn)
            else:
                unreal.SystemLibrary.execute_console_command(
                    world, "SW.EnemyShip.Teleport DebugShip_M_1 DebugArrival", pawn.get_controller())
            departed = now
            phase = "observe"
            return
        elapsed = now - departed
        # Stress run only. The engine clears ForceReconcile after one correction.
        if force_replay and 16 <= elapsed < 28 and game.get_game_mode(world) is None:
            unreal.SystemLibrary.execute_console_command(world, "np.ForceReconcile 1", pawn.get_controller())
        if elapsed - last_report < 0.25:
            return
        last_report = elapsed
        pos = pawn.get_actor_location()
        ships = game.get_all_actors_of_class_with_tag(world, unreal.EnemyShip, "DebugShip_M_1")
        if len(ships) == 1:
            ship = ships[0]
            delta = pos - ship.get_actor_location()
            distance = math.hypot(delta.x, delta.y)
            mover = pawn.get_component_by_class(unreal.MoverComponent)
            base = mover.get_movement_base() if mover else None
            arrived |= bool(base and base.get_owner() == ship)
            enemies = []
            for enemy in game.get_all_actors_of_class(world, unreal.Character):
                if not enemy.get_name().startswith("T1_BP_DeckMeleeEnemy_"):
                    continue
                offset = enemy.get_actor_location() - pos
                if control and offset.length() < 3000 and enemy.get_actor_enable_collision():
                    ai = enemy.get_controller()
                    brain = ai.get_editor_property("brain_component") if ai else None
                    if brain and brain.is_running():
                        ai.stop_movement()
                        brain.stop_logic("PIE deck contact idle control")
                        stopped.add(enemy.get_name())
                        log(f"control stopped={enemy.get_name()}")
                if abs(offset.z) < 180 and enemy.get_actor_enable_collision():
                    enemies.append((math.hypot(offset.x, offset.y), enemy.get_name(), offset.z))
            xy, name, z = min(enemies, default=(math.inf, "None", 0.0))
            closest = min(closest, xy)
            log(f"elapsed={elapsed:.3f} shipXY={distance:.1f} nearest={name} xy={xy:.2f} dz={z:.2f}")
        if elapsed > 10 and not arrived:
            finish("ERROR target ship not reached")
        elif elapsed > 28:
            finish(f"END closestXY={closest:.2f} cm control={control} stopped={len(stopped)}; "
                   "verify contact, base and authority in probe log")
        return


def tick(_delta):
    global phase
    if phase == "closing":
        if not levels.is_in_play_in_editor():
            unreal.unregister_slate_post_tick_callback(handle)
            unreal.EditorPythonScripting.set_keep_python_script_alive(False)
        return
    try:
        elapsed = time.monotonic() - start
        if elapsed > 180:
            finish(f"ERROR timeout in {phase}")
        elif phase == "editor":
            if elapsed < 3:
                return
            if editor.get_editor_world().get_path_name() != "/Game/Level/EnemyTest/LV_ET.LV_ET":
                finish("ERROR expected LV_ET")
                return
            phase = "spawn"
            levels.editor_request_begin_play()
        else:
            observe()
    except Exception:
        finish("ERROR " + traceback.format_exc())


unreal.EditorPythonScripting.set_keep_python_script_alive(True)
handle = unreal.register_slate_post_tick_callback(tick)
