# Player–Enemy 갑판 충돌 진단

| 항목 | 내용 |
| --- | --- |
| 작성자 | wonkii |
| 작성일 / 최종 갱신 | 2026-12-19 / 2026-12-19 |
| 기준 브랜치 / 커밋 | `jwj-Conflict` / `b7ce3597f151` |
| 상태 | 완료 |
| 관련 경로 | [LV_ET](../../../../Content/Level/EnemyTest/LV_ET.umap), [BP_ES_Mid_1](../../../../Content/GameplayAbilitySystem/Enemy/Balancing/Final/BP_ES_Mid_1.uasset), [Player 이동 코드](../../../../Source/ClassFeature/Private/BasePlayer.Mover.cpp), [갑판 경로 코드](../../../../Source/Enemy/Private/DeckAI/DeckWalkRouteComponent.cpp) |

## 진단 요약

2026-12-18 `JYU/detail` 로그에서 T1 근접병의 Character Movement Component(CMC)가 여성 Player 캡슐에 침투한 채 이동에 실패한 사례를 두 건 확인했다. `jwj-Conflict` 코드에도 Player Mover와 적 CMC가 이동하는 갑판에서 각각 캡슐 이동과 베이스 갱신을 처리하는 구조가 있다. 현재 브랜치의 접촉 재현, 최초 침투 방향, Player 위치 보정 또는 롤백 발생 여부는 미확인이다. [후속 1단계 결과](../logs/2026-12-19_PlayerEnemyDeckCollision.md)

## 기준 브랜치에서 확인한 구조

| 항목 | 코드 근거 |
| --- | --- |
| 충돌 프로필 | `Pawn`은 오브젝트 타입 `Pawn`, `QueryAndPhysics`이며 Pawn 응답은 기본 Block을 따른다. `CharacterMesh`는 Pawn을 Ignore한다. `AShip`은 `DeckMesh_Simple`과 `DeckMesh_Complex`에 `ShipDeck`을 적용하고 Pawn을 Block한다. [DefaultEngine.ini](../../../../Config/DefaultEngine.ini), [Ship.cpp](../../../../Source/WaterAndShip/Private/Ship.cpp) |
| Player 이동 | `ABasePlayer`의 C++ 기본값은 `bUseMoverLocomotion=false`다. 옵션이 켜지면 `InitializeMoverLocomotion`에서 `USWPlayerMoverComponent`를 등록하고 CMC의 이동 소유권을 Mover로 넘긴다. `USWMoverWalkingMode`는 Smooth Walking 실행 후 걸을 수 있는 동적 바닥의 수직 침투를 검사하고, 머리 위 여유가 있으면 캡슐과 동기화 상태를 올린다. `RefreshBasedFrame`은 베이스 이동 후 캡슐 위치를 읽어 캐시를 갱신한다. [BasePlayer.h](../../../../Source/ClassFeature/Public/BasePlayer.h), [BasePlayer.Mover.cpp](../../../../Source/ClassFeature/Private/BasePlayer.Mover.cpp), [SWMoverWalkingMode.cpp](../../../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp) |
| 갑판 적 이동 | `ADeckEnemy`와 `AShipBossEnemy`가 `UDeckEnemyCharacterMovementComponent`와 `UDeckWalkRouteComponent`를 사용한다. CMC는 충돌과 침투 보정 요청을 경로 컴포넌트에 전달한다. 경로 컴포넌트가 같은 갑판에서 안전한 수평 이탈 후보를 찾으면 해당 변위를 사용하고, 후보가 없으면 CMC 기본 보정으로 돌아간다. [DeckRangedEnemy.cpp](../../../../Source/Enemy/Private/DeckAI/DeckRangedEnemy.cpp), [ShipBossEnemy.cpp](../../../../Source/Enemy/Private/BossAI/ShipBossEnemy.cpp), [DeckEnemyCharacterMovementComponent.cpp](../../../../Source/Enemy/Private/DeckAI/DeckEnemyCharacterMovementComponent.cpp), [DeckWalkRouteComponent.cpp](../../../../Source/Enemy/Private/DeckAI/DeckWalkRouteComponent.cpp) |
| 경로 충돌 회피 | 권한을 가진 적의 일반 보행 중 최근 적 CMC 충돌이나 선행 캡슐 스윕을 확인하고, 차단 시 충돌 정보를 저장해 다음 경로 선택 시점을 정한다. 통과할 수 있으면 실제 바닥 컴포넌트를 이동 베이스로 삼고 갑판 좌표의 이동 방향을 월드 좌표로 변환해 입력한다. 기본값은 회피 활성, 선행 기준 거리 60 cm, 충돌 후 경로 선택 간격 0.25초, 차단 기억 1.25초다. 속도와 남은 경로 길이에 따라 스윕 거리가 달라지고, 반복 차단 시 재시도 간격이 늘어난다. `UDeckEnemyNavigationComponent`의 목표 갱신 기본값은 100 cm와 최소 0.35초다. [DeckWalkRouteComponent.cpp](../../../../Source/Enemy/Private/DeckAI/DeckWalkRouteComponent.cpp), [DeckWalkRouteComponent.h](../../../../Source/Enemy/Public/DeckAI/DeckWalkRouteComponent.h), [DeckEnemyNavigationComponent.h](../../../../Source/Enemy/Public/DeckAI/DeckEnemyNavigationComponent.h) |

