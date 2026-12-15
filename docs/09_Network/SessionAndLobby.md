# 로비와 접속 준비

로비에서 방 생성과 이어하기 요청을 Room 서브시스템에 전달한다. 방 코드는 인코딩·디코딩을 거치고 직접 접속은 연결 서브시스템에서 처리한다.

## 처리 흐름

연결 준비에는 클라이언트 월드, 로컬 컨트롤러, `PlayerState`, Pawn과 빙의, `BeginPlay`, Room 월드 준비가 포함된다.

## 싱글 플레이

`WBP_ConnectionLobby`의 Home 화면에서 **Single Player**를 누르면 서버를 실행하거나 Room을 저장하지 않고 지정된 맵을 연다. 위젯에 `SinglePlayerButton`이 없으면 초기화 시 기존 방 만들기 버튼과 같은 세로 목록에 추가한다. Designer에서 직접 배치할 때는 같은 이름의 Button을 변수로 노출하면 된다. OnClicked는 C++에서 연결한다.

1. **Project Settings → Game → TimeLiner Single Player → Single Player Level**에서 플레이할 월드를 선택한다. 로비 자체는 대상에서 제외한다.
2. [SWPackagingAssetManager](../../Source/ArtisticSWCore/Private/Packaging/SWPackagingAssetManager.cpp)가 기본 로비와 설정한 맵을 Cook 목록에 추가한다. `Config/DefaultGame.ini`의 선택값을 저장하고 `ArtisticSW2026` Game 타깃으로 패키징한다.
3. 플레이 맵의 World Settings에서 `AMultiGameMode` 파생 GameMode와 `ABasePlayerController` 파생 컨트롤러를 사용한다. 프로젝트 기본 `BP_ThirdPersonGameMode`와 `BP_BasePlayerController`가 이 조건을 만족한다. 슬롯 0의 Pawn, PlayerStart, 함선 부활 지점, `IMC_Default`의 `IA_RoomMenu` 매핑을 확인한다.
4. Standalone Game으로 로비에서 시작한다. `?SWSinglePlayer` 옵션과 Standalone 조건을 모두 충족하면 해당 월드에서만 1인 자동 준비와 일시정지를 허용한다. 플레이 맵을 직접 열면 일반 실행이다.

일반 적과 보스는 `ABaseEnemy`의 실제 사망 통보로 집계한다. 비활성 갑판 예비 인원은 활성화될 때 등록한다. 함선 자체는 집계하지 않는다. 단순 디스폰이나 언로드는 처치로 인정하지 않으므로 대상 적은 처치할 수 있도록 배치한다. 일반 맵에서는 최소 한 번의 처치 후 남은 적이 없으면 0.75초 뒤 사망 연출과 추가 생성을 재확인한다. `AWaveGameMode`와 웨이브 매니저를 사용하는 경우 최종 승리 이벤트도 기다린다.

별도 타이머나 스토리로 후속 적을 생성하는 맵에서는 **Wait For Final Spawn**을 켜고 마지막 생성 직후 레벨 Blueprint에서 **Get SW Single Player Objective Subsystem → Finish Single Player Spawning**을 한 번 호출한다. 이 설정은 해당 호출이 올 때까지 승리 판정을 보류한다.

ESC는 열려 있는 게임 UI를 먼저 닫는다. 일시정지 메뉴에서 재개 또는 ESC로 복귀하고, 처음부터 하기는 맵을 다시 열어 슬롯 0의 임시 스냅샷과 스토리 진행을 초기화한다. 함선 침몰 패배 시 다시 시작하거나 종료할 수 있다. 클리어 후 종료하기는 게임을 종료한다. [자동화 테스트](../../Source/Enemy/Private/Tests/SWSinglePlayerTests.cpp)는 진입 조건과 처치 판정을 검증한다. 패키지에서 실제 ESC와 종료 동작도 확인한다.

## 확인할 사항

로딩이 멈추면 서버 시작 상태와 목적 맵, 충족되지 않은 준비 조건을 확인한다. 접속 성공과 플레이 준비 완료 시점을 구분한다.

## 관련 파일

- [SWConnectionLobbyWidget.cpp](../../Source/ArtisticSW2026/Network/Lobby/SWConnectionLobbyWidget.cpp)
- [SWSinglePlayerSubsystem.cpp](../../Source/ArtisticSWCore/Private/SinglePlayer/SWSinglePlayerSubsystem.cpp)
- [SWSinglePlayerObjectiveSubsystem.cpp](../../Source/Enemy/Private/SinglePlayer/SWSinglePlayerObjectiveSubsystem.cpp)
- [SWSinglePlayerMenu.cpp](../../Source/ClassFeature/Private/UI/SWSinglePlayerMenu.cpp)
- [SWRoomSubsystem.cpp](../../Source/ArtisticSW2026/Network/Lobby/SWRoomSubsystem.cpp)
- [SWRoomCode.cpp](../../Source/ArtisticSW2026/Network/Lobby/SWRoomCode.cpp)
- [SWConnectionSubsystem.cpp](../../Source/ArtisticSW2026/Network/SWConnectionSubsystem.cpp)
- [SWLoadingScreenWidget.cpp](../../Source/ArtisticSW2026/Network/SWLoadingScreenWidget.cpp)

[전체 목차](../README.md) · [Room 저장과 복원](../09_Network/RoomAndSave.md) · [로딩 화면과 플레이어 HUD](../10_Presentation/UI.md)
