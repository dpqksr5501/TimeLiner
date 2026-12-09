"""Bake the woman's Relaxed ground posture into existing animation sequences.

Run with Unreal's Python commandlet. SW_POSTURE_WORK contains ground_posture_audit.json
from audit_woman_ground_posture.py. Set SW_POSTURE_MODE to plan, apply, or verify.
Apply checks the planned source hashes and retains the originals for reproducible verification.
For incremental imports, SW_POSTURE_TARGETS can point to a JSON list of new package paths.
"""
import hashlib
import json
import math
import os
import shutil
import statistics
from pathlib import Path

import unreal

ROOT = Path(unreal.Paths.project_dir()).resolve()
WORK = Path(os.environ["SW_POSTURE_WORK"])
PLAN = WORK / "ground_posture_plan.json"
REPORT = WORK / "ground_posture_bake.json"
BACKUP = WORK / "BeforeGroundPosture"
MESH = "/Game/jiwon/Characters/ChWomanUE5/SKM_ChWoman_UE5"

# Maximum swing, a comfortable forward distance, and the distance for full swing.
# Movement keeps progressively more of the authored lean as gait speed increases.
POLICY = {"standing": (9.5, 1.0, 4.6), "walk": (5.0, 2.5, 5.7), "run": (2.5, 5.5, 8.5)}
PARENTS = {"spine_04": "spine_03", "spine_05": "spine_04", "head": "neck_02",
           "clavicle_l": "spine_05", "clavicle_r": "spine_05"}
LOWER = ("root", "pelvis", "thigh_l", "thigh_r", "calf_l", "calf_r", "foot_l", "foot_r",
         "ball_l", "ball_r", "ik_foot_root", "ik_foot_l", "ik_foot_r")
DIRECTION = ("head", "clavicle_l", "clavicle_r", "hand_l", "hand_r")
OBSERVED = (*LOWER, *DIRECTION, "spine_05")
POSE = unreal.AnimPoseExtensions
LIB = unreal.AnimationLibrary
WORLD = unreal.AnimPoseSpaces.WORLD
LOCAL = unreal.AnimPoseSpaces.LOCAL


def write(path, data):
    temp = path.with_suffix(".new")
    temp.write_text(json.dumps(data, indent=2), encoding="utf-8")
    temp.replace(path)


def package(path):
    return Path(path.removeprefix("/Game/") + ".uasset")


def digest(path):
    with path.open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def family(path, routes):
    if any(route.startswith("Man:") for route in routes):
        return None
    name = path.rsplit("/", 1)[1].removeprefix("M_Relaxed_").removeprefix("A_")
    if name.startswith("Stand_Turn_") or path.endswith("/Relaxed/Idle/A_Stand_Idle_Loop"):
        return "standing"
    if name.startswith("Walk_") or (name.startswith("Transition_") and "_to_Walk_" in name):
        return "walk"
    if name.startswith("Run_") or (name.startswith("Transition_") and "_to_Run_" in name):
        return "run"
    return None


def plan():
    audit = json.loads((WORK / "ground_posture_audit.json").read_text(encoding="utf-8"))
    target_list = os.environ.get("SW_POSTURE_TARGETS")
    targets = set(json.loads(Path(target_list).read_text(encoding="utf-8"))) if target_list else set(audit["clips"])
    assert targets <= audit["clips"].keys(), targets - audit["clips"].keys()
    rows = {}
    for path, data in audit["clips"].items():
        if path not in targets:
            continue
        group = family(path, data["routes"])
        if not group:
            continue
        minimum = {"standing": 1.9, "walk": 3.3, "run": 6.4}[group]
        if data["woman"]["median"][0] < minimum:
            continue
        rows[path] = {"family": group, "source_hash": digest(ROOT / "Content" / package(path)),
                      "routes": data["routes"], "referencers": data["refs"]}
    assert rows
    assert not PLAN.exists() and not REPORT.exists() and not BACKUP.exists()
    write(PLAN, rows)
    unreal.log(f"Posture plan contains {len(rows)} sequences")


def options():
    raw = unreal.AnimPoseEvaluationOptions()
    raw.set_editor_property("should_retarget", False)
    target = unreal.AnimPoseEvaluationOptions()
    target.set_editor_property("optional_skeletal_mesh", unreal.load_asset(MESH))
    target.set_editor_property("evaluation_type", unreal.AnimDataEvalType.COMPRESSED)
    return raw, target


