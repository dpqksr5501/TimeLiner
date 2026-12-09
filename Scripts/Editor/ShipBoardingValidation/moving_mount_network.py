"""Run through the UE 5.8 editor with -PktLag=90 -PktLoss=5 and -FPS=30 -UseFixedTimeStep."""
import json
import math
import os
import time
import traceback
from pathlib import Path

import unreal as u

ACTORS = u.get_editor_subsystem(u.EditorActorSubsystem)
LEVEL = u.get_editor_subsystem(u.LevelEditorSubsystem)
UTIL = u.SWCharacterRigValidationLibrary
PIE = u.SWAudioAuthoringLibrary
CANNON_API = u.SWCannonOperatorAuthoringLibrary
SHIP_API = u.SWShipBoardingValidationLibrary
FLOOR_Z = 1000.0
STYLES = {"Man": "Neutral", "Woman": "Relaxed"}
PHYSICS = "-SWMountPhysics" in u.SystemLibrary.get_command_line()
REPORT_DIR = Path(os.environ.get("SW_MOUNT_REPORT_DIR", u.Paths.project_saved_dir()))
REPORT_DIR.mkdir(parents=True, exist_ok=True)
FILE = REPORT_DIR / ("MovingShipMountPhysics.json" if PHYSICS else "MovingShipMountAudit.json")


def spawn(world, path, location):
    cls = u.load_class(None, f'{path}.{path.rsplit("/", 1)[1]}_C')
    transform = u.Transform(location=location)
    statics = u.get_default_object(u.GameplayStatics)
    method = u.SpawnActorScaleMethod.MULTIPLY_WITH_ROOT
    actor = statics.call_method('BeginDeferredActorSpawnFromClass', args=(
        world, cls, transform, u.SpawnActorCollisionHandlingMethod.ALWAYS_SPAWN, None, method))
    assert actor, path
    statics.call_method('FinishSpawningActor', args=(actor, transform, method))
    return actor


class MountFixture:
    def __init__(self):
        self.pie_settings = PIE.configure_audio_pie(2)
        self.records = []
        self.deadline = time.monotonic() + 85
        self.phase_index = -1
        self.ending = False
        fixture = u.load_asset("/Game/Developers/ChManRigValidation/BP_RigValidationGameMode")
        assert UTIL.configure_ragdoll_test_game_mode(fixture)
        world = u.EditorLoadingAndSavingUtils.new_blank_map(False)
        world.get_world_settings().set_editor_property("default_game_mode", fixture.generated_class())
        floor = ACTORS.spawn_actor_from_class(u.StaticMeshActor, u.Vector(0, 0, FLOOR_Z - 50))
        floor.set_actor_scale3d(u.Vector(400, 400, 1))
        component = floor.get_component_by_class(u.StaticMeshComponent)
        component.set_static_mesh(u.load_asset("/Engine/BasicShapes/Cube"))
        component.set_collision_profile_name("BlockAll")
        self.worlds = {}
        self.pawns = {}
        self.spawned = False
        self.handle = u.register_slate_post_tick_callback(self.tick)
        LEVEL.editor_request_begin_play()

    def connect(self):
        self.worlds = {PIE.describe_audio_world(w).split("NetMode=")[1].split()[0]: w for w in PIE.get_audio_pie_worlds()}
        if not all(mode in self.worlds for mode in ("2", "3")):
            return
        server = self.worlds["2"]
        controllers = [u.GameplayStatics.get_player_controller(server, i) for i in range(2)]
        if not all(controllers):
            return
        if not self.spawned:
            for i, body in enumerate(STYLES):
                p = UTIL.spawn_test_character(server, u.load_asset(f"/Game/Blueprints/Player/BP_Player_{body}"),
                                              u.Vector(0, i * 3500, FLOOR_Z + 94))
                controllers[i].possess(p)
            self.spawned = True
        client = self.worlds["3"]
        host = u.GameplayStatics.get_player_pawn(server, 0)
        guest = u.GameplayStatics.get_player_pawn(client, 0)
        if not host or not isinstance(guest, u.BasePlayer):
            return
        for world in self.worlds.values():
            for pawn in u.GameplayStatics.get_all_actors_of_class(world, u.BasePlayer):
                pawn.get_editor_property("mesh").set_editor_property(
                    "visibility_based_anim_tick_option", u.VisibilityBasedAnimTickOption.ALWAYS_TICK_POSE_AND_REFRESH_BONES)
        if sum(len(u.GameplayStatics.get_all_actors_of_class(world, u.BasePlayer)) for world in self.worlds.values()) != 4:
            return
        host.get_controller().set_control_rotation(u.Rotator(yaw=0))
        guest.get_controller().set_control_rotation(u.Rotator(yaw=0))
        self.pawns = {"Man": host, "Woman": guest}
        self.advance()

    def finish(self, error=None):
        if self.ending:
            return
        self.ending = True
        if error:
            u.log_error(error)
        try:
            FILE.write_text(json.dumps({"phases": self.records, "error": error}, indent=2), encoding="utf8")
            u.log(f"Moving ship audit report: {FILE.resolve()}")
        finally:
            LEVEL.editor_request_end_play()

    def now(self):
        return u.GameplayStatics.get_time_seconds(self.worlds['2'])

    def next_phase(self):
        self.phase_index += 1
        self.phase_start = self.now()

    def tick_fixture(self):
        if not self.ending:
            if time.monotonic() > self.deadline:
                raise TimeoutError("Waiting for the PIE players")
            self.connect()
            return
        if not LEVEL.is_in_play_in_editor():
            PIE.restore_audio_pie(self.pie_settings)
            u.unregister_slate_post_tick_callback(self.handle)
            u.EditorPythonScripting.set_keep_python_script_alive(False)
            u.SystemLibrary.quit_editor()


