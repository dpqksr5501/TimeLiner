# 로딩 화면과 플레이어 HUD

로딩 위젯은 목적지와 상태를 표시한다. 플레이어 HUD는 상호작용 안내, 인벤토리와 보관 창의 표시를 관리한다.

## 처리 흐름

Room 메뉴는 저장·저장 후 종료·방 코드 복사 입력을 처리한다. 제작과 강화 화면은 각 기능의 컴포넌트에서 받은 상태를 표시한다.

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

## 확인할 사항

표시 문제가 있으면 위젯의 소유 플레이어와 초기화 순서를 확인한다. 서버 요청 결과와 화면 갱신 이벤트를 구분한다.

## 관련 파일

- [SWLoadingScreenWidget.cpp](../../Source/ArtisticSW2026/Network/SWLoadingScreenWidget.cpp)
- [PlayerHUDWidget.cpp](../../Source/ClassFeature/Private/UI/PlayerHUDWidget.cpp)
- [SWRoomMenuWidget.cpp](../../Source/ClassFeature/Private/UI/SWRoomMenuWidget.cpp)
- [CraftingPanelWidget.cpp](../../Source/ClassFeature/Private/UI/Crafting/CraftingPanelWidget.cpp)
- [ShipUpgradeScreenWidget.cpp](../../Source/ShipUpgradeUI/Private/UI/ShipUpgradeScreenWidget.cpp)

[전체 목차](../README.md) · [제작과 시설 접근](../06_Item/Crafting.md) · [함선 강화 트리와 공유 상태](../04_Ship/ShipUpgrade.md)
