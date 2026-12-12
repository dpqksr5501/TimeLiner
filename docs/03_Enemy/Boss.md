# 보스 행동과 복귀

선상 보스의 공통 상태와 조우 처리는 `ShipBossEnemy` 및 `BossEncounterComponent`에서 추적한다. 총잡이의 전투 설정은 전용 데이터로 분리되어 있다.

## 처리 흐름

연속 돌진과 연속 소멸은 개별 능력으로 구현되어 있다. 사무라이 돌진 실패 복구와 공통 갑판 복귀는 각각 별도의 컴포넌트가 담당한다.

## 확인할 사항

보스 유형별 실제 사용 패턴은 부여된 능력과 행동 트리에서 확인한다. 실패 후에는 이동 목표와 갑판 복귀 상태를 함께 점검한다.

## 관련 파일

- [ShipBossEnemy.cpp](../../Source/Enemy/Private/BossAI/ShipBossEnemy.cpp)
- [BossEncounterComponent.cpp](../../Source/Enemy/Private/BossAI/BossEncounterComponent.cpp)
- [GunnerBossCombatData.cpp](../../Source/Enemy/Private/BossAI/GunnerBossCombatData.cpp)
- [GA_BossChainSlashDash.cpp](../../Source/Enemy/Private/GAS/Ability/Boss/GA_BossChainSlashDash.cpp)
- [GA_BossChainVanish.cpp](../../Source/Enemy/Private/GAS/Ability/Boss/GA_BossChainVanish.cpp)
- [SamuraiDashRecoveryComponent.cpp](../../Source/Enemy/Private/BossAI/SamuraiDashRecoveryComponent.cpp)
- [BossDeckRecoveryComponent.cpp](../../Source/Enemy/Private/BossAI/BossDeckRecoveryComponent.cpp)

[전체 목차](../README.md) · [갑판 적의 생성·이동·전투](../03_Enemy/DeckEnemy.md) · [상자 보상과 고정 드롭](../07_Progression/Rewards.md)
