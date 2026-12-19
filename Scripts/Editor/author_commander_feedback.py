"""Build T1 presentation from project-owned assets with UE Python. No changes to shared effects or sources."""
import math
import shutil
import wave
from array import array
from pathlib import Path

import unreal as ue

ROOT = '/Game/GameplayAbilitySystem/Enemy/Balancing/T1/'
OUT = ROOT + 'Sengoku/Audio'
FX = '/Game/Resources_Assets/Shooter_VFXPack/Particles/'
WORK = Path(ue.Paths.project_saved_dir()).resolve() / 'CommanderFeedback'
RATE = 44100


def load(path, cls):
    asset = ue.load_asset(path)
    if not isinstance(asset, cls):
        raise ValueError(f'{path} expected {cls} got {asset}')
    return asset


def source(path):
    task = ue.AssetExportTask()
    task.object = load('/Game/Audio/World/Waves/' + path, ue.SoundWave)
    task.filename = str(WORK / (path.replace('/', '_') + '.wav'))
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    task.exporter = ue.SoundExporterWAV()
    if not ue.Exporter.run_asset_export_task(task):
        raise RuntimeError(path)
    with wave.open(task.filename, 'rb') as f:
        if f.getsampwidth() != 2:
            raise ValueError('Expected signed 16 bit samples')
        channels, rate = f.getnchannels(), f.getframerate()
        raw = array('h', f.readframes(f.getnframes()))
    values = [sum(raw[i:i+channels])/channels for i in range(0, len(raw), channels)]
    peak = max(map(abs, values))
    start = next(i for i, v in enumerate(values) if abs(v) > peak * 0.045)
    return [v / peak for v in values[max(0, start - int(0.003 * rate)):]], rate


def mix(name, seconds, layers, drum=False):
    samples = [0.] * int(seconds * RATE)
    for (data, rate), speed, gain, delay, decay in layers:
        for i in range(int(RATE * delay), len(samples)):
            t = i / RATE - delay
            p = max(0., t * rate * speed)
            j = int(p)
            if j + 1 >= len(data):
                break
            samples[i] += (data[j] + (data[j+1]-data[j])*(p-j)) * gain * math.exp(-decay*t)
    if drum:
        # Two low, pitched strokes mark the command without obscuring the arrow cue.
        for delay, pitch, gain in [(0., 116., 0.5), (0.19, 82., 0.9)]:
            for i in range(int(delay*RATE), len(samples)):
                t = i/RATE-delay
                phase = 2 * math.pi * (t*pitch + 1.25*(1-math.exp(-45*t)))
                samples[i] += gain * (math.sin(phase)+0.27*math.sin(phase*1.55)) * math.exp(-8*t)
    peak = max(map(abs, samples))
    if peak < 0.001:
        raise ValueError(name)
    out = WORK / (name + '.wav')
    with wave.open(str(out), 'wb') as wav:
        wav.setparams((1, 2, RATE, 0, 'NONE', 'NONE'))
        pcm = array('h', (int(27600 * math.tanh(x * 1.8 / peak) * min(1., i/32., (len(samples)-i)/1600.))
                          for i, x in enumerate(samples)))
        wav.writeframes(pcm.tobytes())
    return out


