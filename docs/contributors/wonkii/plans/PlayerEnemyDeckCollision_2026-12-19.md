# Player–Enemy 갑판 충돌 구현 계획

| 항목 | 내용 |
| --- | --- |
| 작성자 | wonkii |
| 작성일 / 최종 갱신 | 2026-12-19 / 2026-12-19 |
| 기준 브랜치 / 커밋 | `jwj-Conflict` / `b7ce3597f151` |
| 상태 | 1단계 계측·기준 관찰 완료 · 후속 진단 진행 중 |
| 관련 경로 | [현 브랜치 진단](../impl/PlayerEnemyDeckCollision_2026-12-19.md) · [검증 계획](PlayerEnemyDeckValidation_2026-12-19.md) · [개인 목차](../README.md) · [기존 충돌 재탐색 가이드](../../../DeckEnemy_Collision_Replanning_2026-10-09.md) |

일반 근접병이 접근해도 무입력 플레이어가 갑판 위에서 밀리지 않고, 공격과 의도된 넉백은 유지하는 것이 목표다. 현 브랜치의 계측 빌드와 기준 관찰을 완료했다. 이전 `JYU/detail`의 32.601 cm 관측값은 기준선 산출에서 제외한다. [1단계 완료 기록](../logs/2026-12-19_PlayerEnemyDeckCollision.md)

## 1. 서버에서 최초 접촉 경로 확인

관측된 Player 캡슐 접촉은 모두 적 공격 루트 모션 중에 발생했고 시작 침투는 없었다. 일반 보행 감속은 적용 보류한다. 전용 서버에서 관측한 피격 종료 후 속도 차이와 재시뮬레이션을 우선 추적하며, 무피격 정면 접근과 선박 이동을 분리해 기준을 보강한다.

- `HandleImpact`와 `GetPenetrationAdjustment` 진입 및 반환, 접근·측면 이동 BT의 실행 전후와 정리 직전을 같은 서버 시간·프레임에 연결해 기록한다. 적과 플레이어 식별자, Route 세대, 각자의 호스트·보행면·선박 로컬 위치·이동 베이스, 이동 모드와 입력, 공격 준비·commit·루트 모션·넉백 상태를 포함한다. Hit 컴포넌트, 법선, `bStartPenetrating`, 깊이, 선택된 보정 벡터 및 이동 이후 실제 위치를 남겨 요청된 보정과 실제 변위를 구분한다.
- `TickRoute`는 종점 도달 시 대기 중인 impact를 소비하기 전에 `Reached`를 반환할 수 있다. 접근 BT는 `AttackReady`가 참이면 `TickRoute`를 건너뛴다. 세대가 바뀌기 전에 기록해 BT 성공·정리와 CMC 접촉의 선후를 확인한다. 기존 `[DeckWalkBlocked]` 출력은 주석 처리되어 있고 CMC 관측도 일반 보행 상태로 제한되므로, 별도 진단 로그는 해당 필터 이전에 수집한다.
- [검증 계획](PlayerEnemyDeckValidation_2026-12-19.md)의 정지 플레이어 접근, 측면 이동, 이동 선박, 공격·외력 분리 장면에서 재현한다. 양쪽이 같은 호스트·보행면에 있고 적이 일반 보행할 때 캡슐 간격이 먼저 닫히는 증거가 있으면 2단계로 진행한다. 일반 보행 밖에서만 발생하거나 재현이 성립하지 않으면 이동 정책 변경을 중단하고 해당 상태와 미확인 항목을 진단에 남긴다.

근거 [Enemy CMC](../../../../Source/Enemy/Private/DeckAI/DeckEnemyCharacterMovementComponent.cpp) · [DeckWalkRouteComponent](../../../../Source/Enemy/Private/DeckAI/DeckWalkRouteComponent.cpp) · [접근 이동 BT](../../../../Source/Enemy/Private/Task/BTT_MoveToDeckWaypoint.cpp) · [측면 이동 BT](../../../../Source/Enemy/Private/Task/BTT_MoveAroundDeckTarget.cpp)

## 2. 일반 근접병 접근·측면 이동 감속

