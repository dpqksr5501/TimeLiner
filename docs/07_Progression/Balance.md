# 밸런스 데이터 위치

`DefaultGame.ini`의 `ProgressionBalanceData`와 `FixedChestDropData`는 각각 `DA_ProgressionBalance`와 `DA_FixedChestDrops`를 참조한다.

## 처리 흐름

적의 기본 수치·전투·조우는 별도 CSV로 관리한다. 무기 수치는 `WeaponBalance`, 제작 재료는 `CraftingRecipes`, 강화 비용은 강화 트리에서 확인한다.

## 확인할 사항

CSV 수정 후 실제 `DataTable`의 임포트 경로와 행을 확인한다. `Legacy`의 `BalanceDraft` CSV와 던전 시트는 작성 당시 참고 자료로만 사용한다.

## 관련 파일

- [DefaultGame.ini](../../Config/DefaultGame.ini)
- [ProgressionBalanceData.cpp](../../Source/ArtisticSWCore/Private/Balance/ProgressionBalanceData.cpp)
- [EnemyBaseStats.csv](../../DataTable/EnemyBaseStats.csv)
- [EnemyCombatBalance.csv](../../DataTable/EnemyCombatBalance.csv)
- [EnemyEncounterBalance.csv](../../DataTable/EnemyEncounterBalance.csv)
- [WeaponBalance.csv](../../DataTable/WeaponBalance.csv)

[전체 목차](../README.md) · [제작과 시설 접근](../06_Item/Crafting.md) · [함선 강화 트리와 공유 상태](../04_Ship/ShipUpgrade.md)
