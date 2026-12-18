"""UE Python. Apply just the T1 commander and its summon variant. Run audit() in a fresh process."""
from pathlib import Path
from shutil import copy2

import unreal as ue

ROOT = '/Game/GameplayAbilitySystem/Enemy/Balancing/T1/'
PROJECT = Path(ue.Paths.project_dir()).resolve()
LIB = ue.EditorAssetLibrary
EDIT = ue.MaterialEditingLibrary
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
BOSS = 'BP_T1Boss_Enemy'
CREW = 'BP_T1Boss_SummonedRanged'
ABP = 'Animations/ABP_T1Boss_Rifle'
AIM = 'Animations/AS_T1Boss_RifleAim'
COMBAT = 'T1_DA_GunnerCombat'
PANTS = 'Sengoku/MI_T1_CrewIndigo'
CLOTH = 'Sengoku/M_T1_CrewCloth'
BODY = 'Sengoku/SKM_SengokuCommander'
FX_SOCKET = 'Sengoku_FX'
ARRIVAL = 'VFX/M_T1_CrewArrival'
STREAK = 'VFX/M_T1Boss_ShotCylinder'
LASER_RADIUS_CM = 0.45


def asset(key, cls=None, factory=None):
    path = ROOT + key
    if cls and not LIB.does_asset_exist(path):
        folder, name = path.rsplit('/', 1)
        obj = TOOLS.create_asset(name, folder, cls, factory())
    else:
        obj = ue.load_asset(path)
    if not obj or (cls and not isinstance(obj, cls)):
        raise RuntimeError(path)
    return obj


def defaults(key):
    return ue.get_default_object(asset(key).generated_class())


def save(obj):
    if not LIB.save_loaded_asset(obj, False):
        raise RuntimeError(obj.get_path_name())


