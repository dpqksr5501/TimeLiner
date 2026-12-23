# 아이템·인벤토리·소모품

아이템 정의 조회, 플레이어 보유 상태, 현재 장비 상태는 각각 아이템 서브시스템과 인벤토리·장비 컴포넌트에 분리되어 있다.

## 처리 흐름

소모품 정의와 GAS 효과를 함께 대조한다. 장비의 Room 복원은 `RestoreRoomEquippedItem` 경로를 사용한다.

## 시작 인벤토리

에디터와 패키지 모두 [DefaultGame.ini](../../Config/DefaultGame.ini)의 `SWDevelopmentSettings`에서 `bGiveStartingItems`와 `StartingItems`를 읽는다. [BasePlayer.cpp](../../Source/ClassFeature/Private/BasePlayer.cpp)의 `FinalizeStartingInventory`는 서버에서 새 인벤토리에 Sword A2와 ShortBow1을 1개씩, 나무판자를 5개까지 채운다. 복원한 인벤토리의 Sword A1은 교체하지 않는다.

아이템을 바꾸면 `DA_ItemData`의 태그와 `DT_WeaponBalance`의 무기 행을 확인한다. [패키징 에셋 매니저](../../Source/ArtisticSWCore/Private/Packaging/SWPackagingAssetManager.cpp)는 설정의 `ItemAssetRegistry`를 쿠킹 대상에 포함한다. [시작 시 전체 스킬 테스트](../02_Combat/Skills.md#시작-시-전체-스킬-테스트)와 아이템 지급은 독립적으로 동작한다.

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
