# 승선과 갑판 이동

승선 지점이 활성 상호작용 형태와 소속 선박을 결정한다. 해상 승선은 `IsWithinSeaBoardingReach`에서 접근 가능 범위를 검사한다.

## 처리 흐름

승선 후 보행 모드는 움직이는 갑판을 이동 베이스로 추적한다. 검증 라이브러리의 위치 재배치와 실제 승선 요청은 별도 경로다.

## 확인할 사항

접근 실패는 활성 영역과 거리, 승선 직후 미끄러짐은 바닥 결과와 이동 베이스를 확인한다. 정박·항해 중 상황을 나눠 점검한다.

## 관련 파일

- [ShipBoardingPoint.cpp](../../Source/WaterAndShip/Private/ShipBoardingPoint.cpp)
- [Ship.cpp](../../Source/WaterAndShip/Private/Ship.cpp)
- [BasePlayer.Mover.cpp](../../Source/ClassFeature/Private/BasePlayer.Mover.cpp)
- [SWMoverWalkingMode.cpp](../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp)
- [SWShipBoardingValidationLibrary.cpp](../../Source/ClassFeatureEditor/Private/SWShipBoardingValidationLibrary.cpp)

[전체 목차](../README.md) · [이동·점프·구르기·수영](../01_Player/Movement.md) · [카메라 거리와 가림 처리](../01_Player/Camera.md)
