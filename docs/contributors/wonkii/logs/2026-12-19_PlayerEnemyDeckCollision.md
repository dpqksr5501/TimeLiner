# Player–Enemy 갑판 충돌 1단계 완료 기록

| 항목 | 내용 |
| --- | --- |
| 작성자 | wonkii |
| 작성일 / 최종 갱신 | 2026-12-19 / 2026-12-19 |
| 기준 브랜치 / 커밋 | `jwj-Conflict` / `b7ce3597f151` |
| 상태 | 1단계 계측·기준 관찰 완료 · 전체 검증 진행 중 |
| 관련 경로 | [구현 계획](../plans/PlayerEnemyDeckCollision_2026-12-19.md) · [검증 계획](../plans/PlayerEnemyDeckValidation_2026-12-19.md) · [PIE 진단 스크립트](../../../../Scripts/Diagnostics/DeckContactPIE.py) · [로그 요약 스크립트](../../../../Scripts/Diagnostics/SummarizeDeckContact.py) |

## 계측 범위

근접병의 접근 또는 측면 이동, Enemy CMC 접촉·침투 보정, Player Mover의 실제 변위를 동일한 PIE 실행에서 추적한다. 계측은 Development 또는 Editor에서 `-SWDeckContactProbe`를 지정해 켠다. Enemy는 권한이 있고 갑판 보행 영역을 사용할 수 있는 개체에 대해 500 cm 이내의 Player를 기록한다. Player의 베이스가 잡혀 있으면 같은 배의 컴포넌트인지 확인한다. 발밑 보행면이 해석되는 동안에는 일시적 베이스 상실도 기록한다. Player Mover 계측은 게임 스레드에서 동작한다.

| 로그 키 | 읽는 값 |
| --- | --- |
| `[SWDeckContact]` `Approach.*`, `Strafe.*`, `Route.*` | `Approach.ExecuteReady`·`Approach.AttackReady`, `Strafe.EarlySuccess`, `*.Result`와 `*.Cleanup`을 `Generation`, `Goal`, `Pending`과 함께 비교한다. `Route.Clear`는 세대 증가 전에 기록한다. `*.Result`의 `Result`는 `EDeckWalkRouteTick`, `Route.Block`의 `Result`는 `EDeckWalkBlockReason`이다. |
| `[SWDeckContact]` `Impact.Enter/Exit`, `Adjustment.Enter/Safe/Default`, `Resolve.Request/Actual` | `HitActor`, `HitComponent`, `Normal`, `StartPenetrating`, `Depth`로 맞은 컴포넌트와 침투를 식별한다. `Adjustment.Safe/Default`와 `Resolve.Request`의 `Delta`는 요청값이다. `Resolve.Actual`의 `Delta`는 CMC 호출 전후 갱신 컴포넌트의 실측 월드 변위이며 `Result`는 엔진 반환값이다. |
| `[SWDeckContact]` `Move.Enter/Exit`, `Impulse`, `Force`, `Launch` | `Move.Exit`의 `Delta`는 CMC 이동 전체의 실측 월드 변위다. `Impulse`, `Force`, `Launch`는 이동 전에 대기하던 외력 벡터다. `Ordinary`, `Mode`, `Commit`, `RootMotion`, `Sources`, `Knockback`, `Damaged`로 일반 보행과 전투·외력 구간을 구분한다. `EnemyLocal`, `PlayerLocal`, `Gap`은 해당 배의 보행 영역 좌표와 캡슐 표면 수평 간격이다. |
| `[SWDeckMover]` `ProduceInput`, `PostSim`, `Finalize` | `ServerFrame`, `BaseSimTimeMs`, `Resim`, `Role`, `Input`, `Move`, `Jump`, `Montage`, `RootMotion`, `HitPush`를 비교한다. `Capsule`, `Sync`, `Mesh`와 `CapsuleLocal`, `SyncBaseSpace`를 각각 확인한다. `CapsuleLocal`은 `Base`의 컴포넌트 좌표이고, Enemy 로그의 `PlayerLocal`은 갑판 보행 영역 좌표다. |
| `[SWDeckMover]` `RefreshBefore/After`, `LiftSkipped/Blocked/Applied`, `Rollback` | 베이스 갱신 시 `BaseDelta`와 `SyncDelta`, 상향 보정 시 `Floor`, `Penetration`, `LiftDelta`를 확인한다. `Rollback`은 엔진 복원 직후의 스냅샷이므로 `ExpungedFrame`·`ExpungedTimeMs`와 직전 동일 Player 표본을 연결한다. |

