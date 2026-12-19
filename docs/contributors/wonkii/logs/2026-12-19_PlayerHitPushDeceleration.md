# Player 피격 밀림 종료 감속 3단계 기록

| 항목 | 내용 |
| --- | --- |
| 작성자 | wonkii |
| 작성일 / 최종 갱신 | 2026-12-19 / 2026-12-19 |
| 기준 브랜치 / 커밋 | `jwj-Conflict` / `b7ce3597f151` |
| 상태 | 피격 밀림 중 감속 상태 복원 검증 완료 · 밀림 종료 후 롤백 및 상향 보정 조사 필요 |
| 관련 문서 | [2단계 네트워크 기록](2026-12-19_PlayerHitPushNetwork.md) · [검증 계획](../plans/PlayerEnemyDeckValidation_2026-12-19.md) |

## B1·B2 종료 전후 속도

`Saved/Logs/DeckContactB1.log`와 `Saved/Logs/DeckContactB2.log`는 UE 5.8.3 CL 58210709, `LV_ET`, 단일 프로세스 전용 서버와 클라이언트 2명, `-NullRHI`, `t.MaxFPS 30`, `-SWDeckContactProbe` 조건에서 수집했다. `BP_Player_Woman_C_0`의 `HitPush=1 → 0` 첫 스텝을 `0`으로 두고, 실제 순방향 `PostSim`(`Resim=0`)을 같은 `ServerFrame`으로 맞췄다. 네 종료의 48쌍 모두 양쪽에서 `BP_ES_Mid_1_C_1.DeckMesh_Simple`을 베이스로 쓰는 `Walking` 상태였다. 각 스텝은 16 ms이며, 입력 데이터가 있는 상태에서 이동 벡터와 점프는 0이었다. `Montage=None`, `RootMotion=0`이었고 해당 구간에 `LiftApplied`는 없었다.

표의 값은 월드 XY 속력(cm/s)이며 각 칸은 권한 / 소유 순서다.

| 종료 기준 스텝 | B1 · 1494 | B1 · 1892 | B2 · 1490 | B2 · 1888 |
| ---: | ---: | ---: | ---: | ---: |
| -1 | 450.00 / 449.95 | 386.48 / 391.94 | 450.00 / 449.95 | 377.69 / 386.60 |
| 0 | 120.00 / 120.00 | 120.00 / 120.00 | 120.00 / 120.00 | 120.00 / 120.00 |
| +1 | 67.04 / 113.33 | 73.78 / 110.88 | 67.04 / 127.35 | 74.73 / 114.67 |
| +2 | 34.09 / 158.31 | 43.90 / 149.75 | 34.09 / 149.95 | 45.27 / 148.56 |
| +3 | 14.15 / 190.08 | 24.88 / 174.26 | 14.15 / 177.70 | 26.37 / 172.07 |
| +4 | 2.57 / 220.85 | 13.04 / 197.64 | 2.57 / 204.88 | 14.47 / 194.42 |
| +5 | 3.72 / 247.59 | 5.92 / 217.47 | 3.72 / 228.54 | 7.17 / 213.29 |
| +6 | 6.77 / 269.01 | 2.11 / 232.74 | 6.77 / 10.63 | 2.97 / 227.70 |
| +7 | 7.86 / 284.81 | 1.64 / 243.26 | 7.86 / 8.98 | 1.31 / 237.49 |
| +8 | 7.85 / 295.27 | 2.39 / 4.47 | 7.85 / 7.44 | 1.70 / 5.41 |
| +9 | 7.26 / 300.92 | 2.73 / 3.77 | 7.26 / 6.07 | 2.11 / 4.57 |
| +10 | 6.40 / 5.90 | 2.72 / 3.12 | 6.40 / 4.89 | 2.21 / 3.78 |

종료 스텝은 네 건 모두 120.00 cm/s였다. 권한은 `+1`에서 67.04–74.73 cm/s로 감속했다. 소유는 `+1`에서 110.88–127.35 cm/s였고 `+2`부터 큰 폭으로 빨라졌다. 네 건 모두 `0` 이후의 순방향 표본에서 `HitPush=0`이었다.

## 소유 클라이언트 롤백과 재시뮬레이션

