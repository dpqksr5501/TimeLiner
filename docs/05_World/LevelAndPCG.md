# 레벨 진입과 PCG 경계

기본 시작 맵은 `ConnectionLobby`다. Room 경로 해석과 레벨 진입 지점은 `ArtisticSWCore`에서 관리한다.

## 처리 흐름

`PCGVolumeBounds`는 `QueryOnly` 경계 프로필이다. Arrow 응답은 Block이며 화살 질의에서 경계 여부를 식별해 건너뛴다. 생성 메시의 충돌 설정과 구분한다.

## 확인할 사항

레벨 수정 후 볼륨 브러시의 프로필과 생성 메시의 응답을 따로 확인한다. 개별 맵 배치 상태는 에디터에서 다시 확인한다.

## 관련 파일

- [DefaultEngine.ini](../../Config/DefaultEngine.ini)
- [SWLevelEntryPoint.cpp](../../Source/ArtisticSWCore/Private/Room/SWLevelEntryPoint.cpp)
- [SWRoomRuntimePaths.cpp](../../Source/ArtisticSWCore/Private/Room/SWRoomRuntimePaths.cpp)
- [ArrowCollisionQuery.cpp](../../Source/ArtisticSWCore/Private/Item/Projectiles/ArrowCollisionQuery.cpp)
- [PlayerArrowCollisionTests.cpp](../../Source/ArtisticSWCore/Private/Tests/PlayerArrowCollisionTests.cpp)

[전체 목차](../README.md) · [Room 저장과 복원](../09_Network/RoomAndSave.md) · [장비 전환과 공격 처리](../02_Combat/Weapon.md)