def arrival():
    mat = asset(ARRIVAL, ue.Material, ue.MaterialFactoryNew)
    EDIT.delete_all_material_expressions(mat)
    mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)

    def node(cls, x, y, **props):
        obj = EDIT.create_material_expression(mat, cls, x, y)
        for key, value in props.items():
            obj.set_editor_property(key, value)
        return obj

    inputs = {'UV': node(ue.MaterialExpressionTextureCoordinate, -850, -300),
              'Clock': node(ue.MaterialExpressionTime, -850, -130)}
    for i, (key, default) in enumerate([('Born', 0.0), ('Lifetime', 0.84), ('Vertical', 0.0)]):
        inputs[key] = node(ue.MaterialExpressionScalarParameter, -850, 50 + 170 * i,
                           parameter_name=key, default_value=default)
    ports = []
    for key in inputs:
        port = ue.CustomInput()
        port.set_editor_property('input_name', key)
        ports.append(port)
    code = (PROJECT / 'Scripts/Editor/SengokuArrival.hlsl').read_text(encoding='utf-8-sig')
    shader = node(ue.MaterialExpressionCustom, -380, -100, code=code, inputs=ports,
                  output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3, description='Deck ripples and motes')
    for key, source in inputs.items():
        if not EDIT.connect_material_expressions(source, '', shader, key):
            raise RuntimeError(key)
    if not EDIT.connect_material_property(shader, '', ue.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError('Arrival output')
    EDIT.recompile_material(mat)
    save(mat)
    return mat


def cloth_base():
    # The Fab base adds a tint to a red cloth texture. Dye the fabric by its
    # luminance and retain the original wraps, normal map, AO and roughness.
    if LIB.does_asset_exist(ROOT + CLOTH):
        return asset(CLOTH)
    base = LIB.duplicate_asset('/Game/Fab/Stylized_Warrior/Textures/M_RangedWarrior', ROOT + CLOTH)
    original = EDIT.get_material_property_input_node(base, ue.MaterialProperty.MP_BASE_COLOR)
    tint, texture = EDIT.get_inputs_for_material_expression(base, original)
    assert isinstance(tint, ue.MaterialExpressionVectorParameter)
    assert isinstance(texture, ue.MaterialExpressionTextureSample)
    ports = []
    for name in ['Albedo', 'Dye']:
        port = ue.CustomInput()
        port.set_editor_property('input_name', name)
        ports.append(port)
    dye = EDIT.create_material_expression(base, ue.MaterialExpressionCustom, -365, -410)
    dye.set_editor_property('inputs', ports)
    dye.set_editor_property('output_type', ue.CustomMaterialOutputType.CMOT_FLOAT3)
    dye.set_editor_property('description', 'Indigo cloth with undyed leg wraps')
    dye.set_editor_property('code', """
float mask = smoothstep(0.015, 0.07, Albedo.r - min(Albedo.g, Albedo.b));
return lerp(Albedo.rgb, Dye.rgb * (0.32 + 4.0 * Albedo.r), mask);
""")
    if not (EDIT.connect_material_expressions(texture, '', dye, 'Albedo')
            and EDIT.connect_material_expressions(tint, '', dye, 'Dye')
            and EDIT.connect_material_property(dye, '', ue.MaterialProperty.MP_BASE_COLOR)):
        raise RuntimeError('Cloth wiring')
    EDIT.delete_material_expression(base, original)
    EDIT.recompile_material(base)
    save(base)
    return base


def align_flash():
    # Local to the commander mesh. Never edit the shared mannequin skeleton.
    mesh = asset(BODY)
    anchor = mesh.find_socket('Gun')
    loc = anchor.get_socket_local_transform().transform_location(ue.Vector(68.59, 0.016, 8.695))
    socket = mesh.find_socket(FX_SOCKET)
    if not socket:
        socket = ue.SkeletalMeshSocket(outer=mesh)
        mesh.add_socket(socket, False)
        if not mesh.rename_socket(socket.socket_name, FX_SOCKET):
            raise RuntimeError('Unable to name commander FX socket')
        socket.set_socket_parent(mesh, anchor.bone_name)
    assert socket.get_outer() == mesh and socket.bone_name == anchor.bone_name
    local = anchor.get_socket_local_transform()
    local.translation = loc
    socket.set_socket_local_transform(local)
    assert mesh.find_socket(FX_SOCKET) == socket
    save(mesh)


def outfit():
    pants = asset(PANTS, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew)
    EDIT.set_material_instance_parent(pants, cloth_base())
    # UE 5.8's vector setter returns false unconditionally. Check the resulting parameter.
    cloth = ue.LinearColor(0.022, 0.046, 0.086, 0)
    EDIT.set_material_instance_vector_parameter_value(pants, 'Yellow', cloth)
    if EDIT.get_material_instance_vector_parameter_value(pants, 'Yellow') != cloth:
        raise RuntimeError('Missing cloth color')
    save(pants)
    mesh = defaults(CREW).get_editor_property('mesh')
    index = mesh.get_material_index('M_WarriorLegs')
    if index < 0:
        raise RuntimeError('Leg slot changed')
    materials = list(mesh.get_editor_property('override_materials'))
    materials += [None] * max(0, index + 1 - len(materials))
    materials[index] = pants
    mesh.set_editor_property('override_materials', materials)


def audit():
    assert ue.GunnerAnimationEditorLibrary.set_gunner_carry_pose(asset(ABP), asset(AIM), True)
    assert defaults(BOSS).get_editor_property('deck_patterns').get_editor_property('summon_material') == asset(ARRIVAL)
    assert defaults(BOSS).get_editor_property('deck_patterns').get_editor_property('reload_montage') is None
    assert defaults(CREW).get_editor_property('arrow_trail_material') == asset(STREAK)
    mesh = defaults(CREW).get_editor_property('mesh')
    assert mesh.get_material(mesh.get_material_index('M_WarriorLegs')) == asset(PANTS)
    cloth = EDIT.get_material_instance_vector_parameter_value(asset(PANTS), 'Yellow')
    assert 0 < cloth.r < cloth.g < cloth.b < 0.15
    ray = asset(COMBAT).get_editor_property('ray')
    assert abs(ray.get_editor_property('shot_radius') - LASER_RADIUS_CM) < 0.001
    assert asset(COMBAT).get_editor_property('fire_socket_name') == FX_SOCKET
    assert asset(BODY).find_socket(FX_SOCKET).get_outer() == asset(BODY)
    assert asset(PANTS).get_editor_property('parent') == asset(CLOTH)
    assert ray.get_editor_property('shot_material') == asset(STREAK)
    for key in [BOSS, CREW]:
        assert not defaults(key).get_editor_property('use_controller_rotation_yaw')
        movement = defaults(key).get_editor_property('character_movement')
        assert abs(movement.get_editor_property('rotation_rate').yaw - 200) < 0.001
    ue.log('T1_PRESENTATION_AUDIT_OK')


def main():
    for key in [BOSS, CREW, ABP, COMBAT, PANTS, ARRIVAL, BODY]:
        src = PROJECT / 'Content' / (ROOT[6:] + key + '.uasset')
        dst = PROJECT / 'Saved/SengokuPrep/BeforePresentation' / (key + '.uasset')
        if src.is_file() and not dst.exists():
            dst.parent.mkdir(exist_ok=True, parents=True)
            copy2(src, dst)
    if not ue.GunnerAnimationEditorLibrary.set_gunner_carry_pose(asset(ABP), asset(AIM), False):
        raise RuntimeError('Check slot, pose and spine layer before saving')
    save(asset(ABP))
    align_flash()
    outfit()
    defaults(CREW).set_editor_property('arrow_trail_material', asset(STREAK))
    boss = defaults(BOSS)
    settings = boss.get_editor_property('deck_patterns')
    settings.set_editor_property('summon_material', arrival())
    settings.set_editor_property('reload_montage', None)
    boss.set_editor_property('deck_patterns', settings)
    for key in [BOSS, CREW]:
        actor = defaults(key)
        actor.set_editor_property('use_controller_rotation_yaw', False)
        movement = actor.get_editor_property('character_movement')
        movement.set_editor_property('orient_rotation_to_movement', False)
        movement.set_editor_property('use_controller_desired_rotation', True)
        movement.set_editor_property('rotation_rate', ue.Rotator(pitch=0, yaw=200, roll=0))
        save(asset(key))
    combat = asset(COMBAT)
    combat.set_editor_property('fire_socket_name', FX_SOCKET)
    ray = combat.get_editor_property('ray')
    ray.set_editor_property('shot_radius', LASER_RADIUS_CM)
    ray.set_editor_property('shot_brightness', 4.5)
    combat.set_editor_property('ray', ray)
    save(combat)
    audit()


if __name__ == '__main__':
    main()
