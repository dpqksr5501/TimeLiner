# 총잡이 발사 원통·총구 Niagara와 갑판 적 Focus

대상 보스: `/Game/GameplayAbilitySystem/Enemy/Balancing/T1/BP_T1Boss_Enemy`.

T1은 발사 0.5초 전부터 가는 붉은 선과 끝점을 표시한다. 발사 순간에는 금빛 섬광이 0.075초 동안 선을 따라 이동하고 주황색 잔광이 약해진다. 서버는 발사 시점에 즉시 판정한다. 공격 완료·취소·사망 때 선과 섬광을 함께 제거한다. 시작점은 전투 데이터의 `FireSocketName`으로 지정하며 T1은 전용 메시의 `Sengoku_FX`를 쓴다. 발사 뒤에는 충돌한 대상이나 함선의 로컬 지점을 따라간다.

## T1 지휘관과 지원병

- 조준선 끝점은 실제 충돌 위치에 표시한다. 확정된 방향에서 캐릭터가 벗어나면 점도 캐릭터를 따라가지 않는다. [허위 조준·연사·합동 공격](Gunner_Basic_Attack_and_Periodic_Summon.md)의 판정은 서버에서 처리한다.
- T1 전용 연출을 다시 생성하려면 기본 외형 설정 후 UE Python에서 `Scripts/Editor/author_commander_feedback.py`를 실행한다. 이 작업은 T1의 전투 데이터와 `Sengoku/Audio` 아래 전용 SoundWave 6개를 갱신한다. 원본은 프로젝트의 포성과 나무·금속 착지음이다. 지휘 신호에는 두 번의 북소리를 합성했다.
- 카메라에 가까우면 섬광이 작아지고 연기가 줄어든다. 탄착음과 효과는 캐릭터·목재·금속·물·기타 표면으로 나눈다. 허공에는 탄착 효과가 없다. 보스 피격음은 실제 직접 피해에만 재생하고 0.17초 안에 반복하지 않는다.

- `ABP_T1Boss_Rifle`은 이동 포즈 위에 `spine_01`부터 조준 자세를 합성한다. `GunnerFullBody` 슬롯은 이 결과 위에서 동작한다. T1의 `ReloadMontage`는 비워 두고 공격 사이에 1.65초 동안 기본 자세로 회복한다. 기존 공격 횟수와 중단 규칙은 유지한다.
- 조준 중 갑판 평면에서 몸 중심을 기준으로 회전한다. 105cm 이내에서는 방향을 유지하고 205cm까지 회전 속도를 점차 높인다. 최대 회전 속도는 초당 185도다. 방향을 고정한 뒤에는 함선의 회전만 반영한다.
- `BP_T1Boss_SummonedRanged`의 다리 재질과 화살 잔광은 해당 변형에만 설정한다. 소환 성공 시 `SummonMaterial`이 갑판을 따라 0.84초 동안 표시된다. 공격 범위 표시와 별개로 동작한다.
- UE Python에서 `Scripts/Editor/author_sengoku_presentation.py`를 실행하면 T1 전용 설정과 재질을 적용한다. 소환 셰이더 원본은 같은 폴더의 `SengokuArrival.hlsl`이다. 저장 후 새 세션에서 모듈의 `audit()`으로 연결을 검증할 수 있다.

공격 완료 동기화 변경 검증(2026-10-31): `Saved/GunnerAttackEndBeamBuild.log` 빌드 성공, `Saved/GunnerAttackEndBeamTestsReport/index.json` 자동 검사 3개 성공. 원통 검사는 긴 공격 중 1초 뒤에도 유지, 1초 이전 정상 완료 시 즉시 숨김/파괴, 취소 시 즉시 제거, 이동한 양 끝점 연결과 끝점 파괴 시 숨김을 포함한다. 기존 주기 소환과 타깃 유지 검사도 통과했다. 실제 PIE/멀티플레이 화면 검증은 미실행이다.

별도 확인: 이번 작업 전 08:53에 저장된 총잡이 BT에는 Task가 4개이며 Focus 서비스 전체 검사가 실패한다. 이전의 3개 Task/20초 Sequence 구조를 엄격히 요구하는 소환 에셋 검사도 실패한다(`Saved/GunnerAttackEndBeamAudit.log`, `Saved/GunnerAttackEndBeamVisualAudit.log`). 이 작업에서는 해당 BT 에셋을 보존했다. 이번 발사 표시 변경은 C++ 종료 처리와 그 검사에 적용된다.

## 직접 조절할 위치

보스의 Combat Data로 연결된 `T1_DA_GunnerCombat`을 연다.

