# Player 피격 밀림 종료 후 늦은 롤백 6단계 기록

| 항목 | 내용 |
| --- | --- |
| 작성자 | wonkii |
| 작성일 / 최종 갱신 | 2026-12-19 / 2026-12-19 |
| 기준 브랜치 / 커밋 | `jwj-Conflict` / `b7ce3597f151` |
| 상태 | 종료 +10까지 수정 · 강제 +2·+4·+8 검증 · 자동화 9건 통과 |
| 관련 문서 | [5단계 피격 밀림 종료 후 롤백](2026-12-19_PlayerHitPushRollback.md) · [4단계 갑판 상향 보정](2026-12-19_PlayerDeckFloorLift.md) · [검증 계획](../plans/PlayerEnemyDeckValidation_2026-12-19.md) |

## 기존 C3·C5·E3 로그 비교

`Saved/Logs/DeckContact{C3,C5,E3}.log`의 UE 5.8.3 CL 58210709 `LV_ET` 단일 프로세스 전용 서버 PIE와 클라이언트 2명 기록을 재집계했다. 여성 Player의 `HitPush=1 → 0` 첫 권한 순방향 스텝을 `0`으로 두고, 같은 `ServerFrame`의 권한 `WalkingSpring`과 소유 `Resim=1 FirstResim=1`을 대조했다. C3·C5는 자연 롤백, E3는 승선 요청 뒤 16~28초 동안 매 틱 `np.ForceReconcile 1`을 요청한 5단계 강제 롤백 검사다.

| 실행 · 종료 SF | 늦은 첫 롤백 SF | 시작 XY 권한 / 소유 (cm/s) | 제안 XY 권한 / 소유 재실행 (cm/s) |
| --- | --- | ---: | ---: |
| C3 · 1537 | 1541 (+4) | 14.15 / 14.12 | 2.57 / 13.54 |
| C3 · 1537 | 1545 (+8) | 7.86 / 7.83 | 7.85 / 7.51 |
| C5 · 1513 | 1519 (+6) | 3.72 / 3.68 | 6.77 / 3.52 |
| C5 · 1689 | 1699 (+10) | 6.60 / 6.60 | 4.79 / 6.33 |
| E3 · 1500 | 1508 (+8) | 7.86 / 7.85 | 7.85 / 7.53 |
| E3 · 1682 | 1690 (+8) | 10.72 / 10.72 | 7.57 / 10.28 |
| E3 · 1844 | 1848 (+4) | 14.56 / 14.57 | 3.09 / 13.96 |

