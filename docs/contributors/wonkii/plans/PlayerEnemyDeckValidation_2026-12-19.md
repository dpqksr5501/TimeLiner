# Player–Enemy 갑판 충돌 검증 계획

| 항목 | 내용 |
| --- | --- |
| 작성자 | wonkii |
| 작성일 / 최종 갱신 | 2026-12-19 / 2026-12-19 |
| 기준 브랜치 / 커밋 | `jwj-Conflict` / `b7ce3597f151` |
| 상태 | 1단계 기준 관찰 완료 · 전체 검증 진행 중 |
| 관련 경로 | [LV_ET](../../../../Content/Level/EnemyTest/LV_ET.umap), [BP_ES_Mid_1](../../../../Content/GameplayAbilitySystem/Enemy/Balancing/Final/BP_ES_Mid_1.uasset), [Lvl_CY](../../../../Content/Level/Lvl_CY.umap), [UE 5.8 에디터 검증](../../../UE58_Editor_Verification.md) |

[갑판 충돌 진단](../impl/PlayerEnemyDeckCollision_2026-12-19.md) · [구현 계획](PlayerEnemyDeckCollision_2026-12-19.md) · [개인 목차](../README.md)

## 1. 기준과 PIE 준비

UE 5.8.3 CL 58210709에서 단계 1의 단독 및 네트워크 기준 관찰과 기존 자동화 검사 6개를 완료했다. 최초 접촉과 Player 변위 관측값은 [1단계 완료 기록](../logs/2026-12-19_PlayerEnemyDeckCollision.md)에 남겼다. 아래 비교 절차는 엔진 CL과 장면을 맞춘 반복 측정 및 후보 변경 검증에 사용한다.

- [ ] Launcher UE 5.8.4 CL 58902052를 기본으로 사용한다. A는 `jwj-Conflict` 기준 커밋, B는 같은 기준에 후보 변경을 적용한 상태로 구성한다. 다른 브랜치를 병합하지 않고 A/B의 엔진 CL, 계측, 에셋, PIE 설정을 맞춘다. 실행마다 `LogInit`과 커밋을 기록한다. 로컬 설치 및 과거 실행의 UE 5.8.3 CL 58210709는 별도 표본으로 관리한다. `JYU/detail` / `9eb7544e`의 32.601 cm는 과거 관측값이며, 이번 기준값은 A에서 다시 측정한다.
- [ ] `LV_ET`의 `BP_ES_Mid_1`에서 여성 Player와 `T1_BP_DeckMeleeEnemy`로 시작한다. Player의 Mover 활성화, 적의 CMC, 양쪽 캡슐 충돌 설정과 실제 갑판 베이스를 확인한다.
- [ ] 정상 PlayerStart로 시작해 빙의와 적함 활성화를 기다린다. 배 인스턴스의 Actor Tag `DebugShip_M_1`과 움직이는 갑판 아래 도착 컴포넌트의 Component Tag `DebugArrival`이 각각 유일한지 확인한다. 소유 플레이어 창에서 이동한 뒤 갑판 착지와 베이스 설정을 확인하고 계측을 시작한다. [적함 디버그 이동 가이드](../../../EnemyShip_Debug_Teleport.md)

  ```text
  SW.EnemyShip.Teleport DebugShip_M_1 DebugArrival
  ```

- [ ] 소유 클라이언트 콘솔에서 다음 표시를 켜고 영상에 남긴다. 각 명령을 다시 실행하면 해당 표시가 꺼진다. 정량 판정에는 프레임별 로그를 사용한다.

  ```text
  Mover.LocalPlayer.ShowCorrections
  Mover.LocalPlayer.ShowTrail
  Mover.LocalPlayer.ShowTrajectory
  show collision
  ```

## 2. 재현 순서와 대조군

- [ ] 최소 조건은 단독 PIE, 정지한 배의 갑판 중앙, 여성 Player와 보행 AI 근접병 1명이다. 같은 경로에서 적 없음, 정지한 적, 보행 AI를 차례로 확인한다. 무입력 구간과 정해진 입력으로 접근하는 구간을 기록한다.
- [ ] 조건마다 Player와 적의 갑판 로컬 시작점과 방향, AI 목표, 입력 순서와 시각, 선속·회전·파도 상태, 서버·클라이언트 틱률과 프레임 설정을 기록한다. 같은 조건은 매회 착지 및 AI 초기 상태부터 재설정한다.
- [ ] 최소 재현 조건에서 아래 축을 하나씩 바꾼다. 여러 축이 동시에 필요한 경우 조합을 추가하고 고정된 조건을 기록한다.

  | 축 | 확인할 조건 |
  | --- | --- |
  | 동작 | 무입력 플레이어에게 접근 → 정면 맞걷기 → 측면 교차. 공격·피격·구르기는 각각 따로 추가 |
  | 위치·밀도 | 중앙 기준에서 난간 근처와 다수 적을 각각 추가 |
  | 적함 | 정지 → 직진 → 선회. 파도 조건은 선속과 선회 상태를 고정해 추가 |
  | 실행 형태 | 단독 PIE → 전용 서버 + 클라이언트 2명. 서버, 소유자, 관찰자 로그 확보 |
  | 네트워크 | 정상망 → 지연·손실 모사. 예를 들어 90 ms 지연과 5% 손실을 적용하고 방향과 실제 설정을 기록 |