def quat(rotation):
    return rotation.x, rotation.y, rotation.z, rotation.w


def multiply(a, b):
    x, y, z, w = a
    X, Y, Z, W = b
    return (w*X+x*W+y*Z-z*Y, w*Y-x*Z+y*W+z*X, w*Z+x*Y-y*X+z*W, w*W-x*X-y*Y-z*Z)


def inverse(q):
    return -q[0], -q[1], -q[2], q[3]


def angle_between(a, b):
    a, b = quat(a), quat(b)
    dot = sum(x*y for x,y in zip(a,b))
    return math.degrees(2*math.acos(min(1, abs(dot/math.sqrt(sum(x*x for x in a)*sum(x*x for x in b))))))


def get_world(pose, name):
    return POSE.get_bone_pose(pose,name,WORLD)


def shoulder_axis(left, right):
    side = left.translation-right.translation
    length = math.hypot(side.x,side.y)
    assert length > 1.0
    return side.x/length, side.y/length


def forward(sample):
    sx, sy = shoulder_axis(sample["clavicle_l"],sample["clavicle_r"])
    delta = sample["head"].translation-sample["spine_05"].translation
    return -sy*delta.x+sx*delta.y


def sample(clip, time, target):
    pose = POSE.get_anim_pose_at_time(clip,time,target)
    return {name:get_world(pose,name) for name in OBSERVED}


def metadata(clip):
    return (clip.get_play_length(), LIB.get_num_frames(clip),
            tuple(str(v) for v in LIB.get_animation_track_names(clip)),
            tuple(v.export_text() for v in LIB.get_animation_notify_events(clip)),
            tuple(v.export_text() for v in LIB.get_animation_sync_markers(clip)),
            clip.get_editor_property("enable_root_motion"), str(clip.get_editor_property("root_motion_root_lock")),
            clip.get_editor_property("force_root_lock"))


def angles(path, values, step, group):
    maximum, start, end = POLICY[group]
    weights = [max(0., min(1., (f-start)/(end-start))) for f in values]
    amounts = [maximum*t*t*(3.0-2.0*t) for t in weights]
    loop = "_Loop" in path
    radius = max(1, round(.10/step))
    offsets = range(-radius, radius+1)
    denominator = (radius+1)**2
    last = len(amounts)-1

    def at(i):
        return amounts[i % last if loop else min(last,max(0,i))]

    return [sum((radius+1-abs(d))*at(i+d) for d in offsets)/denominator for i in range(last+1)]


def posture_keys(clip, times, amounts, raw):
    keys = {name:([],[],[]) for name in PARENTS}
    for time, amount in zip(times, amounts):
        pose = POSE.get_anim_pose_at_time(clip,time,raw)
        x,y = shoulder_axis(get_world(pose,"clavicle_l"),get_world(pose,"clavicle_r"))
        half = math.radians(amount)/2
        upper = (x*math.sin(half),y*math.sin(half),0.,math.cos(half))
        lower = (x*math.sin(half*.25),y*math.sin(half*.25),0.,math.cos(half*.25))
        for bone, parent in PARENTS.items():
            local = POSE.get_bone_pose(pose,bone,LOCAL)
            parent_rotation = quat(get_world(pose,parent).rotation)
            rotation = quat(get_world(pose,bone).rotation)
            if bone == "spine_04":
                rotation = multiply(lower,rotation)
            elif bone == "spine_05":
                parent_rotation = multiply(lower,parent_rotation)
                rotation = multiply(upper,rotation)
            else:
                parent_rotation = multiply(upper,parent_rotation)
            positions, rotations, scales = keys[bone]
            positions.append(local.translation)
            rotations.append(unreal.Quat(*multiply(inverse(parent_rotation),rotation)))
            scales.append(local.scale3d)
    return keys


def compare(before, after):
    pairs = list(zip(before,after))
    return {
        "keys": len(pairs),
        "head_before_cm": statistics.median(map(forward,before)),
        "head_after_cm": statistics.median(map(forward,after)),
        "max_lower_body_change_cm": max((b[n].translation-a[n].translation).length() for a,b in pairs for n in LOWER),
        "max_lower_body_change_deg": max(angle_between(a[n].rotation,b[n].rotation) for a,b in pairs for n in LOWER),
        "max_head_shoulder_hand_rotation_change_deg": max(angle_between(a[n].rotation,b[n].rotation) for a,b in pairs for n in DIRECTION),
        "max_hand_translation_change_cm": max((b[n].translation-a[n].translation).length()
                                              for a,b in pairs for n in ("hand_l","hand_r")),
    }


