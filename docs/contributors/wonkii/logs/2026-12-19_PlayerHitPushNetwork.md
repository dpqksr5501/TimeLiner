# Player 피격 밀림 네트워크 2단계 기록

| 항목 | 내용 |
| --- | --- |
| 작성자 | wonkii |
| 작성일 / 최종 갱신 | 2026-12-19 / 2026-12-19 |
| 기준 브랜치 / 커밋 | `jwj-Conflict` / `b7ce3597f151` |
| 상태 | 2단계 종료 스텝 수정 검증 완료 · 후속 속도 차이 조사 필요 |
| 관련 문서 | [1단계 완료 기록](2026-12-19_PlayerEnemyDeckCollision.md) · [검증 계획](../plans/PlayerEnemyDeckValidation_2026-12-19.md) |

## 범위와 측정 방법

피격 밀림 종료 시 권한과 소유 클라이언트의 수평 속도를 비교한다. 일반 보행 접근·측면 이동 감속은 적용 근거가 확보될 때까지 보류한다.

`LV_ET`에서 UE 5.8.3 CL 58210709, 전용 서버와 클라이언트 2명, 동일 프로세스, 무입력, `-NullRHI`, `t.MaxFPS 30`, `-SWDeckContactProbe` 조건을 사용했다. `BP_Player_Woman_C_0`이 `BP_ES_Mid_1_C_1.DeckMesh_Simple`을 밟은 표본으로 집계했다. 종료 속도는 역할별 연속 `ServerFrame`의 `PostSim`에서 `HitPush=1` 다음 `HitPush=0`이 된 첫 스텝의 월드 XY 속력이다. 위치 오차는 각 `ServerFrame`에서 역할별 마지막 `Finalize`의 `CapsuleLocal` XYZ 거리다. `Resim`과 `RootMotion`을 함께 확인한다. [로그 요약 스크립트](../../../../Scripts/Diagnostics/SummarizeDeckContact.py)

## A6–A8 기준 관측

아래 여덟 종료 스텝은 권한과 소유 양쪽에서 `Resim=0`, `RootMotion=0`이었다. A6의 종료 직후 오차를 바탕으로 권한의 종료 프레임부터 `+5`까지를 탐색 구간으로 정했다. 이 구간에서 양쪽 `Finalize`가 있는 표본만 비교했으며, A6–A8에서 종료당 3쌍을 확보했다.

| 실행 | 종료 `ServerFrame` | 권한 XY (cm/s) | 소유 XY (cm/s) | 구간 위치 오차 최대 (cm) |
| --- | ---: | ---: | ---: | ---: |
| A6 · `Saved/Logs/DeckContactA6.log` | 1498 | 120.00 | 441.44 | 23.55 |
| A6 | 1680 | 120.00 | 270.43 | 18.11 |
| A6 | 1842 | 120.00 | 445.82 | 36.92 |
| A7 · `Saved/Logs/DeckContactA7.log` | 1491 | 120.00 | 445.84 | 37.22 |
| A7 | 1889 | 120.00 | 382.09 | 30.22 |
| A8 · `Saved/Logs/DeckContactA8.log` | 1494 | 120.00 | 441.38 | 23.59 |
| A8 | 1676 | 120.00 | 261.89 | 10.39 |
| A8 | 1836 | 120.00 | 445.86 | 36.93 |

A6의 종료 `PostSim` 1842 이후 `Finalize` 1847에서 36.92 cm가 기록됐고, 소유자 롤백·재시뮬레이션 뒤 1849에서 0.95 cm로 줄었다. A7은 전체 위치 비교 725쌍에서 p95 2.90 cm, 최대 52.64 cm였다. 최대 프레임 1948은 권한 `LiftApplied` 1947·1948과 겹쳤고, 소유의 `LiftApplied`는 1949·1950에 기록됐다. 이 상향 보정 네 건은 `RootMotion=1`, `HitPush=0`이었다. A7의 전체 최대값은 종료 속도 표의 두 스텝과 분리해 해석한다.

A8은 `FinishMode`와 `FinishClamp` 계측을 추가한 기준 실행이다. 세 종료 직전 `PostSim`에서 권한은 `2/120.00`(`ClampVelocity`), 소유는 `0/0.00`(`MaintainLastRootMotionVelocity`)이었다. 전체 `HitPush=1` 표본에서 권한은 `2/120.00` 42건, 소유는 `2/120.00` 10건과 `0/0.00` 38건이었다. 위치 비교 781쌍의 p95는 2.74 cm였고 최대는 `ServerFrame=1841`의 36.93 cm였다.

## 종료 속도 설정 경로