B1 두 건과 B2의 두 번째 종료는 `0`과 `+1` 순방향 실행 뒤 `HitPush=1`인 상태로 롤백됐다. `Resim=1`의 `0`은 세 건 모두 120.00 cm/s였고, `+1`은 각각 131.46, 128.84, 128.47 cm/s였다. B2의 첫 종료는 `-2`와 `-1`을 재시뮬레이션한 뒤 `0`과 `+1`을 순방향으로 실행했다. 이 경우에도 `+1`에서 권한과 소유의 속도가 갈라졌다.

이후 네 건 모두 `HitPush=0`인 저속 상태로 롤백됐다. 아래 표의 프레임은 롤백 로그의 `ServerFrame`과 `ExpungedFrame`이며, 속력은 소유 클라이언트의 월드 XY 값(cm/s)이다.

| 실행 · 종료 프레임 | 롤백 `ServerFrame` / `ExpungedFrame` | 롤백 직전 소유 순방향 속력 | 복원 속력 | 재시뮬레이션 속력 두 스텝 | 다음 순방향 스텝과 속력 |
| --- | --- | ---: | ---: | ---: | ---: |
| B1 · 1494 | 1502 / 1503 | 300.92 | 7.85 | 7.53 → 6.79 | +10 · 5.90 |
| B1 · 1892 | 1898 / 1899 | 243.26 | 5.95 | 5.70 → 5.15 | +8 · 4.47 |
| B2 · 1490 | 1494 / 1495 | 228.54 | 14.16 | 13.57 → 12.25 | +6 · 10.63 |
| B2 · 1888 | 1894 / 1895 | 237.49 | 7.20 | 6.91 → 6.23 | +8 · 5.41 |

롤백 로그는 복원 직후의 스냅샷이다. 후속 `PostSim`의 `Resim=1` 두 스텝에서 같은 갑판 베이스와 무입력 조건으로 저속이 유지됐다. 기존 로그로는 종료 다음 스텝부터 재발한 속도 차이와 롤백 뒤 회복 시점을 확인했다. 루트 모션 중의 상향 보정은 2단계 기록의 별도 관측 구간이다.

## B3 보행 스프링 재초기화 확인

`Saved/Logs/DeckContactB3.log`는 같은 PIE 조건에 `WalkingSpring` 계측을 추가한 실행이다. `BeforeXY`와 `AfterXY`는 이동 제안 생성 전후의 `SpringVelocity`(`V`), `SpringAcceleration`(`A`), `IntermediateVelocity`(`I`)의 XY 크기다. `WalkingSpring`의 `HitPush`는 스텝 시작 상태를 읽으므로 종료 프레임 1850에서 `1`이다. 같은 프레임의 `PostSim`에서는 `0`이며 권한, 소유 순방향, 소유 재시뮬레이션에서 모두 120.00 cm/s였다. [보행 계측](../../../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp)

| `ServerFrame` | 권한·소유 재시뮬레이션의 동일한 `BeforeXY` `(V, A, I)` | 권한 `Found/DidGenerateMove` · `AfterXY.I` (cm/s) | 소유 재시뮬레이션 `Found/DidGenerateMove` · `AfterXY.I` (cm/s) |
| ---: | --- | --- | --- |
| 1842 | `(395.08, 3510.23, 42.98)` | `1/1` · 26.98 | `0/0` · 434.03 |
| 1850 | `(383.46, 4128.44, 0.00)` | `1/1` · 0.00 | `0/0` · 434.03 |

두 재시뮬레이션의 시작 속력은 450.03 cm/s였다. `DidGenerateMove` 조회 실패 뒤 재초기화가 일어났고 해당 스텝을 계산한 뒤 `I`는 434.03 cm/s였다. 종료 다음 프레임 1851의 속력은 권한 67.04, 소유 순방향 113.34, 소유 재시뮬레이션 131.46 cm/s였다. 종료 `+5`인 1855의 권한·소유 순방향 속력은 3.72 / 247.62 cm/s였고, 1851에서 5스텝 뒤인 1856에서는 6.77 / 269.04 cm/s였다. 비교한 `PostSim`에서 `DeckMesh_Simple` 베이스와 무입력 조건이 유지됐다.

