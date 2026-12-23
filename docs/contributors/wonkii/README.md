# `wonkii` 작업 현황 및 문서 목차

작성자 `wonkii` · 최초 작성 2026-12-11 · 최종 갱신 2026-12-22

[공용 문서 안내](../../README.md) · [저장소 작업 규칙](../../../AGENTS.md)

## 전시용 LAN 멀티플레이

[로비 연결과 Windows 패키징 계획 및 결과](plans/ExhibitionLAN_2026-12-22.md) · 완료 · 동일 PC 두 프로세스 검증, 실제 부스 검증 별도

## 플레이어와 적 AI의 충돌 및 이동

`jwj-Conflict`의 2026-12-20 변경에서 플레이어 캡슐과 겹쳤을 때 적이 밀리는 예외를 제거했다. [적용 내용과 검증 결과](../../Player_AI_Collision_Prevention_Plan.md)와 [1차 구현과 실측 기록](../../Player_AI_Collision_Plan.md)을 참고한다.

### 2026-12-19 갑판 충돌과 피격 감속 조사

당시 기준은 `jwj-Conflict`의 `b7ce3597f151`이다. [시험 맵](../../../Content/Level/EnemyTest/LV_ET.umap) · [플레이어 이동 코드](../../../Source/ClassFeature/Private/BasePlayer.Mover.cpp) · [갑판 적 경로 코드](../../../Source/Enemy/Private/DeckAI/DeckWalkRouteComponent.cpp)

단독 PIE와 전용 서버·클라이언트 2명에서 관측한 Player 캡슐 접촉은 Enemy 공격 루트 모션 중 발생했다. 2·3단계에서 피격 종료 속력과 활성 피격 중 롤백 감속을 수정했다. 4단계에서 약 83 cm의 단측 상향 보정을 재현하고 같은 갑판의 중심선 재검사를 추가했다. 5·6단계에서는 피격 종료 후 무입력 보행 이력을 최대 10스텝 유지했다. 종료 후 10스텝의 최대 속력 차이는 일반 PIE 0.12 cm/s, 강제 롤백 0.26 cm/s였다. 피격 감속 조사를 마쳤으며 `Lvl_CY` 실제 승선 회귀는 미실시다.

| 문서 | 상태 |
| --- | --- |
| [Player–Enemy 갑판 충돌 진단](impl/PlayerEnemyDeckCollision_2026-12-19.md) | 완료 |
| [Player–Enemy 갑판 충돌 구현 계획](plans/PlayerEnemyDeckCollision_2026-12-19.md) | 진행 중 |
| [Player–Enemy 갑판 충돌 검증 계획](plans/PlayerEnemyDeckValidation_2026-12-19.md) | 진행 중 |
| [Player–Enemy 갑판 충돌 1단계 완료 기록](logs/2026-12-19_PlayerEnemyDeckCollision.md) | 완료 |
| [Player 피격 밀림 네트워크 2단계 기록](logs/2026-12-19_PlayerHitPushNetwork.md) | 종료 첫 스텝 검증 완료 |
| [Player 피격 밀림 종료 감속 3단계 기록](logs/2026-12-19_PlayerHitPushDeceleration.md) | 활성 밀림 롤백 검증 완료 · 종료 후 속력 차이 조사 필요 |
| [Player 갑판 상향 보정 4단계 기록](logs/2026-12-19_PlayerDeckFloorLift.md) | 수정·자동화 9건·`LV_ET` 전용 서버 PIE 2회 확인 · `Lvl_CY` 회귀 미실시 |
| [Player 피격 밀림 종료 후 롤백 5단계 기록](logs/2026-12-19_PlayerHitPushRollback.md) | 종료 +2 복원 검증 · +4·+8 감속 차이 남음 |
| [Player 피격 밀림 종료 후 늦은 롤백 6단계 기록](logs/2026-12-19_PlayerHitPushLateRollback.md) | +10까지 이력 유지 · 강제 +2·+4·+8 복원 검증 · 자동화 9건 통과 |

## 계획

기획, 설계, 구현 계획은 [`plans/`](plans/)에 `<Topic>_YYYY-MM-DD.md` 형식으로 작성한다.

| 문서 | 상태 | 최종 갱신 |
| --- | --- | --- |
| [움직이는 갑판에서 플레이어 화살의 직선 비행 계획](plans/PlayerArrowDeckFlight_2026-12-20.md) | 완료 | 2026-12-20 |
| [여러 목표와 조종 상황별 HUD 설계](plans/Multi_Objective_HUD_2026-12-14.md) | 완료 | 2026-12-14 |
| [레벨 진입 목표 HUD 설계](plans/Level_Objective_HUD_2026-12-14.md) | 완료 | 2026-12-14 |
| [`wonkii` 전용 문서 분리 및 AI 규칙 적용 계획](plans/Agent_Docs_Separation_Plan_2026-12-11.md) | 완료 | 2026-12-11 |
| [Dedicated Server 조타(Helm) Network Physics 추진력 미적용 원인 분석 및 해결 계획](plans/DedicatedServer_Helm_NetworkPhysics_Fix_Plan_2026-12-11.md) | 초안 | 2026-12-11 |

## 구현 및 인수인계

구현 요약, 에디터 설정, 진단, 인수인계는 [`impl/`](impl/)에 `<Topic>_YYYY-MM-DD.md` 형식으로 작성한다.

| 문서 | 상태 | 최종 갱신 |
| --- | --- | --- |
| [포트포워딩 호스팅 및 접속 체크리스트](impl/PortForwarding_HostJoin_Guide_2026-12-22.md) | 완료 | 2026-12-22 |
| [플레이어 화살의 갑판 직선 비행과 검증](impl/PlayerArrowDeckFlight_2026-12-20.md) | 완료 | 2026-12-20 |
| [Unreal MCP와 Codex 로컬 연동](impl/Unreal_MCP_Codex_Setup_2026-12-13.md) | 완료 | 2026-12-14 |
| [Dedicated Server 조타 Network Physics 수정](impl/DedicatedServer_Helm_NetworkPhysics_Fix_2026-12-12.md) | 완료 | 2026-12-12 |

## 작업 로그

일자별 작업 내용과 트러블슈팅은 [`logs/`](logs/)에 `YYYY-MM-DD_<Topic>.md` 형식으로 작성한다. 갑판 충돌과 피격 감속 로그는 위 조사 항목에서 확인할 수 있다.
