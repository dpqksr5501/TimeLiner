# 상호작용과 보관함

상호작용 서브시스템이 기능 데이터를 조회한다. 상호작용 대상 컴포넌트와 실제 저장 내용을 관리하는 컴포넌트의 책임이 나뉜다.

## 처리 흐름

상자 풀은 대상 상자의 설정을 수집하고 근접 여부 등을 평가해 필요한 상자를 복원한다. 보상 재분배를 위한 실체화 경로도 있다.

## 확인할 사항

표시가 없으면 상호작용 정의와 활성 영역을 확인한다. 재접근 후 내용이 다르면 풀 복원과 공유 보관 상태를 대조한다.

## 관련 파일

- [InteractionSubsystem.cpp](../../Source/ArtisticSWCore/Private/Interactable/InteractionSubsystem.cpp)
- [InteractableComponent.cpp](../../Source/ArtisticSWCore/Private/Interactable/InteractableComponent.cpp)
- [StorageComponent.cpp](../../Source/ClassFeature/Private/Storage/StorageComponent.cpp)
- [SharedStorageChest.cpp](../../Source/ClassFeature/Private/Storage/SharedStorageChest.cpp)
- [StorageChestPool.cpp](../../Source/ClassFeature/Private/Storage/StorageChestPool.cpp)
- [InteractionFeatureDataTable.csv](../../DataTable/InteractionFeatureDataTable.csv)

[전체 목차](../README.md) · [상자 보상과 고정 드롭](../07_Progression/Rewards.md)
