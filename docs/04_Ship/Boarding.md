# 승선과 갑판 이동

승선 지점이 활성 상호작용 형태와 소속 선박을 결정한다. 해상 승선은 `IsWithinSeaBoardingReach`에서 접근 가능 범위를 검사한다.

## 처리 흐름

승선 후 보행 모드는 움직이는 갑판을 이동 베이스로 추적한다. 검증 라이브러리의 위치 재배치와 실제 승선 요청은 별도 경로다.

## 계단과 수면 충돌

- 새 계단은 로컬 +Z가 경사면의 법선인 충돌 컴포넌트에 `ShipStairRamp` 태그를 붙인다. 기존 `Stair_Front`와 `Stair_Back`에는 자동으로 적용된다. 해당 컴포넌트의 보행 한계는 선체 기울기를 고려해 73°로 설정한다.
- Mover는 계단에서 이동 방향과 경사로 한 프레임의 낙차를 계산한다. 필요한 순간에만 바닥 탐색 거리를 최대 80 cm까지 늘린 뒤 원래 값으로 복원한다. 단차를 오르는 높이는 유지한다.
- 켈빈 배와 적선의 양 측면 및 용골에는 Pawn만 차단하는 쿼리 전용 박스가 있다. 선체 메시를 교체하면 `InstallWaterlineCollision`의 위치와 크기가 수면선에 맞고 선실 통로를 막지 않는지 확인한다.

## 확인할 사항

접근 실패는 활성 영역과 거리, 승선 직후 미끄러짐은 바닥 결과와 이동 베이스를 확인한다. 정박·항해 중 상황을 나눠 점검한다.

[승선 자동 검사](../../Source/ClassFeature/Private/Tests/ShipBoardingMovementTests.cpp)에서 두 배의 계단을 걷기·달리기·전력 질주로 왕복한다. 파도에 따라 기울기가 변하는 상황과 고속 항해 중 승선은 멀티플레이에서 별도로 확인한다. [기존 승선 검증 기록](../Legacy/docs/Ship_Boarding_Roll.md)도 참고한다.

## 관련 파일

- [ShipBoardingPoint.cpp](../../Source/WaterAndShip/Private/ShipBoardingPoint.cpp)
- [Ship.cpp](../../Source/WaterAndShip/Private/Ship.cpp)
- [BasePlayer.Mover.cpp](../../Source/ClassFeature/Private/BasePlayer.Mover.cpp)
- [SWMoverWalkingMode.cpp](../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp)
- [SWShipBoardingValidationLibrary.cpp](../../Source/ClassFeatureEditor/Private/SWShipBoardingValidationLibrary.cpp)

[전체 목차](../README.md) · [이동·점프·구르기·수영](../01_Player/Movement.md) · [카메라 거리와 가림 처리](../01_Player/Camera.md)
