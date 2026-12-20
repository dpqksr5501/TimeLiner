# 구현 문서 안내

최신 갱신: 2026-12-09. UE 5.8.4 `TimeLiner` 이관 검증 및 라이브 PIE QA 결과를 반영하여 이동·카메라·구르기·날씨·서버 빌드·서드파티 고지 문서를 보강했다. 사운드 통합·적 발 접촉·함선/물/날씨 음향 검증 요약은 2026-10-28, 갑판 적 생명주기·저장/복제·근접 전투·PCG·함선 편성의 기존 대조 기록은 2026-10-08 기준이다. 문서별 작성일·검증 범위를 함께 확인하며 전체 시스템을 이번에 다시 검증했다는 뜻은 아니다.

## 2026-12-09 UE 5.8.4 `TimeLiner` 이관·라이브 QA 반영 사항

- **동적 선박 갑판 관통 보정 (`SWMoverWalkingMode`)**: `BP_EnemyShip` 등의 얇은 동적 갑판(`DeckMesh_Simple`) 위에서 캡슐이 바닥에 관통한 채 `Walking`이 유지되던 현상을 천장 간섭 검사 포함 상향 보정 및 `LastFloorResult` / `LastFoundDynamicMovementBase` 동기화로 해결 (`Lvl_CY` 상갑판·선실·파도·점프·착지 재검증).
- **선체/지형 카메라 관통 방지**: [플레이어 수동 카메라 줌](Player_Manual_Camera_Zoom.md) · [카메라 장애물 정책](Camera_Obstacle_Policy.md) — `bDoCollisionTest = false` 수동 줌을 유지하면서 `USWCameraSpringArmComponent::bPreventHullAndTerrainClipping`으로 `ShipDeck`/`CameraObstacleMesh`/`ECC_WorldStatic` 관통만 차단.
- **Mover 방향 구르기 (`C` + WASD)**: [Player Roll MVP Handoff](Player_Roll_MVP_Handoff.md) — `SWPlayerLocomotion::ResolveDirectionalMoveWorld` 및 `ABasePlayer::ResolveMoverRollDirection`으로 컨트롤러 시점 기준 이동 입력 방향 구르기 및 정지 시 정면 폴백을 일치시키고 `Key.Default.C` `EventMagnitude`로 클라이언트·서버 예측 동기화. `USWMoverGroundAnimInstance`는 `bRollMontageOwnsFacing` 중 `OffsetRootBone`을 즉시 `Release`/바이패스하고, `FSWMoverMontageRootMove`는 `SWPlayerLocomotion::ComputeRollTurnYawRate`(`RollMaxTurnRateDegPerSec = 1200°/s`)와 0프레임 `SetActorRotation` 스냅 제거로 첫 입력부터 즉시 방향 이동과 부드러운 고속 회전을 함께 보장.
- **날씨 이벤트 스폰 가드 & 적선 풀 기상 우선순위**: `ASWNetworkWeatherActor::EnterSegment`에서 `GetPlayerPawn(0)` 준비 전 `WeatherEventCall` 호출 보류(`BP_WeatherEvent_Effect` `SpawnEmitterAttached` `Accessed None` 제거), `AEnemyShipBundlePool::ProcessTransitionQueue`의 `Wake` 우선 처리, `USWShipBoardingValidationLibrary::QueueRelocate` Mover 베이스 해제 적용.
- **이관 및 서드파티 고지**: [서버 빌드 가이드](../Scripts/SERVER_BUILD.md) 예제 경로 정리, [루트 README](../README.md) 및 [서드파티 고지](../THIRD_PARTY_NOTICES.md)에 외부 에셋 팩 확인 목록 추가.

## 현재 구현과 설정