| 설정 | 초기값 | 의미 |
|---|---|---|
| Ray → Shot Radius | 0.45cm | 월드 단위 반경 |
| Ray → Shot Color | 주황 | 발사 원통 색 |
| Ray → Shot Brightness | 4.5 | 발광 세기 |
| Ray → Pre Shot Show Time | 0.5초 | 예정 발사 시각보다 이 시간만큼 앞서 표시 |
| Ray → Shot Lifetime | 이전 값 보관 | 호환용 값. 현재 종료 시점은 공격 완료가 결정 |
| Ray → Shot Material | M_T1Boss_ShotCylinder | 수정/교체 가능한 Additive·Unlit 재질 |
| Presentation → Muzzle Flash | NS_T1Boss_MuzzleFlash | 발사마다 생성할 총구 Niagara |
| Presentation → Muzzle Flash Scale | 0.68 | T1 섬광 기본 배율 |

발사 전 표시는 서버의 예정 발사 시각으로 계산한다. 기본 단발은 0.6초 전, 연사는 0.44초 전에 방향을 고정한다. 경고선은 0.5초 전부터 나타난다. 발사 후 0.17초에 잔광이 사라지고 연사 중에는 동일한 표시 액터를 다시 사용한다. 공격이 끝나거나 중단되면 즉시 제거한다.

플레이어 전용 피격 능력은 좌우 전용 몽타주가 비어 있을 때 상체 피격 모션을 재사용한다. Mover와 CMC 모두 실제 피격 방향을 유지한다. 전용 몽타주를 연결하면 해당 방향의 에셋이 우선한다.

총구는 매 프레임 다시 조회한다. 조준을 고정한 공격에서 총구와 명중점 사이 거리가 150cm 미만이면 갑판 기준으로 고정한 방향과 실제 명중 거리를 잔광에 사용한다. 피격 동작으로 대상의 본이 총구를 지나가도 잔광이 반대로 꺾이지 않는다. 그 외에는 충돌 컴포넌트나 본의 로컬 좌표를 저장해 대상의 이동·회전을 따라가며, 허공을 쏘면 함선 로컬 좌표를 기준으로 유지한다.

조준 고정부터 발사 직전까지는 현재 총구에 함선 로컬 방향과 서버가 검사한 충돌 거리를 적용해 표시한다. 플레이어가 옆으로 피해도 경고선 방향은 고정된다. 공격 몽타주가 중단되면 예약 사격과 표시를 함께 해제한다.

원통은 충돌이 없는 시각 효과다. 피해 판정은 발사 순간의 기존 서버 Line Trace 1회이며, 이후 원통 갱신으로 피해를 추가 적용하지 않는다. `Thickness`, `Shot Thickness`, 준비 색상, `Shot Lifetime`, `End Presentation Lifetime`은 이전 데이터 호환용이다. 반경·색·밝기·발사 전 표시 시간은 계속 조절할 수 있으며, 발사 후 유지 시간은 공격의 Recovery Time을 따른다.

## 빠른 발사 후 복귀

단발 후딜을 1.2초에서 0.35초, 연사 마지막 후딜을 2.5초에서 0.5초로 변경했다. 단발의 후딜 후 공통 공격 대기는 0.6초에서 0.2초다. 실제 준비·고정·피해·발 수·쿨다운은 유지한다.

전용 단발/연사 몽타주의 Fire 세그먼트는 0.2초 이내에 반동 클립 전체를 재생하고 Recover 준비 자세로 넘어가도록 했다. 긴 Recover 루프를 유지하던 기존 후딜도 단축해, 빠르게 이동/다음 공격 판단으로 복귀한다. 원본 Rifle 클립, 총구 Niagara 크기, 원통 반경/색/밝기는 수정하지 않았다.

설정 적용 스크립트: `Scripts/tune_gunner_beam_and_recovery.py`. 변경 전 데이터/몽타주: `Saved/GunnerRecoveryTimingBackup`. 재로드 검사: `Scripts/audit_gunner_beam_window_and_recovery.py`.

표시 시간/빠른 복귀 변경 검증: `Saved/GunnerBeamWindowBuild.log` 빌드 성공, `Saved/GunnerBeamWindowAudit.log`에서 저장된 0.5초/1초 및 단발 0.35초/연사 0.5초 확인, `Saved/GunnerBeamWindowTestsReport/index.json` 자동 검사 2개 성공. 발사 전 경계, 발사 후 종료 경계, 연사 구간 겹침, 다음 긴 조준 중 숨김, 짧은 후딜 후 자동 제거 예약을 검사했다. 실제 PIE 화면 검증은 미실행이다.

재질 및 Niagara 경로: `/Game/GameplayAbilitySystem/Enemy/Balancing/T1/VFX`.

