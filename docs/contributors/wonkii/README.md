# wonkii 개인 작업 문서

| 항목 | 내용 |
| --- | --- |
| 작성자 | wonkii |
| 작성일 / 최종 갱신 | 2026-12-19 / 2026-12-19 |
| 기준 브랜치 / 커밋 | `jwj-Conflict` / `b7ce3597f151` |
| 상태 | 진행 중 |
| 관련 경로 | [LV_ET](../../../Content/Level/EnemyTest/LV_ET.umap), [Player 이동 코드](../../../Source/ClassFeature/Private/BasePlayer.Mover.cpp), [갑판 경로 코드](../../../Source/Enemy/Private/DeckAI/DeckWalkRouteComponent.cpp) |

## 갑판의 Player와 Enemy 충돌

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
