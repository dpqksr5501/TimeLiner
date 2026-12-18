# Boss Attacks Core Guide

This document summarizes the **structure and runtime contracts** of the Rogue Boss BasicAttack and DashSlash systems.  
Detailed editor click paths, tuning examples, troubleshooting logs, initialization scripts, and automated test commands are intentionally omitted.

## 1. Overall Responsibility Structure

```text
Behavior Tree
  ├─ decides whether/which attack can start
  ├─ prepares destination data when required
  └─ activates the Gameplay Ability by tag

Gameplay Ability
  ├─ Commit / Cooldown
  ├─ Montage and action lifecycle
  ├─ movement and hit detection
  ├─ damage request
  └─ cancellation / cleanup

GameplayEffect
  └─ authoritative damage application

GameplayCue
  ├─ ability presentation: Telegraph / Path effects
  └─ confirmed-damage feedback: Impact / Hit effects
```

- `BTT_SelectBossDestinationPoint` prepares mobility destinations before Dash/Vanish abilities start.
- `BTT_ActivateBossAbility` activates the matching GA Spec and waits for that action to finish.
- BT conditions are primarily **start conditions**. After BasicAttack or DashSlash commits, ordinary BT branch aborts do not cancel the atomic action; GAS cancellation rules such as hit/death remain authoritative.
- Damage feedback cues are not fired simply because an attack started. Impact/Hit feedback is emitted after authoritative Health loss is confirmed.

### 갑판 추가 패턴

세 보스의 Class Defaults → **Boss / Deck Patterns**에서 패턴별로 활성화한다. 에셋 재생성이 필요하면 에디터에서 `Scripts/Editor/author_boss_deck_patterns.py`를 실행한다. 별도 설정이 없는 기존 보스는 이 패턴들을 선택하지 않는다.

- 로그의 단발 은신은 유효한 같은 층 위치가 있을 때 잔상과 실제 재등장 예고 또는 출발점 지연 베기를 선택한다. 연속 은신은 별도 동작을 유지한다. 출발점 타격과 재등장 후속 공격 사이에는 딜레이가 있다.
- 사무라이의 정면 가드와 고리 공격은 기존 근접 공격 결정에서 제안한다. 가드는 정면의 첫 유효타를 막고 방향을 유지한 채 반격을 예고한다. 측면·후면과 기존 머리 피격 기절은 일반 피해 경로를 사용한다. 고리는 표기된 안·바깥 경계 사이에만 피해가 있다.
- 추가 패턴의 시간과 명중은 서버가 결정한다. `UBossDeckPatternComponent`가 함선 로컬의 범위·방향과 서버 종료 시각을 복제한다. 피해에는 갑판 지지면, 엄폐, 공용 GAS 피해 규칙을 적용한다. `UGA_BossDeckPattern`과 단발 은신 능력이 각자 소유한 예고와 타이머를 종료할 때 정리한다.
- 로그의 가짜 잔상은 기존 스켈레탈 메시와 자세를 복사해 갑판에 붙인다. 예고가 끝나면 잔상도 제거한다. 지연 베기, 사무라이의 타격, 신호수의 발사는 서버가 판정을 처리한 뒤 짧은 발동 연출과 거리 감쇠가 적용된 효과음을 재생한다. 신호수의 궤적은 플레이어나 엄폐물에 닿으면 그 위치에서, 빗나가면 예고한 사선 끝에서 사라진다.
- 갑판 표시는 `M_BossDeckWarning`과 100cm 정사각형 평면을 사용한다. `Scripts/Editor/BossDeckWarning.hlsl`의 코드는 에셋 생성 시 머티리얼에 포함된다. 반지름, 사선 폭과 각도는 타격 판정과 같은 값으로 전달한다. 바닥 표시는 기본 공격 범위를 보여 주며, 실제 엄폐 판정은 발동 순간에 처리한다. 표시 에셋을 지정하지 않은 보스는 기존 선 표시를 사용한다.
- 보라색 잔상은 짧게 전진하며 사라진다. 실제 등장 위치는 교차하는 두 선으로 표시한다. 사무라이의 푸른 부채꼴은 가드, 바깥쪽으로 차오르는 주황색 부채꼴은 반격이다. 가드와 고리의 준비 구간은 가장 늦은 반격까지 한 번의 동작으로 이어진다.

