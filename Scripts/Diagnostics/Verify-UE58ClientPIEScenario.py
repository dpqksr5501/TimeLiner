"""Run client PIE movement via the editor's -ExecutePythonScript startup runner."""

import json
import math
import os
import time
import unreal
from pathlib import Path

editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
report = Path(unreal.Paths.project_saved_dir()) / 'Logs/UE58Upgrade' / os.environ['SW_CLIENT_REPORT']
state = 'start'
started = time.monotonic()
phase_start = started
origin = None
movement = 0
samples = 0
detail = os.environ.get('SW_CLIENT_NET_DETAIL') == '1'
duration = float(os.environ.get('SW_CLIENT_DURATION', '24'))
idle_before_input = float(os.environ.get('SW_CLIENT_IDLE', '0'))

def finish(error=None):
    global state, phase_start
    report.write_text(json.dumps({'passed': error is None, 'error': error, 'samples': samples,
                                  'movement_cm': movement}), encoding='utf-8')
    if error is not None:
        unreal.log_error(error)
    if levels.is_in_play_in_editor():
        levels.editor_request_end_play()
    state = 'ending'
    phase_start = time.monotonic()

def tick(delta):
    global state, phase_start, origin, movement, samples
    now = time.monotonic()
    if state == 'closing':
        return
    if state == 'ending':
        if not levels.is_in_play_in_editor() and now - phase_start > 1:
            state = 'closing'
            unreal.unregister_slate_post_tick_callback(handle)
            # The -ExecutePythonScript runner completes its notification before queuing editor exit.
            unreal.EditorPythonScripting.set_keep_python_script_alive(False)
        return
    try:
        if now - started > 150:
            raise RuntimeError(f'Client PIE timed out during {state}')
        if state == 'start' and now - phase_start > 4:
            world = editor.get_editor_world()
            assert '/Game/Level/Lvl_CY.' in world.get_path_name(), world.get_path_name()
            state = 'join'
            levels.editor_request_begin_play()
            return
        if state not in ('join', 'play'):
            return
        for world in unreal.SWAudioAuthoringLibrary.get_audio_pie_worlds():
            if unreal.GameplayStatics.get_game_mode(world) is not None:
                continue
            pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
            if not pawn or not pawn.is_locally_controlled():
                continue
            if state == 'join':
                if detail:
                    unreal.SystemLibrary.execute_console_command(world, 'Log LogNetPlayerMovement VeryVerbose')
                if os.environ.get('SW_CLIENT_NET_TRAFFIC') == '1':
                    unreal.SystemLibrary.execute_console_command(world, 'Log LogNet VeryVerbose')
                origin = pawn.get_actor_location()
                phase_start = now
                state = 'play'
            elapsed = now - phase_start
            input_elapsed = elapsed - idle_before_input
            if 0 <= input_elapsed < 10:
                pawn.add_movement_input(unreal.Vector(1, 0, 0), 1.0)
            elif 10 <= input_elapsed < 15:
                pawn.add_movement_input(unreal.Vector(0, 1, 0), 1.0)
            samples += 1
            current = pawn.get_actor_location()
            movement = max(movement, math.hypot(current.x - origin.x, current.y - origin.y))
            if elapsed > duration:
                assert movement > 100, f'Client pawn did not move at least one meter: {movement}'
                finish()
            return
    except Exception as exc:
        finish(str(exc))

unreal.EditorPythonScripting.set_keep_python_script_alive(True)
handle = unreal.register_slate_post_tick_callback(tick)