`git diff HEAD 9eb7544e`에서 [LV_ET](../../../../Content/Level/EnemyTest/LV_ET.umap), [BP_ES_Mid_1](../../../../Content/GameplayAbilitySystem/Enemy/Balancing/Final/BP_ES_Mid_1.uasset), [여성 Player BP](../../../../Content/Blueprints/Player/BP_Player_Woman.uasset), [남성 Player BP](../../../../Content/Blueprints/Player/BP_Player_Man.uasset), [T1 근접병 BP](../../../../Content/GameplayAbilitySystem/Enemy/Balancing/T1/T1_BP_DeckMeleeEnemy.uasset)의 파일 차이는 없었다. [조총 보스 BP](../../../../Content/GameplayAbilitySystem/Enemy/Balancing/T1/BP_T1Boss_Enemy.uasset), [Player Mover 보행 코드](../../../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp), [갑판 경로 코드](../../../../Source/Enemy/Private/DeckAI/DeckWalkRouteComponent.cpp)에는 차이가 있다. 현재 `TickRoute`에는 보스 목표 감속용 `bBrakeAtGoal`이 없으며, `BlockRoute`의 `[DeckWalkBlocked]` 출력은 주석 처리되어 있다. [DefaultEngine.ini](../../../../Config/DefaultEngine.ini)의 차이는 `ServerDefaultMap` 한 줄이다.

## 이전 브랜치의 에디터 및 로그 기록

`JYU/detail` / `9eb7544e`에서 Unreal MCP로 PIE가 꺼진 상태의 `LV_ET`와 `DebugShip_M_1`(`BP_ES_Mid_1`)을 확인했다. 당시 남녀 Player, `T1_BP_DeckMeleeEnemy`, `BP_T1Boss_Enemy` BP 기본 객체의 캡슐은 모두 반경 35 cm, 반높이 90 cm, `ECC_Pawn`, `QueryAndPhysics`, Pawn 응답 Block, `SimulatePhysics=false`였다. Player는 `bUseMoverLocomotion=true`, 적은 `UDeckEnemyCharacterMovementComponent`였다. 경로 회피는 활성이고 선행 기준은 60 cm, 재계획은 0.25초, 차단 기억은 1.25초였다. 근접병의 목표 갱신은 100 cm와 최소 0.35초였다.

아래 시각은 `Saved/Logs/ArtisticSW2026.log`의 2026-12-18 기록이다. 로그의 `LogInit`과 조사 시 확인한 설치 `Build.version`은 UE 5.8.3 CL 58210709이다. 저장소의 표준 검증 대상은 UE 5.8.4 CL 58902052이다. [UE 5.8 검증 문서](../../../UE58_Editor_Verification.md)

| 로그 시각 | 이동 실패를 기록한 근접병 | 충돌 컴포넌트 | 침투 깊이 |
| --- | --- | --- | --- |
| 14:53:55.024 | `T1_BP_DeckMeleeEnemy_C_2` | `BP_ES_Mid_1_C_1.DeckMesh_Simple` | 2.171 cm |
| 14:53:59.229 | `T1_BP_DeckMeleeEnemy_C_0` | `BP_Player_Woman_C_0.CollisionCylinder` | 32.601 cm |
| 14:54:13.027 | `T1_BP_DeckMeleeEnemy_C_2` | `BP_Player_Woman_C_0.CollisionCylinder` | 0.837 cm |
| 15:06:57.959 | `T1_BP_DeckMeleeEnemy_C_0` | `BP_ES_Mid_1_C_1.DeckMesh_Simple` | 14.065 cm |

14:53:59.114의 경로 선택 실패는 다른 근접병(`T1_BP_DeckMeleeEnemy_C_9`)에서 발생했다. 같은 로그에 서버의 Network Prediction 입력 부족(`input stream starvation`) 기록도 있다. 경로 실패나 입력 부족이 위 캡슐 침투 또는 Player 위치 변화와 연결되는지는 확인되지 않았다.

## 가설과 확인할 항목

- Player Mover와 적 CMC가 이동 베이스를 서로 다른 시점에 반영하거나 한쪽이 먼저 전진하면서 상호 Block 캡슐의 시작 침투가 생길 수 있다. 어느 쪽의 어떤 이동 단계에서 침투가 처음 발생하는지와 적 회피 스윕이 그 직전에 어떤 결과를 냈는지 현재 브랜치의 같은 프레임에서 확인해야 한다.
- `DeckMesh_Simple` 침투는 갑판 형상과 베이스 이동을 추적할 근거다. 갑판 메시와 Player 캡슐의 충돌 기록을 각각 컴포넌트 이름으로 식별하고 시각과 변위를 대조해야 한다.
- Player 측 위치 변화가 재현되면 서버와 소유 클라이언트의 Mover 입력, 이동·충돌 결과, 베이스, 권한 위치 및 재시뮬레이션 기록을 대조해야 한다. 현재 기록만으로는 일반 충돌 정지, 베이스 보정, 네트워크 롤백 중 어느 동작이 있었는지 판정할 수 없다.

## Epic 참고 문서

[충돌 필터링](https://www.unrealengine.com/blog/collision-filtering?lang=en-US) · [Mover와 CMC 비교](https://dev.epicgames.com/documentation/en-us/unreal-engine/comparing-mover-and-character-movement-component-in-unreal-engine) · [네트워크 에뮬레이션](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-network-emulation-in-unreal-engine)

[개인 목차](../README.md) · [구현 계획](../plans/PlayerEnemyDeckCollision_2026-12-19.md) · [검증 계획](../plans/PlayerEnemyDeckValidation_2026-12-19.md)