UE 5.8.3 CL 58210709의 Mover 소스에서 `USimpleWalkingMode`는 `DidGenerateMove`를 `ThroughNextFrame`으로 등록하고 이동 제안을 생성한 뒤 `true`로 기록한다. 이 엔트리는 `MakeSingleFrameEntrySettings`에서 만들어진다. `URollbackBlackboard`는 해당 버퍼에 슬롯 두 개를 두고, 롤백에서 대상 프레임보다 앞선 값이 남아 있을 때 복원한다. `USmoothWalkingMode`는 로컬 시뮬레이션의 `DidGenerateMove` 조회에 실패하면 기존 `FSmoothWalkingState`가 있어도 스프링과 중간 속도를 시작 속도로 다시 초기화한다. B3에서 관측한 감속 상태 손실은 이 재초기화 경로와 일치한다.

엔진 근거는 `Engine/Plugins/Experimental/Mover/Source/Mover/Private` 아래 `DefaultMovementSet/Modes/SimpleWalkingMode.cpp` 18–21·121–123행, `DefaultMovementSet/Modes/SmoothWalkingMode.cpp` 54–68행, `MoveLibrary/RollbackBlackboard.cpp` 26–29·46–70·95–103행, `MoveLibrary/RollbackBlackboardLibrary.cpp` 19–25행이다.

## 수정 전 종료 구간 지표

속력 차이는 종료 `+1~+10`의 같은 프레임에서 순방향 `PostSim`을 비교했다. 위치 오차는 `0~+10`에서 양쪽의 같은 시뮬레이션 프레임에 마지막으로 기록된 `Finalize`의 `CapsuleLocal` XYZ 거리다. `Finalize`가 양쪽에 있는 프레임만 집계했다. [로그 요약 스크립트](../../../../Scripts/Diagnostics/SummarizeDeckContact.py)

| 실행 · 종료 `ServerFrame` | XY 속력 차이 최대 (cm/s) · 프레임 (쌍) | 로컬 XYZ 위치 오차 최대 (cm) · 프레임 (쌍) |
| --- | --- | --- |
| B1 · 1494 | 293.66 · 1503 (10) | 32.36 · 1503 (5) |
| B1 · 1892 | 241.62 · 1899 (10) | 18.92 · 1899 (5) |
| B2 · 1490 | 224.82 · 1495 (10) | 12.43 · 1495 (5) |
| B2 · 1888 | 236.18 · 1895 (10) | 18.43 · 1895 (5) |
| B3 · 1850 | 293.71 · 1859 (10) | 32.24 · 1859 (5) |

## 수정과 자동화 검증

