# 로딩 화면과 플레이어 HUD

로딩 위젯은 목적지와 상태를 표시한다. 플레이어 HUD는 상호작용 안내, 인벤토리와 보관 창의 표시를 관리한다.

## 처리 흐름

Room 메뉴는 저장·저장 후 종료·방 코드 복사 입력을 처리한다. 제작과 강화 화면은 각 기능의 컴포넌트에서 받은 상태를 표시한다.

## 확인할 사항

표시 문제가 있으면 위젯의 소유 플레이어와 초기화 순서를 확인한다. 서버 요청 결과와 화면 갱신 이벤트를 구분한다.

## 관련 파일

- [SWLoadingScreenWidget.cpp](../../Source/ArtisticSW2026/Network/SWLoadingScreenWidget.cpp)
- [PlayerHUDWidget.cpp](../../Source/ClassFeature/Private/UI/PlayerHUDWidget.cpp)
- [SWRoomMenuWidget.cpp](../../Source/ClassFeature/Private/UI/SWRoomMenuWidget.cpp)
- [CraftingPanelWidget.cpp](../../Source/ClassFeature/Private/UI/Crafting/CraftingPanelWidget.cpp)
- [ShipUpgradeScreenWidget.cpp](../../Source/ShipUpgradeUI/Private/UI/ShipUpgradeScreenWidget.cpp)

[전체 목차](../README.md) · [제작과 시설 접근](../06_Item/Crafting.md) · [함선 강화 트리와 공유 상태](../04_Ship/ShipUpgrade.md)