Enemy CMC의 `Frame`은 같은 월드의 Player Mover `GFrameCounter`에 대응한다. `World`, 개체 이름, 역할, 시각과 로그 순서를 함께 확인한다. 하나의 `ServerFrame`에 `Finalize`가 여러 번 찍힐 수 있으므로 렌더·게임 프레임과 시뮬레이션 프레임을 구분한다. `Input=NA`는 이벤트에 입력 표본이 전달되지 않은 경우이고, `Input=Missing`은 전달된 명령에서 기본 입력 데이터가 없는 경우다. `Gap`은 수평 간격이며, 같은 `Ship`, 보행면 및 좌우의 베이스가 확인된 표본에서 Hit 정보와 함께 사용한다.

양쪽의 프레임별 로그와 Enemy의 주변 플레이어·보행면 조회는 실행 시간에 영향을 줄 수 있다. 기준과 후보의 비교에서는 계측 설정을 맞추고 로그를 실행별로 남긴다.

근거 [Enemy 계측](../../../../Source/Enemy/Private/DeckAI/DeckContactProbe.cpp) · [Enemy CMC](../../../../Source/Enemy/Private/DeckAI/DeckEnemyCharacterMovementComponent.cpp) · [Player 계측](../../../../Source/ClassFeature/Private/Movement/SWDeckMoverProbe.cpp) · [Mover 보행](../../../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp)

## 단독 PIE 재실행

UE 5.8.3 CL 58210709의 `ArtisticSW2026Editor` Win64 Development 빌드로 진행했다. 최초 빌드는 동시 편집 중 진단 헤더가 완성되기 전에 컴파일되어 실패했다. 재시도에서 `Mover` 심볼 링크 오류 `LNK2019`가 발생했고, `Enemy.Build.cs`에 Editor 및 Development용 `Mover` 모듈 의존성을 추가한 뒤 빌드에 성공했다. 기본 검증 계획의 UE 5.8.4 CL 58902052와는 엔진 CL을 분리해서 기록한다. [Enemy 모듈](../../../../Source/Enemy/Enemy.Build.cs)

저장소 루트에서 PowerShell로 실행한다. 아래 명령은 A2처럼 단독 PIE와 `t.MaxFPS 30`을 적용하고 새 로그를 만든다. 에디터 설치 위치가 다르면 `$deckContactEditor`를 조정한다.

```powershell
$deckContactEditor = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$deckContactRoot = (Get-Location).Path
$deckContactLog = Join-Path $deckContactRoot ('Saved\Logs\DeckContact-{0:yyyyMMdd-HHmmss}.log' -f (Get-Date))
$deckContactProject = Join-Path $deckContactRoot 'ArtisticSW2026.uproject'
$deckContactScript = Join-Path $deckContactRoot 'Scripts\Diagnostics\DeckContactPIE.py'
$deckContactPIE = '-ini:EditorPerProjectUserSettings:[/Script/UnrealEd.LevelEditorPlaySettings]:PlayNetMode=PIE_Standalone,[/Script/UnrealEd.LevelEditorPlaySettings]:PlayNumberOfClients=1,[/Script/UnrealEd.LevelEditorPlaySettings]:RunUnderOneProcess=True'
$deckContactArgs = @(
    ('"{0}"' -f $deckContactProject),
    '/Game/Level/EnemyTest/LV_ET -unattended -nop4 -nosound -NullRHI -NoSplash -NoLiveCoding -SWDeckContactProbe',
    $deckContactPIE,
    ('-ExecutePythonScript="{0}"' -f $deckContactScript),
    ('-abslog="{0}"' -f $deckContactLog),
    '-ExecCmds="t.MaxFPS 30"'
) -join ' '
Start-Process -FilePath $deckContactEditor -ArgumentList $deckContactArgs -WindowStyle Hidden -Wait
```

스크립트는 `LV_ET`의 PIE를 시작하고 로컬 `BP_Player_Woman`이 게임 시각 5초를 지난 뒤 승선을 요청한다. 단독 PIE는 `SW.EnemyShip.Teleport DebugShip_M_1 DebugArrival` 명령을 사용한다. 같은 프로세스의 전용 서버와 클라이언트 2명을 띄우려면 `$deckContactPIE`의 `PlayNetMode=PIE_Standalone`을 `PlayNetMode=PIE_Client`로, `PlayNumberOfClients=1`을 `PlayNumberOfClients=2`로 바꾼다. 최신 스크립트는 전용 서버에서 소유 클라이언트의 `player_id`와 일치하는 컨트롤러를 찾아 서버의 `ServerEnemyShipDebugTeleport`를 호출한다.

