# 로비와 접속 준비

로비에서 방 생성과 이어하기 요청을 Room 서브시스템에 전달한다. 방 코드는 인코딩·디코딩을 거치고 직접 접속은 연결 서브시스템에서 처리한다.

## 처리 흐름

연결 준비에는 클라이언트 월드, 로컬 컨트롤러, `PlayerState`, Pawn과 빙의, `BeginPlay`, Room 월드 준비가 포함된다.

## 인터넷 전시용 전용 서버와 클라이언트 2개

개발 PC에서 UE 에디터의 `-server` 프로세스와 Windows 게임 클라이언트 하나를 실행한다. 다른 장소의 PC는 같은 버전의 Windows 클라이언트 하나만 실행한다. 기존 저장 방과 별도로 동작하며 전시 세션은 저장하지 않는다. 별도 서버 EXE가 필요한 경우 [소스 엔진 빌드 절차](../../Scripts/SERVER_BUILD.md)를 따른다.

1. 개발 PC에는 프로젝트, 설치된 UE 5.8, 현재 소스의 에디터 빌드가 필요하다. Win64 Development 패키지의 `Packaged/<배포 폴더>/`에 [시작 파일](../../Scripts/Online/Start_Server_and_Client.bat)을 두고, [나머지 실행 파일과 안내문](../../Scripts/Online/)은 그 아래 `Windows/`에 둔다. 기본 설치 경로가 다르면 `SW_UE_LAUNCHER_ROOT`를 지정한다.
2. 공유기 WAN의 공인 IPv4를 확인하고 외부 UDP 7777을 개발 PC의 고정 내부 IPv4 UDP 7777에 전달한다. Windows 방화벽은 현재 프로필의 `UnrealEditor-Cmd.exe`에 대해 UDP 7777 수신을 외부 참가자 공인 IPv4로 제한한다. 이 모드는 외부 참가자를 인증하지 않는다. 전시 후 임시 규칙을 해제한다.
3. 개발 PC에서 `Start_Server_and_Client.bat`을 실행한다. `/Game/GameplayAbilitySystem/Lv_SampleBuild -server -SWExhibitionServer -port=7777`로 시작한 서버의 준비 로그를 기다린 후 `Windows/Start_LocalClient.bat`으로 첫 클라이언트를 연다. 서버 창은 계속 열어 둔다. 첫 클라이언트만 다시 열 때는 `Start_LocalClient.bat`을 쓴다.
4. 외부 PC에는 `Windows/` 전체를 복사한다. `Start_RemoteClient.bat`을 실행하고 서버 공유기의 공인 IPv4만 입력한다. 포트와 방 코드는 입력하지 않는다. 통신사가 공인 IPv4를 공유하거나 상위 공유기가 있으면 추가 네트워크 설정이 필요하다.

