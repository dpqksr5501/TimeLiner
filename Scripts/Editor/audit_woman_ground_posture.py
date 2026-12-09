"""Measure the Relaxed ground clips reachable through the operating Chooser and databases."""

import json
import math
import os
import statistics
from collections import defaultdict
from pathlib import Path
import unreal as u

work = Path(os.environ["SW_POSTURE_WORK"])
project = Path(u.Paths.project_dir()).resolve()
stage = project.name == "AnimGraphStage"
registry = u.AssetRegistryHelpers.get_asset_registry()
deps = u.AssetRegistryDependencyOptions(include_hard_package_references=True, include_soft_package_references=True)
registry.scan_paths_synchronous(["/Game/Locomotion/Ground", "/Game/Anim_Logic", "/Game/Characters/UEFN_Mannequin"])
poses = u.AnimPoseExtensions
world = u.AnimPoseSpaces.WORLD
mesh_root = "/Game/jiwon/Characters/ChWomanUE5/SKM_ChWoman_UE5"
meshes = {"woman": mesh_root, "manny": "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple",
          "uefn": "/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin"}
options = {}
for key, path in meshes.items():
    option = u.AnimPoseEvaluationOptions()
    option.set_editor_property("optional_skeletal_mesh", u.load_asset(path))
    option.set_editor_property("evaluation_type", u.AnimDataEvalType.COMPRESSED)
    options[key] = option

def direct(path):
    return {str(x) for x in registry.get_dependencies(path, deps) or []}

def measure(clip, target):
    rows = []
    for i in range(25):
        pose = poses.get_anim_pose_at_time(clip, clip.get_play_length()*i/24, options[target])
        loc = {b:poses.get_bone_pose(pose,b,world).translation for b in
               ("head","clavicle_l","clavicle_r","spine_05","spine_03","neck_01")}
        axis = loc["clavicle_l"]-loc["clavicle_r"]
        length = math.hypot(axis.x,axis.y)
        def fwd(a,b):
            d = loc[a]-loc[b]
            return (-axis.y*d.x+axis.x*d.y)/length, d.z
        rows.append([fwd("head","spine_05")[0], math.degrees(math.atan2(*fwd("spine_05","spine_03"))),
                     math.degrees(math.atan2(*fwd("head","neck_01")))])
    return {"median": [round(statistics.median(col),3) for col in zip(*rows)],
            "min": [round(min(col),3) for col in zip(*rows)], "max": [round(max(col),3) for col in zip(*rows)]}

paths = defaultdict(set)
databases = {}
if not stage:
    for style, side in (("RELAXED","Woman"),("NEUTRAL","Man")):
        chooser = u.load_asset("/Game/Locomotion/Ground/CHT_GroundDatabases")
        for phase in ("IDLE","TURN_IN_PLACE","LOOP","START","STOP","PIVOT","MOVING_TURN","GAIT_TRANSITION","LATERAL_CYCLE"):
            for gait in ("WALK","RUN","SPRINT"):
                query = u.SWGroundLocomotionQuery(style=getattr(u.SWGroundLocomotionStyle,style), gait=getattr(u.SWPlayerGait,gait),
                                                 phase=getattr(u.SWGroundLocomotionPhase,phase))
                db = u.SWGroundLocomotionLibrary.select_database(chooser,query)
                if not db:
                    continue
                key = f"{side}:{phase}:{gait}"
                databases[key] = db.get_path_name()
                for i in range(db.get_num_animation_assets()):
                    clip = db.get_animation_asset(i)
                    if isinstance(clip,u.AnimSequence):
                        paths[clip.get_path_name().split(".")[0]].add(key)
        root = f"/Game/Locomotion/Ground/Strafe/Choosers/CHT_PlayerStrafe_{side}"
        graph = f"/Game/Anim_Logic/Locomotion/ABP_PlayerLocomotion_{side}"
        for p in direct(root) | direct(graph):
            if p.startswith("/Game/Locomotion/Ground/"):
                if not u.EditorAssetLibrary.does_asset_exist(p):
                    continue
                obj = u.load_asset(p)
                if isinstance(obj,u.AnimSequence):
                    paths[p].add(f"{side}:Direct")
                if isinstance(obj,u.BlendSpace):
                    for sp in direct(p):
                        if sp.startswith("/Game/Locomotion/Ground/"):
                            sample = u.load_asset(sp)
                            if isinstance(sample,u.AnimSequence):
                                paths[sp].add(f"{side}:Slope")

source = defaultdict(list)
for asset in registry.get_assets_by_path("/Game/Characters/UEFN_Mannequin/Animations",recursive=True):
    if str(asset.asset_class_path.asset_name) == "AnimSequence":
        source[str(asset.asset_name)].append(str(asset.package_name))
if stage:
    for asset in registry.get_assets_by_path("/Game/Locomotion/Ground/Gasp58/Sequences",recursive=True):
        name = str(asset.asset_name)
        path = str(asset.package_name)
        if str(asset.asset_class_path.asset_name) == "AnimSequence" and "/ChWoman/" not in path and "/ChMan/" not in path:
            if name.startswith("M_Relaxed_") and any(token in name for token in ("Stand_Turn","Idle_Loop","Walk_Loop_F","Run_Loop_F","Walk_Stop_F")):
                paths[path].add("Stage")

rows = {}
for path, routes in sorted(paths.items()):
    if not stage and not any(k.startswith("Woman:") for k in routes):
        continue
    clip = u.load_asset(path)
    name = clip.get_name()
    alt = name if not name.startswith("A_") else "M_Relaxed_"+name[2:]
    matches = source[name] or source[alt]
    row = {"routes": sorted(routes), "woman": measure(clip,"woman"),
           "refs": sorted(str(x) for x in registry.get_referencers(path,deps) or [])}
    if stage or "Stand_Turn" in name or name in {"M_Relaxed_Stand_Idle_Loop","M_Relaxed_Walk_Loop_F","M_Relaxed_Run_Loop_F",
                                                   "A_Walk_Loop_F","A_Run_Loop_F","A_Stand_Idle_Loop"}:
        row["manny"] = measure(clip,"manny")
        if len(matches) == 1:
            row["source_path"] = matches[0]
            row["uefn"] = measure(u.load_asset(matches[0]),"uefn")
    rows[path] = row

(work/("stage_ground_posture_audit.json" if stage else "ground_posture_audit.json")).write_text(
    json.dumps({"databases":databases,"clips":rows},indent=2),encoding="utf8")