`USWMoverWalkingMode`는 재시뮬레이션 첫 스텝에서 이동 의도가 없고, `Walking`의 피격 밀림과 복원된 `SmoothWalkingState`가 있으며, 애니메이션 루트 모션이 비활성이고 `DidGenerateMove` 조회가 실패한 경우에만 보행 계산 전에 `DidGenerateMove=true`를 기록한다. 기존 스프링 상태를 이어 쓰게 하는 표시이며, 기록 성공 여부는 `WalkingSpring.Restored`에 남긴다. [복원 조건](../../../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp#L452) · [보행 계산 호출부](../../../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp#L520)

UE 5.8.3 CL 58210709의 `ArtisticSW2026Editor` Win64 Development 빌드에 성공했다. `ArtisticSW.GAS.HitReaction.PushWalkingResim`에는 `DidGenerateMove` 조회 성공 여부를 주입해 복원 조건을 검증한다. 일반 보행, 대기 중인 밀림, 기존 표시, 이동 입력, 이후 재실행 스텝, 순방향 스텝, 낙하, 스프링 상태 없음, 동시 애니메이션 루트 모션에서 복원 조건이 성립하지 않는지 확인한다. 실제 블랙보드 기록과 스프링 상태는 PIE에서 계측한다. [자동화 코드](../../../../Source/ClassFeature/Private/Tests/PlayerHitReactionTests.cpp#L183)

`Saved/Logs/DeckDecayGreen.log`에서 `PushWalkingResim`, 2단계 `PushNetSerialize`, 기존 회귀 검사 6개의 `Result={Success}`와 `Automation Test Queue Empty 8 tests performed`를 확인했다. [기존 회귀 검사 목록](2026-12-19_PlayerEnemyDeckCollision.md#기존-자동화-회귀-검사)

## 수정 후 전용 서버 PIE

기준과 같은 조건의 `Saved/Logs/DeckContactC1.log`와 `Saved/Logs/DeckContactC2.log`에서 소유 클라이언트의 `HitPush=1`, `FirstResim=1`, `Found=0`, `Restored=1` 표본을 각각 5건 확인했다. 예를 들어 B3의 1842와 C1의 1847은 소유 재시뮬레이션의 `BeforeXY.I`가 42.98 cm/s로 같았다. 이동 제안을 생성한 뒤 B3은 `I=434.03`, C1은 권한과 같이 `I=26.98`이었다. C1·C2의 여섯 종료에서 권한과 소유의 첫 종료 속력은 모두 120.00 cm/s였다.

| 실행 · 종료 `ServerFrame` | `+5` 권한 / 소유 XY (cm/s) | `+1~+10` XY 속력 차이 최대 (cm/s) · 프레임 (쌍) | `0~+10` 로컬 XYZ 위치 오차 최대 (cm) · 프레임 (쌍) |
| --- | ---: | --- | --- |
| C1 · 1517 | 3.72 / 3.72 | 0.00 · 전 구간 (10) | 1.84 · 1520 (5) |
| C1 · 1693 | 24.36 / 25.02 | 0.75 · 1696 (10) | 0.29 · 1700 (5) |
| C1 · 1855 | 3.72 / 3.72 | 0.01 · 1859 (10) | 1.14 · 1856 (5) |
| C2 · 1511 | 3.72 / 54.40 | 57.68 · 1515 (10) | 7.11 · 1514 (5) |
| C2 · 1687 | 24.14 / 24.13 | 0.44 · 1688 (10) | 0.55 · 1688 (5) |
| C2 · 1849 | 4.61 / 4.75 | 0.85 · 1851 (10) | 0.40 · 1858 (5) |

C2의 1511 종료 뒤 1513은 소유의 첫 재시뮬레이션 스텝이었다. 이때 `HitPush=0`, `Found=0`, `Restored=0`이었다. 권한과 소유 재시뮬레이션의 `BeforeXY`는 `(V=67.04, A=2597.52, I=0.00)`으로 같았고, 생성 뒤 권한의 `I`는 0.00에 머물렀지만 소유는 51.06 cm/s였다. 1513의 최초 순방향 실행은 양쪽 34.09 cm/s였으며, 재시뮬레이션 이후의 순방향 `+4`인 1515에서는 2.57 / 60.25 cm/s였다. 피격 밀림이 이미 끝난 뒤 별도 롤백에서 나타난 차이이며, 일반 보행까지의 복원 확대는 보류한다.

## 판정과 남은 검증

피격 밀림이 활성인 첫 재시뮬레이션에서 감속 상태가 보존되는 것을 전용 서버 PIE 두 번에서 확인했다. `+1~+10` 속력 차이 최대는 B1–B3에서 종료별 224.82–293.71 cm/s였고, C1·C2의 여섯 종료 중 다섯 건에서는 0.85 cm/s 이하였다. C2의 종료 후 별도 롤백이 있었던 한 건은 57.68 cm/s였다. `0~+10` 위치 오차 최대는 종료별 12.43–32.36 cm에서 0.29–7.11 cm로 줄었다.

두 실행의 전체 `Finalize` 최대 오차는 종료 탐색 구간 밖에 있었다. C1의 719쌍에서 p95 4.05 cm, 최대 86.32 cm(1752)였고 1749에 권한에서만 `LiftApplied`로 월드 Z가 83.445 cm 올랐다. 당시 `AM_Player_HitBack_RootMotion` 몽타주가 재생 중이었으며 `RootMotion=0`, `HitPush=0`이었다. 1752의 권한에서는 `RootMotion=1`이었다. C2의 746쌍에서 p95 4.34 cm, 최대 83.49 cm(1836)였고 1833에 소유에서만 `LiftApplied`로 월드 Z가 83.118 cm 올랐다. 이때 `Montage=None`, `RootMotion=0`, `HitPush=0`이었다. 다음 검증은 이 단측 상향 보정이 발생하는 조건과 전체 최대 위치 오차의 관계를 확인한다.

두 실행의 `LV_ET` 로드에서 기존 `RespawnShipMissing: duplicate player ship BP_PlayerShip_Kelvin_C_2`가 기록됐다. 상향 보정 및 피격 밀림과의 관련성은 미확인이다.
