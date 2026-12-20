"""Bake the T1 upper-body action against its entry and exit poses. Run with UE Python."""
import math
import unreal as ue


T1 = '/Game/GameplayAbilitySystem/Enemy/Balancing/T1/'
ANIMS = T1 + 'Animations/'
OUT = T1 + 'Sengoku/'
LIB = ue.EditorAssetLibrary
POSE = ue.AnimPoseExtensions


def multiply(a, b):
    x, y, z, w = a
    i, j, k, r = b
    return (w*i+x*r+y*k-z*j, w*j-x*k+y*r+z*i, w*k+x*j-y*i+z*r, w*r-x*i-y*j-z*k)


def quaternion(transform):
    r = transform.rotation
    return (r.x, r.y, r.z, r.w)


def mix(a, b, alpha):
    if sum(x*y for x, y in zip(a, b)) < 0:
        b = [-v for v in b]
    return normalize([x+(y-x)*alpha for x, y in zip(a, b)])


def normalize(q):
    length = math.sqrt(sum(x*x for x in q))
    if length < 0.00001:
        raise ValueError('Invalid bone rotation')
    return tuple(x/length for x in q)


def vector(a, b, alpha):
    return ue.Vector(*(x+(y-x)*alpha for x, y in zip((a.x, a.y, a.z), (b.x, b.y, b.z))))


def local(pose, bone):
    return POSE.get_bone_pose(pose, bone, ue.AnimPoseSpaces.LOCAL)


def bake(mesh, aim, source, dest, entry_time):
    raw = ue.AnimPoseEvaluationOptions()
    raw.set_editor_property('evaluation_type', ue.AnimDataEvalType.RAW)
    raw.set_editor_property('should_retarget', False)
    # Pelvis translations are authored in the aim clip's reference proportions.
    dest.set_editor_property('retarget_source_asset', aim.get_editor_property('retarget_source_asset'))
    frames = ue.AnimationLibrary.get_num_frames(source)
    start = POSE.get_anim_pose_at_time(aim, entry_time, raw)
    end = POSE.get_anim_pose_at_time(aim, 0, raw)
    poses = [POSE.get_anim_pose_at_time(source, i*source.get_play_length()/frames, raw)
             for i in range(frames+1)]
    bones = set(str(n) for n in ue.AnimationLibrary.get_animation_track_names(source))
    component = ue.SkeletalMeshComponent()
    component.set_skeletal_mesh_asset(mesh)
    upper = {'spine_01'}
    for index in range(component.get_num_bones()):
        name = component.get_bone_name(index)
        if str(component.get_parent_bone(name)) in upper:
            upper.add(str(name))
    if not {'hand_r', 'hand_l', 'head'}.issubset(bones & upper):
        raise RuntimeError('Incompatible upper-body hierarchy')
    controller = dest.controller
    controller.open_bracket('T1 commander pose continuity')
    try:
        for bone in sorted(bones):
            a, b = local(start, bone), local(end, bone)
            first, last = quaternion(local(poses[0], bone)), quaternion(local(poses[-1], bone))
            positions, rotations, scales = [], [], []
            previous = None
            for i, pose in enumerate(poses):
                u = i/frames
                alpha = u*u*(3-2*u)
                q = mix(quaternion(a), quaternion(b), alpha)
                if bone in upper:
                    x, y, z, w = mix(first, last, alpha)
                    delta = multiply((-x, -y, -z, w), quaternion(local(pose, bone)))
                    q = normalize(multiply(q, delta))
                if previous and sum(x*y for x, y in zip(previous, q)) < 0:
                    q = tuple(-x for x in q)
                previous = q
                rotations.append(ue.Quat(*q))
                positions.append(vector(a.translation, b.translation, alpha))
                scales.append(vector(a.scale3d, b.scale3d, alpha))
            if not controller.set_bone_track_keys(bone, positions, rotations, scales):
                raise RuntimeError('Track write failed for '+bone)
    finally:
        controller.close_bracket()


def duplicate(source, path):
    return ue.load_asset(path) if LIB.does_asset_exist(path) else LIB.duplicate_asset(source.get_path_name(), path)


def main():
    aim = ue.load_asset(ANIMS+'AS_T1Boss_RifleAim')
    source = ue.load_asset(ANIMS+'AS_T1Boss_RifleFire')
    mesh = ue.load_asset(OUT+'SKM_SengokuCommander')
    anim_bp = ue.load_asset(ANIMS+'ABP_T1Boss_Rifle')
    combat = ue.load_asset(T1+'T1_DA_GunnerCombat')
    for mode, label in [('basic', 'Shot'), ('burst', 'Burst')]:
        pattern = combat.get_editor_property(mode)
        entry = pattern.get_editor_property('prepare_time') * pattern.get_editor_property('montage_play_rate')
        dest = duplicate(source, OUT+'AS_Sengoku'+label)
        bake(mesh, aim, source, dest, entry % aim.get_play_length())
        original = ue.load_asset(ANIMS+'AM_T1Boss_Rifle'+label)
        montage = duplicate(original, OUT+'AM_Sengoku'+label)
        gap = pattern.get_editor_property('shot_gap')
        duration = min(0.2, gap) if mode == 'burst' and gap > 0 else 0.2
        lib = ue.GunnerAnimationEditorLibrary
        if not lib.configure_combat_montage(montage, aim, dest, duration) or not lib.audit_combat_assets(anim_bp, montage):
            raise RuntimeError('Invalid combat montage '+label)
        for asset in (dest, montage):
            if not LIB.save_loaded_asset(asset, False):
                raise RuntimeError(asset.get_path_name())
    ue.log('SENGOKU_MOTION_OK')


if __name__ == '__main__':
    main()
