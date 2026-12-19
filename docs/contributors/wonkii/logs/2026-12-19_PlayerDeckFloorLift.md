# Player 갑판 상향 보정 4단계 기록

| 항목 | 내용 |
| --- | --- |
| 작성자 | wonkii |
| 작성일 / 최종 갱신 | 2026-12-19 / 2026-12-19 |
| 기준 브랜치 / 커밋 | `jwj-Conflict` / `b7ce3597f151` |
| 상태 | 단측 보정 재현 및 수정 완료 · `LV_ET` 전용 서버 PIE 2회 검증 · `Lvl_CY` 회귀 미실시 |
| 관련 문서 | [3단계 감속 기록](2026-12-19_PlayerHitPushDeceleration.md) · [구현 계획](../plans/PlayerEnemyDeckCollision_2026-12-19.md) · [검증 계획](../plans/PlayerEnemyDeckValidation_2026-12-19.md) |

## 기존 실행에서 확인한 상향 보정

UE 5.8.3 CL 58210709, `LV_ET`, `-NullRHI`, `t.MaxFPS 30`, `-SWDeckContactProbe` 조건의 `Saved/Logs/DeckContact{A2,A7,B1,B2,C1,C2}.log`를 비교했다. A2는 단독 PIE이며 나머지는 단일 프로세스 전용 서버와 클라이언트 2명이다. 보정 집계 대상은 `BP_Player_Woman_C_0`에서 `Base`와 `Floor`가 모두 `BP_ES_Mid_1_C_1.DeckMesh_Simple`인 `LiftApplied`다. 위치 오차는 같은 `ServerFrame`의 역할별 마지막 `Finalize`를 짝지어 두 역할이 해당 갑판 베이스를 공유할 때의 `CapsuleLocal` 차이를 사용했다. 표의 `XY / |Z| / XYZ`는 수평 거리, 수직 절대 차이, 3차원 거리이며 단위는 cm다.

| 실행 | 권한 `LiftApplied` 프레임·월드 Z (cm) | 소유 `LiftApplied` 프레임·월드 Z (cm) | 보정 시 `RootMotion/HitPush` |
| --- | --- | --- | --- |
| A2 | 1626 · +85.271, 1880–1881 · 각각 +28.489 | 단독 PIE | 1626에서 `0/0`, 1880–1881에서 `0/1` |
| A7 | 1947–1948 · +26.389, +25.990 | 1949–1950 · +26.232, +25.822 | `1/0` |
| B1 | 1950–1951 · +26.468, +26.073 | 1952–1953 · +26.214, +25.806 | `1/0` |
| B2 | 1946–1947 · +26.133, +25.724 | 1948–1949 · +26.192, +25.779 | `1/0` |
| C1 | 1749 · +83.445 | 0건 | `0/0`, 권한 피격 몽타주 재생 중 |
| C2 | 0건 | 1833 · +83.118 | `0/0`, 양쪽 `Montage=None` |

A2의 1626 전후 권한 `Finalize`는 같은 베이스에서 로컬 Z가 1625의 767.477에서 1627의 852.268 cm로 바뀌었다. A7·B1·B2는 권한의 두 보정에 이어 소유도 두 스텝 늦게 각각 보정했다. 같은 `ServerFrame`에서 양쪽 `LiftApplied`가 나온 사례는 이 실행들에서 0건이었다.

| 실행 | 보정 직전 `Finalize` 쌍 프레임 · XY / \|Z\| / XYZ | 최대 `Finalize` 쌍 프레임 · XY / \|Z\| / XYZ | 최대 표본 `RootMotion/HitPush` 권한 · 소유 | 이후 `Finalize` 쌍 프레임 · XY / \|Z\| / XYZ |
| --- | --- | --- | --- | --- |
| A7 | 1946 · 1.52 / 0.60 / 1.63 | 1948 · 3.55 / 52.52 / 52.64 | `1/0` · `0/0` | 1950 · 15.99 / 24.71 / 29.43 |
| B1 | 1949 · 1.83 / 0.43 / 1.88 | 1951 · 1.42 / 52.85 / 52.87 | `1/0` · `0/0` | 1953 · 15.79 / 24.80 / 29.40 |
| B2 | 1945 · 1.79 / 0.25 / 1.81 | 1947 · 2.63 / 52.37 / 52.44 | `1/0` · `0/0` | 1949 · 15.78 / 25.11 / 29.66 |
| C1 | 1748 · 0.51 / 0.06 / 0.51 | 1752 · 22.43 / 83.35 / 86.32 | `1/0` · `0/0` | 1758 · 0.21 / 0.16 / 0.27 |
| C2 | 1832 · 0.33 / 0.13 / 0.36 | 1836 · 14.13 / 82.28 / 83.49 | `0/1` · `0/0` | 1838 · 6.13 / 0.03 / 6.13 |

