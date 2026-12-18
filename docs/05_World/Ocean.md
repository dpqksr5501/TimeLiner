# 수면·항적·거품과 선실

수면 정보는 공통 질의 라이브러리에서 조회한다. 잔물결과 항적은 각각 별도 서브시스템이 관리하며 항적은 서버·예측·복제 이벤트를 받는다.

## 처리 흐름

거품 필드는 상태 렌더 타깃을 갱신해 수면 머티리얼로 전달한다. 선실 컬링은 선실 내부 판정과 변환 데이터 업로드를 담당한다.

## 확인할 사항

수면 높이와 화면 표시를 구분해 점검한다. 선실에 물이 보이면 컬링 영역과 이동한 선체의 변환을 먼저 대조한다.

## 관련 파일

- [WaterSurfaceQueryLibrary.cpp](../../Source/WaterAndShip/Private/WaterSurfaceQueryLibrary.cpp)
- [RippleSubsystem.cpp](../../Source/WaterAndShip/Private/RippleSubsystem.cpp)
- [SWShipWakeSubsystem.cpp](../../Source/WaterAndShip/Private/SWShipWakeSubsystem.cpp)
- [SWPersistentFoamField.cpp](../../Source/WaterAndShip/Private/SWPersistentFoamField.cpp)
- [SWCabinWaterCullComponent.cpp](../../Source/WaterAndShip/Private/SWCabinWaterCullComponent.cpp)

[전체 목차](../README.md) · [조타·부력과 네트워크 물리](../04_Ship/ShipMovement.md) · [날씨와 시간 동기화](../05_World/Weather.md)
