# 갑판 적의 생성·이동·전투

스포너는 선박 상태, 보행 영역 준비, Room 복원 완료에 반응한다. 생성이 지연되면 대기 사유와 앵커 유효성을 확인한다.

## 처리 흐름

내비게이션은 목표 지점을 선점하고 대상 이동에 따라 경로를 다시 계산한다. 전투 컴포넌트는 쿨다운과 시야를 평가하고 공격 시작·확정·취소를 관리한다.

## 확인할 사항

갑판 이탈은 복귀 경로와 보행면부터 점검한다. 재활성화 시 기존 슬롯과 복원된 승무원이 중복되는지도 확인한다.

## 관련 파일

- [DeckEnemySpawnerComponent.cpp](../../Source/Enemy/Private/DeckAI/DeckEnemySpawnerComponent.cpp)
- [DeckWalkAreaComponent.cpp](../../Source/Enemy/Private/DeckAI/DeckWalkAreaComponent.cpp)
- [DeckSpawnAnchorValidator.cpp](../../Source/Enemy/Private/DeckAI/DeckSpawnAnchorValidator.cpp)
- [DeckEnemyNavigationComponent.cpp](../../Source/Enemy/Private/DeckAI/DeckEnemyNavigationComponent.cpp)
- [DeckEnemyCombatComponent.cpp](../../Source/Enemy/Private/DeckAI/DeckEnemyCombatComponent.cpp)

[전체 목차](../README.md) · [적 함선과 편성 관리](../03_Enemy/EnemyShip.md) · [보스 행동과 복귀](../03_Enemy/Boss.md)
