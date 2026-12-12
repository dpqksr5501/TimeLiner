# 로비와 접속 준비

로비에서 방 생성과 이어하기 요청을 Room 서브시스템에 전달한다. 방 코드는 인코딩·디코딩을 거치고 직접 접속은 연결 서브시스템에서 처리한다.

## 처리 흐름

연결 준비에는 클라이언트 월드, 로컬 컨트롤러, `PlayerState`, Pawn과 빙의, `BeginPlay`, Room 월드 준비가 포함된다.

## 확인할 사항

로딩이 멈추면 서버 시작 상태와 목적 맵, 충족되지 않은 준비 조건을 확인한다. 접속 성공과 플레이 준비 완료 시점을 구분한다.

## 관련 파일

- [SWConnectionLobbyWidget.cpp](../../Source/ArtisticSW2026/Network/Lobby/SWConnectionLobbyWidget.cpp)
- [SWRoomSubsystem.cpp](../../Source/ArtisticSW2026/Network/Lobby/SWRoomSubsystem.cpp)
- [SWRoomCode.cpp](../../Source/ArtisticSW2026/Network/Lobby/SWRoomCode.cpp)
- [SWConnectionSubsystem.cpp](../../Source/ArtisticSW2026/Network/SWConnectionSubsystem.cpp)
- [SWLoadingScreenWidget.cpp](../../Source/ArtisticSW2026/Network/SWLoadingScreenWidget.cpp)

[전체 목차](../README.md) · [Room 저장과 복원](../09_Network/RoomAndSave.md) · [로딩 화면과 플레이어 HUD](../10_Presentation/UI.md)