## C1·C2의 단측 보정과 롤백

- C1의 1749에서 권한 `Penetration=81.295` cm, 소유 `LiftSkipped`의 `Penetration=-0.994` cm였다. 같은 프레임 양쪽 `PostSim`의 XY / |Z| 오차는 4.28 / 83.40 cm였으며 `Finalize` 쌍은 없었다. 첫 후속 쌍인 1750에서도 4.28 / 83.40 cm였다. 소유는 1752의 최초 `Finalize` 이후 1751의 권한 위치로 롤백했다. 1754·1756 `Finalize`에서 소유는 `Falling`·`Base=None`, 권한은 `Walking`·갑판 베이스였다. 1758에서 양쪽 갑판 베이스가 다시 일치했다.
- C2의 1833에서 소유 `Penetration=80.968` cm, 권한 `LiftSkipped`의 `Penetration=-1.723` cm였다. 같은 프레임 양쪽 `PostSim`의 XY / |Z| 오차는 6.33 / 82.77 cm였으며 `Finalize` 쌍은 없었다. 첫 후속 쌍인 1834에서도 6.33 / 82.77 cm였다. 소유는 1836의 최초 `Finalize` 이후 1835로 롤백했다. 1836 소유 `PostSim`의 `Resim=1`에서는 권한과 같이 `HitPush=1`이 되었고, 이어진 1838 `Finalize`에서 로컬 Z 오차는 0.03 cm였다.

C1의 719쌍과 C2의 746쌍에서 전체 위치 오차 p95는 각각 4.05 cm와 4.34 cm였다. 두 실행에서 높이 차이는 `RootMotion=0`, `HitPush=0`인 보정 스텝에 먼저 생겼다. 3스텝 뒤의 최대 위치 오차에서는 권한과 소유의 전투 상태가 서로 달랐고 수평 오차도 커졌다. 같은 갑판에서 `Penetration`이 약 81 cm로 기록된 원인은 후보 계측으로 확인한다. [보행 구현](../../../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp) · [Mover 계측](../../../../Source/ClassFeature/Private/Movement/SWDeckMoverProbe.cpp)

## 수정 전 추가 계측

기존 보정 동작에 바닥 Hit 정보, 같은 컴포넌트에 대한 캡슐 겹침 검사와 중심선 질의를 계측하고 같은 조건에서 전용 서버 PIE를 두 번 더 실행했다. `Saved/Logs/DeckContactC3.log`와 `Saved/Logs/DeckContactC4.log`에서 자연 발생한 `LiftApplied`와 `LiftBlocked`는 각각 0건이었다. 기존 보정이 그대로 동작하는 재실행에서도 약 83 cm의 단측 보정은 재현되지 않았다.

| 실행 | `Finalize` 쌍 | XYZ p95 (cm) | XYZ 최대 프레임 · XY / \|Z\| / XYZ (cm) | 최대 표본 `RootMotion/HitPush` 권한 · 소유 |
| --- | ---: | ---: | --- | --- |
| C3 | 735 | 2.82 | 1594 · 20.52 / 0.04 / 20.52 | `1/0` · `1/0` |
| C4 | 734 | 5.07 | 1898 · 19.53 / 0.06 / 19.53 | `1/0` · `1/0` |

### C5 실제 단측 보정 재현

`Saved/Logs/DeckContactC5.log`에서 소유 1838에 갑판 상향 보정 한 건이 재현됐다. 보정 당시 `RootMotion=0`, `HitPush=0`, `Montage=None`이었다. `bLineTrace=1`, `FloorDist=-35.000`, `LineDist=4.085`, `Penetration=81.004` cm였고, 같은 갑판의 중심선 높이는 캡슐 바닥보다 4.085 cm 낮았다. 소유의 월드 Z는 83.154 cm 올랐다. 같은 프레임 권한은 `HitPush=1`이고 `LiftSkipped`의 `Penetration=-2.150` cm였다.

같은 갑판 베이스의 720쌍에서 XYZ p95는 3.58 cm였다. 보정 직전 1837의 `Finalize` 쌍에서 XY / |Z| / XYZ 오차는 0.69 / 0.10 / 0.70 cm였다. 보정 프레임의 `Finalize` 쌍은 없었다. 후속 1839에서 12.88 / 82.36 / 83.36 cm, 최대 1841에서 18.56 / 82.37 / 84.44 cm였으며, 최대 표본에서 양쪽 `RootMotion=0`, `HitPush=1`이었다. 소유 롤백 후 1843에는 0.36 / 0.002 / 0.36 cm로 줄었다.

### C5 가상 좌표 질의