`[DeckContactPIE]`는 약 0.25초마다 배 원점까지의 월드 XY 거리와 높이 차가 180 cm 이내인 충돌 활성 근접병 중 가장 가까운 개체의 거리를 기록한다. A1–A4 실행 시점에는 배 원점 4,000 cm 이내를 도착으로 집계했고, 최신 스크립트는 실제 Mover 베이스 소유자가 대상 배인지 확인한다. A5의 대조 조건은 `$deckContactArgs`에 `-SWDeckIdleControl`을 추가한다. 스크립트는 관측 시점에 Player 3,000 cm 이내인 충돌 활성 `T1_BP_DeckMeleeEnemy`의 AI 이동과 브레인 로직을 정지시키고 개체 이름을 로그에 남긴다. 접촉과 밀림 판정은 양쪽 계측의 실제 갑판 베이스, Hit와 변위를 사용한다.

## 기준 실행 결과

| 실행 | 설정 | 관측 | 판정 |
| --- | --- | --- | --- |
| A1 · `Saved/Logs/DeckContactA1.log` | 단독 PIE · 무입력 · `-NullRHI` | 게임 시각 5.008초에 `BP_ES_Mid_1_C_1 / Arrow`로 디버그 이동 성공 메시지가 출력됐다. 해당 명령 바로 전후 `GFrameCounter` 521과 522의 `Finalize`는 `ServerFrame=300`, `Base=None`, 캡슐 `(215370.000, -124160.000, 430.000)`으로 동일했다. 명령 10.085초 뒤 `shipXY=46941.5`와 `ERROR target ship not reached`가 기록됐다. | 갑판 도착 미확인 · 접촉과 변위 기준값 산출 보류 |
| A2 · `Saved/Logs/DeckContactA2.log` | 단독 PIE · 무입력 · `-NullRHI` · `t.MaxFPS 30` | 배 도착 및 `UpperDeck` 지지 확인. 스크립트의 최소 월드 XY 중심거리 70.98 cm. Player 캡슐에 대한 Enemy `Impact.Enter` 3건과 갑판에 대한 `Adjustment.Enter` 5건. | Player 캡슐 접촉 3건은 모두 공격 루트 모션 중 발생했고 시작 침투 깊이는 0 cm였다. 일반 보행 밀림의 기준값은 확보하지 못했다. |
| A3 · `Saved/Logs/DeckContactA3.log` | 전용 서버 + 클라이언트 2명 · 단일 프로세스 · 무입력 · `-NullRHI` · `t.MaxFPS 30` | 소유 클라이언트의 콘솔 명령으로 승선을 요청했다. 권한, 소유, 관찰 Mover 표본이 수집됐다. 명령 10.193초 뒤 `shipXY=47243.9`와 `ERROR target ship not reached`가 기록됐다. | 네트워크 접촉 및 위치 오차 판정 보류 |
| A4 · `Saved/Logs/DeckContactA4.log` | 전용 서버 + 클라이언트 2명 · 단일 프로세스 · 무입력 · `-NullRHI` · `t.MaxFPS 30` | 소유 클라이언트의 컨트롤러에서 `ServerEnemyShipDebugTeleport`를 리플렉션으로 호출했다. 권한, 소유, 관찰 Mover 표본이 수집됐다. 호출 10.190초 뒤 `shipXY=47181.8`과 `ERROR target ship not reached`가 기록됐다. | 네트워크 접촉 및 위치 오차 판정 보류 |
| A5 · `Saved/Logs/DeckContactA5.log` | 단독 PIE · 무입력 · `-NullRHI` · `t.MaxFPS 30` · `-SWDeckIdleControl` | `T1_BP_DeckMeleeEnemy_C_8`과 `_C_9`의 AI를 정지했다. 스크립트의 최소 월드 XY 중심거리 897.54 cm. 대상 배 데크 베이스의 권한 `Finalize` 842건에서 `HitPush=1`은 0건이었다. `LiftApplied`는 0건이었다. | 동일 베이스의 연속 게임 프레임에서 Player 캡슐 로컬 XY 최대 이동 0.59 cm |
| A6 · `Saved/Logs/DeckContactA6.log` | 전용 서버 + 클라이언트 2명 · 단일 프로세스 · 무입력 · `-NullRHI` · `t.MaxFPS 30` | 클라이언트 2명 접속 성공. `player_id`로 찾은 서버 컨트롤러에서 승선을 직접 호출했다. 대상 여성 Player의 권한·소유·관찰 로그에서 `BP_ES_Mid_1_C_1.DeckMesh_Simple` 베이스를 확인했다. | Player 캡슐 접촉 1건은 적 공격 루트 모션 중 발생했고 시작 침투 깊이는 0 cm였다. 권한·소유의 같은 시뮬레이션 프레임 비교 727쌍에서 위치 오차 p95 3.14 cm, 최대 36.92 cm였다. |