- [ ] 침투 시작 주체를 더 확인해야 하면 별도 진단 실행에서 대상 Player와 적 두 캡슐의 이동 스윕에만 상대를 상호 제외한다. 해당 실행 직후 원복하고 일반 A/B 결과와 따로 기록한다. 동일한 밀림이 지속되면 캡슐 접촉을 단독 원인으로 판단하지 않고 베이스 갱신, 입력 누락, 루트 모션을 각각 추적한다.

## 3. 프레임별 계측

| 확인 항목 | 기록할 값 |
| --- | --- |
| 공통 식별자 | 실행 ID, `ServerFrame`·`BaseSimTimeMs`(가능한 경우), 월드 시각과 틱, 역할(권한 서버·소유자·관찰자), Player·Enemy·베이스 개체와 컴포넌트 이름. CMC 이벤트는 같은 서버 틱의 Mover 프레임에 대응시킨다. |
| 적 CMC와 회피 | 첫 `bStartPenetrating` 프레임, `PenetrationDepth`(cm), 법선, 대상 컴포넌트, 해소 프레임과 지속 시간, 요청·적용된 이탈 변위, 이동 차단과 재계획. Player 캡슐 접촉과 `DeckMesh_Simple` 등 갑판 충돌을 구분한다. `[DeckWalkBlocked]` 출력은 주석 처리되어 있으므로 `BlockRoute` 및 적 CMC 충돌·침투 보정 경로에 동일한 임시 계측을 적용한다. [갑판 경로](../../../../Source/Enemy/Private/DeckAI/DeckWalkRouteComponent.cpp), [적 CMC](../../../../Source/Enemy/Private/DeckAI/DeckEnemyCharacterMovementComponent.cpp) |
| Player 위치와 베이스 | 이동 모드, 베이스 컴포넌트의 변환, 갑판 로컬 XY·Z를 기록한다. `SWMoverWalkingMode` 상향 보정의 적용 여부와 변위 및 `RefreshBasedFrame` 전후 값을 기록한다. 캡슐, `SyncState`, 메시 위치는 각각 수집한다. [Player 보행 및 베이스 갱신](../../../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp) |
| 롤백과 전투 | `OnPostSimulationRollback` 전후 위치와 복귀 프레임을 남기고, `bIsResimulating` 구간의 변위를 같은 프레임에서 대조한다. 입력 생성·소비 및 누락, 공격·피격·구르기 몽타주와 루트 모션·외력의 시각과 변위를 같이 남긴다. |

## 4. 비교 및 판정

- [ ] 재현 조건마다 A/B 각 10회 실행을 제안한다. 같은 관측 구간과 오차 허용 범위를 A 실행 전에 정한다. 시도 횟수, 접촉 발생 횟수와 재현 횟수를 각각 남긴다. A에서 재현하지 못하면 개선 판정을 보류한다.
- [ ] 접촉 1건마다 최대 침투 깊이와 지속 시간, 무입력 구간의 최대 갑판 로컬 밀림(XY·Z)을 계산한다. 서버와 소유자의 같은 시뮬레이션 프레임에서 캡슐 위치 오차 p95·최대를 비교한다. 롤백 횟수와 거리, 접촉 또는 보정 시작부터 정해 둔 허용 범위로 돌아와 안정될 때까지의 회복 시간을 기록한다. 구간 종료까지 회복하지 못한 사례도 남긴다.
- [ ] 재현 조건에서 B의 무입력 밀림이 감소하고, 대조군의 침투·위치 오차·롤백·회복 지표가 악화되지 않아야 한다. 이동 고착, 난간 이탈, 의도하지 않은 베이스 상실, 전투 동작 또는 판정 누락은 각각 0건이어야 한다.
- [ ] `Lvl_CY`에서 실제 적함 접근과 승선, 상갑판·선실·계단 이동, 점프와 착지, 근접병 교전 및 피격·구르기를 회귀 확인한다. 단독 및 전용 서버 2클라이언트 결과를 기록한다.
- [ ] 에디터 콘솔에서 기존 자동화 검사를 실행하고 각 등록명의 결과와 로그 경로를 남긴다. 실제 접촉과 롤백은 위 PIE 프레임 기록으로 검증한다.

  ```text
  Automation RunTests ArtisticSW.Enemy.DeckMVP.WaypointFollowsMovingDeck+ArtisticSW.Enemy.DeckMVP.PointReservationLifecycle+ArtisticSW.Enemy.Network.MVPPolicyDefaults+ArtisticSW.Mover.Locomotion.Gait+ArtisticSW.GAS.Roll.DirectionalInputResolution+ArtisticSW.GAS.HitReaction.PlayerConfiguration
  ```

## 결과 기록 양식

- 실행일 / 실행자 / 엔진 버전·CL / A·B 커밋 / 로그·영상 경로
- 조건 ID / 맵·배·Pawn / 시작점·방향 / AI 목표·입력 시각 / 선속·파도 / PIE·틱률·망 설정
- 관측 구간 / 안정 판정 허용 범위 / 최초 침투의 시도 ID·프레임·개체·컴포넌트 / 계측 파일

| 조건·A/B | 시도 / 접촉 / 재현 | 접촉 최대 침투 cm / 지속 ms | 무입력 밀림 XY·Z cm | 서버–소유자 오차 p95 / 최대 cm | 롤백 건수 / 거리 cm | 회복 시간 ms / 미회복 건수 | 고착 / 이탈 / 베이스 상실 / 전투 누락 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| A | | | | | | | |
| B | | | | | | | |

- `Lvl_CY` 회귀 결과 / 자동화 개별 결과 및 로그 / A/B 판정 및 근거 프레임