기준 실행의 `UGA_PlayerHitReaction::StartFallbackRootMotion`은 Mover에서 `FSWMoverHitReactionPush`를 생성하고 종료 모드를 `ClampVelocity`, 제한값을 `120.f`로 설정했다. 종료 모드와 제한값의 직접 계측은 A8부터 적용했다. [피격 능력 구현](../../../../Source/ClassFeature/Private/GAS/Ability/GA_PlayerHitReaction.cpp#L89)

기준의 `FSWMoverHitReactionPush`는 `FLayeredMove_LinearVelocity`의 직렬화를 상속했다. UE 5.8.3 CL 58210709의 `Engine/Plugins/Experimental/Mover/Source/Mover/Private/LayeredMove.cpp:13–31`에서 `FLayeredMoveFinishVelocitySettings::NetSerialize`는 저장 시 설정 유무 플래그를 `0`으로 기록하므로 종료 모드와 제한값이 전송 데이터에서 빠진다. A8의 종료 직전 설정 차이와 부합한다. [피격 밀림 타입](../../../../Source/ClassFeature/Private/Movement/SWMoverMontageRootMove.h#L30)

## 수정과 자동화 검증

수정 전 `ArtisticSW.GAS.HitReaction.PushNetSerialize`는 새 수신 객체와 재사용 객체에서 모두 실패했다. 종료 제한값은 각각 0과 999 cm/s였고, 종료 모드도 `ClampVelocity` 검사를 통과하지 못했다. `Saved/Logs/DeckPushRed.log`의 `Result={Fail}`을 확인했다. [직렬화 테스트](../../../../Source/ClassFeature/Private/Tests/PlayerHitReactionTests.cpp#L125)

`FSWMoverHitReactionPush`의 생성자와 성공한 역직렬화 직후에 `ClampVelocity` 모드와 `120.f`를 설정하도록 수정했다. 직렬화는 기존 `Super::NetSerialize` 전송 형식을 사용한다. 피격 능력에 있던 중복 설정은 제거했다. UE 5.8.3 CL 58210709의 `ArtisticSW2026Editor` Win64 Development 빌드를 완료했다. [피격 밀림 구현](../../../../Source/ClassFeature/Private/Movement/SWMoverMontageRootMove.cpp#L48)

수정 후 `Saved/Logs/DeckPushGreen.log`에서 `ArtisticSW.GAS.HitReaction.PushNetSerialize`와 기존 회귀 검사 6개의 성공 및 `Automation Test Queue Empty 7 tests performed`를 확인했다. [기존 회귀 검사 목록](2026-12-19_PlayerEnemyDeckCollision.md#기존-자동화-회귀-검사)

## 수정 후 전용 서버 PIE

같은 PIE 조건에서 B1·B2의 `HitPush=1` `PostSim` 표본은 모두 `FinishMode=2`, `FinishClamp=120.00`이었다. 권한·소유 순으로 B1은 28·28건, B2는 28·32건이다. 아래 종료 스텝은 양쪽 `Resim=0`, `RootMotion=0`이었다.

| 실행 | 종료 `ServerFrame` | 권한 XY (cm/s) | 소유 XY (cm/s) | 구간 위치 오차 최대 (cm) |
| --- | ---: | ---: | ---: | ---: |
| B1 · `Saved/Logs/DeckContactB1.log` | 1494 | 120.00 | 120.00 | 13.32 (3쌍) |
| B1 | 1892 | 120.00 | 120.00 | 11.32 (3쌍) |
| B2 · `Saved/Logs/DeckContactB2.log` | 1490 | 120.00 | 120.00 | 12.43 (3쌍) |
| B2 | 1888 | 120.00 | 120.00 | 11.04 (3쌍) |

두 실행 모두 종료 5스텝 뒤의 `PostSim`에서 수평 속도 차이가 다시 관측됐다. 아래 표본은 양쪽 `Resim=0`, `RootMotion=0`, `HitPush=0`이었다. B1의 `Finalize` 위치 차이는 탐색 구간을 지난 1503에서 32.36 cm였다.

| 실행 | `ServerFrame` | 권한 XY (cm/s) | 소유 XY (cm/s) |
| --- | ---: | ---: | ---: |
| B1 | 1499 | 3.72 | 247.59 |
| B1 | 1897 | 5.92 | 217.47 |
| B2 | 1495 | 3.72 | 228.54 |
| B2 | 1893 | 7.17 | 213.29 |

전체 위치 비교에서 B1은 748쌍, p95 4.00 cm, 최대 52.87 cm(`ServerFrame=1951`)였다. B2는 735쌍, p95 3.73 cm, 최대 52.44 cm(`ServerFrame=1947`)였다. 각각 권한의 `LiftApplied` 1950·1951과 1946·1947이 최대값 구간과 겹쳤다. 소유의 `LiftApplied`는 각각 1952·1953과 1948·1949였다. 이 상향 보정은 모두 `RootMotion=1`, `HitPush=0`이었다. 두 실행의 `LV_ET` 로드에서 기존 `RespawnShipMissing: duplicate player ship BP_PlayerShip_Kelvin_C_2`가 다시 기록됐다. 피격 밀림과의 관련성은 미확인이다.

## 2단계 판정과 남은 검증

수정 후 두 실행의 종료 네 건에서 권한과 소유의 첫 종료 스텝이 모두 120.00 cm/s로 일치했다. 같은 탐색 구간의 위치 오차 최대는 A6–A8에서 종료별 10.39–37.22 cm, B1·B2에서 11.04–13.32 cm였다. 각 종료에서 비교 가능한 `Finalize`가 3쌍인 탐색 결과다.

첫 피격의 순방향 `PostSim`은 종료 바로 다음 스텝부터 달랐다. B1의 1495에서 권한 67.04, 소유 113.33 cm/s였고 B2의 1491에서는 권한 67.04, 소유 127.35 cm/s였다. 다음 단계에서는 종료 직전부터 10스텝 뒤까지 무입력 감속과 롤백·재시뮬레이션 시 복원되는 상태를 대조한다. 루트 모션 중 상향 보정은 별도 구간으로 검증한다. 일반 보행 접근·측면 이동 감속은 보류한다.