def xyz(value):
    return [value.x, value.y, value.z]


def dist(first, second):
    return math.dist(xyz(first), xyz(second))


class MovingShipCheck(MountFixture):
    def advance(self):
        self.phase_index = 0
        self.phase_start = self.now()
        self.cycle = 0
        self.last_time = -1.0
        self.next_wall = time.monotonic()
        self.deadline = self.next_wall + 110
        world = self.worlds["2"]
        self.server_pawns = {pawn.get_class().get_name().split("_")[2]: pawn
                             for pawn in u.GameplayStatics.get_all_actors_of_class(world, u.BasePlayer)}
        self.ship = spawn(world, "/Game/Blueprints/Ship/Blueprints/BP_PlayerShip_Kelvin",
                          u.Vector(0, 1300, FLOOR_Z+(2500 if PHYSICS else 530)))
        self.root = self.ship.get_editor_property("buoyancy_root")
        self.root.set_simulate_physics(PHYSICS)
        if PHYSICS:
            self.root.set_collision_profile_name("PlayerShip")
            ignore = self.root.get_collision_response_to_channel(u.CollisionChannel.ECC_PAWN)
            self.root.set_collision_response_to_all_channels(ignore)
            self.root.set_enable_gravity(False)
        self.ship.set_replicate_movement(True)
        self.ship_start = self.ship.get_actor_location()
        self.motion_started = self.now()
        helm_exit = self.ship.get_editor_property("helm_exit_point").get_world_location()
        self.cannon = spawn(world, "/Game/Blueprints/Ship/Cannon/BP_Cannon", helm_exit+u.Vector(-900, 0, -86))
        self.cannon.set_replicate_movement(True)
        assert self.cannon.attach_to_actor(self.ship,"",u.AttachmentRule.KEEP_WORLD,u.AttachmentRule.KEEP_WORLD,
                                         u.AttachmentRule.KEEP_WORLD,False)
        self.failures = []
        self.host_body = "Man"
        self.guest_body = "Woman"
        self.target = {"Man": "cannon", "Woman": "helm"} if PHYSICS else {"Man": "helm", "Woman": "cannon"}
        self.reset_measurements()

    def reset_measurements(self):
        self.samples = {}
        self.start_ship = self.ship.get_actor_location()
        self.start_yaw = self.ship.get_actor_rotation().yaw
        self.release = {}

    def collect(self, now, phase):
        for net, world in self.worlds.items():
            for pawn in u.GameplayStatics.get_all_actors_of_class(world, u.BasePlayer):
                body = pawn.get_class().get_name().split("_")[2]
                station = self.target[body]
                key = f"{net}-{body}-{station}"
                s = self.samples.setdefault(key, {"capsule_cm": [], "capsule_deg": [], "seat_cm": [],
                                                   "contacts_cm": [], "modes": [], "frames": 0, "base_failures": 0})
                mover = pawn.get_locomotion_mover()
                mode = str(mover.get_movement_mode_name())
                s["modes"].append(mode)
                s["frames"] += 1
                server_station = self.cannon if station == "cannon" else self.ship
                mount = next((a for a in u.GameplayStatics.get_all_actors_of_class(world, server_station.get_class())
                              if a.get_name() == server_station.get_name()), None)
                if mount is None:
                    s["base_failures"] += 1
                    continue
                capsule = pawn.get_actor_location()
                synced = CANNON_API.get_mover_sync_transform(pawn)
                s["capsule_cm"].append(dist(capsule, synced.translation))
                capsule_rot = pawn.get_actor_rotation()
                sync_rot = synced.rotation.rotator()
                s["capsule_deg"].append(max(abs((a-b+180)%360-180) for a,b in zip(
                    (capsule_rot.pitch,capsule_rot.yaw,capsule_rot.roll), (sync_rot.pitch,sync_rot.yaw,sync_rot.roll))))
                if phase == "mounted":
                    base = mover.get_movement_base()
                    if not base or base.get_owner() != mount or pawn.get_mounted_station() != mount or pawn.get_attach_parent_actor():
                        s["base_failures"] += 1
                    anchor = mount.get_editor_property("player_mount_point" if station == "cannon" else "helm_seat_point")
                    anchor_position = anchor.get_world_location()
                    if "first_anchor" not in s:
                        s["first_anchor"] = xyz(anchor_position)
                        s["anchor_travel_cm"] = 0
                    s["anchor_travel_cm"] = max(s["anchor_travel_cm"],math.dist(xyz(anchor_position),s["first_anchor"]))
                    local = anchor.get_world_transform().inverse_transform_location(capsule)
                    if station == "cannon":
                        s["seat_cm"].append(math.sqrt(sum(x*x for x in xyz(local))))
                        s["contacts_cm"].extend(CANNON_API.get_operator_contact_error(pawn, i) for i in range(4))
                    else:
                        if "first_local" not in s:
                            s["first_local"] = xyz(local)
                        s["seat_cm"].append(math.dist(xyz(local),s["first_local"]))
                else:
                    anchor = mount.get_editor_property("player_exit_point" if station == "cannon" else "helm_exit_point")
                    exit_location=anchor.get_world_location()
                    if now <= 0.7:
                        s.setdefault("transitions",[]).append([round(now,3),mode,pawn.is_locally_controlled(),xyz(capsule),xyz(exit_location)])
                    if key not in self.release and mode != "Mounted":
                        self.release[key] = {"time": now, "exit_cm": dist(capsule,exit_location),
                                             "station_cleared": not pawn.get_mounted_station(),
                                             "capsule_cm": s["capsule_cm"][-1]}

    def assert_window(self, phase):
        summary = {}
        for key,s in self.samples.items():
            summary[key] = {"frames":s["frames"],"capsule_cm":max(s["capsule_cm"],default=-1),
                            "capsule_deg":max(s["capsule_deg"],default=-1),"seat_cm":max(s["seat_cm"],default=-1),
                            "contacts_cm":max(s["contacts_cm"],default=-1),"modes":sorted(set(s["modes"])),
                            "base_failures":s["base_failures"],"first_local":s.get("first_local"),
                            "anchor_travel_cm":s.get("anchor_travel_cm"),
                            "transitions":s.get("transitions",[])}
        travel = dist(self.start_ship,self.ship.get_actor_location())
        yaw = abs((self.ship.get_actor_rotation().yaw-self.start_yaw+180)%360-180)
        self.records.append({"cycle": self.cycle,"phase":phase,"ship_travel_cm":travel,"ship_yaw_deg":yaw,
                             "samples":summary,"release":self.release.copy()})
        assert len(summary)==4 and travel>100 and yaw>5,(len(summary),travel,yaw)
        if phase == "mounted":
            for key,s in summary.items():
                if (s["modes"] != ["Mounted"] or s["base_failures"] or s["capsule_cm"] > 0.1
                        or s["capsule_deg"] > 0.1 or s["seat_cm"] > 40 or s["anchor_travel_cm"] < 50):
                    self.failures.append((phase,key,s))
                if key.endswith("cannon") and (s["contacts_cm"]>35 or min(self.samples[key]["contacts_cm"])<0):
                    self.failures.append(("contacts",key,s))
        else:
            for key,s in summary.items():
                r = self.release.get(key)
                if (not r or r["exit_cm"] > 60 or not r["station_cleared"]
                        or s["capsule_cm"] > 0.1 or s["capsule_deg"] > 0.1 or self.samples[key]["modes"][-1] != "Walking"):
                    self.failures.append((phase,key,r,s))

    def tick(self, unused):
        try:
            wall = time.monotonic()
            next_wall = getattr(self,"next_wall",wall)
            if next_wall > wall:
                time.sleep(next_wall-wall)
            self.next_wall = time.monotonic()+1/30
            if self.ending or self.phase_index < 0:
                self.tick_fixture()
                return
            if time.monotonic() > self.deadline:
                raise TimeoutError("Moving ship PIE audit")
            t = self.now()-self.phase_start
            if t <= self.last_time:
                return
            self.last_time = t
            if PHYSICS:
                if not self.root.is_simulating_physics():
                    self.root.set_simulate_physics(True)
                    if t > 0.9:
                        raise RuntimeError(f"Kelvin body never started: {self.root.get_editor_property('static_mesh')} {self.root.get_collision_profile_name()} {self.root.get_collision_enabled()} {self.root.get_editor_property('mobility')}")
                self.root.set_physics_linear_velocity(u.Vector(135,35,0))
                self.root.set_physics_angular_velocity_in_degrees(u.Vector(0,0,9))
            else:
                elapsed = self.now()-self.motion_started
                self.ship.set_actor_location_and_rotation(self.ship_start+u.Vector(135*elapsed,35*elapsed,0),
                                                          u.Rotator(yaw=9*elapsed),False,True)
            if self.phase_index == 0 and t>1.2:
                for body, station in self.target.items():
                    pawn = self.server_pawns[body]
                    assert pawn.get_controller()
                    assert (CANNON_API.queue_operator_board(pawn,self.cannon) if station=="cannon"
                            else SHIP_API.queue_helm_validation_action(pawn,self.ship,True))
                self.next_phase()
                self.last_time = -1
                self.reset_measurements()
            elif self.phase_index == 1:
                if 1.2 < t:
                    self.collect(t,"mounted")
                if t > 2.8:
                    self.assert_window("mounted")
                    assert CANNON_API.queue_operator_exit(self.cannon)
                    helm = next(b for b in self.target if self.target[b]=="helm")
                    assert SHIP_API.queue_helm_validation_action(self.server_pawns[helm],self.ship,False)
                    self.next_phase()
                    self.last_time = -1
                    self.reset_measurements()
            elif self.phase_index == 2:
                self.collect(t,"exit")
                if t > 2.1:
                    self.assert_window("exit")
                    assert u.GameplayStatics.get_player_pawn(self.worlds["2"],0) == self.server_pawns[self.host_body]
                    assert u.GameplayStatics.get_player_pawn(self.worlds["3"],0).get_class().get_name()==f"BP_Player_{self.guest_body}_C"
                    if self.cycle==0:
                        self.cycle = 1
                        self.target = {body: "cannon" if station=="helm" else "helm" for body,station in self.target.items()}
                        if not PHYSICS:
                            host = u.GameplayStatics.get_player_controller(self.worlds["2"],0)
                            guest = u.GameplayStatics.get_player_controller(self.worlds["2"],1)
                            host.un_possess()
                            guest.un_possess()
                            self.host_body, self.guest_body = self.guest_body, self.host_body
                            host.possess(self.server_pawns[self.host_body])
                            guest.possess(self.server_pawns[self.guest_body])
                        self.phase_index = 0
                        self.phase_start = self.now()
                        self.last_time = -1
                    else:
                        assert not self.failures,self.failures
                        self.finish()
        except Exception:
            self.finish(traceback.format_exc())


u.EditorPythonScripting.set_keep_python_script_alive(True)
MovingShipCheck()
