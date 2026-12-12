# 함선 강화 트리와 공유 상태

트리 데이터가 노드와 연결을 정의한다. 컴포넌트는 노드별 활성화 가능 여부와 사유, 현재 능력치와 적용 후 예상치를 제공한다.

## 처리 흐름

클라이언트 요청은 `ServerRequestActivateNode`를 거친다. 공유 상태가 등록된 플레이어 함선의 능력치 변경을 처리하고 화면은 활성화 결과와 데이터 변경에 반응한다.

## 확인할 사항

노드 ID, 선행 조건과 재료를 확인한다. 테스트용 재료 우회 설정이 켜졌는지 확인한 뒤 여러 함선과 재접속 화면의 값을 비교한다.

## 관련 파일

- [ShipUpgradeTreeDataAsset.cpp](../../Source/WaterAndShip/Private/Upgrade/ShipUpgradeTreeDataAsset.cpp)
- [ShipUpgradeComponent.cpp](../../Source/WaterAndShip/Private/Upgrade/ShipUpgradeComponent.cpp)
- [SharedShipUpgradeState.cpp](../../Source/WaterAndShip/Private/Upgrade/SharedShipUpgradeState.cpp)
- [ShipUpgradeScreenWidget.cpp](../../Source/ShipUpgradeUI/Private/UI/ShipUpgradeScreenWidget.cpp)
- [FacilityHubWidget.cpp](../../Source/ClassFeature/Private/UI/FacilityHubWidget.cpp)

[전체 목차](../README.md) · [제작과 시설 접근](../06_Item/Crafting.md) · [밸런스 데이터 위치](../07_Progression/Balance.md)