| 내용 | 문서 |
| --- | --- |
| 플레이어 접촉 시 AI 밀림 예외 제거 | [적용 내용과 검증 결과](Player_AI_Collision_Prevention_Plan.md) · [1차 구현과 실측 기록](Player_AI_Collision_Plan.md) |
| 총잡이 보스 전체 구현 순서·에셋·검증 기준 (2026-10-31 재작성) | [총잡이 보스 전체 계획](../Planning/Gunner_Boss_Full_Implementation_Plan_2026-10-30.md) |
| BP_T1Boss_Enemy 전용 에셋 연결·직접 넣을 자산 | [T1 총잡이 구현 및 수동 작업](T1Boss_Gunner_Implementation_and_Assets.md) |
| 총잡이 발사 원통·Niagara 조절 및 갑판 적 Focus | [발사 효과와 갑판 Focus](Gunner_Shot_Cylinder_Niagara_and_Deck_Focus.md) |
| Player 끼임 감지·3초 홀드 탈출 설정 | [Player 끼임 복구 가이드](Player_Stuck_Recovery_Editor_Guide.md) |
| Lvl_CY 사운드 적용·음원 제작·2인 PIE·추가 에셋 목록 | [World audio 통합](World_Audio_Integration.md) |
| 플레이어 Notify·적 접촉·표면별 발소리 | [Foley 시스템](Foley_Audio_System.md) |
| 사운드 최종 자동화·출력 수치·미검증 범위 | [2026-10-28 검증 요약](validation/World_Audio_20261028.json) |
| 갑판 적 공통 책임·스폰·풀·복제 | [DeckEnemy 공통 구조](DeckEnemy_Core.md) |
| 휴면/Sight/슬롯/Room 복원 수동 확인 | [스폰 생명주기 검증](Deck_Enemy_Spawn_Refactoring_Editor_Test_Guide.md) |
| 원인 수정과 구현된 계약·남은 검증 | [생명주기 구현 상태](../Planning/Enemy%20On%20Ship/Deck_Enemy_Spawn_Lifecycle_Refactoring_Plan_2026-10-07.md) |
| 보행면 이동·스폰 구조 | [DeckWalk 구현](DeckWalk_Implementation.md) |
| 앵커·편성·보스 에디터 설정 | [앵커 설정 가이드](DeckWalk_Manual_Anchor_Editor_Setup.md) |
| 전투 BT와 쿨타임 재배치 | [Deck 전투 BT](DeckEnemy_Combat_BT_Design_2026-10-04.md) |
| Enemy 공통 기능·스탯 저장 | [BaseEnemy 공통 구조](BaseEnemy_Core.md) |
| Strength 피해 경로와 검증 기록 | [Strength 전투 가이드](Strength_Combat_Implementation_and_Editor_Guide.md) |
| 검 피격 후보·거절 사유 진단 | [검 피격 진단](Deck_Melee_Hit_Diagnosis.md) |
| 피격 연출·Capsule/Physics Asset 정책 | [Damage feedback and hurtboxes](Damage_Feedback_And_Animated_Hurtbox.md) |
| PCG Profile 적용 상태·PIE 절차 | [PCG 적용 가이드](PCG_Combat_Fix_Editor_Check.md) |
| PCG 생성·충돌 보존 근거 | [PCG 영향 검토](PCG_Biome_Collision_Impact_Review_2026-10-07.md) |
| 최신 LV_ET/Lvl_CY 편성·앵커 비교 | [레벨 비교](LV_ET_vs_Lvl_CY_EnemySpawn_Audit.md) |
| Lvl_CY 상세 스탯·배치와 조사 시점 | [Lvl_CY 설정 기록](Lvl_CY_EnemyShip_Editor_Setup_Audit.md) |

## 과거 진단과 설계 문서

[스폰 실패 진단](LV_ET_EnemySpawn_Pipeline_Diagnosis.md)은 리팩터링 전 휴면/풀 스탯 문제의 재현 기록이다. 그 실패 흐름을 현재 구현 동작으로 읽지 않는다. Planning의 설계 문서는 계획·구현 상태를 확인하고 해당 현재 구현 가이드를 우선한다. 과거 Test_Level 노드 수·BP 설정과 테스트 성공 기록은 그 실행 시점에 한정된다.

## 2026-10-08 점검에서 확인한 상태

- `ArtisticSW2026Editor / Win64 / Development` 빌드 성공.
- 두 저장 레벨 각각 EnemyShip 51척, BossSpawnPoint=20, Boss Encounter=false. LV_ET 티어 편성은 이름에 맞게 정리되어 있다.
- PCG_Biome Profile은 LV_ET=`PCGVolumeBounds`, Lvl_CY=`Custom`. Lvl_CY 추가 적용과 실제 피해/벽 차단 PIE가 남아 있다.
- 2026-10-07 실제 검 BP Capsule 테스트는 성공 기록이 있다. 기존 SharedHitResolver/MeleePayload 실패는 피격 진단 문서에 보존했다. 이번 정리에서는 전투 자동화를 재실행하지 않았다.
- 읽기 전용 레벨 조회 중 기존 `GCNS_Rogue_Arrival` BP 컴파일 오류가 기록되었다. C++ 빌드 성공을 에셋 전체 검증 성공으로 해석하지 않는다.
- 생명주기 변경의 실제 Sight·휴면·귀환·보스·멀티플레이·Room 복원 및 성능 측정은 남은 검증이다.

로컬 Saved 진단·백업은 Git 제외 경로다. 저장 결과의 핵심은 각 문서에 기록했고 임시 검사 파일은 푸시에 포함하지 않는다.
