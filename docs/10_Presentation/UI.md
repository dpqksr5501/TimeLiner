# 로딩 화면과 플레이어 HUD

로딩 위젯은 목적지와 상태를 표시한다. 플레이어 HUD는 상호작용 안내, 인벤토리와 보관 창의 표시를 관리한다.

## 처리 흐름

Room 메뉴는 저장·저장 후 종료·방 코드 복사 입력을 처리한다. 제작과 강화 화면은 각 기능의 컴포넌트에서 받은 상태를 표시한다.

## 전시 LAN 메뉴와 목표 HUD

[2인 LAN 전시](../09_Network/SessionAndLobby.md#2인-lan-전시)에서 `Lv_SampleBuild`는 아래의 메뉴 세 개와 `WBP_PlayerHUD`를 함께 사용한다. 전시용 문구와 버튼은 [공통 부모](../../Source/ClassFeature/Private/UI/SWSinglePlayerMenu.cpp)에서 실행 중 설정한다.

[인터넷 전시](../09_Network/SessionAndLobby.md#인터넷-전시용-전용-서버와-클라이언트-2개)도 같은 위젯을 사용한다. 전용 서버는 화면을 띄우지 않는다. 첫 클라이언트가 호스트용 버튼을 사용하며 서버가 재시작 요청자의 슬롯을 확인한다. 첫 클라이언트만 종료해도 서버 프로세스는 유지된다.

- ESC는 열려 있는 인벤토리 등의 창을 먼저 닫는다. 게임 메뉴는 누른 사람에게만 열리고 전투와 시간은 계속 진행된다. ESC 또는 **재개하기**로 닫으면 조작과 목표 표시가 돌아온다. 목표 진행은 플레이어별로 관리한다.
- [호스트](../../Source/ArtisticSWCore/Private/MultiGameMode.cpp)가 함선 침몰 후 제거 또는 [적 소탕](../../Source/Enemy/Private/SinglePlayer/SWSinglePlayerObjectiveSubsystem.cpp)을 판정하면 양쪽에 게임 오버 또는 클리어 화면을 표시한다. 이미 열린 ESC 메뉴도 결과 화면으로 전환한다.
- ESC와 게임 오버 화면에서 호스트만 **처음부터 하기**로 두 플레이어를 함께 재시작할 수 있다. 클리어 화면은 기존 종료 버튼을 사용한다. LAN 리슨 서버에서는 호스트가 종료하면 연결도 끊긴다.

[두 프로세스 검사](../../Source/ClassFeature/Private/Tests/ExhibitionMenuTests.cpp)는 동일 PC에서 에디터 게임의 호스트와 게스트 양쪽에 `-SWMenuRun=<이번 실행의 양의 정수> -ExecCmds="Automation RunTests ArtisticSW.Exhibition.Menus"`를 추가해 실행한다. 두 프로세스는 같은 번호로 `Saved/LANUITests/<번호>/`에서 진행 단계를 맞추므로 매 실행마다 새 번호를 사용한다. 테스트 전용 세션에서 승패 통지를 직접 발생시키고 재시작한다.

## 싱글 플레이 메뉴 편집

[싱글 플레이](../09_Network/SessionAndLobby.md#싱글-플레이)에서는 [플레이어 컨트롤러](../../Source/ClassFeature/Private/BasePlayerController.cpp)가 상태에 따라 다음 위젯 중 하나를 연다. **Content → Blueprints → 02_UI → UI_HUD → UI_SinglePlayer**에서 원하는 위젯을 더블클릭하고 **Designer**를 선택한다.

| 화면 | 위젯 | 버튼 순서 | 컨트롤러 기본값 |
| --- | --- | --- | --- |
| 게임 클리어 | [WBP_GameClear](../../Content/Blueprints/02_UI/UI_HUD/UI_SinglePlayer/WBP_GameClear.uasset) | 게임 종료하기 | Game Clear Widget Class |
| 게임 오버 | [WBP_GameOver](../../Content/Blueprints/02_UI/UI_HUD/UI_SinglePlayer/WBP_GameOver.uasset) | 처음부터 하기, 종료하기 | Game Over Widget Class |
| 일시정지 | [WBP_PauseMenu](../../Content/Blueprints/02_UI/UI_HUD/UI_SinglePlayer/WBP_PauseMenu.uasset) | 재개하기, 처음부터 하기, 종료하기 | Pause Menu Widget Class |

- **문구와 글꼴**은 Hierarchy에서 `MenuTitle`, `MenuMessage`, 각 버튼의 `…Label`을 선택한 뒤 **Details → Content → Text**와 **Appearance → Font → Size**에서 편집한다. 제목 30, 본문 17, 버튼 18이다. 패배·일시정지의 `MenuMessage`는 재시작 실패 시에만 표시하므로 기본 **Visibility**를 **Collapsed**로 유지한다.
- **배경과 크기**는 `Shade`와 `MenuCard`의 **Brush Color**, `MenuCard`의 **Padding**, 각 버튼을 감싼 `…Size`의 **Width Override / Height Override**에서 바꾼다. 현재 버튼은 320 × 56이다. 위젯마다 별도로 편집하고 **Compile → Save**한다.
- [공통 부모](../../Source/ClassFeature/Private/UI/SWSinglePlayerMenu.cpp)는 버튼과 ESC, 첫 버튼 포커스를 처리한다. `MenuMessage`, `QuitButton`, 해당 화면의 `RestartButton`과 `ResumeButton`은 이름과 **Is Variable**을 유지한다. 같은 동작을 Graph에서 중복 연결하지 않는다.
- 기본 연결은 이미 지정돼 있다. 다른 위젯으로 교체할 때만 [BP_BasePlayerController](../../Content/Blueprints/Player/BP_BasePlayerController.uasset)의 **Class Defaults → UI → Single Player**에서 해당 클래스를 변경한다. 부모는 `SWSinglePlayerMenu`를 사용한다.
- **실행 확인**은 `ConnectionLobby`에서 **Standalone Game → Single Player**로 진입한다. 일시정지는 ESC, 패배는 함선 침몰, 승리는 적 소탕 판정으로 열린다. 직접 PIE에서 목표 HUD가 보여도 싱글 플레이 승패 조건은 활성화되지 않는다. [메뉴 자동화 테스트](../../Source/ClassFeatureEditor/Private/Tests/SinglePlayerMenuTests.cpp) `ArtisticSW.SinglePlayer.MenuBlueprints`는 세 클래스의 구분과 버튼 연결을 확인한다.

## 싱글 플레이 목표 편집

[WBP_PlayerHUD](../../Content/Blueprints/02_UI/UI_HUD/WBP_PlayerHUD.uasset)와 기존 [BP_BasePlayerController](../../Content/Blueprints/Player/BP_BasePlayerController.uasset)의 **Player HUD Widget Class**를 사용한다. [Lv_SampleBuild](../../Content/GameplayAbilitySystem/Lv_SampleBuild.umap)에 액터를 배치하거나 레벨 Blueprint를 수정할 필요가 없다.

### 위치와 스타일

**Content → Blueprints → 02_UI → UI_HUD → WBP_PlayerHUD**를 연다. 위치와 폭은 Designer에서 수정한다. 나머지는 **Graph → Class Defaults**를 누르고 Details에서 아래 영문 속성명을 검색한다.

| 바꿀 내용 | 설정 위치와 현재 값 |
| --- | --- |
| 위치 | **Designer → Hierarchy → LevelObjectivePanel → Slot (Canvas Panel Slot)**에서 Position X 48, Y -40. 왼쪽 중앙 앵커와 Alignment (0, 0.5) 기준이다. X를 늘리면 오른쪽, Y를 늘리면 아래로 이동한다. |
| 폭과 줄바꿈 | 같은 패널에서 **Width Override** 400. **Size To Content**를 켜 두면 본문 줄바꿈에 맞춰 높이가 바뀐다. |
| 대상 레벨과 문구 | **Level Objective → Objective Level**과 **Objective Definitions → 각 항목 → Text**. 본문만 입력한다. 공통 접두어는 **Title**의 ‘목표:’다. |
| 글꼴·색·배치 | **Text Size** 18, **Title Size** 16, **Font**, **Text Color**, **Background**, **Accent**, **Accent Width** 3, **Padding**, **Row Spacing** 8. |
| 완료 표시 | **Check Size** 24, **Check Color**, **Completed Background**, **Completed Brightness** 0.65. **Check Image**가 비어 있으면 기본 체크를 그린다. 별도 텍스처를 지정할 수 있다. |
| 시간과 이동량 | **Objective Animation**의 **Objective Intro Duration** 0.25초, **Objective Lift** 8, **Check Hold Duration** 0.55초, **Objective Fade Duration** 0.20초. |
| Designer 미리보기 | **Objective Preview**의 **Preview Cannon**으로 일반·대포 목록을 전환한다. **Preview Row Count**는 1~3, **Preview Completed Row**는 0이면 체크 없음, 1~3이면 위에서부터 해당 행을 완료 상태로 표시한다. 미리보기는 자동 표시 항목을 먼저 채운 뒤 같은 상황의 수동 항목도 예시로 사용한다. 실제 진행에는 영향이 없다. |

**Compile → Save → Designer**에서 확인한 뒤, 맵을 직접 열고 **Play → Selected Viewport** 또는 **New Editor Window (PIE)**를 실행한다. PIE 중 수정한 기본값은 PIE를 종료하고 컴파일·저장한 뒤 다시 실행해 확인한다.

### 목표 추가와 완료

| Id | Text | Complete On | Cannon Only | Auto Show |
| --- | --- | --- | --- | --- |
| `PilotShip` | 배 조종하기 | Ship Control | 끔 | 켬 |
| `ControlCannon` | 대포 조종하기 | Cannon Control | 끔 | 켬 |
| `FireCannon` | 좌클릭으로 대포 발사하기 | Cannon Fire | 켬 | 켬 |
| `ClearEnemies` | 대포를 이용해 모든 적을 소탕하라 | Manual | 끔 | 끔 |

1. **Objective Definitions → +**로 항목을 추가하고 고유한 **Id**와 **Text**를 입력한다. 문구를 바꿀 때는 Id를 유지한다. 빈 문구와 중복 Id는 건너뛴다.
2. **Cannon Only**를 켜면 대포 조종 중에만 보인다. **Auto Show**를 켜면 해당 상황의 초기 목록에 배열 순서대로 최대 3개가 표시된다.
3. 특정 시점에 추가하려면 **Auto Show**를 끈다. HUD 생성 후 해당 로컬 플레이어의 **Get Player Controller → Cast To BP_BasePlayerController → Add Objective**에 Id를 전달한다. **Complete On**을 **Manual**로 정한 목표는 성공 이벤트에서 같은 컨트롤러의 **Complete Objective**에 같은 Id를 전달한다. 두 노드의 반환값은 상태 변경 여부다. 서버에서 판정한 결과는 해당 소유 클라이언트에 전달한 후 호출한다.
4. 새 목표는 맨 위에 들어가고 기존 행은 잠깐 위로 움직인다. 네 번째 추가 시 가장 오래된 항목은 체크 없이 빠진다. 밀려난 미완료 항목은 명시적으로 다시 추가할 수 있다. 완료 표시 중 들어온 변경은 퇴장 후 반영한다.

### 표시와 검증

- 대포 조종이 시작되면 다른 일반 목표가 숨고 조종 목표만 체크 후 사라진다. 이어 전용 목표를 표시한다. 조종을 해제하면 남아 있는 일반 목록이 돌아온다. 조종은 Pawn 변경, 전용 목표는 해당 플레이어의 게임 내 성공 통지로 완료한다. 먼저 내리면 미완료 전용 목표가 재탑승 시 다시 보인다.
- 진행은 플레이어와 월드별로 관리한다. 같은 판에서 완료한 항목은 HUD 재생성이나 재탑승으로 반복되지 않는다. 인벤토리와 기존 HUD 숨김 조건을 따른다. 이 안내는 싱글 플레이의 적 소탕·승패 판정을 변경하지 않는다.
- 대상 맵과 일치하는 직접 PIE에서는 각 로컬 플레이어가 독립적으로 확인할 수 있다. 단순 PIE 미리보기로 싱글 승패 판정과 ESC 메뉴가 활성화되지는 않는다. **Standalone Game**에서는 `ConnectionLobby`의 **Single Player**로 진입한다. 다른 레벨로 옮길 때는 **Project Settings → Game → TimeLiner Single Player → Single Player Level**도 맞춘다.
- **RootCanvasPanel → ObjectiveSafeZone → ObjectiveCanvas → LevelObjectivePanel → ObjectiveList**와 세 자식의 순서를 유지한다. [WBP_ObjectiveEntry](../../Content/Blueprints/02_UI/UI_HUD/WBP_ObjectiveEntry.uasset)는 한 행의 내부 구조다. C++에 연결된 이름과 **Is Variable**을 유지한다. 행의 본문과 스타일은 상위 HUD에서 적용한다.
- [목록과 전환](../../Source/ClassFeature/Private/UI/PlayerHUDObjectives.cpp) · [진행 상태와 체크 표시](../../Source/ClassFeature/Private/UI/SWObjectiveEntry.cpp) · [플레이어 컨트롤러](../../Source/ClassFeature/Private/BasePlayerController.cpp) · [자동화 테스트](../../Source/ClassFeatureEditor/Private/Tests/LevelObjectiveHUDTests.cpp) `ArtisticSW.SinglePlayer.LevelObjectiveHUD`

## 확인할 사항

표시 문제가 있으면 위젯의 소유 플레이어와 초기화 순서를 확인한다. 서버 요청 결과와 화면 갱신 이벤트를 구분한다.

## 관련 파일

- [SWLoadingScreenWidget.cpp](../../Source/ArtisticSW2026/Network/SWLoadingScreenWidget.cpp)
- [PlayerHUDWidget.cpp](../../Source/ClassFeature/Private/UI/PlayerHUDWidget.cpp)
- [SWRoomMenuWidget.cpp](../../Source/ClassFeature/Private/UI/SWRoomMenuWidget.cpp)
- [CraftingPanelWidget.cpp](../../Source/ClassFeature/Private/UI/Crafting/CraftingPanelWidget.cpp)
- [ShipUpgradeScreenWidget.cpp](../../Source/ShipUpgradeUI/Private/UI/ShipUpgradeScreenWidget.cpp)

[전체 목차](../README.md) · [제작과 시설 접근](../06_Item/Crafting.md) · [함선 강화 트리와 공유 상태](../04_Ship/ShipUpgrade.md)
