# 플레이어 접촉 시 적 AI 위치 유지 계획

2026-12-20 · 구현 전 기준 `jwj-Conflict` / `f7b42f03906e` · 로컬 UE 5.8.3 CL 58210709

[구현 범위와 실측 결과](#구현-범위와-실측-결과)에서 최종 동작과 검증한 조건을 확인할 수 있다.

> 이 문서는 플레이어 분리 요청이 실패하거나 불가능할 때 적의 기본 침투 보정을 허용하던 1차 구현 기록이다. 현재는 이 예외를 제거했다. [후속 구현과 검증 결과](Player_AI_Collision_Prevention_Plan.md)를 참고한다.

## 목표와 경계

플레이어가 서 있는 적을 향해 계속 걸어도 적이 밀려나지 않아야 한다. 정면은 막히고 비스듬한 접근은 옆으로 흘러야 한다. 겹침이 생기면 안전한 공간이 있는 플레이어 쪽에서 해소한다. 양쪽이 벽이나 난간에 갇힌 경우에는 관통과 영구 끼임을 피하기 위해 기존 안전 복구를 허용한다.

대상은 `ABaseEnemy` 계열의 지상 근접·원거리 적, 갑판병, 선박 보스와 총잡이 보스다. 정지 및 일반 보행을 포함한다. AI가 선택한 추적·후퇴·회피, 공격 루트 모션, 대시, 피격·넉백, 사망, 선체 추종은 유지한다. 함선 자체, 대화 NPC, 적끼리의 충돌, PvP, 무기와 피격 판정은 변경 범위에서 제외한다.

## 확인한 동작과 원인 가설

| 경로 | 확인한 내용 |
| --- | --- |
| [플레이어](../Source/ClassFeature/Private/BasePlayer.cpp)와 [적](../Source/Enemy/Private/BaseEnemy.cpp) | 양쪽 CMC의 물리 상호작용과 밀기 힘은 이미 꺼져 있다. [기존 조사](contributors/wonkii/impl/PlayerEnemyDeckCollision_2026-12-19.md)에서 확인한 BP 캡슐은 물리 시뮬레이션을 하지 않고 서로 Pawn Block으로 설정돼 있다. 플레이어는 [Mover](../Source/ClassFeature/Private/BasePlayer.Mover.cpp) 또는 기존 CMC가 이동을 담당한다. |
| 일반 적 | UE의 `CharacterMovementComponent.cpp`와 `MovementComponent.cpp`에서 이동 시작 시 이미 겹치면 `GetPenetrationAdjustment`가 법선 방향 보정량을 계산하고 `ResolvePenetrationImpl`이 자기 캡슐을 움직인다. 상대가 플레이어여도 적이 먼저 처리하면 적이 이동할 수 있다. 단순한 비관통 Block에는 이 과정이 필요 없다. |
| [갑판 CMC](../Source/Enemy/Private/DeckAI/DeckEnemyCharacterMovementComponent.cpp)와 [갑판 경로](../Source/Enemy/Private/DeckAI/DeckWalkRouteComponent.cpp) | `ADeckEnemy`와 `AShipBossEnemy`가 공용으로 사용한다. `TryGetSafePenetrationAdjustment`는 조건을 만족하면 플레이어 충돌도 수평 이탈 후보로 검사한다. 시작 거리가 최소 5 cm여서 작은 겹침도 큰 변위가 될 수 있다. 후보가 없으면 엔진 보정으로 돌아간다. |

[12월 19일 계측](contributors/wonkii/logs/2026-12-19_PlayerEnemyDeckCollision.md)에서 확인한 플레이어 접촉 4건은 공격 루트 모션 중 발생했고 시작 침투는 0 cm였다. 과거 다른 브랜치의 침투 기록과 이번 증상 사이의 인과는 확인되지 않았다. 위 코드는 적을 이동시킬 수 있는 경로를 보여 준다. **재현 시 권한 서버의 플레이어 캡슐 충돌과 실제 적 변위를 함께 측정**해 원인을 판별한다. 일반 접촉에서 침투가 없으면 이동 입력, AI의 후퇴·경로 선택, 갑판 베이스, 클라이언트 보간을 각각 대조한다. [이전 계획](contributors/wonkii/plans/PlayerEnemyDeckCollision_2026-12-19.md)의 감속·군집 회피는 이번에 변경하지 않는다.

## 최소 변경 순서

1. **기준 시험부터 작성한다.** 평지에서 이동 명령과 공격을 끈 적의 CMC는 계속 틱한다. 플레이어의 실제 이동으로 정면·측면 접촉을 만들고, 별도 시험에서 1~3 cm 수평 겹침을 의도적으로 만들어 적이 먼저 보정하는 순서를 재현한다. 최초 접촉 전후의 양쪽 위치, 충돌한 컴포넌트, 침투 깊이, 실제 보정량을 기록한다. 강제 겹침과 자연 접근의 결과를 구분한다.
2. **적 CMC 한 곳에서 보정 주체를 결정한다.** `ABaseEnemy`의 `CharacterMovementComponentName`에 공통 적 CMC를 지정하고 `UDeckEnemyCharacterMovementComponent`가 이 클래스를 상속하게 한다. 기존 갑판·보스의 하위 클래스 지정과 갑판 계측의 `Super` 호출은 유지한다. 공통 `ResolvePenetrationImpl`은 모든 빌드에 적용한다. 기존 `ObserveMovementImpact`와 재계획, 일반 충돌의 정지·슬라이드는 유지한다.
3. **조건을 좁힌다.** 서버 권한, 살아 있는 지상 적, 상호 Block인 실제 플레이어 본체 캡슐, `bBlockingHit && bStartPenetrating`, 수평 측면 겹침을 모두 확인한다. 스케일이 반영된 반경과 실제 중심으로 현재 겹침을 재검사한다. AI의 목표 유무는 조건으로 쓰지 않는다. 수직 착지·바닥, 다른 Pawn·메시, 비행·수영·탑승, 공격 확정·루트 모션·피격·넉백·외력, 충돌 비활성 및 프록시는 기존 경로에 맡긴다.
4. **플레이어가 빠질 수 있는 경우에만 적의 보정을 막는다.** 플레이어가 적 반대 방향으로 겹친 거리와 작은 여유만큼 이동할 때 실제 캡슐 경로와 도착점, 보행면과 단차를 검사한다. 벽·다른 적·난간을 통과하거나 갑판 밖으로 나가는 후보는 거부한다. 안전하면 적의 이번 보정은 이동하지 않았음을 반환하고 플레이어 이동기가 겹침을 해소하게 한다. 적 CMC에서 상대의 위치를 직접 바꾸지 않는다. 같은 방향으로 계속 압박할 때 시간 경과만으로 적이 주기적으로 밀려서는 안 된다.
5. **정지 중에도 실제로 분리되는지 검증한다.** Mover와 CMC의 기본 해소가 부족하면 해당 플레이어 이동 단계에서 남은 겹침만 재검사하고 안전한 최소 수평 변위를 적용한다. [Mover 보행](../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp)의 경우 정적 바닥에서도 실행되도록 하고 캡슐, `OutputSync`, 바닥 결과와 동적 베이스를 함께 갱신한다. 보정 거리를 다음 프레임 속도로 누적하지 않는다. [기존 CMC](../Source/ClassFeature/Private/SWCharacterMovementComponent.cpp)는 Mover가 소유한 동안 중복 실행하지 않는다. `ABaseCharacter::IsEnemyCharacterForEffects()`로 적을 식별하면 ClassFeature에서 Enemy 모듈을 역참조할 필요가 없다.
6. **예외는 기존 안전 복구로 반환한다.** 중심이 일치해 방향을 정할 수 없거나 깊은 스폰 침투, 플레이어 이동 불가, 여러 장애물로 해소 실패 시 갑판의 안전 후보 및 엔진 복구를 보존한다. 보류 상태를 저장한다면 상대·풀 재사용·텔레포트·베이스 변경 시 폐기하고 무한 보류를 방지한다. `MaxDepenetrationWithPawn` 전역 변경, 충돌 무시, 매 틱 좌표 복원, 강제 속도 초기화는 적용하지 않는다.

## 검증 및 완료 기준

아래 수치는 첫 비교에 사용할 제안 기준이다. 기존 시험 결과와 구현 후 측정값은 구분해 기록한다.

| 시험 | 통과 기준 |
| --- | --- |
| 신규 `ArtisticSW.Enemy.PlayerCollision` 자동화 | 근접·원거리·갑판·보스 CMC 타입 확인. 실제 캡슐과 이동기를 사용해 동일 장면에서 적 먼저·플레이어 먼저, 무입력·지속 입력을 실행한다. 안전한 수평 겹침에서 적의 보정 변위는 0이고 플레이어는 2회 이동 업데이트 안에 분리된다. 벽·바닥·다른 적·전투 이동은 기존 복구를 유지한다. |
| 평지 및 갑판 PIE | 정지 적에 정면 5초 압박을 3회 반복한다. 입력 중 최대 및 종료 후 적의 수평 변위가 무입력 대조군 대비 1 cm 이내이고 누적 후퇴가 없어야 한다. 측면 교차, 달리기, 구르기, 후진 이탈에서 통과·지속 겹침·덜컹임이 없어야 한다. 갑판은 같은 배의 로컬 좌표로 비교한다. |
| 예외와 회귀 | 난간·계단·벽 모서리·두 플레이어·여러 적·풀 재활성에서 영구 끼임과 갑판 이탈이 없어야 한다. 길을 비우면 추적을 재개하고 공격, 대시, 피격, 넉백, 사망이 유지돼야 한다. |
| 네트워크 | 단독 PIE와 전용 서버 + 클라이언트 2명에서 권한·소유·관찰 측을 비교한다. 정지·직진·선회 중 서버 적의 로컬 위치와 플레이어 캡슐·동기화 상태를 확인한다. 지연·손실을 넣어도 반복 롤백, 위치 튐, 관통이 새로 발생하지 않아야 한다. |

UE 5.8 `ArtisticSW2026Editor Win64 Development` 빌드 후 신규 그룹과 `ArtisticSW.Enemy.MeleeEnemy.MVPDefaults`, `ArtisticSW.Enemy.RangedEnemy.Defaults`, `ArtisticSW.Enemy.DeckMVP`, `ArtisticSW.Enemy.BossMVP.Defaults`, `ArtisticSW.Enemy.BossMVP.DashSlashServerPhases`, `ArtisticSW.Player.Mover.DeckLiftVerification`, `ArtisticSW.GAS.HitReaction.PushWalkingResim`을 실행한다.

갑판 기준 장면은 `LV_ET`의 `DebugShip_M_1`이다. [PIE 실행 절차](contributors/wonkii/logs/2026-12-19_PlayerEnemyDeckCollision.md)와 [진단 스크립트](../Scripts/Diagnostics/DeckContactPIE.py)를 사용해 `-SWDeckContactProbe`에서 `HitActor`, `HitComponent`, `Resolve.Actual`, `EnemyLocal`, `Gap`, `RootMotion`, `HitPush`를 대조한다. 기존 자동 승선만으로 정지 적 압박 시험을 대체할 수 없으므로 접촉 유무를 확인한다. 마지막으로 `Lvl_CY` 실제 승선 회귀를 확인하고 실행하지 못한 조건은 별도 표기한다.

## 구현 범위와 실측 결과

서버의 [공통 적 이동 컴포넌트](../Source/Enemy/Private/EnemyCharacterMovementComponent.cpp)가 플레이어 본체와 가로로 겹친 경우에만 분리를 요청한다. [일반 적](../Source/Enemy/Private/BaseEnemy.cpp)은 이 컴포넌트를 직접 사용하고, [갑판병과 보스](../Source/Enemy/Public/DeckAI/DeckEnemyCharacterMovementComponent.h)는 기존 갑판 클래스에서 상속한다. Pawn 채널과 블루프린트 설정은 유지한다.

- [플레이어 이동 컴포넌트](../Source/ClassFeature/Private/SWCharacterMovementComponent.cpp)는 두 캡슐의 원통 부분이 겹치고 깊이가 작은 쪽 반경의 25% 이내일 때만 처리한다. 처음 적용한 보수적 기준으로, 깊은 스폰 겹침은 기존 엔진 복구로 처리한다. 분리 거리는 겹친 깊이에 0.25cm를 더한 값이다.
- 양쪽이 보행 중이고 서로 차단해야 한다. 플레이어의 이동 경로, 도착 공간, 중심 아래 지지면을 요청 시점과 이동 직전에 검사한다. 공격·피격·넉백 관련 상태, 막힌 경로, 지지면이 없는 경우에는 기존 보정을 유지한다. 겹치지 않은 일반 접근은 별도 보정이 없다.
- [Mover 보행](../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp)은 일반 보행 계산 후에도 겹침이 남아 있을 때만 플레이어 위치, 바닥, 베이스와 동기화 상태를 함께 갱신한다. 기존 CMC는 이동 처리 직전에 적용한다. 한 번의 요청은 다음 프레임까지 유효하고 보정 거리는 이동 속도에 더하지 않는다.

### 재현 방법

`LV_ET` 단독 PIE에서 임시 평면 위에 `BP_Player_Woman`과 `T1_BP_MeleeEnemy`를 같은 높이로 배치한다. 적의 행동 트리만 정지하고 이동 컴포넌트는 계속 실행한다. 두 캡슐의 반경 합은 70cm다. 350cm 거리에서 전진 입력을 주는 시험과, 중심 간 거리를 66cm로 맞추고 적에게 플레이어 방향 입력을 한 프레임 주는 시험을 구분한다. 후자는 강제로 겹친 직후를 변위의 기준점으로 삼는다. 단위는 cm이며, 양수는 적이 플레이어로부터 멀어지는 방향이다.

| 단독 PIE 조건 | 변경 전 적 변위 | 변경 후 적 변위 | 변경 후 관찰 |
| --- | ---: | ---: | --- |
| 정면 접근 | 0.000 | 0.000 | 변경 전 2.5초 1회, 변경 후 전진 입력 5.9초씩 3회. 세 번 모두 최대 변위 0, 종료 간격 0.100. 사이에 후진으로 이탈했다. |
| 강제 4cm 겹침, 플레이어 정지 | 4.125 | 0.000 | 첫 프레임은 CMC 이동 실패 로그 1건이 남았다. 두 번째 프레임(약 67ms)에 플레이어가 4.250 이동해 0.250 간격을 확보했다. |
| 강제 4cm 겹침, 플레이어 전진 | 0.000 | 0.000 | 첫 프레임에 플레이어가 4.080 이동했다. |
| 접촉 후 비스듬히 이동 | 미측정 | 0.000 | 플레이어가 측면으로 341.27 이동했다. |

이 비교에서 재현한 원인은 **이미 겹친 상태에서 적이 먼저 수행한 침투 보정**이다. 자연 접근 시험에서는 변경 전에도 적이 밀리지 않았다. 기존 플레이 중 모든 후퇴의 원인을 이 시험으로 확정할 수는 없다. 단독 PIE 로그는 로컬 `Saved/Logs/PlayerAIOriginal.log`와 `PlayerAIChanged.log`에 기록했다.

### 빌드와 자동화

UE 5.8.3 Win64 Development 에디터 빌드 성공. [신규 테스트](../Source/Enemy/Private/Tests/EnemyPlayerCollisionTests.cpp) 2건과 위에 지정한 이동·전투·갑판·네트워크 회귀를 포함해 22건이 통과했다(`Saved/Logs/PlayerAIRegressionA.log`). 일반 적과 갑판 적의 2cm 겹침에서 적이 먼저 보정해도 적 변위 0, 기존 CMC 플레이어 변위 2.25cm였다. 플레이어가 먼저 이동한 경우도 적 변위는 0이었다. 적이 공중이거나 공격 중일 때, 플레이어 뒤가 벽이거나 바닥이 없을 때, 적끼리 겹쳤을 때는 기존 복구가 작동했다.

## 설계 보완 · 움직이는 갑판에서 선체 추종이 막히는 경우

### 전용 서버 PIE에서 추가로 확인한 변위

로컬 `Saved/CheckPlayerAIDeck2.py`는 `LV_ET`에서 갑판병의 AI만 정지시킨 뒤 플레이어가 접근하도록 한다. `Saved/Logs/PlayerAIDeck2.log`의 권한 서버에서 `T1_BP_DeckMeleeEnemy_C_8`과 `BP_Player_Woman_C_0`은 같은 `BP_ES_Mid_1_C_1`의 상갑판에 있었다. 적의 베이스는 `BuoyancyRoot`, 플레이어의 베이스는 `DeckMesh_Simple`이었다.

| 프레임 | 적 갑판 좌표 X, Y (cm) | 캡슐 수평 간격 (cm) |
| --- | --- | ---: |
| 908 | 826.006, 114.401 | 0.062 |
| 909 | 805.806, 111.485 | 3.777 |
| 913 | 763.883, 108.065 | 22.229 |

이 구간에서 적의 속도와 보행 중 수평 변위는 0이었고 `Resolve.Actual`도 없이 갑판 기준 약 62.45 cm 뒤처졌다. 무입력 5초 대조군에서도 XY 변동이 11.627 cm였으므로 파도로 인한 캡슐 중심 변동과 접촉 직후의 누적 이탈을 분리한다. 기존 로그에는 선체 추종 스윕의 차단 대상이 없어 플레이어에 의한 차단 여부는 추가 계측으로 판정한다.

### 선체 추종 중 차단된 거리만 재시도

UE 5.8.3 `CharacterMovementComponent.cpp`의 `MaybeUpdateBasedMovement`는 물리 베이스 갱신을 물리 계산 뒤로 미룰 수 있다. `UpdateBasedMovement`는 발 위치 기준으로 새 월드 좌표를 구해 스윕하고 목표에 도달하지 못하면 `OnUnableToFollowBaseMove`를 호출한다. 이때 베이스 제외 플래그가 유지되고 기본 콜백은 비어 있다. 한편 Mover의 `BasedMovementUtils.cpp`에서 `ApplyMovementBaseChange`는 플레이어의 바닥 접점과 월드 오프셋으로 별도 스윕한다. 두 이동기가 같은 선체 변환을 적용하는 시점이 다르면 상대의 이전 위치가 경로를 가로막을 수 있다.

1. [갑판 적 CMC](../Source/Enemy/Private/DeckAI/DeckEnemyCharacterMovementComponent.cpp)의 `OnUnableToFollowBaseMove`에서만 처리한다. 일반 보행·루트 모션 스윕과 지상 적의 동작은 유지한다. 권한 서버에서 유효한 보행 중인 양쪽 본체 캡슐의 상호 Block과 차단 Hit를 확인하고, 실제 양쪽 이동 베이스의 소유 선박이 같은지 비교한다. 베이스 컴포넌트 포인터의 일치만 요구하면 위 사례가 누락된다. 공중·탑승·사망·전투 이동, 다른 배, 베이스 상실, 비정상적으로 큰 순간이동은 제외한다.
2. 적의 목표는 `OldLocation + DeltaPosition`이며 재시도 거리는 여기서 현재 위치를 뺀 값이다. 플레이어가 **먼저 갱신됐다면** 현재 캡슐을 기준으로 목표가 안전한지 확인한다. **아직 갱신 전이라면** 플레이어의 `LastFoundDynamicMovementBase`에 있는 바닥 접점을 최신 베이스 변환으로 옮기고 월드 오프셋을 더해 같은 시점의 예상 위치를 구한다. 기존 CMC도 유효한 베이스 정보가 있어야 한다. 예상 위치로 플레이어를 직접 옮기지 않는다. 한쪽의 갱신 순서를 고정 가정하지 않는다.
3. 두 캐릭터가 같은 시점에 놓였을 때 서로 지나치거나 깊이 겹치는 경우, 플레이어의 예상 경로가 벽에 막히거나 베이스를 신뢰할 수 없는 경우에는 재시도를 생략한다. 일시적인 좌표 차이로 판단되면 적의 이동 컴포넌트에서 해당 플레이어 캡슐 하나만 `IgnoreComponentWhenMoving`으로 제외하고 현재 회전으로 `MoveUpdatedComponent`를 한 번 더 스윕한다. 기존 제외 목록을 보존하고 이번에 추가한 항목만 즉시 복구한다. 다른 플레이어·적·벽·난간이 막으면 그 지점에서 멈춘다. `bFastAttachedMove`나 비스윕 순간이동을 사용하지 않는다.
4. 양쪽 베이스 갱신이 끝난 뒤 실제 간격을 확인한다. 이전 좌표와 비교해 일시적으로 겹쳤다는 이유만으로 플레이어를 밀지 않는다. 실제 얕은 겹침이 남으면 [플레이어 분리 검사](../Source/ClassFeature/Private/SWCharacterMovementComponent.cpp)로 안전 경로를 재확인하고, 해소가 불가능하면 기존 안전 복구를 유지한다.

### 원인 판정과 회귀 검증

`-SWDeckContactProbe`를 켜고 [기존 계측](../Source/Enemy/Private/DeckAI/DeckContactProbe.cpp)의 `SWDeckContact::Sample`에 `Base.Blocked`(최초 Hit와 남은 변위), `Base.Retry`(최초 Hit와 재시도 실측 변위), 재차 막힌 경우 `Base.RetryBlocked`(두 번째 Hit와 미달 거리)를 기록한다. 같은 서버 프레임·적·`HitActor`·`HitComponent`로 연결하고 플레이어의 `RefreshBefore/After` 순서를 대조한다. 차단 대상이 선체나 다른 적이면 플레이어 예외를 확대하지 않는다.

정지·직진·선회하는 배에서 무입력과 3회 반복 압박을 비교한다. 양쪽 갱신 순서를 바꿔 같은 배의 일시적 차단에서만 잔여 거리가 복구되고 일반 이동 시에는 즉시 다시 차단되는지 확인한다. 평가는 양쪽 갱신 완료 후 갑판 기준 **발 위치**와 재시도 미달 거리로 한다. 장애물이 없는 경우 접촉으로 인한 추가 수평 이탈은 대조군 대비 1 cm 이하를 목표로 한다. 벽·다른 배·공중 플레이어·두 번째 차단물·사전 등록한 제외 목록을 자동화에 포함한다. 간격이 지속적으로 음수가 되거나 통과·난간 이탈·반복 서버 보정이 생기면 실패로 기록한다.

### 선체 추종 구현과 전용 서버 결과

[갑판 이동 컴포넌트](../Source/Enemy/Private/DeckAI/DeckEnemyCharacterMovementComponent.cpp)는 선체를 따라갈 때 플레이어가 막은 잔여 이동만 한 번 더 스윕한다. 같은 배에 서 있는 두 캐릭터의 갱신 시점을 맞춰 비교한다. 한 번의 선체 이동 또는 플레이어의 예상 이동이 100cm를 넘거나, 예상 위치에서 겹침이 1cm를 넘거나, 서로 지나치는 방향이거나, 플레이어의 예상 경로가 막히면 재시도하지 않는다. 수치는 이번 구현의 안전 제한이다. 재시도 중 해당 플레이어의 캡슐만 이동 검사에서 잠시 제외하고 즉시 복구한다.

`LV_ET` 전용 서버와 클라이언트 2명, 30 FPS 제한, `-SWDeckContactProbe`로 확인했다. `DebugShip_M_1`에 승선한 여성 플레이어와 `T1_BP_DeckMeleeEnemy`의 행동을 분리하기 위해 주변 적의 행동 트리를 정지했다. 근접병을 배 기준 (830, 115, 770)cm에 놓고 안정화 후 5초간 무입력으로 관찰했다. 이후 적을 향해 6.2초씩 전진하고 사이에 후진했다. 매 프레임 캡슐 중심에서 월드 수직으로 반높이를 뺀 발 위치를 배 좌표로 바꿔 각 시험 시작점과의 수평 거리를 측정했다.

| 선체 추종 보완 전후 | 접촉에 가까운 프레임 수(간격 1cm 미만) | 서버에서 본 발 위치 최대 변화 |
| --- | ---: | ---: |
| 무입력 대조 | 0 | 0.000cm |
| 보완 전 첫 접근 | 7 | 251.950cm |
| 보완 후 첫 접근 | 172 | 0.037cm |
| 보완 후 두 번째 접근 | 173 | 0.037cm |
| 보완 후 세 번째 접근 | 174 | 0.019cm |

보완 전에는 처음 뒤처진 뒤 선체 충돌까지 이어졌고 나머지 두 접근은 접촉이 성립하지 않았다. 251.950cm는 선체 충돌까지 포함한 전체 변위다. 보완 후 플레이어 캡슐이 선체 추종을 막은 18건에서 재시도 18건, 재차 차단된 건은 0건이었다. 캡슐 중심은 파도에 따라 최대 24.340cm 변했다. 로그는 `Saved/Logs/PlayerAIDeckBefore.log`와 `PlayerAIDeckAfter.log`다.

신규 `DeckBaseFollow`를 포함한 자동화 23건이 통과했다. 20cm 선체 이동에서 적 우선·플레이어 우선 모두 20cm를 따라갔다. 다른 배·공중·막힌 플레이어 경로에서는 추종 재시도를 생략했다. 두 번째 장애물이 있을 때는 일반 스윕을 두 번 실행해 얻은 정지점과 대조했다. 첫 시험의 예상값 10cm는 UE가 충돌 직전 여유를 두는 거리를 반영하지 않아 실제 스윕을 기준으로 수정했다.

### 갑판 지지면 판정과 최종 재검사

일반 접근과 별도로 4cm 겹침을 강제로 만들었을 때, 바닥을 검사하는 코드가 선박을 다른 캐릭터와 같은 방식으로 제외하는 문제를 발견했다. [AShip](../Source/WaterAndShip/Public/Ship.h)이 `APawn`을 상속하기 때문이다. `PlayerAIDeckProbe.log`의 여섯 건 모두 `CenterFloor`에서 `DeckMesh_Simple`을 거부했다. 현재는 바닥이 보행 가능하고 양쪽 이동 베이스가 같은 선박에 속할 때만 해당 선박을 허용한다. 바닥 컴포넌트는 플레이어의 실제 베이스이거나 `ShipDeck` 프로필이어야 한다. 다른 Pawn 위로는 이동하지 않는다.

최종 빌드에서 같은 배 위의 2cm 겹침을 `DeckBaseFollow` 테스트에 추가했고, 전체 23건이 통과했다(`Saved/Logs/PlayerAIDeckRegression.log`). 전용 서버 `PlayerAIDeckFinal.log`에서는 전진 입력 3회 동안 적 발의 최대 이동 거리가 각각 0.037cm, 0.037cm, 0.018cm였다. 선체 추종 차단과 재시도는 각각 14건이었다. 시험 끝에 같은 자리로 초기화하지 않고 적을 계속 플레이어 쪽에 4cm씩 겹쳐 놓은 별도 시험에서는 앞 3회 적의 발 변위가 0cm였고 뒤 3회는 기존 복구가 작동해 약 4.1cm 이동했다.

`PlayerAIDeckSafety.log`에서 같은 시험을 한 번 더 수행했다. 강제 배치 직후 플레이어 현재 위치와 4.25cm 이탈 후보에 실제 크기 캡슐로 WorldDynamic 겹침 검사를 따로 실행했다.

| 강제 겹침 순서 | 플레이어 현재 위치와 후보 위치 | 0.8초 후 적 발 수평 변위 |
| --- | --- | ---: |
| 1~3회 | 두 위치 모두 갑판과 겹치지 않음 | 0.000cm |
| 4~6회 | 두 위치 모두 `DeckMesh_Simple`과 겹침 | 4.099~4.101cm |

1차 구현에서는 **한 방향의 분리 후보가 막히면 적이 움직일 수 있다.** 이 시험에서는 다른 방향의 탈출 가능성까지 확인하지 않았다. 같은 실행의 자연 접근 3회에서는 발 위치가 최대 0.037cm 변했다.

### 네트워크 관찰과 남은 확인

[기존 로그 요약 도구](../Scripts/Diagnostics/SummarizeDeckContact.py)로 위 두 실행의 플레이어 캡슐을 같은 서버 프레임끼리 대조했다. 선체 추종 보완 전후에 권한과 소유 클라이언트의 갑판 로컬 위치 차이 95백분위는 4.72cm와 2.87cm, 최대는 32.90cm와 8.15cm였다. 소유자의 롤백 기록은 각각 147회와 118회였다. 접촉 지속 시간과 배의 움직임이 다른 단일 실행이므로 네트워크 개선 수치로 일반화하지 않는다. 이 값은 적의 발 위치 변화와 별개다.

이번 확인은 화면 렌더링을 끈 `LV_ET` PIE와 자동화 기준이다. 실제 `Lvl_CY` 승선, 인위적인 지연·손실, 여러 플레이어가 동시에 압박하는 상황, 눈으로 보는 메시 흔들림은 추가 확인이 필요하다. `LV_ET`에서 변경 전후에 공통으로 기록된 `RespawnShipMissing: duplicate player ship` 오류는 이번 충돌 변경 범위에 포함하지 않았다.