일곱 표본의 `PostSim`에서 양쪽 모두 `Walking`, 이동과 점프 입력 없음, `RootMotion=0 HitPush=0`이었으며 `BP_ES_Mid_1_C_1.DeckMesh_Simple`을 베이스로 사용했다. `BeforeXY`의 `V·A·I` 크기는 표시 정밀도에서 일치했다. 권한은 `DidGenerateMove=1`이고 소유 첫 재실행은 `Found=0 Restored=0 DidGenerateMove=0`이었다. E3의 늦은 표본은 `PushDecaySteps=0`이었다. 두 역할 모두 `AfterXY.I=0`이었지만 `AfterXY.A`와 제안 속력은 갈렸다. 자연 롤백 C3 +4와 강제 롤백 E3 +4는 각각 10.97·10.87 cm/s의 제안 차이를 보였다. 5단계에서 복원을 확인한 E3 +2는 `PushDecaySteps=1 Restored=1`이었고 제안 속력 차이는 0.01 cm/s였다. [5단계 실측](2026-12-19_PlayerHitPushRollback.md#수정-후-직접-검증)

| 실행 · 종료 SF | +1~+10 순방향 최대 XY 속력 차이 (cm/s) | +10 속력 권한 / 소유 (cm/s) | 0~+10 최대 로컬 XY / 절대 Z (cm) |
| --- | ---: | ---: | ---: |
| C3 · 1537 | 3.83 | 6.40 / 5.88 | 5.918 / 0.571 |
| C5 · 1513 | 5.09 | 6.40 / 1.93 | 7.365 / 0.416 |
| C5 · 1689 | 50.27 | 4.79 / 33.06 | 5.183 / 0.075 |
| E3 · 1500 | 0.50 | 6.40 / 5.90 | 1.506 / 0.191 |
| E3 · 1682 | 4.28 | 3.77 / 8.05 | 0.260 / 0.348 |
| E3 · 1844 | 4.42 | 6.28 / 5.03 | 1.376 / 0.067 |

각 행의 순방향 `PostSim` 10쌍과 같은 갑판 베이스의 마지막 `Finalize` 5쌍을 사용했다. C5 종료 1689에는 `IntermediateVelocity`가 소유에서 70.90 cm/s까지 증가한 +2 재실행이 포함된다. 이 창의 50.27 cm/s 차이와 이후 +10 첫 재실행의 제안 차이 1.54 cm/s는 각각 기록했다. 전체 C5의 상향 오보정은 별도 `SF1838`에서 발생했고 수정 후 E3의 상향 적용과 차단은 각각 0건이었다. [4단계 바닥 보정](2026-12-19_PlayerDeckFloorLift.md#c5-실제-단측-보정-재현)

## 수정 범위

기존 `FSWMoverGaitState`의 피격 종료 이력을 2스텝에서 10스텝(16 ms × 10)으로 늘렸다. 마지막으로 차이가 관측된 +10까지 포함하고 +11부터 만료한다. 같은 베이스와 본에서 무입력 보행이 이어질 때만 카운터가 유지된다. 다른 레이어 이동, 이동 입력, 보행 이탈, 베이스 전환 시 지운다. 첫 재시뮬레이션에서 보행 스프링이 있고 `DidGenerateMove` 키가 없을 때만 복원한다. 보행 상태 전송 크기가 6비트에서 8비트로 변경돼 서버와 클라이언트는 같은 빌드를 사용해야 한다. 일반 보행, Enemy 경로 및 갑판 보정 코드는 이번 단계에서 변경하지 않았다.

## 강제 롤백 F2

`Saved/Logs/DeckContactF2.log`에서 같은 베이스의 보행, 피격·루트 모션 비활성, 동일한 시작 스프링을 확인했다. 아래 세 건 모두 `FirstResim=1 Found=0 Restored=1`이었다. 활성 피격과 종료 이력이 모두 없는 소유 첫 재실행 93건은 복원 0건이었다.

| 종료 SF | 첫 재실행 SF | 남은 스텝 | 제안 XY 권한 / 소유 (cm/s) |
| --- | --- | ---: | ---: |
| 1493 | 1497 (+4) | 7 | 2.57 / 2.58 |
| 1891 | 1893 (+2) | 9 | 34.66 / 34.65 |
| 1891 | 1899 (+8) | 3 | 7.60 / 7.62 |

C3 SF1541과 F2 SF1497에서 권한 제안은 2.57 cm/s로 같았고 소유 재실행은 13.54에서 2.58 cm/s로 달라졌다. 서로 다른 PIE 실행이므로 전체 위치 오차 변동을 수정 효과로 단정할 수 없다. F2 전 구간 763쌍의 XYZ p95는 3.10 cm, 최대 18.93 cm(SF1552)는 권한에만 루트 모션이 있었다. 최대 절대 Z는 3.764 cm였다. 권한과 소유가 각각 22건의 상향 후보를 거부했고 적용과 차단은 0건이었다.

## 일반 PIE F1 및 종료 구간 비교

`Saved/Logs/DeckContactF1.log`는 강제 재조정 없이 수집했다. 같은 갑판 730쌍의 XYZ p95는 4.30 cm, 최대 17.98 cm(SF1548)는 권한에만 루트 모션이 있었다. 최대 절대 Z는 3.650 cm였다. 권한 16건과 소유 20건의 상향 후보를 거부했고 적용과 차단은 0건이었다. 두 종료 모두 +10까지 새 롤백이 없었다. F1과 F2의 네 종료 속력은 모두 양쪽 120.00 cm/s였다.

| 실행 · 종료 SF | +1~+10 최대 속력 차이 (cm/s) | +10 권한 / 소유 (cm/s) | 0~+10 갑판 최대 XY / 절대 Z (cm) |
| --- | ---: | ---: | ---: |
| F1 · 1489 | 0.01 | 6.40 / 6.40 | 7.198 / 0.367 |
| F1 · 1887 | 0.12 | 6.30 / 6.30 | 0.444 / 0.330 |
| F2 · 1493 | 0.01 | 6.40 / 6.40 | 4.816 / 0.272 |
| F2 · 1891 | 0.26 | 6.22 / 6.25 | 0.479 / 0.351 |

각 종료에서 순방향 속력 10쌍과 위치 5쌍을 비교했다. 두 실행 모두 `RespawnShipMissing: duplicate player ship BP_PlayerShip_Kelvin_C_2`가 남아 있으며 감속 차이와의 관련성은 확인하지 못했다. F1·F2의 해당 적 선박에서 이 Player에 대한 Enemy Impact 표본은 0건이다. 일반 보행이 밀림의 원인이라는 근거가 없어 감속·교차·군집 정책은 변경하지 않는다.

## 판정과 한계

Development Editor 빌드 및 `Saved/Logs/DeckLateRollbackGreen.log`의 9건이 통과했다. PointReservationLifecycle, WaypointFollowsMovingDeck, MVPPolicyDefaults, PlayerConfiguration, PushNetSerialize, PushWalkingResim, DirectionalInputResolution, Gait, DeckLiftVerification을 실행했다. PushWalkingResim에서 +1~+10 허용, +11 만료, 입력과 베이스 분리, 8비트 왕복, 잘못된 카운터 11 거부를 확인했다.

해당 피격 감속 수정은 여기서 마친다. 새 빌드의 실제 +6·+10 첫 롤백과 자연 롤백 재발 여부는 PIE에서 확인하지 못했다. `Lvl_CY` 실제 승선, 계단·선실 및 루트 모션 시점 차이는 별도 검증 대상이다. 실제 승선이나 일반 보행에서 독립된 밀림 증거가 수집되면 [검증 계획](../plans/PlayerEnemyDeckValidation_2026-12-19.md)의 해당 장면을 다시 확인한다.

## 직접 테스트

1. UE 5.8.3 CL 58210709에서 `/Game/Level/EnemyTest/LV_ET`를 `Play As Client`, 플레이어 2명, `Run Under One Process`로 실행한다. [PIE PowerShell 예시](2026-12-19_PlayerEnemyDeckCollision.md#단독-pie-재실행)의 `PlayNetMode=PIE_Client`, `PlayNumberOfClients=2`, `-NullRHI`, `-ExecCmds="t.MaxFPS 30"`과 `-SWDeckContactProbe -SWDeckFloorSamples`를 사용한다.
2. `-ExecutePythonScript`로 `Scripts/Diagnostics/DeckContactPIE.py`를 실행한다. 스크립트가 여성 Player에 대응하는 서버 컨트롤러에서 `ServerEnemyShipDebugTeleport("DebugShip_M_1", "DebugArrival")`를 호출한다. 갑판 도착 후 이동·점프·구르기를 입력하지 않고 적의 공격을 받는다. 자연 롤백 실행을 저장한 뒤 `-SWDeckForceReplay`를 추가해 별도 실행한다. 강제 실행에서는 스크립트가 승선 요청 16~28초 뒤 `np.ForceReconcile 1`을 반복한다.
3. 같은 갑판 베이스에서 `HitPush=1 → 0` 뒤 10스텝 동안 권한·소유 `PostSim` XY 속력과 `Finalize.CapsuleLocal`의 XY·Z를 대조한다. 종료 속력은 양쪽 120 cm/s이고 이후 감속한다. 늦은 롤백에서 `FirstResim=1`일 때 `WalkingSpring`의 `BeforeXY`, `AfterXY`, `ProposedXY`를 함께 확인한다. 속력 차이가 수십 cm/s로 지속되거나 갑판 Z가 급등하면 `RootMotion`, `HitPush`, `LiftApplied`를 확인한다. 새 롤백이 생긴 경우에만 해당 스텝의 재발 여부를 판정한다.
4. `python Scripts/Diagnostics/SummarizeDeckContact.py Saved/Logs/DeckContactF2.log`에서 파일명을 실제 로그로 바꾼다. `owner_first_replays`에서 이력이 남고 키가 없으면 `Restored=1`이고 `AuthorityProposedXY`와 `ProposedXY`가 가까워야 한다. +4에서 2.57 / 13.54처럼 벌어지면 재발 징후다.