A1–A6의 `LV_ET` 로드에서 `RespawnShipMissing: duplicate player ship BP_PlayerShip_Kelvin_C_2`가 공통으로 기록됐다. 갑판 접촉과의 관련성은 미확인이다.

### A2 프레임 대조

| `GFrameCounter` | 같은 실행의 관측 |
| --- | --- |
| 794–800 | Player `PostSim`은 `HitPush=1`이며, 16 ms 시뮬레이션 스텝당 월드 XY `SimDelta`가 약 7.20 cm였다. 기록된 각 게임 프레임에는 두 스텝이 있어 게임 프레임당 약 14.4 cm였다. |
| 869 | Player `LiftApplied`에서 `DeckMesh_Simple`, `Penetration=83.121`, `LiftDelta.Z=85.271 cm`였다. 이 표본은 `HitPush=0`이었다. |
| 952–966 | `Adjustment.Enter` 5건은 모두 적함 `DeckMesh_Simple`을 대상으로 했다. 각각 `StartPenetrating=1`, `Depth=0.09377–0.49831 cm`였다. |
| 990–992 | `T1_BP_DeckMeleeEnemy_C_9` → `BP_Player_Woman_C_0.CollisionCylinder`로 `Impact.Enter`가 각각 1회 기록됐다. `Ordinary=0`, `Commit=1`, `RootMotion=1`, `StartPenetrating=0`, `Depth=0`이며 표면 간격 `Gap`은 1.1093–1.1410 cm였다. |
| 996 | 시뮬레이션 `ServerFrame` 1880, 1881에서 Player `LiftApplied`의 `LiftDelta.Z`가 각각 28.489 cm였다. 두 표본 모두 바닥은 `DeckMesh_Simple`, `HitPush=1`이었다. |

같은 베이스 `BP_ES_Mid_1_C_1.DeckMesh_Simple`의 연속 `GFrameCounter`에서 권한 `Finalize`의 `CapsuleLocal` XY 차이를 계산했다. 보행 AI가 활성화된 A2의 최대 이동은 14.85 cm였다. 최대가 기록된 프레임 831은 `HitPush=1`이며 같은 베이스의 전체 811건 중 25건에서 `HitPush=1`이 기록됐다. AI 정지 대조 A5의 최대는 0.59 cm였다. 각 조건에서 한 차례 측정했으며 A5에서는 적이 접촉 거리까지 접근하지 않았다.

### A6 프레임 대조

권한 쪽 `GFrameCounter=966`에서 `T1_BP_DeckMeleeEnemy_C_8`이 `BP_Player_Woman_C_0.CollisionCylinder`에 `Impact.Enter`를 한 번 기록했다. `Ordinary=0`, `Commit=1`, `RootMotion=1`, `StartPenetrating=0`, `Depth=0`이었다. `Adjustment.Enter` 4건의 Hit 컴포넌트는 모두 `DeckMesh_Simple`이었다.

대상 여성 Player의 `Finalize`에서 `BP_ES_Mid_1_C_1.DeckMesh_Simple`을 지지 베이스로 잡은 표본은 권한 842건, 소유 840건, 관찰 146건이었다. 해당 배와 베이스를 공유하는 `Authority`·`Owner` 로그에서 각 `ServerFrame`의 역할별 마지막 `Finalize`를 짝지어 `CapsuleLocal` XYZ의 유클리드 거리를 계산했다. 유효한 727쌍의 p95는 오름차순 올림 순위로 3.14 cm였다. 소유자의 `Rollback` 20건에는 이동 직후 `GFrameCounter` 195·198의 두 건이 포함된다. 소유자의 `PostSim`에서 `Resim=1`은 54건이었다.