def apply():
    assert not REPORT.exists() and not BACKUP.exists(), "Use Verify or a new plan. The original files are in BeforeGroundPosture."
    rows = json.loads(PLAN.read_text(encoding="utf-8"))
    for path,data in rows.items():
        assert digest(ROOT / "Content" / package(path)) == data["source_hash"], path
    for path in rows:
        relative = package(path)
        destination = BACKUP / relative
        destination.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(ROOT / "Content" / relative,destination)
        assert digest(destination) == rows[path]["source_hash"], destination

    raw, target = options()
    edited = {}
    for path, data in rows.items():
        clip = unreal.load_asset(path)
        assert isinstance(clip,unreal.AnimSequence), path
        original = metadata(clip)
        if not set(PARENTS).issubset(original[2]):
            data["skipped"] = "Required tracks are absent"
            continue
        step = original[0]/original[1]
        times = [i*step for i in range(original[1]+1)]
        before = [sample(clip,t,target) for t in times]
        values = [forward(row) for row in before]
        amounts = angles(path,values,step,data["family"])
        keys = posture_keys(clip,times,amounts,raw)
        controller = clip.controller
        controller.open_bracket("Bake Relaxed ground posture")
        try:
            for bone, tracks in keys.items():
                assert controller.set_bone_track_keys(bone,*tracks), (path,bone)
        finally:
            controller.close_bracket()
        after = [sample(clip,t,target) for t in times]
        metrics = compare(before,after)
        assert metrics["max_lower_body_change_cm"] < .025 and metrics["max_lower_body_change_deg"] < .10, (path,metrics)
        assert metrics["max_head_shoulder_hand_rotation_change_deg"] < .15, (path,metrics)
        assert metrics["max_hand_translation_change_cm"] < 2.25, (path,metrics)
        assert metrics["head_after_cm"] < metrics["head_before_cm"]-.04, (path,metrics)
        assert min(map(forward,after)) >= min(0.,min(values))-.30, (path,metrics)
        assert metadata(clip) == original, path
        data.update(metrics, max_correction_deg=max(amounts))
        # Save a repeatable compressed-pose signature after checking every key.
        data["saved_forward_cm"] = [forward(after[round(i*original[1]/8)]) for i in range(9)]
        edited[path] = clip
        unreal.log(f'{path}: {metrics["head_before_cm"]:.2f} -> {metrics["head_after_cm"]:.2f} cm')

    for path, clip in edited.items():
        assert unreal.EditorAssetLibrary.save_loaded_asset(clip,False), path
        rows[path]["baked_hash"] = digest(ROOT / "Content" / package(path))
    write(REPORT,rows)


def verify():
    rows = json.loads(REPORT.read_text(encoding="utf-8"))
    _, target = options()
    for path, data in rows.items():
        assert digest(BACKUP / package(path)) == data["source_hash"], path
        assert digest(ROOT / "Content" / package(path)) == data.get("baked_hash",data["source_hash"]), path
        if "baked_hash" not in data:
            continue
        clip = unreal.load_asset(path)
        duration,frames = clip.get_play_length(),LIB.get_num_frames(clip)
        measured = [forward(sample(clip,round(i*frames/8)*duration/frames,target)) for i in range(9)]
        assert max(abs(a-b) for a,b in zip(measured,data["saved_forward_cm"])) < .025, (path,measured)
    databases = sorted({ref for data in rows.values() if "baked_hash" in data for ref in data["referencers"]
                        if ref.startswith("/Game/Locomotion/Ground/Relaxed/Databases/")})
    candidates = {}
    for path in databases:
        database = unreal.load_asset(path)
        assert isinstance(database,unreal.PoseSearchDatabase), path
        count = database.get_num_animation_assets()
        assert count and all(database.get_animation_asset(i) for i in range(count)), path
        candidates[path] = count
    write(WORK / "ground_posture_reload.json",{"verified": sum("baked_hash" in row for row in rows.values()),
                                               "database_candidates": candidates})


{"plan":plan,"apply":apply,"verify":verify}[os.environ["SW_POSTURE_MODE"]]()
