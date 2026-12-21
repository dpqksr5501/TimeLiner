"""Author the opt-in boss patterns, their dedicated montages, and presentation settings."""

import shutil
from pathlib import Path

import unreal


ROOT = "/Game/GameplayAbilitySystem/Enemy/Balancing/"
SAMURAI = ROOT + "T4/T4_BP_ShipBoss_Samurai"
ROGUE = ROOT + "T2/T2_BP_ShipBoss_Rogue"
GUNNER = ROOT + "T1/BP_T1Boss_Enemy"
LIBRARY = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
WHOOSH = "/Game/SoundEffect/WhooshSFXPackLite/Cues/Whooshes_SFX_Pack_Lite/"


def required(path):
    asset = unreal.load_asset(path)
    if not asset:
        raise RuntimeError(f"Missing {path}")
    return asset


def save(asset):
    if not LIBRARY.save_loaded_asset(asset, False):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def build_montage(folder, name, source, slot, strike_start=0.0, strike_contact=0.0,
                  section="None", duration=0.0, preserve_root_pose=False, authored_clip=None):
    clip_path = authored_clip or folder + "/AS_" + name
    clip = (required(clip_path) if authored_clip or LIBRARY.does_asset_exist(clip_path)
            else LIBRARY.duplicate_asset(source, clip_path))
    if not clip:
        raise RuntimeError(f"Could not copy {source}")
    clip.set_editor_property("additive_anim_type", unreal.AdditiveAnimationType.AAT_NONE)
    clip.set_editor_property("ref_pose_type", unreal.AdditiveBasePoseType.ABPT_NONE)
    clip.set_editor_property("ref_pose_seq", None)

    montage_name = "AM_" + name
    montage_path = folder + "/" + montage_name
    if LIBRARY.does_asset_exist(montage_path):
        montage = required(montage_path)
    else:
        factory = unreal.AnimMontageFactory()
        factory.set_editor_property("source_animation", clip)
        montage = TOOLS.create_asset(montage_name, folder, unreal.AnimMontage, factory)
    if not montage or not unreal.BossAnimationEditorLibrary.configure_deck_pattern_montage(
            montage, clip, slot, strike_start, strike_contact, section, duration):
        raise RuntimeError(f"Could not configure {montage_path}")
    if preserve_root_pose:
        # The bow clips turn into a side-on stance through the root track.
        # Keep that rotation in the pose. Actor motion extraction remains off.
        clip.set_editor_property("force_root_lock", False)
    save(clip)
    save(montage)
    return montage


def set_patterns(path, **settings):
    asset = required(path)
    cdo = unreal.get_default_object(asset.generated_class())
    profile = cdo.get_editor_property("deck_patterns")
    for key, value in settings.items():
        profile.set_editor_property(key, value)
    cdo.set_editor_property("deck_patterns", profile)
    save(asset)
    for key, value in settings.items():
        if cdo.get_editor_property("deck_patterns").get_editor_property(key) != value:
            raise RuntimeError(f"Could not verify {key} on {path}")


def backup_bosses():
    project = Path(unreal.Paths.project_dir()).resolve()
    backup = project / "Saved" / "BossDeckPatterns" / "Before"
    backup.mkdir(parents=True, exist_ok=True)
    for path in (SAMURAI, ROGUE, GUNNER):
        source = project / "Content" / (path.removeprefix("/Game/") + ".uasset")
        destination = backup / source.name
        if not destination.exists():
            shutil.copy2(source, destination)


