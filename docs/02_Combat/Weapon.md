# 장비 전환과 공격 처리

장비 컴포넌트가 인벤토리 아이템의 장착·해제와 전환 상태를 관리한다. 소유 클라이언트는 장착 정보 복제를 통해 화면을 갱신한다.

## 처리 흐름

기본 공격은 공격 능력과 애니메이션 판정 구간을 함께 사용한다. 활은 조준 능력과 발사 준비 코드에서 입력과 발사 정보를 처리한다.

## 확인할 사항

교체 중 공격이 중단되면 전환 상태와 애니메이션 알림을 확인한다. 밸런스 행과 장비 정의가 같은 대상을 가리키는지도 대조한다.

## 관련 파일

- [PlayerEquipmentComponent.cpp](../../Source/ClassFeature/Private/Equipment/PlayerEquipmentComponent.cpp)
- [GA_PlayerBasicAttack.cpp](../../Source/ClassFeature/Private/Attacker/GA_PlayerBasicAttack.cpp)
- [ANS_HitScanWindow.cpp](../../Source/ArtisticSWCore/Private/AnimNotify/ANS_HitScanWindow.cpp)
- [GA_BowAimFire.cpp](../../Source/ClassFeature/Private/Attacker/GA_BowAimFire.cpp)
- [PlayerBowShotPreparation.cpp](../../Source/ClassFeature/Private/Combat/PlayerBowShotPreparation.cpp)
- [WeaponBalance.csv](../../DataTable/WeaponBalance.csv)

[전체 목차](../README.md) · [아이템·인벤토리·소모품](../06_Item/ItemAndInventory.md) · [모션 매칭과 상체 전투 오버레이](../01_Player/Animation.md)