`BTT_SelectDeckWaypoint`의 전투 위치 선택과 `BTT_MoveAroundDeckTarget`의 측면 구간은 `PlanTargetDistanceRoute`를 사용한다. 종점 검사에는 캡슐 반경 합 + 10 cm가 적용되고 타깃 위치 재계획 기본값은 100 cm와 최소 0.35초다. 두 이동 Task가 공유하는 `TickRoute`의 기본 전방 검사값은 60 cm이며, 실제 길이는 남은 구간 거리와 `max(60 cm, MoveSpeed × 0.15초)`로 정한다. 현재 이동 입력 배율은 1.0이다.

1. 두 BT 호출부에서 일반 근접병의 전투 접근과 쿨다운 측면 이동에만 정책을 활성화한다. 서버에서 같은 시점의 갑판 좌표계로 양쪽 실제 캡슐 중심을 변환한다. 동일 호스트와 동일 보행면에 지지가 확인되면 수평 중심거리에서 스케일된 반경 합을 빼 표면 간격을 구한다. 이동 방향 중 플레이어에게 다가가는 성분에만 감속을 적용하고 접선·이탈 이동을 허용한다.
2. 현재 접근 속도, 유효 제동 및 프레임 여유로 정지거리를 산정한다. 이동 입력을 줄인 뒤에도 CMC 관성이 남으므로 실제 속도와 최저 간격으로 결과를 검증한다. 부족하면 일반 보행 중 안쪽 속도 성분만 줄이는 방식을 검토한다. GAS 이동 속도와 공격 사거리·LOS·공격 슬롯 판정은 유지한다. 플레이어 쪽으로 밀어 넣는 이동, 위치 강제 보정, 전역 CMC 제동 설정 변경은 피한다.
3. 의도적 감속·양보 대기를 기존 0.3초 상한 `NoProgress`와 구분한다. 느린 실제 진행을 유효 속도로 평가하고 대기에는 독립적인 제한 시간을 둔다. 플레이어가 물러나거나 안전 구간이 생기면 진행을 재개한다. 실제 blocking·침투는 기존 처리 흐름을 유지하고, 제한 시간 내 안전 이동이 불가능하면 기존 Goal·Claim 해제와 재계획을 사용한다. 대기를 `Reached` 또는 공격 준비로 처리하지 않는다.
4. 정지 대상, 정면 접근, 측면 유지, GAS Slow, 회전 중 선박에서 최저 간격과 침투·보정 발생, 정상 공격 진입·LOS, 대기 종료, 재계획 횟수를 비교한다. 목표 간격 때문에 유효 공격 위치에 닿지 못하거나 정상 진행이 반복 `NoProgress`로 분류되면 해당 단계의 설정·변경을 되돌린다. 이 단계에서 교차와 군집 검증까지 통과하면 후속 이동 정책은 추가하지 않는다.

근거 [목적지 선택 BT](../../../../Source/Enemy/Private/Task/BTT_SelectDeckWaypoint.cpp) · [근접 위치 계획](../../../../Source/Enemy/Private/DeckAI/DeckEnemyNavigationComponent.cpp) · [재계획 기본값](../../../../Source/Enemy/Public/DeckAI/DeckEnemyNavigationComponent.h) · [전방 검사 기본값](../../../../Source/Enemy/Public/DeckAI/DeckWalkRouteComponent.h) · [공격 사거리·LOS·슬롯 판정](../../../../Source/Enemy/Private/DeckAI/DeckEnemyCombatComponent.cpp)

## 3. 교차 접촉이 남을 때만 짧은 회피

- 같은 호스트·보행면에서 연속 서버 샘플의 로컬 상대 위치를 차분한다. 샘플 간격이 유효하고 수렴 중일 때만 상대 속도로 최근접 시간과 거리를 예측한다. 층·호스트 변경, 순간이동, 좌표계 또는 Route 세대가 바뀐 구간의 샘플을 폐기한다. 선체 운동과 서버 보정이 큰 프레임은 새 표본부터 시작한다.
- 예측 구간 안에서 반경 합과 여유 간격을 침범할 때 좌우 후보를 짧게 검사한다. 같은 지지면 해석, 난간·단차, 실제 캡슐 Sweep을 모두 통과한 후보만 사용한다. 양쪽이 막히면 제한 대기 뒤 기존 `Blocked` 재계획으로 복귀한다. 기존 보행 검사와 검사 예산을 사용하고 반복 교차 시 좌우 선택이 매 프레임 뒤집히는지 관찰한다.
- 캡슐 반경 35 + 35 cm, 표면 여유 15~25 cm, 감속 시작 중심거리 130~150 cm, 예측 0.10~0.20초는 첫 비교용 후보값이다. 각 변형의 실제 스케일 반경, 정지거리, 유효 무기 사거리와 LOS에서 먼저 확인한다. 교차 검증에서 개선이 없거나 좁은 곳에서 흔들림·대기가 늘면 교차 회피 변경만 되돌리고 2단계를 다시 검증한다.

