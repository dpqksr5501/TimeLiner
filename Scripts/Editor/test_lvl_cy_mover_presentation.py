"""Check ground, jump and turn-in-place presentation in real Lvl_CY network PIE."""

import json
import math
import re
import time
import traceback
from pathlib import Path

import unreal


RESULT = Path(unreal.Paths.project_saved_dir()) / "PlayerMoverTerrainValidation.json"
LEVEL = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
PIE = unreal.SWAudioAuthoringLibrary
VALIDATION = unreal.SWCharacterRigValidationLibrary
BONES = ("pelvis", "foot_l", "foot_r", "upperarm_l", "hand_l", "upperarm_r", "hand_r")
TURN_REQUESTS = (90.0, -135.0)
TURN_START = 6.5
TURN_DURATION = 1.8
TURN_SEQUENCE = re.compile(r"A_Stand_Turn_\d{3}_([RL])")


def coordinates(vector):
    return vector.x, vector.y, vector.z


def angle_delta(target, current):
    return (target - current + 180.0) % 360.0 - 180.0


class TerrainPresentationCheck:
    def __init__(self):
        assert unreal.EditorLoadingAndSavingUtils.load_map("/Game/Level/Lvl_CY")
        self.settings = PIE.configure_audio_pie(2)
        self.reference = {}
        self.groups = {}
        self.entry_points = []
        self.turn_index = -1
        self.target_yaw = {}
        self.started = None
        self.deadline = time.monotonic() + 90.0
        self.last_sample = -1.0
        self.jump_started = False
        self.ending = False
        unreal.EditorPythonScripting.set_keep_python_script_alive(True)
        self.handle = unreal.register_slate_post_tick_callback(self.tick)
        LEVEL.editor_request_begin_play()

    def sample(self, world, pawn, elapsed):
        mesh = pawn.get_editor_property("mesh")
        anim = mesh.get_anim_instance()
        assert isinstance(anim, unreal.SWMoverGroundAnimInstance), pawn.get_name()
        mover = pawn.get_locomotion_mover()
        assert mover and anim.has_bound_mover_animation(), pawn.get_name()
        asset = mesh.get_skeletal_mesh_asset()
        key = asset.get_path_name()
        if key not in self.reference:
            info = json.loads(VALIDATION.describe_mesh(asset))
            self.reference[key] = {bone["name"]: bone["position"] for bone in info["bones"] if bone["name"] in BONES}
        reference = self.reference[key]
        pose = {name: coordinates(mesh.get_socket_transform(name, unreal.RelativeTransformSpace.RTS_COMPONENT).translation)
                for name in BONES}
        rows = self.groups.setdefault(f"{world} {pawn.get_name()}", [])
        actor_yaw = pawn.get_actor_rotation().yaw
        root_yaw = mesh.get_socket_transform("root", unreal.RelativeTransformSpace.RTS_WORLD).rotation.rotator().yaw
        expected_root_yaw = actor_yaw + mesh.get_editor_property("relative_rotation").yaw
        turn = TURN_SEQUENCE.search(anim.get_editor_property("BlendStackInputs").export_text())
        rows.append({
            "time": elapsed, "position": coordinates(pawn.get_actor_location()),
            "mode": str(mover.get_movement_mode_name()), "air_pose": anim.get_airborne_pose_branch(),
            "pelvis_fraction": pose["pelvis"][2] / reference["pelvis"][2],
            "distance_from_reference_cm": max(math.dist(pose[name], reference[name]) for name in BONES),
            "foot_positions": (pose["foot_l"], pose["foot_r"]),
            "turn": self.turn_index,
            "facing_error_deg": abs(angle_delta(self.target_yaw.get(pawn.get_name(), actor_yaw), actor_yaw)),
            "root_error_deg": abs(angle_delta(expected_root_yaw, root_yaw)),
            "turn_clip": turn.group(1) if turn else None,
        })

    def check(self):
        assert len(self.groups) == 4, list(self.groups)
        for name, rows in self.groups.items():
            steady = [row for row in rows if 1.0 < row["time"] < 2.9 and row["mode"] == "Walking"]
            assert len(steady) >= 5, (name, "never settled on the beach")
            assert all(min(math.dist(row["position"][:2], point[:2]) for point in self.entry_points) < 350
                       for row in steady), (
                name, "missed the authored entry area")
            assert min(row["pelvis_fraction"] for row in steady) > .5, (name, "pelvis below the grounded pose")
            air = [row for row in rows if row["time"] >= 3.2 and row["mode"] == "Falling"]
            assert len(air) >= 8, (name, "missing airborne samples")
            assert min(row["distance_from_reference_cm"] for row in air) > 2.0, (name, "reference pose during jump")
            branches = {row["air_pose"] for row in rows if row["time"] >= 3}
            assert {1, 3, 4}.issubset(branches), (name, "missing takeoff, fall or landing pose", branches)
            fall = [row["foot_positions"] for row in air if row["air_pose"] == 3]
            assert len(fall) >= 5, (name, "insufficient fall samples")
            for foot in (0, 1):
                assert max(math.dist(pose[foot], fall[0][foot]) for pose in fall) > 1.0, (
                    name, "foot remained pinned in the air", foot)
            assert rows[-1]["mode"] == "Walking" and rows[-1]["air_pose"] == 0, (name, "failed to return to ground")
            for index, heading in enumerate(TURN_REQUESTS):
                turn = [row for row in rows if row["turn"] == index]
                settled = turn[-5:]
                assert len(settled) == 5, (name, index, "no settled turning samples")
                assert any(row["turn_clip"] == ("R" if heading > 0 else "L") for row in turn), (
                    name, index, "missing directional turn animation")
                assert max(row["facing_error_deg"] for row in settled) < 8.0, (name, index, "capsule facing", settled)
                assert max(row["root_error_deg"] for row in settled) < 8.0, (name, index, "mesh facing", settled)
                assert math.dist(turn[0]["position"][:2], turn[-1]["position"][:2]) < 8.0, (
                    name, index, "idle turn displaced the capsule")

    def drive_turns(self, local, elapsed):
        index = min(int((elapsed - TURN_START) / TURN_DURATION), len(TURN_REQUESTS) - 1)
        if self.turn_index != index:
            self.turn_index = index
            self.target_yaw = {pawn.get_name(): pawn.get_controller().get_control_rotation().yaw + TURN_REQUESTS[index]
                               for pawn in local}
        for pawn in local:
            current = pawn.get_controller().get_control_rotation().yaw
            error = angle_delta(self.target_yaw[pawn.get_name()], current)
            if abs(error) > .5:
                pawn.do_look(max(-10.0, min(10.0, error * .5)), 0.0)

    def finish(self, error=None):
        self.ending = True
        RESULT.write_text(json.dumps({"error": error, "samples": self.groups}, indent=2), encoding="utf8")
        LEVEL.editor_request_end_play()

    def tick(self, _delta):
        if self.ending:
            if not LEVEL.is_in_play_in_editor():
                PIE.restore_audio_pie(self.settings)
                unreal.unregister_slate_post_tick_callback(self.handle)
                unreal.EditorPythonScripting.set_keep_python_script_alive(False)
                unreal.SystemLibrary.quit_editor()
            return
        try:
            if time.monotonic() > self.deadline:
                raise RuntimeError("Network PIE did not complete in time")
            worlds = {PIE.describe_audio_world(world).split("NetMode=")[1].split()[0]: world
                      for world in PIE.get_audio_pie_worlds()}
            if not all(mode in worlds for mode in ("2", "3")):
                return
            pawns = {mode: unreal.GameplayStatics.get_all_actors_of_class(worlds[mode], unreal.BasePlayer)
                     for mode in ("2", "3")}
            local = [unreal.GameplayStatics.get_player_pawn(worlds[mode], 0) for mode in ("2", "3")]
            if any(len(actors) != 2 for actors in pawns.values()) or not all(
                    isinstance(pawn, unreal.BasePlayer) and pawn.is_locally_controlled() for pawn in local):
                return
            now = unreal.GameplayStatics.get_time_seconds(worlds["3"])
            if self.started is None:
                for entry in unreal.GameplayStatics.get_all_actors_of_class(worlds["2"], unreal.SWLevelEntryPoint):
                    if entry.get_editor_property("entry_role") in (unreal.SWLevelEntryRole.HOST, unreal.SWLevelEntryRole.GUEST):
                        self.entry_points.append(coordinates(entry.get_actor_location()))
                assert len(self.entry_points) == 2, self.entry_points
                self.started = now
            elapsed = now - self.started
            if elapsed >= 3.0 and not self.jump_started:
                self.jump_started = True
                for pawn in local:
                    pawn.do_jump_start()
            if elapsed >= 3.2:
                for pawn in local:
                    pawn.do_jump_end()
            if elapsed >= TURN_START:
                self.drive_turns(local, elapsed)
            if elapsed - self.last_sample >= .03:
                self.last_sample = elapsed
                for mode, actors in pawns.items():
                    for pawn in actors:
                        self.sample(mode, pawn, elapsed)
            if elapsed >= TURN_START + len(TURN_REQUESTS) * TURN_DURATION:
                self.check()
                self.finish()
        except Exception:
            self.finish(traceback.format_exc())


TerrainPresentationCheck()
