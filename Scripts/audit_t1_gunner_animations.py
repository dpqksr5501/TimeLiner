"""Reload audit; no saving or gameplay changes."""
import unreal

FOLDER = '/Game/GameplayAbilitySystem/Enemy/Balancing/T1/'
ANIMS = FOLDER + 'Animations/'
bp = unreal.load_asset(FOLDER + 'BP_T1Boss_Enemy')
boss = unreal.get_default_object(bp.generated_class())
anim_bp = unreal.load_asset(ANIMS + 'ABP_T1Boss_Rifle')
assert boss.get_editor_property('mesh').get_editor_property('anim_class') == anim_bp.generated_class()
combat = boss.get_editor_property('combat_data')
component = boss.get_editor_property('mesh')
mesh = component.get_editor_property('skeletal_mesh_asset')
dedicated = FOLDER + 'Sengoku/'
commander = mesh.get_path_name().split('.')[0] == dedicated + 'SKM_SengokuCommander'
if commander:
    assert component.get_material(0) == unreal.load_asset(dedicated + 'M_SengokuCommander')
    assert mesh.get_editor_property('physics_asset')
    assert all(component.does_socket_exist(socket) for socket in ('Gun', 'Gun_Muzzle'))
    assert unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).get_lod_count(mesh) >= 3
    aim = unreal.load_asset(ANIMS + 'AS_T1Boss_RifleAim')
    poses = unreal.AnimPoseExtensions
    options = unreal.AnimPoseEvaluationOptions()
    options.set_editor_property('optional_skeletal_mesh', mesh)
    options.set_editor_property('evaluation_type', unreal.AnimDataEvalType.COMPRESSED)

    def check_join(a, t, b):
        before = poses.get_anim_pose_at_time(a, t, options)
        after = poses.get_anim_pose_at_time(b, 0, options)
        for bone in ('foot_l', 'foot_r', 'hand_l', 'hand_r', 'head', 'pelvis'):
            x = poses.get_bone_pose(before, bone, unreal.AnimPoseSpaces.WORLD)
            y = poses.get_bone_pose(after, bone, unreal.AnimPoseSpaces.WORLD)
            assert (x.translation - y.translation).length() < 0.1, (bone, a, b)
            dot = sum(getattr(x.rotation, k) * getattr(y.rotation, k) for k in 'xyzw')
            assert abs(dot) > 0.99999, (bone, a, b)


for name, suffix in [('basic', 'Shot'), ('burst', 'Burst')]:
    pattern = combat.get_editor_property(name)
    if commander:
        montage = unreal.load_asset(dedicated + 'AM_Sengoku' + suffix)
        clip = unreal.load_asset(dedicated + 'AS_Sengoku' + suffix)
        entry = pattern.get_editor_property('prepare_time') * pattern.get_editor_property('montage_play_rate')
        check_join(aim, entry % aim.get_play_length(), clip)
        check_join(clip, clip.get_play_length(), aim)
    else:
        montage = unreal.load_asset(ANIMS + 'AM_T1Boss_Rifle' + suffix)
    assert pattern.get_editor_property('montage') == montage
    assert pattern.get_editor_property('prepare_section') == 'Aim'
    assert pattern.get_editor_property('fire_section') == 'Fire'
    assert pattern.get_editor_property('recovery_section') == 'Recover'
    assert pattern.get_editor_property('lock_time') > 0
    assert unreal.GunnerAnimationEditorLibrary.audit_combat_assets(anim_bp, montage)
fire = unreal.load_asset(ANIMS + 'AS_T1Boss_RifleFire')
assert fire.get_editor_property('additive_anim_type') == unreal.AdditiveAnimationType.AAT_NONE
original = unreal.load_asset('/Game/Characters/Mannequins/Anims/Rifle/MM_Rifle_Fire')
assert original.get_editor_property('additive_anim_type') == unreal.AdditiveAnimationType.AAT_ROTATION_OFFSET_MESH_SPACE
ray = combat.get_editor_property('ray')
assert ray.get_editor_property('color') == ray.get_editor_property('locked_color')
assert ray.get_editor_property('color') != ray.get_editor_property('shot_color')
unreal.log('T1_GUNNER_ANIMATION_RELOAD_AUDIT_OK')