근거 [보행면·캡슐 검사와 Claim](../../../../Source/Enemy/Private/DeckAI/DeckWalkAreaComponent.cpp) · [타깃의 보행면 해석](../../../../Source/Enemy/Private/DeckAI/DeckCombatTargetResolverComponent.cpp)

## 4. 군집 교착이 남을 때만 위치 분산

- 단일 적·교차 장면은 통과하지만 여러 적이 같은 좁은 구역에서 반복해서 멈추는 경우 적용한다. 기존 종점 Claim과 근접 공격자 수 제한을 유지하고, 기존 후보 점수에서 서로 다른 접근 각도의 유효 공격 위치를 우선한다. 통로를 비웠을 때 이동 재개와 대기 적의 공격 기회를 검증한다.
- 종점 분산 및 기존 재시도 지연 이후에도 통로 교착이 반복될 때만 짧은 통로 예약을 별도로 검토한다. 서버의 호스트·보행면 단위로 만료와 순위를 정하고, 통과 완료·Task 중단·사망·풀 반환·호스트 변경 시 해제한다. 만료 뒤 기존 재탐색으로 돌려보낸다. 이동 재개가 늦어지거나 한 적이 계속 밀리면 통로 예약부터 되돌린다.

근거 [기존 종점 예약](../../../../Source/Enemy/Public/DeckAI/DeckPointReservation.h) · [근접 공격 슬롯](../../../../Source/Enemy/Private/BaseEnemy.cpp) · [재시도 분산·세대 초기화](../../../../Source/Enemy/Private/DeckAI/DeckWalkRouteComponent.cpp)

## 5. 충돌·이동 베이스 경계와 중단 기준

- 전 단계에서 `TryGetSafePenetrationAdjustment`와 CMC 기본 보정 경로를 보존한다. 실제 바닥 컴포넌트를 따라가는 이동 베이스, 루트 모션 변위, 넉백·피격 외력은 분리해 검증한다. 이 상태에서만 문제가 재현되면 해당 이동 경로를 별도 범위로 진단한다.
- Pawn 응답의 일괄 `Ignore`는 금지한다. 채널 변경은 무기 Sweep, 화살과 `CombatHurtbox` 및 MovementCapsule 판정, 스폰의 `ECC_Pawn` 점유 검사, 보스 대시의 Pawn 조회·응답 복구 의존성을 확인한 다음 별도 변경으로 판단한다.
- 각 단계는 별도 변경으로 남기고 [검증 계획](PlayerEnemyDeckValidation_2026-12-19.md)의 동일 장면과 서버 로그로 직전 단계와 비교한다. 공격·LOS·피격, 난간·계단·층 이동, 원격 복제, 풀 재활성에 회귀가 생기면 마지막 변경을 되돌린 뒤 해당 장면을 재검증한다. 일반 보행의 목표 검증을 처음 통과한 단계에서 구현을 마친다.

근거 [이동 베이스](../../../../Source/ArtisticSWCore/Public/Movement/SWMovementBase.h) · [적 근접 무기](../../../../Source/Enemy/Private/Weapon/BaseWeapon.cpp) · [플레이어 검](../../../../Source/ArtisticSWCore/Private/Item/Weapons/SwordItem.cpp) · [화살 판정](../../../../Source/ArtisticSWCore/Private/Item/Projectiles/ArrowCollisionQuery.cpp) · [CombatHurtbox](../../../../Source/ArtisticSWCore/Private/Components/CombatHurtboxComponent.cpp) · [갑판 스폰](../../../../Source/Enemy/Private/DeckAI/DeckEnemySpawnerComponent.cpp) · [보스 대시](../../../../Source/Enemy/Private/GAS/Tasks/AbilityTask_BossSlashDashExecution.cpp) · [충돌 프로파일](../../../../Config/DefaultEngine.ini)
