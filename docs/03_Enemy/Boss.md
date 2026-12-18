# 보스 행동과 복귀

선상 보스의 공통 상태와 조우 처리는 `ShipBossEnemy` 및 `BossEncounterComponent`에서 추적한다. 총잡이의 전투 설정은 전용 데이터로 분리되어 있다.

## 처리 흐름

연속 돌진과 연속 소멸은 개별 능력으로 구현되어 있다. 사무라이 돌진 실패 복구와 공통 갑판 복귀는 각각 별도의 컴포넌트가 담당한다.

## 갑판 패턴과 조총 지휘관

| 보스 | 전투 중 확인할 동작 |
| --- | --- |
| 로그 | 소멸 전후의 페인트와 도착 지점, 이동 흔적의 범위 표시를 실제 타격 위치와 비교한다. |
| 사무라이 | 방어와 반격, 고리형 공격을 구분한다. 돌진을 준비할 때 표적이 옆으로 지나가도 확정된 방향이 따라 돌지 않는지 확인한다. |
| 조총 지휘관 | 기본 사격과 연사, 소환병을 활용하는 신호 공격을 확인한다. 소환병이 없는 상황과 신호 도중 쓰러지는 상황도 시험한다. |

갑판 패턴의 위치와 방향은 선박 기준으로 기록한다. 배가 선회하는 동안 예고 범위와 판정이 일치하는지 확인한다. 지휘관 전용 설정은 bCommanderPatterns로 구분한다. 연사 횟수는 2~3발이며 발사 간격은 최소 0.19초다. 모델이나 무기를 교체할 때는 이동 중 총의 위치, 근접 피격 시 조준 방향, 발사 직전 조준선과 총구 화염의 시작점, 사격음의 거리 감쇠를 함께 확인한다.

싱글플레이에서는 [소환병의 목표 등록과 해제](DeckEnemy.md)를 함께 확인한다.

## 확인할 사항

보스 유형별 실제 사용 패턴은 부여된 능력과 행동 트리에서 확인한다. 실패 후에는 이동 목표와 갑판 복귀 상태를 함께 점검한다.

## 관련 파일

- [BossDeckPatternComponent.cpp](../../Source/Enemy/Private/BossAI/BossDeckPatternComponent.cpp)
- [BossGunCombatComponent.cpp](../../Source/Enemy/Private/BossAI/BossGunCombatComponent.cpp)
- [BossGunAimLine.cpp](../../Source/Enemy/Private/BossAI/BossGunAimLine.cpp)
- [ShipBossEnemy.cpp](../../Source/Enemy/Private/BossAI/ShipBossEnemy.cpp)
- [BossEncounterComponent.cpp](../../Source/Enemy/Private/BossAI/BossEncounterComponent.cpp)
- [GunnerBossCombatData.cpp](../../Source/Enemy/Private/BossAI/GunnerBossCombatData.cpp)
- [GA_BossChainSlashDash.cpp](../../Source/Enemy/Private/GAS/Ability/Boss/GA_BossChainSlashDash.cpp)
- [GA_BossChainVanish.cpp](../../Source/Enemy/Private/GAS/Ability/Boss/GA_BossChainVanish.cpp)
- [SamuraiDashRecoveryComponent.cpp](../../Source/Enemy/Private/BossAI/SamuraiDashRecoveryComponent.cpp)
- [BossDeckRecoveryComponent.cpp](../../Source/Enemy/Private/BossAI/BossDeckRecoveryComponent.cpp)

[전체 목차](../README.md) · [갑판 적의 생성·이동·전투](../03_Enemy/DeckEnemy.md) · [상자 보상과 고정 드롭](../07_Progression/Rewards.md)