[접속 옵션](../../Source/ArtisticSW2026/Network/Lobby/SWExhibitionOptions.cpp)은 `-Exhibition -LocalClient`와 `-Exhibition -RemoteClient=<공인 IPv4>`를 구분한다. [게임 모드](../../Source/ArtisticSWCore/Private/MultiGameMode.cpp)는 0번 자리를 로컬 루프백 접속에만 허용하며 1번 자리를 외부 참가자에게 배정한다. [전시 메뉴](../10_Presentation/UI.md#전시-lan-메뉴와-목표-hud)에서 0번 클라이언트가 두 사람의 재시작을 요청할 수 있다. 서버는 두 클라이언트가 나가도 실행되므로 새 회차 시작 전 서버 창을 닫는다.

에디터 전시 서버는 맵 초기화 시 복제 대상인 자식 액터를 동적으로 전송한다. 패키지 클라이언트는 대포, 승선 지점 등의 자식 액터를 서버에서 받아 생성한다. 맵이나 엔진 버전을 바꾼 뒤에는 두 클라이언트의 액터 생성과 재시작 전후의 복제 실패 로그를 확인한다.

동일 PC에서 [전용 서버와 두 클라이언트 검사](../../Scripts/Diagnostics/Test-ExhibitionOnline.ps1)를 실행하려면 UDP 7777을 비우고 `./Scripts/Diagnostics/Test-ExhibitionOnline.ps1 -WindowsFolder '<배포 폴더>/Windows'`를 사용한다. 외부 역할도 루프백에서 실행하므로 공유기 포트포워딩은 외부망에서 별도 확인한다.

## 2인 LAN 전시

같은 Windows Game 패키지를 두 PC에 설치한다. [실행 스크립트와 운영 안내](../../Scripts/Exhibition/)의 세 파일은 패키지 루트의 `ArtisticSW2026.exe` 옆에 둔다. 실행 옵션 없이 열면 기존 싱글 플레이와 온라인 로비를 표시한다. 온라인 방 생성에는 [전용 서버 설정](../../Scripts/SERVER_BUILD.md)이 필요하다.

1. 두 PC를 같은 사설 망에 연결한다. 호스트 PC는 게임 프로세스의 UDP 7777을 부스 네트워크에서 허용한다.
2. 첫 PC에서 `Start_Host.bat`을 실행한다. `-Exhibition -Host -port=7777`은 `ConnectionLobby`에서 `ServerDefaultMap`인 `/Game/GameplayAbilitySystem/Lv_SampleBuild`를 리슨 서버로 연다. 첫 PC가 플레이어 0과 서버 역할을 겸한다.
3. 호스트가 맵에 진입한 뒤 두 번째 PC에서 `Start_Guest.bat`을 실행하고 호스트의 유선 IPv4를 입력한다. 예를 들어 `-Exhibition -Join=192.168.0.10`은 해당 주소의 7777번 포트에 접속한다. 사설 IPv4와 동일 PC 시험용 `127.0.0.1`만 허용한다. 공인 IP 조회와 방 코드 변환을 거치지 않는다.
4. 게스트의 첫 연결이 로비에서 실패하면 3초 간격으로 최대 3회 추가 시도한다. 재시도 버튼의 툴팁에서 오류를 확인한다. 주소를 바꾸려면 게스트를 다시 실행한다. 플레이 중이거나 게임 오버 화면이면 호스트가 **처음부터 하기**로 두 플레이어를 함께 재시작할 수 있다. 양쪽을 종료한 경우 호스트부터 시작한다.

전시 리슨 서버는 두 슬롯의 로그인 시 자동 준비를 적용한다. 게스트는 일반 직접 접속의 월드·컨트롤러·Pawn 준비 검사를 사용한다. 전용 서버의 방 저장·이어하기와 복원 세대는 사용하지 않는다. [전시 LAN 메뉴와 목표 HUD](../10_Presentation/UI.md#전시-lan-메뉴와-목표-hud)는 각 플레이어 화면에서 동작하며 ESC로 게임을 멈추지 않는다. 호스트 종료 시 연결도 종료된다. 맵 교체 시 서버 기본 맵과 Cook 목록, `Player_0`·`Player_1` 시작 위치를 함께 확인한다.

[옵션 파서](../../Source/ArtisticSW2026/Network/Lobby/SWExhibitionOptions.cpp) · [게임 모드](../../Source/ArtisticSWCore/Private/MultiGameMode.cpp) · [맵 검사](../../Scripts/Python/validate_sample_build_lan.py) · [옵션과 방 코드 자동화](../../Source/ArtisticSW2026/Network/Tests/SWExhibitionOptionsTests.cpp)

Development 패키지의 기본 로비와 동일 PC 두 프로세스 접속은 아래 명령으로 확인한다. UDP 7777이 비어 있어야 한다. 로그는 `Saved/ExhibitionTests/`에 남는다. 선택 옵션 `-Render`는 오프스크린으로 양쪽 게임 화면도 캡처한다. 실제 PC 두 대의 네트워크, 입력과 선박 전투는 별도로 점검한다.

```powershell
.\Scripts\Diagnostics\Test-ExhibitionLAN.ps1 -WindowsFolder '<패키지의 Windows 폴더>'
```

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