`-SWDeckFloorSamples`로 보정 직전 갑판 로컬 좌표와 대조 좌표를 현재 권한 월드의 갑판 변환으로 옮겨 `FindFloor`, 캡슐 겹침, 중심선을 조회했다. 실제 Player 이동과 별개인 가상 질의다. 1,357개 표본 중 기존 보정 진입 조건인 `Walkable=1`, `SameBase=1`, `2.4 < SweepPen < 90.0` cm를 충족한 626개를 집계했다. 90 cm는 실측 캡슐 반높이다. [좌표 질의](../../../../Source/ClassFeature/Private/Movement/SWDeckMoverProbe.cpp)

| 가상 좌표 | 보정 후보 / 전체 | 후보 중 `bLineTrace` | 기존 `ImpactPoint` 기준 높이 (cm) | 현재 중심선 높이 (cm) |
| --- | ---: | ---: | ---: | ---: |
| C1 보정 직전 | 44/85 | 44 | 27.027~82.268 | -3.445~-2.561 |
| C2 보정 직전 | 35/85 | 35 | 9.497~81.038 | -4.783~-3.887 |
| A2 1626 보정 직전 | 83/85 | 83 | 49.502~88.971 | -3.110~-2.219 |
| A7 첫 보정 직전 | 5/85 | 5 | 4.719~87.904 | -5.355~-4.580 |
| A7 두 번째 보정 직전 | 5/85 | 5 | 4.361~76.652 | Hit 없음 |
| C1 보정 직전에서 로컬 X +3 cm | 77/85 | 77 | 49.506~82.714 | -3.445~-2.550 |
| 평탄 갑판의 6 cm 관통 대조군 | 75/82 | 0 | 6.124~10.178 | 6.000 |

높이는 캡슐 바닥 기준이다. 선 질의로 대체된 551개 후보 중 546개는 같은 갑판의 보행 가능 중심면을 캡슐 바닥 아래에서 찾았고, 5개는 중심선 Hit가 없었다. 나머지 75개는 평탄면의 6 cm 관통 대조군이었다.

UE 5.8.3 CL 58210709의 `FFloorCheckResult::SetFromLineTrace`는 선 질의 결과를 받아도 스윕의 `ImpactPoint`와 `Location`을 보존한다. 기존 `USWMoverWalkingMode`는 이 `ImpactPoint`를 캡슐 바닥과 비교해 보정량을 정했다. C5 실제 보정에서 이 계산이 캡슐 바닥보다 4.085 cm 낮은 중심면을 81.004 cm 높은 바닥으로 처리하는 것을 확인했다. C1·C2의 과거 `LiftApplied`에는 `bLineTrace` 값이 없어, 당시 개별 Hit의 경로는 미확인이다. 엔진 근거는 `Engine/Plugins/Experimental/Mover/Source/Mover/Private/MoveLibrary/FloorQueryUtils.cpp` 353–373행이다.

## 수정과 회귀 검사