- `M_T1Boss_ShotCylinder`: 실제 Cylinder 메시에서 사용하는 발광 재질. `ShotColor`, `Brightness`, `Fade` 파라미터를 제공한다.
- `NS_T1Boss_MuzzleFlash`: 기존 `P_MuzzleFlash_01`을 전용 복제하고 MuzzleFlash01 이미터만 활성화한 간단한 섬광. 원본 효과는 보존했다. Niagara 에디터에서 수명·색·크기·스프라이트를 추가 조절할 수 있다.

Niagara는 서버 확정 사격에서만 클라이언트/호스트에 1회 생성한다. 전용 서버에서는 시각 효과를 만들지 않는다. 일회성 네트워크 연출은 패킷 손실 시 생략될 수 있지만 피해에는 영향이 없다.

## 갑판 적과 보스의 시선 유지

9개 Combat Subtree의 118개 Task에 기존 `Maintain Deck Combat Focus` 서비스를 각각 연결했다. 단발 SetFocus Task만 앞에 추가하는 대신 Task 진입 및 실행 중 0.1초 간격으로 같은 Focus 동작을 수행한다. 기존 그래프의 순서·레이아웃·Decorator·공격 선택은 보존한다. Controller Tick도 Task 전환 사이의 Focus를 복구한다.

적용 대상: 갑판 근접/원거리 Combat·NoAlarm 트리, Rogue·Samurai·기존 T1/T3 보스 트리, 총잡이 전용 트리.

- 처음 인식해 획득한 타깃만 유지한다. 보이지 않는 플레이어를 새로 선택하지 않는다.
- 일시적인 시야 상실이나 난간 가림 때 같은 갑판의 유효 추적 앵커가 있으면 현재 플레이어를 버리지 않는다.
- 공격 중 지연된 타깃 재평가에서도 같은 규칙을 사용한다.
- 시야를 잃은 뒤에는 주기적으로 추적 가능 여부를 검사하므로, 사망·파괴·갑판 이탈 시 영구 추적하지 않는다. 기존 짧은 추적 유예는 유지한다.
- 기존 ClearFocus Task가 전투 종료만으로 플레이어 시선을 끊지 않도록 했다. 일반 지상 적의 ClearFocus는 기존대로다.
- 총잡이 공격 중에는 공격 컴포넌트가 추적/고정 방향을 소유한다. Focus 서비스가 고정된 사선을 플레이어 쪽으로 다시 돌리지 않는다. 돌진·은신·스턴·넉백 방향도 강제로 덮지 않는다.

## 재현 및 검증

- 생성/연결: Editor 빌드 후 `Scripts/author_gunner_shot_and_deck_focus.py`.
- 저장 재로드 검사: `Scripts/audit_gunner_shot_and_deck_focus.py`.
- 자동 검사 묶음: `ArtisticSW.Enemy.ShotFocus`.
- 변경 전 Combat Data와 BT 복사본: `Saved/GunnerShotFocusBackup`.

실제 화면에서 원통 반경·밝기 및 총구 소켓 정렬을 확인하고 취향에 맞게 조절한다. PIE/멀티플레이 시각 검증은 별도 확인 대상이다.

2026-10-31 검증 결과:

- Editor Win64 Development 빌드 성공: `Saved/GunnerShotFocusFinalBuild.log`.
- 새 에디터 프로세스에서 원통 재질·Niagara 참조 및 9개 트리의 118개 Task 서비스 재로드 확인: `Saved/GunnerShotFocusAudit.log`, `GUNNER_SHOT_FOCUS_RELOAD_AUDIT_OK`.
- `ArtisticSW.Enemy.ShotFocus` 자동 검사 2개 통과: `Saved/GunnerShotFocusTestsReport/index.json`.
- ShotCylinder: 아래 후속 변경 전에는 발사 전용 표시와 시간 만료를 검사했다. 최신 검사는 조준 시작 표시, 이동한 총구/대상에 대한 연결, 공격 종료 시 즉시 제거를 검사하도록 변경했다.
- SightLossAndTaskRefresh: 일반 갑판 적과 총잡이 보스 각각에서 같은 갑판의 시야 상실 후 타깃 유지, Task 사이 Focus 복구, 갑판 이탈 시 타깃 해제 확인.

연속 연결 후속 검증도 통과했다: `Saved/GunnerLiveBeamBuild.log`, `Saved/GunnerLiveBeamTestsReport/index.json`(2개 성공). 새 ShotCylinder 검사는 조준 시작 표시, 이동한 현재 총구, 이동·회전한 대상의 로컬 충돌점, 두 끝점에 따른 원통 위치/길이 갱신, 후딜 중 유지, 끝점 파괴 시 숨김, 공격 완료 시 액터 즉시 제거를 확인한다. 2인 PIE 화면 검증은 미실행이다.
