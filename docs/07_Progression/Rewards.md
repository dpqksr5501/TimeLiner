# 상자 보상과 고정 드롭

전역 전리품 관리자가 구역과 진행도 데이터를 사용해 상자를 초기화하고 재분배한다. 기본 분배와 구역별 추가 드롭은 별도로 판단한다.

## 처리 흐름

`DA_FixedChestDrops`의 각 항목은 구역별 확률을 가진다. 보스 보장 보상은 `EnsureBossGuaranteedLoot` 경로에서 따로 처리한다.

## 확인할 사항

상자 유형과 구역을 먼저 기록한다. 확률 드롭과 보스 보장 보상을 구분하고 실제 수치는 현재 데이터 에셋에서 확인한다.

## 관련 파일

- [GlobalLootSpawnManager.cpp](../../Source/ClassFeature/Private/ItemSpawn/GlobalLootSpawnManager.cpp)
- [FixedChestDropData.cpp](../../Source/ArtisticSWCore/Private/Balance/FixedChestDropData.cpp)
- [BossChestGuaranteedLootData.cpp](../../Source/ClassFeature/Private/ItemSpawn/BossChestGuaranteedLootData.cpp)
- [ChestProgressionPipelineTests.cpp](../../Source/ClassFeature/Private/Tests/ChestProgressionPipelineTests.cpp)
- [DefaultGame.ini](../../Config/DefaultGame.ini)

[전체 목차](../README.md) · [밸런스 데이터 위치](../07_Progression/Balance.md) · [상호작용과 보관함](../06_Item/InteractionAndStorage.md)
