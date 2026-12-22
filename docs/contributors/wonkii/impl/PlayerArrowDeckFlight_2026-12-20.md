# 플레이어 화살의 갑판 직선 비행과 검증

- 작성자 `wonkii` · 작성일 / 최종 갱신 2026-12-20
- 기준 브랜치 / 커밋 `jwj-bugfix-projectile` / `c7b7ae50` 이후 작업 트리
- 상태 완료
- 관련 경로 [구현 계획](../plans/PlayerArrowDeckFlight_2026-12-20.md) · [무기 동작](../../../02_Combat/Weapon.md#움직이는-갑판에서-활-쏘기) · [자동화](../../../../Source/ClassFeature/Private/Tests/PlayerBowLaunchTests.cpp) · [시험 맵](../../../../Content/Level/EnemyTest/LV_ET.umap)

## 원인과 적용 범위

기존 방식은 발사 시 소켓 지점의 선체 속도를 한 번 상속한다. 배의 등속 이동은 반영하지만 이후의 가속과 회전은 반영하지 않는다. 중력도 별도로 작용한다. 같은 배에 고정된 두 지점 사이를 직선으로 연결하려면 사선을 선체 좌표로 유지해야 한다. 이번 변경은 플레이어 활에서만 이 조건을 선택한다. 적 화살과 함포 설정, 기존 발사 속도, BP 에셋은 그대로 두었다.

서버는 선체 좌표에서 발사 지점과 진행 방향을 고정하고 매 틱 이동 거리를 더한다. 선체와 함께 움직이는 피격면은 현재 선체 자세에 맞춘 구간으로, 고정된 월드 장애물은 화살의 직전 월드 위치에서 새 위치까지 검사한다. 먼저 맞은 대상에 기존 충돌·피해 처리를 적용한다. 선체 기준 구간이 끝나면 남은 틱 시간부터 독립 비행한다. 원격 조준은 시선 하나를 전달하며, 발사 후 적의 속도나 위치를 사용하지 않는다.

## 재현과 검증

로컬 Launcher UE 5.8.3 CL 58210709에서 `ArtisticSW2026Editor Win64 Development` 빌드가 성공했다. 프로젝트의 기본 엔진과 `EngineAssociation`은 유지했다. 자동화는 `-NullRHI`, 실제 카메라 조준 PIE는 `-RenderOffscreen`으로 실행했다.

- 변경 전 `Saved/BowDeckBaseline.log`에서 기존 10건이 통과했다. 이 중 `ShipPointVelocity`와 `IndependentFlight`는 기존 물리 발사 경로의 회귀 기준이다.
- `DeckFlight`는 [BP_Arrow](../../../../Content/GameplayAbilitySystem/Weapon/BP_Arrow.uasset)와 [T1 갑판 근접 적](../../../../Content/GameplayAbilitySystem/Enemy/Balancing/T1/T1_BP_DeckMeleeEnemy.uasset)을 로드한다. 20 ms 간격으로 선체 위치와 회전을 바꿔 4,000 cm/s 화살의 갑판 좌표를 검사한다. 명중 시 체력 100 → 90, 회피와 난간 차단 시 100 유지가 기준이다.
- `DeckView`는 저장된 시선의 수신과 발사 사이에 선체를 이동·회전한다. 중복 요청, 선체 불일치와 이탈, 시각과 시선 값 오류도 검사한다.
- 20 ms 동안 400 cm 횡이동하는 경우 두 경로 중 한쪽만 가로지르는 고정 벽으로 시험했다. 초기에는 동적 쿼리에도 고정 벽이 반환됐다. 충돌 컴포넌트의 실제 이동성을 분류해 같은 구간을 재검사한 뒤 월드 경로상의 벽만 막았다. 이동·회전 시험의 충돌 전 **12개 표본에서 최대 오차는 0.000021 cm**였다. 이 값은 지정한 선체 변환과 수식의 차이이며 네트워크 화면 오차는 포함하지 않는다.
- `Saved/BowDeckRegression.log`에서 12건 모두 성공했다. 실행 필터는 `ArtisticSW.PlayerBow+ArtisticSW.Item.Arrow+ArtisticSW.Item.Bow+ArtisticSW.GAS.Strength.ArrowLaunch+ArtisticSW.Enemy.RangedEnemy.ProjectileTeamFilter+ArtisticSW.Enemy.RangedEnemy.StrengthProjectilePayload`다.

## PIE 점검 절차

1. `LV_ET`에서 `BP_Player_Woman`을 `DebugShip_M_1`의 `DebugArrival`로 이동시킨다. 이동 베이스가 `BP_ES_Mid_1`의 `DeckMesh_Simple`인지 확인하고 `ShortBow1`을 장착한다.
2. 가까운 갑판 적의 AI 이동을 멈춘다. 카메라를 해당 적의 몸통으로 향하게 하고 우클릭을 유지한 채 좌클릭으로 두 번 당겼다가 놓는다. 시험에서는 로컬 스크립트 `Saved/BowDeckPIE.py`로 입력했다.
3. `sw.Projectile.DebugLaunch 1`로 시선 좌표계, 서버의 조준 대상, 정책, 최초 충돌 대상, 체력 변화를 비교한다. 네트워크에서는 같은 발사 ID로 비교한다. 클라이언트와 서버의 액터 이름 끝 번호는 다를 수 있다.

초기 `-NullRHI` PIE에서는 두 요청 모두 시선 수신 기록 없이 거절됐다. 렌더링을 켜고 유효한 뷰포트에서 재시험했다. 첫 원격 사격은 명중했지만 다음 장전이 시작되지 않았다. `BeginRelease`가 유지한 완전 장전 플래그가 반동 중 재장전 분기를 막고 있었다. [발사 능력](../../../../Source/ClassFeature/Private/Attacker/GA_BowAimFire.cpp)의 입력 순서를 수정하고 [장전 중단 시험](../../../../Source/ClassFeature/Private/Tests/PlayerBowInterruptionTests.cpp)에 대기 중 중복 차단과 확정 후 재장전 검사를 추가했다.

## PIE 결과와 적용 한계

- 단독 PIE `Saved/BowDeckSoloVerified.log`에서 두 발 모두 `DeckLine`으로 같은 적을 맞혔다. 대상 체력은 50 → 25 → 0, 옆 적은 50을 유지했다.
- 단일 프로세스 전용 서버와 클라이언트 2명의 `Saved/BowDeckNetworkVerified.log`에서 두 발 모두 서버 명중과 두 클라이언트의 화살 생성을 확인했다. 다만 첫 발의 카메라 광선은 클라이언트에서 `DeckMesh_Complex`를 먼저 선택했고 서버에서 적을 선택했다. 이 두 실행 후 현재 선체가 조준을 가린 경우에도 선체 기준 시선을 전송하도록 수정했다. `DeckView`에서 선체를 이동·회전해도 같은 엄폐물을 선택하고 일반 물리 비행을 유지하는지 확인했다.

- 최종 전용 서버 PIE `Saved/BowDeckRemoteFinal.log`에서는 두 발 모두 클라이언트와 서버에서 `Space=Ship`이었고 서버에서 `Policy=DeckLine`, 속력 4,000 cm/s로 발사됐다. 조준자와 관전자 월드에서 두 화살의 복제 생성을 확인했다. 첫 발이 막힌 상황은 카메라가 엄폐를 선택한 앞선 사례와 구분한다. 이번에는 카메라에 적이 보였고 활 소켓에서 출발한 화살이 선체에 먼저 닿았다.

| 발사 ID 앞 8자리 | 서버 조준 대상 | 최초 충돌 | 대상 체력 |
| --- | --- | --- | --- |
| `266A0EEF` | `T1_BP_DeckMeleeEnemy_C_8` | `BP_ES_Mid_1_C_1.DeckMesh_Complex` | 50 유지 |
| `FE81633D` | `T1_BP_DeckMeleeEnemy_C_8` | 해당 적의 `CollisionCylinder` | 50 → 25 |

맵 초기화 중 `RespawnShipMissing: duplicate player ship` 오류가 변경 전부터 기록됐다. 이 시험은 적선으로 직접 이동하므로 플레이어 선박 리스폰은 검증하지 않았다. 패키징 서버, 인위적인 지연·손실, 클라이언트 화면의 시각적 부드러움, 비행 중 Room 복원은 이번 검증 범위에서 제외했다.