def build_afterimage():
    path = ROOT + "T2/VFX/M_RogueAfterimage"
    if LIBRARY.does_asset_exist(path):
        return required(path)
    folder, name = path.rsplit("/", 1)
    material = TOOLS.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    if not material:
        raise RuntimeError(f"Could not create {path}")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("used_with_skeletal_mesh", True)
    edit = unreal.MaterialEditingLibrary

    def node(cls, x, y, **properties):
        value = edit.create_material_expression(material, cls, x, y)
        for key, prop in properties.items():
            value.set_editor_property(key, prop)
        return value

    rim = node(unreal.MaterialExpressionFresnel, -620, 50, exponent=3.2)
    shade = node(unreal.MaterialExpressionConstant3Vector, -650, -200,
                 constant=unreal.LinearColor(0.08, 0.025, 0.26, 1.0))
    edge = node(unreal.MaterialExpressionConstant3Vector, -650, -75,
                constant=unreal.LinearColor(1.4, 0.62, 3.0, 1.0))
    tint = node(unreal.MaterialExpressionLinearInterpolate, -280, -160)
    for source, pin in ((shade, "A"), (edge, "B"), (rim, "Alpha")):
        edit.connect_material_expressions(source, "", tint, pin)
    edit.connect_material_property(tint, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    face_alpha = node(unreal.MaterialExpressionLinearInterpolate, -280, 100, const_a=0.32, const_b=0.78)
    edit.connect_material_expressions(rim, "", face_alpha, "Alpha")
    fade = node(unreal.MaterialExpressionScalarParameter, -600, 285, parameter_name="Opacity", default_value=1.0)
    opacity = node(unreal.MaterialExpressionMultiply, -40, 145)
    edit.connect_material_expressions(face_alpha, "", opacity, "A")
    edit.connect_material_expressions(fade, "", opacity, "B")
    edit.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    edit.recompile_material(material)
    save(material)
    return material


def build_attenuation():
    folder = "/Game/GameplayAbilitySystem/Enemy/Audio"
    name = "ATT_BossDeckPattern"
    path = folder + "/" + name
    if LIBRARY.does_asset_exist(path):
        return required(path)
    asset = TOOLS.create_asset(name, folder, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    if not asset:
        raise RuntimeError(f"Could not create {path}")
    settings = asset.get_editor_property("attenuation")
    settings.set_editor_property("attenuate", True)
    settings.set_editor_property("spatialize", True)
    settings.set_editor_property("attenuation_shape_extents", unreal.Vector(190, 0, 0))
    settings.set_editor_property("falloff_distance", 1250.0)
    asset.set_editor_property("attenuation", settings)
    save(asset)
    return asset


def build_warning():
    folder = "/Game/GameplayAbilitySystem/Enemy/VFX"
    name = "M_BossDeckWarning"
    path = folder + "/" + name
    material = (required(path) if LIBRARY.does_asset_exist(path) else
                TOOLS.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew()))
    edit = unreal.MaterialEditingLibrary
    edit.delete_all_material_expressions(material)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)

    def node(cls, x, y, **properties):
        value = edit.create_material_expression(material, cls, x, y)
        for key, prop in properties.items():
            value.set_editor_property(key, prop)
        return value

    def wire(source, target, pin, output=""):
        if not edit.connect_material_expressions(source, output, target, pin):
            raise RuntimeError(f"Could not connect {pin}")

    inputs = {"UV": node(unreal.MaterialExpressionTextureCoordinate, -840, -260)}
    for i, (key, default) in enumerate((("BoundsCm", (280, 130, 0.90757)),
                                         ("Phase", (0.62, 0, 0)), ("Ink", (2.6, 0.34, 0.045)))):
        inputs[key] = node(unreal.MaterialExpressionVectorParameter, -840, -120 + 170 * i,
                           parameter_name=key, default_value=unreal.LinearColor(*default, 1.0))
    ports = []
    for key in inputs:
        port = unreal.CustomInput()
        port.set_editor_property("input_name", key)
        ports.append(port)
    code = (Path(unreal.Paths.project_dir()).resolve() / "Scripts/Editor/BossDeckWarning.hlsl").read_text(encoding="utf-8-sig")
    shader = node(unreal.MaterialExpressionCustom, -470, -130, description="Deck warning in cm",
                  output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4, inputs=ports, code=code)
    for key, source in inputs.items():
        wire(source, shader, key)
    rgb = node(unreal.MaterialExpressionComponentMask, -200, -130, r=True, g=True, b=True, a=False)
    alpha = node(unreal.MaterialExpressionComponentMask, -200, 40, r=False, g=False, b=False, a=True)
    wire(shader, rgb, "")
    wire(shader, alpha, "")
    # Fade over open water where the plane extends beyond the deck edge.
    depth = node(unreal.MaterialExpressionDepthFade, -460, 280, fade_distance_default=100.0)
    near = node(unreal.MaterialExpressionOneMinus, -190, 260)
    wire(depth, near, "")
    opacity = node(unreal.MaterialExpressionMultiply, 0, 90)
    wire(near, opacity, "A")
    wire(alpha, opacity, "B")
    if not (edit.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
            and edit.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)):
        raise RuntimeError("Could not wire deck warning output")
    edit.recompile_material(material)
    save(material)
    return material


def configure_presentation():
    attenuation = build_attenuation()
    bow = "/Game/Anim_Logic/Anim_Assets/Bow/Bow_Anims/"
    draw = build_montage(ROOT + "T1/Animations", "SignalDraw", bow + "Standing_Draw_Arrow_Anim",
                         "DefaultSlot", section="Draw", duration=1.0, preserve_root_pose=True)
    fire = build_montage(ROOT + "T1/Animations", "SignalFire", bow + "Shooting_Arrow_Anim",
                         "DefaultSlot", section="Fire", duration=1.65, preserve_root_pose=True)
    common = dict(warning_plane=required("/Engine/BasicShapes/Plane"),
                  warning_material=build_warning(), pattern_attenuation=attenuation)
    set_patterns(ROGUE, **common, rogue_afterimage_material=build_afterimage(),
                 rogue_wake_sound=required(WHOOSH + "Short/Standard/MOVEActv_Short_HA_WHOOSH_08_Cue"))
    set_patterns(SAMURAI, **common,
                 counter_sound=required(WHOOSH + "Short/Heavy/MOVEActv_ShortHeavy_HA_WHOOSH_01_Cue"),
                 ring_sound=required(WHOOSH + "Medium/Heavy/MOVEActv_MediumHeavy_HA_WHOOSH_04_Cue"))
    set_patterns(GUNNER, **common, signal_draw_montage=draw, signal_fire_montage=fire, signal_release_sound=required(
        WHOOSH + "Extra_Fast/Standard/MOVEActv_ExtraFast_HA_WHOOSH_03_Cue"))
    unreal.log("BOSS_DECK_PATTERN_PRESENTATION_AUTHORED")


def main():
    backup_bosses()
    folder = ROOT + "T4/Animations"
    guard = build_montage(folder, "Samurai_GuardCounter", None, "DefaultSlot", 0.32, 0.50,
                          authored_clip=folder + "/AS_Kabuto_Counter")
    ring = build_montage(folder, "Samurai_RingStrike", None, "DefaultSlot", 0.22, 0.39,
                         authored_clip=folder + "/AS_Samurai_RingStrike")
    set_patterns(ROGUE, rogue_feint=True, rogue_wake=True, rogue_arrival_sound=required(
        "/Game/Audio/World/Cues/Footsteps/Cue_Metal_Land"))
    set_patterns(SAMURAI, samurai_guard=True, samurai_ring=True, guard_montage=guard, ring_montage=ring)
    # T1 holds its carry pose through the recovery window.
    set_patterns(GUNNER, shots_before_reload=3, reload_montage=None, gunner_signal=True)
    configure_presentation()
    unreal.log("BOSS_DECK_PATTERNS_AUTHORED")


if __name__ == "__main__":
    main()
