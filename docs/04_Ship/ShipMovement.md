# 조타·부력과 네트워크 물리

AShip은 Super::`BeginPlay` 이전에 `InitializeShipNetworkPhysics`를 호출해 물리 콜백과 입력 이력을 준비한다. 이 순서를 유지해야 전용 서버의 원격 조타 입력이 물리 처리에 전달된다.

## 처리 흐름

원격 조종은 이력의 스로틀과 조타 값을 사용한다. 조종자가 내리면 중립 입력을 기록하고 연결 종료 시 컨트롤러에서 조종 상태를 정리한다.

## 확인할 사항

서버에서 입력 수신, 물리 이력, 실제 선체 속도를 차례로 비교한다. 하선과 연결 종료 후 마지막 조타 입력이 남는지도 확인한다.

## 관련 파일

- [Ship.cpp](../../Source/WaterAndShip/Private/Ship.cpp)
- [ShipPhysicsAsync.cpp](../../Source/WaterAndShip/Private/ShipPhysicsAsync.cpp)
- [SWBuoyancyComponent.cpp](../../Source/WaterAndShip/Private/Buoyancy/SWBuoyancyComponent.cpp)
- [BasePlayerController.cpp](../../Source/ClassFeature/Private/BasePlayerController.cpp)
- [ShipNetworkPhysicsInputTests.cpp](../../Source/WaterAndShip/Private/Tests/ShipNetworkPhysicsInputTests.cpp)

[전체 목차](../README.md) · [승선과 갑판 이동](../04_Ship/Boarding.md) · [수면·항적·거품과 선실](../05_World/Ocean.md)
