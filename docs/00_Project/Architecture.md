# 모듈과 실행 흐름

기본 맵은 `ConnectionLobby`다. `ArtisticSW2026`의 연결 서브시스템이 접속과 월드 준비를 추적한다. 웨이브 게임 모드가 지정된 월드에서는 준비 시간, 웨이브, 휴식과 승패를 관리한다.

## 작업 순서

`ArtisticSWCore`는 공통 태그·Room·진행 데이터를, `GASCore`는 능력과 속성을 제공한다. 플레이어는 `ClassFeature`, 적은 Enemy, 해양과 선체는 `WaterAndShip`에서 시작한다.

## 확인할 사항

맵마다 `GameMode` 재정의와 배치 액터를 확인한다. 모듈 등록만으로 특정 맵에서 기능이 실행된다고 판단하지 않는다.

## 관련 파일

- [ArtisticSW2026.uproject](../../ArtisticSW2026.uproject)
- [DefaultEngine.ini](../../Config/DefaultEngine.ini)
- [SWConnectionSubsystem.cpp](../../Source/ArtisticSW2026/Network/SWConnectionSubsystem.cpp)
- [SWWaveGameMode.cpp](../../Source/ArtisticSWCore/Private/GameFramework/SWWaveGameMode.cpp)

[전체 목차](../README.md) · [로비와 접속 준비](../09_Network/SessionAndLobby.md) · [진행 단계와 플레이어 복귀](../07_Progression/Progression.md)