`USWMoverWalkingMode`에서 스윕이 보행 가능 바닥을 반환한 후보는 스윕 깊이를 사용한다. 선 질의 대체 결과의 후보는 실제 캡슐 중심부터 바닥 아래 15 cm까지 Player 캡슐의 월드 충돌 채널과 응답 설정으로 다시 조사한다. `VerifiedDeckLiftDepth`는 기존 바닥과 같은 컴포넌트의 유효한 보행 가능 Hit에서 깊이가 2.4 cm 초과, 캡슐 반높이 미만일 때 그 깊이를 사용한다. 재검사를 통과하지 못하면 `LiftRejected`, 천장 검사에 걸리면 `LiftBlocked`를 기록한다. 보정에 성공한 경우 실제 이동량과 동기화 상태를 함께 갱신하고, 선 질의 대체 경로의 바닥 캐시에 재검사 Hit를 기록한다. [보행 구현](../../../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp#L422)

C5의 실제 보정 계측은 기존 바닥 컴포넌트에만 직접 중심선을 조사했다. D 실행의 실제 보정은 월드 선 질의에서 다른 차단 컴포넌트가 먼저 맞는 경우까지 반영한다. 가상 좌표에서는 C5부터 월드 선 질의를 사용했고, 수정 후에는 가상 Hit에 `VerifiedDeckLiftDepth`도 실행해 `Verified`와 `VerifiedPen`을 기록한다. 가상 질의에는 실제 캡슐 이동과 천장 검사가 포함되지 않는다. [가상 좌표 계측](../../../../Source/ClassFeature/Private/Movement/SWDeckMoverProbe.cpp#L41)

`ArtisticSW.Player.Mover.DeckLiftVerification`은 스윕 깊이 6 cm 유지와 기존 후보 경계, 선 질의 대체의 중심선 미검출, 다른 컴포넌트, 보행 불가 표면, 내부에서 시작한 Hit, 유효 깊이의 양쪽 경계를 검사한다. 기존 `ImpactPoint`가 82.295 cm를 가리켜도 중심 바닥이 2.476 cm 아래이면 보정을 거부하고, 중심 바닥이 6 cm 위이면 6 cm를 보정 깊이로 반환하는지 확인한다. [자동화 코드](../../../../Source/ClassFeature/Private/Tests/SWPlayerMoverGaitTests.cpp#L13)

UE 5.8.3 CL 58210709의 `ArtisticSW2026Editor` Win64 Development 빌드에 34.98초 만에 성공했다. `Saved/Logs/DeckLiftGreen.log`에서 `DeckLiftVerification`과 3단계까지의 자동화 8건이 모두 `Result={Success}`였으며 `Automation Test Queue Empty 9 tests performed`를 확인했다. [3단계 회귀 검사 기록](2026-12-19_PlayerHitPushDeceleration.md#수정과-자동화-검증)

## 수정 후 전용 서버 PIE

`Saved/Logs/DeckContactD1.log`와 `Saved/Logs/DeckContactD2.log`는 C5와 동일한 전용 서버 PIE와 `-SWDeckFloorSamples` 조건에서 수집했다. 같은 갑판의 `LiftRejected`는 D1 권한 16건·소유 10건, D2 권한 2건·소유 2건이었다. 두 실행의 `LiftApplied`와 `LiftBlocked`는 각각 0건이었다. D1 권한 1755·1756에서 기존 `ImpactPoint`는 81.575 cm 깊이를 가리켰고 중심면은 2.401 cm 아래였다. D2 소유 1741·1742의 기존 깊이는 81.494 cm, 중심면은 2.378 cm 아래였다. 두 사례 모두 `RootMotion=0`, `HitPush=0`, `VerifiedPen=0`, 상향 변위 0 cm였다.

| 실행 | `Finalize` 쌍 | XYZ p95 (cm) | XYZ 최대 프레임 · XY / \|Z\| / XYZ (cm) | 전체 쌍의 최대 \|Z\| (cm) · 프레임 |
| --- | ---: | ---: | --- | --- |
| C5 · 수정 전 | 720 | 3.58 | 1841 · 18.56 / 82.37 / 84.44 | 82.372 · 1841 |
| D1 · 수정 후 | 713 | 3.44 | 1760 · 19.55 / 0.06 / 19.55 | 1.083 · 1758 |
| D2 · 수정 후 | 729 | 5.84 | 1560 · 22.84 / 2.19 / 22.94 | 3.317 · 1670 |

D1의 XYZ 최대 프레임에서 권한과 소유 모두 `RootMotion=1`, `HitPush=0`이었다. D2의 최대 프레임에서는 권한 `RootMotion=1`, 소유 `RootMotion=0`, 양쪽 `HitPush=0`이었다. C5에서 82.372 cm였던 최대 수직 오차는 D1 1.083 cm, D2 3.317 cm였다. D2의 전체 XYZ p95는 C5 3.58 cm에서 5.84 cm로 증가했다.

가상 질의에서 기존 보정 후보는 D1 631개, D2 629개였다. 각 실행에서 중심면이 캡슐 바닥 아래인 547개와 중심선 Hit가 없는 6개를 모두 거부했다. 평탄면 6 cm 관통 대조군의 스윕 후보는 D1 78개에서 깊이 6.119~10.486 cm, D2 76개에서 6.164~10.425 cm를 반환했다. 양의 보정 깊이는 자동화와 가상 질의에서 확인했다. D1·D2 실제 보행에서는 재검사를 통과해 캡슐이 위로 이동한 사례가 관측되지 않았다.

D1의 1443과 D2의 1501·1683·1845에서 피격 밀림 종료 첫 스텝의 순방향 XY 속력은 양쪽 모두 120.00 cm/s였다. 네 구간에서 종료 `+1~+10`의 최대 속력 차이는 0.57 cm/s, `0~+10`의 최대 로컬 XYZ 오차는 6.05 cm였다. 수정 전 C2의 종료 1511 뒤 재시뮬레이션 1513에서 확인한 속력 차이와 C5의 종료 1689 뒤 `+5`에서 관측한 50.27 cm/s 차이는 원인·재발 확인이 남아 있다. [3단계 롤백 기록](2026-12-19_PlayerHitPushDeceleration.md#수정-후-전용-서버-pie) · [로그 요약](../../../../Scripts/Diagnostics/SummarizeDeckContact.py)

두 실행의 `LV_ET` 로드에서 기존 `RespawnShipMissing: duplicate player ship BP_PlayerShip_Kelvin_C_2`가 기록됐다. 이 오류와 보정의 관련성은 미확인이다. `Lvl_CY` 실제 승선과 상갑판·선실·계단 이동, 점프·착지, 피격·구르기 회귀 및 반복 실행은 [검증 계획](../plans/PlayerEnemyDeckValidation_2026-12-19.md)에 남아 있다.
