# 아이템·인벤토리·소모품

아이템 정의 조회, 플레이어 보유 상태, 현재 장비 상태는 각각 아이템 서브시스템과 인벤토리·장비 컴포넌트에 분리되어 있다.

## 처리 흐름

소모품 정의와 GAS 효과를 함께 대조한다. 장비의 Room 복원은 `RestoreRoomEquippedItem` 경로를 사용한다.

## 확인할 사항

아이템이 보이지만 사용할 수 없으면 정의 태그, 보유 수량, 장착 전환 여부와 적용할 효과를 확인한다.

## 관련 파일

- [ItemSubsystem.cpp](../../Source/ArtisticSWCore/Private/Item/ItemSubsystem.cpp)
- [InventoryComponent.cpp](../../Source/ClassFeature/Private/Inventory/InventoryComponent.cpp)
- [PlayerEquipmentComponent.cpp](../../Source/ClassFeature/Private/Equipment/PlayerEquipmentComponent.cpp)
- [ConsumableDefinition.cpp](../../Source/ArtisticSWCore/Private/Item/ConsumableDefinition.cpp)
- [ConsumableGameplayEffects.cpp](../../Source/GASCore/Private/Effects/ConsumableGameplayEffects.cpp)
- [ItemFeatureDataTable.csv](../../DataTable/ItemFeatureDataTable.csv)

[전체 목차](../README.md) · [장비 전환과 공격 처리](../02_Combat/Weapon.md) · [제작과 시설 접근](../06_Item/Crafting.md)
