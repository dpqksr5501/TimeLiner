# 일반 적과 지상 스폰

지상 스폰은 `GroundEnemySpawner`에서 시작한다. 생성된 적은 공통 `BaseEnemy`의 상태 처리와 근접·원거리별 행동을 사용한다.

## 처리 흐름

경보 전달은 `EnemyAlarmComponent`가 담당한다. 개별 적의 수치와 전투 설정은 `EnemyBalanceData`의 조회 경로를 따라간다.

## 확인할 사항

스폰 문제는 배치된 스포너와 적 정의, 전투 문제는 컨트롤러·행동 트리와 능력 태그를 대조한다.

## 관련 파일

- [BaseEnemy.cpp](../../Source/Enemy/Private/BaseEnemy.cpp)
- [GroundEnemySpawner.cpp](../../Source/Enemy/Private/Spawning/GroundEnemySpawner.cpp)
- [EnemyAlarmComponent.cpp](../../Source/Enemy/Private/AI/EnemyAlarmComponent.cpp)
- [MeleeEnemy.cpp](../../Source/Enemy/Private/MeleeEnemy/MeleeEnemy.cpp)
- [RangedEnemy.cpp](../../Source/Enemy/Private/RangedEnemy/RangedEnemy.cpp)
- [EnemyBalanceData.cpp](../../Source/Enemy/Private/EnemyBalanceData.cpp)

[전체 목차](../README.md) · [갑판 적의 생성·이동·전투](../03_Enemy/DeckEnemy.md) · [밸런스 데이터 위치](../07_Progression/Balance.md)