def sound_bank():
    crack = source('Cannon/SW_Cannon_05')
    tail = source('Cannon/SW_Cannon_01')
    wood = source('Footsteps/WOOD/JUMP_LAND/WAV_UI_LAND_1')
    metal = source('Footsteps/METAL_1/JUMP_LAND/WAV_UI_LAND_2')
    paths = [
        mix('SW_CommanderShot', 1.02, [(crack, 1.83, 1., 0., 4.4), (tail, 1.23, 0.50, .008, 3.6),
                                      (crack, 1.48, .16, .095, 5.), (tail, 1.42, .09, .17, 5.)]),
        mix('SW_CommanderReady', .34, [(wood, 1.46, .82, 0., 9.), (metal, 1.79, .35, .095, 14.)]),
        mix('SW_CommanderCall', .83, [(wood, 1.23, .59, 0., 19.), (wood, 1.05, .81, .19, 14.)], True),
        mix('SW_CommanderWood', .34, [(wood, 1.55, 1., 0., 8.), (crack, 2.1, .48, .006, 34.)]),
        mix('SW_CommanderMetal', .38, [(metal, 1.46, 1., 0., 4.), (crack, 2.1, .34, .002, 30.)]),
        mix('SW_CommanderHit', .32, [(wood, .82, 1., 0., 10.), (tail, 1.5, .4, .005, 19.)])]
    tasks = []
    for path in paths:
        task = ue.AssetImportTask()
        task.automated = True
        task.replace_existing = True
        task.save = True
        task.filename = str(path)
        task.destination_path = OUT
        tasks.append(task)
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    return {p.stem: load(OUT + '/' + p.stem, ue.SoundWave) for p in paths}


def main():
    WORK.mkdir(exist_ok=True)
    c = load(ROOT + 'T1_DA_GunnerCombat', ue.GunnerBossCombatData)
    src = Path(ue.Paths.project_content_dir()) / (ROOT[6:] + 'T1_DA_GunnerCombat.uasset')
    if not (WORK / src.name).exists():
        shutil.copy2(src, WORK / src.name)
    sound = sound_bank()
    settings = dict(shot_sound=sound['SW_CommanderShot'], aim_sound=sound['SW_CommanderReady'],
                    command_sound=sound['SW_CommanderCall'], muzzle_flash_scale=0.68,
                    muzzle_flash=load(ROOT+'VFX/NS_T1Boss_MuzzleFlash', ue.NiagaraSystem),
                    smoke=load(FX+'MuzzleFlashes/P_MuzzleFlash_Smoke_01', ue.NiagaraSystem),
                    spatial_attenuation=load('/Game/GameplayAbilitySystem/Enemy/Audio/ATT_BossDeckPattern',
                                             ue.SoundAttenuation), commander_patterns=True, burst_shot_count=3)
    surfaces = {
        'character': (sound['SW_CommanderHit'], '/Game/Variant_Combat/VFX/NS_Damage', .36),
        'wood': (sound['SW_CommanderWood'], FX+'HitsAndExplosions/P_Hit_Smoke', .28),
        'metal': (sound['SW_CommanderMetal'], FX+'Update_1_1/P_Hit_Metal_01', .33),
        'water': (load('/Game/Audio/World/Cues/Cue_CannonWaterImpact', ue.SoundBase),
                  '/Game/Resources_Assets/Splash_Effects/Effects/NS_Hit_Splash_01', .32),
        'other': (sound['SW_CommanderWood'], FX+'HitsAndExplosions/P_Hit_Classic_01', .25)}
    for kind, (cue, effect, scale) in surfaces.items():
        item = ue.GunnerImpactFeedback()
        item.set_editor_property('sound', cue)
        item.set_editor_property('effect', load(effect, ue.NiagaraSystem))
        item.set_editor_property('scale', scale)
        settings[kind+'_hit'] = item
    burst = c.get_editor_property('burst')
    burst.set_editor_property('damage_coefficient', .44)
    burst.set_editor_property('lock_time', .44)
    burst.set_editor_property('post_attack_gap', .35)
    settings['burst'] = burst
    ray = c.get_editor_property('ray')
    ray.set_editor_property('shot_radius', .45)
    settings['ray'] = ray
    for key, value in settings.items():
        c.set_editor_property(key, value)
    if not ue.EditorAssetLibrary.save_loaded_asset(c, False):
        raise RuntimeError('Failed to save commander')
    ue.log('COMMANDER_PROFILE_SAVED ' + c.get_path_name())


if __name__ == '__main__':
    main()