| 프레임 | 같은 실행의 관측 |
| --- | --- |
| `ServerFrame=1841` | 권한과 소유 모두 `HitPush=1`이며 캡슐 로컬 위치 차이는 0.33 cm였다. |
| `ServerFrame=1843` | 양쪽 `HitPush=0`에서 권한 월드 XY 속도는 `(-27.034, 61.869) cm/s`, 소유는 `(-167.097, 406.707) cm/s`였다. 위치 차이는 11.12 cm였다. |
| `ServerFrame=1847` | 소유 `GFrameCounter=974`와 권한 `GFrameCounter=976`의 마지막 `Finalize` 간 위치 차이 36.92 cm가 이번 실행의 최대였다. 권한 월드 XY 속도는 `(-0.314, -3.463) cm/s`, 소유는 `(-151.885, 369.696) cm/s`였다. |
| `GFrameCounter=975` | 소유자의 `Rollback`은 `ExpungedFrame=1847`에서 `ServerFrame=1846`으로 복귀했다. 이어진 `PostSim`의 1846·1847에서 `Resim=1`이 기록됐다. |
| `ServerFrame=1849` | 권한과 소유의 위치 차이가 0.95 cm로 줄었다. |

Player 피격 밀림에 쓰이는 `FSWMoverHitReactionPush`는 종료 속도 `ClampVelocity=120.f`를 설정한다. `HitPush`가 꺼진 1843·1847의 속도 차이는 종료 속도 적용 시점을 확인할 근거지만, 현재 `Finalize` 표본으로는 양쪽에서 제한이 실제 적용된 프레임과 차이가 생긴 원인을 확정할 수 없다. 적의 Player 캡슐 접촉은 게임 프레임 966에서 `StartPenetrating=0`으로 기록됐다. [피격 능력 구현](../../../../Source/ClassFeature/Private/GAS/Ability/GA_PlayerHitReaction.cpp)

## 기존 자동화 회귀 검사

UE 5.8.3 CL 58210709에서 계측을 끄고 [검증 계획](../plans/PlayerEnemyDeckValidation_2026-12-19.md)의 자동화 검사 6개를 실행했다. `Saved/Logs/DeckContactRegressionA.log`의 `Automation Test Queue Empty 6 tests performed`와 종료 코드 0을 확인했다.

| 등록명 | 결과 |
| --- | --- |
| `ArtisticSW.Enemy.DeckMVP.WaypointFollowsMovingDeck` | 성공 |
| `ArtisticSW.Enemy.DeckMVP.PointReservationLifecycle` | 성공 |
| `ArtisticSW.Enemy.Network.MVPPolicyDefaults` | 성공 |
| `ArtisticSW.Mover.Locomotion.Gait` | 성공 |
| `ArtisticSW.GAS.Roll.DirectionalInputResolution` | 성공 |
| `ArtisticSW.GAS.HitReaction.PlayerConfiguration` | 성공 |

## 1단계 판정 및 남은 검증

단독과 전용 서버 PIE에서 수집한 Player 캡슐 접촉 4건은 모두 적 공격 루트 모션 중 발생했고 시작 침투 깊이는 0 cm였다. 단독 PIE에서는 바닥 상향 보정과 피격 이동을 각각 관측했다. 전용 서버 PIE에서 가장 큰 권한·소유 위치 차이는 양쪽 `HitPush=0` 표본에서 나타났고, 소유자의 복귀 및 재시뮬레이션 뒤 차이가 줄었다. 일반 보행이 먼저 Player 캡슐에 침투하는 증거는 확보하지 못해 접근·측면 이동 감속의 적용 조건은 미충족이다. 과거 `JYU/detail`의 32.601 cm는 이번 기준값에서 제외한다.

피격 활성·종료 직후와 무피격 구간에서 속도 및 재시뮬레이션을 먼저 분리한다. 선박 이동을 분리한 대조군과 함께 베이스 갱신·상향 보정 재현을 확인하고, 일반 근접병의 정면 접근은 공격 루트 모션과 피격 이동이 섞이지 않는 구간에서 관찰한다. A2·A5는 조건별 한 차례였고 AI 정지군은 캡슐까지 접근하지 않았다. A6의 p95와 최대는 단일 성공 실행의 프레임 표본이다. 반복 측정, 정지·직진·선회 비교, 측면 교차, 난간·다수 적, 망 지연·손실, `Lvl_CY` 회귀와 기존 중복 스폰 오류의 관련성은 전체 검증에서 남아 있다.
