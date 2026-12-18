# 적 함선과 편성 관리

번들 풀이 배치 함선을 수집하고 편성 등록과 표시 상태를 관리한다. 함선과 갑판 승무원의 준비 시점은 다를 수 있다.

## 처리 흐름

항해는 내비게이션 컴포넌트가 담당한다. 패턴 런타임은 사용 가능한 모듈과 부여된 능력을 검사한 후 선택 결과를 확정한다.

## 확인할 사항

배치 누락은 풀 등록과 함선 원형 데이터를, 패턴 정지는 선택 조건과 활성화 가능한 능력을 점검한다.

## 관련 파일

- [EnemyShip.cpp](../../Source/Enemy/Private/ShipAI/EnemyShip.cpp)
- [EnemyShipBundlePool.cpp](../../Source/Enemy/Private/ShipAI/EnemyShipBundlePool.cpp)
- [EnemyShipNavigationComponent.cpp](../../Source/Enemy/Private/ShipAI/EnemyShipNavigationComponent.cpp)
- [EnemyShipPatternRuntimeComponent.cpp](../../Source/Enemy/Private/ShipAI/EnemyShipPatternRuntimeComponent.cpp)
- [EnemyShipArchetypeData.cpp](../../Source/Enemy/Private/ShipAI/EnemyShipArchetypeData.cpp)

[전체 목차](../README.md) · [조타·부력과 네트워크 물리](../04_Ship/ShipMovement.md) · [갑판 적의 생성·이동·전투](../03_Enemy/DeckEnemy.md)
