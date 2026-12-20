# 진행 단계와 플레이어 복귀

웨이브 게임 모드는 카운트다운, 전투, 휴식과 승패 전환을 관리한다. 현재 단계는 게임 상태와 동기화한다.

## 처리 흐름

Room 진행과 개인 스냅샷을 분리한다. 개인 진행 서브시스템은 일반 복원과 재접속용 스냅샷에 별도 저장·소비 함수를 제공한다.

## 확인할 사항

복귀 문제는 Room 진행 단계, 개인 스냅샷의 존재와 소비 시점, 스토리 조건을 순서대로 확인한다.

## 관련 파일

- [SWWaveGameMode.cpp](../../Source/ArtisticSWCore/Private/GameFramework/SWWaveGameMode.cpp)
- [SWWaveGameState.cpp](../../Source/ArtisticSWCore/Private/GameFramework/SWWaveGameState.cpp)
- [SWRoomProgressSubsystem.cpp](../../Source/ArtisticSWCore/Private/Room/SWRoomProgressSubsystem.cpp)
- [PlayerProgressSubsystem.cpp](../../Source/ArtisticSWCore/Private/PlayerProgressSubsystem.cpp)
- [StorySubsystem.cpp](../../Source/Story/Private/StorySubsystem.cpp)

[전체 목차](../README.md) · [Room 저장과 복원](../09_Network/RoomAndSave.md) · [스토리 조건과 복제](../08_Story/Story.md)
