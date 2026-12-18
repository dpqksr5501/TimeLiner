# 상태 진단과 개발 옵션

적 함선 초기화는 `sw.EnemyShip.InitLog`, 승무원은 `sw.EnemyCrew.Log`, 풀 대기는 `sw.EnemyShipPool.QueueLog`로 추적한다.

## 작업 순서

보관함은 `sw.StorageInteractionLog`, 항적 렌더링은 `sw.ShipWake.Diag.Enable`, 날씨는 `sw.Weather.Diagnostics`에서 확인한다.

## 확인할 사항

콘솔에서 현재 값을 먼저 확인하고 재현에 필요한 항목만 변경한다. 로그에는 실행 주체와 시각을 남기고 변경한 진단 옵션은 원래 값으로 되돌린다.

## Shipping에서 제외하는 개발 기능

Win64 Game 패키지를 만들 때 `BuildCookRun`에 `-target=ArtisticSW2026 -platform=Win64 -clientconfig=Shipping`을 지정한다. 에디터 타깃은 Development로 빌드한다.

- Shipping에서는 게임 콘솔과 `SW.DevTest` 입력이 비활성화된다. `SWConnect`, `SWDisconnect`, `SWConnectionStatus`의 실행 본문을 제외하며 로비 버튼은 기존 서브시스템을 사용한다.
- 음향 상태 조회와 `sw.WaveClockAudit` 명령을 등록하지 않는다. `-EnemyNetProfile`, `-SWProfileLevel`, `-SWProfileRipple`로 테스트 시나리오를 시작할 수 없다.
- 패키지의 `ArtisticSW2026/Binaries/Win64`에서 `ArtisticSW2026-Win64-Shipping.exe`를 확인한다. [싱글 플레이](../09_Network/SessionAndLobby.md#싱글-플레이)에 진입한 뒤 콘솔 키로 입력창이 열리지 않는지, ESC 메뉴에서 정상 종료되는지 확인한다.

## 관련 파일

- [SWDevelopmentOptions.cpp](../../Source/ArtisticSWCore/Private/Development/SWDevelopmentOptions.cpp)
- [EnemyShipDiagnostics.cpp](../../Source/Enemy/Private/ShipAI/EnemyShipDiagnostics.cpp)
- [StorageInteractionDiagnostics.cpp](../../Source/ClassFeature/Private/Storage/StorageInteractionDiagnostics.cpp)
- [SWShipWakeRenderingDiagnostics.cpp](../../Source/WaterAndShip/Private/SWShipWakeRenderingDiagnostics.cpp)
- [SWNetworkWeatherActor.cpp](../../Source/WaterAndShip/Private/SWNetworkWeatherActor.cpp)

[전체 목차](../README.md) · [적 함선과 편성 관리](../03_Enemy/EnemyShip.md) · [날씨와 시간 동기화](../05_World/Weather.md)
