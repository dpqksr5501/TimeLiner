# Room 저장과 복원

저장소는 현재 방 데이터와 새 방의 임시 데이터를 구분한다. 헤더와 내용을 검증하며 준비한 저장본을 확정하거나 폐기할 수 있다.

## 처리 흐름

월드 스냅샷 서브시스템은 액터 등록 ID와 생성·파괴·레벨 노출 이벤트를 추적한다. 풀 반환과 영구 제거는 서로 다른 처리 경로를 사용한다.

## 확인할 사항

복원 누락은 저장 검증, 액터 ID, 풀 반환 기록과 복원 완료 시점을 확인한다. 테스트 전 사용 중인 세이브를 보호한다.

## 관련 파일

- [SWRoomSaveStore.cpp](../../Source/ArtisticSWCore/Private/Room/SWRoomSaveStore.cpp)
- [SWRoomSnapshotSubsystem.cpp](../../Source/ArtisticSWCore/Private/Room/SWRoomSnapshotSubsystem.cpp)
- [SWRoomSnapshotComponent.cpp](../../Source/ArtisticSWCore/Private/Room/SWRoomSnapshotComponent.cpp)
- [SWRoomReadyState.cpp](../../Source/ArtisticSWCore/Private/Room/SWRoomReadyState.cpp)
- [SWRoomMenuWidget.cpp](../../Source/ClassFeature/Private/UI/SWRoomMenuWidget.cpp)

[전체 목차](../README.md) · [진행 단계와 플레이어 복귀](../07_Progression/Progression.md) · [기능별 복제 책임](../09_Network/Replication.md)