---

## 2. BasicAttack Architecture

The Boss uses the dedicated `UGA_BossBasicAttack` for `GameplayAbility.BasicAttack` while the generic weapon melee ability remains available for normal enemy compatibility.

### Shared weapon data

`DA_Weapon > Item.EnemyWeapon.Sword` owns data shared by every Boss BasicAttack:

- `AttackRange`
- `DamageEffectClass`
- weapon impact cue / weapon combat data

Attack entries do **not** own individual attack ranges.

### Variable AttackSet

`DA_RogueBossBasicAttacks > Attacks` contains a variable-length list of attack variations.

Each entry mainly defines:

- Attack ID / Type
- Attack Montage and Play Rate
- Selection Weight
- optional timed HitScan window
- optional individual Cooldown
- optional close-range fraction of the equipped weapon's reach

`UGA_BossBasicAttack`:

1. builds the currently usable attack candidates;
2. excludes entries blocked by individual cooldowns;
3. can exclude the immediately previous attack when `Avoid Immediate Repeat` is enabled;
4. performs weighted selection;
5. plays the selected Montage;
6. applies the shared `Cooldown.Enemy.BasicAttack` plus any entry-specific cooldown.

Multiple Combo entries may share one cooldown tag to place the whole combo group on cooldown together.

Samurai's `ShortC` uses the existing `Anim_Samurai_Attack3_Montage` as the close sweep. The ability prefers it within 72% of weapon reach after applying cooldown and repeat avoidance. It has a separate six-second cooldown. The montage keeps its original hit window, and normal variations cover the rest of melee range.

---

## 3. BasicAttack Hit Detection

Two authoring paths exist; normally use only one per attack.

### Recommended: `ANS_HitScanWindow`

Place HitScan windows directly around the weapon-contact portions of the Montage.

- One window: target can be damaged once during that window.
- Multiple windows: suitable for Combo attacks.
- Starting a new window resets the already-hit target set, allowing the next swing to damage the same player again.

### Fallback: Timed HitScan Window

An AttackSet entry may instead define a normalized timed HitScan interval.

Do not combine the timed window with Montage HitScan windows for the same intended strike, because overlapping detection windows can duplicate attack evaluation.

---

## 4. BasicAttack Behavior Tree Flow

```text
Attack-range start condition
-> BTD_CanActivateAbilityByTag(GameplayAbility.BasicAttack)
-> BTT_ActivateBossAbility(GameplayAbility.BasicAttack)
```

Important settings/concepts:

- `Prefer Current Weapon Ability`: enabled
- `Require Preselected Destination`: disabled
- attack range comes from the equipped Sword
- the range condition determines whether the attack may **start**

Once the Montage has committed, the player leaving attack range does not cancel the BasicAttack. GAS-owned hit/death cancellation still applies.

---

## 5. DashSlash Runtime Architecture

`UGA_BossDashSlash` runs as a **ServerOnly** ability.

Gameplay progression is controlled by server-side section timing and timers, not AnimNotify gameplay events.

```text
Ability:
WindupEntering
-> WindupHolding
-> DashAttacking
-> WaitingForCompletion
-> Recovering
-> End

Montage:
Windup
-> WindupHold (loop)
-> DashSlash
-> DashHold (loop)
-> Recover
```

Required Montage sections:

- `Windup`
- `WindupHold`
- `DashSlash`
- `DashHold`
- `Recover`

The Montage is an **in-place FullBody** animation. Root Motion does not own the Dash movement.

---

## 6. DashSlash Timing & Completion Contract

`WindupHoldDuration` adds a server-controlled preparation hold after the normal Windup section.

When the Hold finishes, the server starts the `DashSlash` Montage section and actual Dash movement/damage evaluation together.

Movement completion and slash animation completion are independent:

```text
Arrive first
-> stop movement/damage
-> let DashSlash animation finish

Slash finishes first
-> stay in DashHold
-> wait for destination arrival

Both complete
-> Recover
-> Ability ends
```

This prevents network or frame timing differences from making animation completion incorrectly determine physical Dash completion.

Dash progress uses authoritative elapsed server time, while destination arrival remains the movement completion criterion.

---

## 7. Dash Destination & Moving-Ship Contract

The BT must prepare the destination before activating DashSlash.

```text
BTD_CanActivateAbilityByTag(GameplayAbility.Boss.DashSlash)
-> optional BTT_BossStrafe
-> BTT_SelectBossDestinationPoint(Purpose = Dash)
-> BTT_ActivateBossAbility(GameplayAbility.Boss.DashSlash)
```

Core destination rules:

- `DestinationPointId` is prepared before activation.
- invalid/default ID is `-1`.
- Dash requires sufficient minimum travel distance.
- `Require Dash Path Through Target` is enabled.
- Dash selection does not use the target-facing Front/Behind filter described for other mobility policies.

At Commit, DashSlash captures its start/end path in **HostShip-local space**.

During Windup:

- the Boss remains based on the moving Deck;
- its own AI movement / walking speed is locked;
- ship movement and tilt still carry the Boss correctly.

When Dash begins:

- movement state is restored;
- movement, Sphere Sweep, Telegraph, and execution-path presentation use the same committed local-space path;
- the Dash finishes at the committed endpoint.

This separates the Boss action from world-space ship motion.

---

## 8. Dash Collision & Damage

`DashDamageVolume` is provided natively by the Boss.

During Dash:

- Boss Capsule temporarily ignores `Pawn`;
- `DashDamageVolume` becomes `QueryOnly` and overlaps Pawns;
- the server additionally performs Sphere Sweeps between movement steps to prevent high-speed tunneling;
- each eligible Actor can receive damage only once per Dash.

On arrival, cancellation, hit/death interruption, or cleanup:

- Dash damage detection is disabled;
- the original Pawn collision response is restored.

---

## 9. DashSlash Presentation & Damage Feedback

### Path presentation

`GameplayCue.Path.Boss.DashSlash.Telegraph`
- active during Windup through an Infinite GameplayEffect;
- shows the committed upcoming path.

`GameplayCue.Path.Boss.DashSlash.Execution`
- uses a Duration GameplayEffect;
- keeps the executed path visible briefly after the Dash.

Both presentations use the same path data as the authoritative Dash.

### Damage feedback

`GameplayCue.Boss.Attack`
- optional attack-start presentation;
- not used as confirmed-damage feedback.

`GameplayCue.Boss.Hit`
- used when a player actually damages the Boss;
- executes only after Boss Health decreases;
- strong feedback is targeted to the instigating local player.

Weapon/Boss Impact Cue
- used when the Boss actually damages a player;
- the Impact Cue tag is carried with the outgoing Damage Spec;
- the victim ASC executes the cue after confirmed Health loss;
- target-local camera/VFX/audio therefore correspond to the actually damaged player.

No Health decrease means no confirmed-hit feedback cue.

---

## 10. Minimal Integration Checklist

### BasicAttack
- Boss has `UGA_BossBasicAttack`.
- `Basic Attack Set` points to `DA_RogueBossBasicAttacks`.
- Sword provides shared range/damage data.
- Combat BT contains the BasicAttack branch.
- Each AttackSet entry has a valid Montage and HitScan authoring method.

### DashSlash
- Boss has the Blueprint/native DashSlash ability only once.
- Dash Montage contains all five required sections.
- BT selects `DestinationPointId` before Dash activation.
- minimum-distance and path-through-target policies agree with the Dash ability.
- Dash uses the native damage volume and server Sweep logic.

### Multiplayer
Verify that:

- BasicAttack and Dash Montage phases appear consistently on clients;
- Dash converges to the server-authoritative destination;
- one Dash does not damage the same Actor repeatedly;
- AnimNotify does not drive duplicate Dash/damage gameplay;
- Impact/Hit feedback appears only after authoritative Health loss.
