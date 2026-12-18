# 카메라 거리와 가림 처리

수동 줌이 목표 거리를 정한다. 커스텀 스프링 암은 선체와 지형 관통 방지 옵션에 따라 카메라 위치를 보정한다.

## 처리 흐름

가림 처리는 로컬 시점에서 플레이어가 가려졌는지 검사하고 시야가 열리면 기존 처리를 해제한다.

## 확인할 사항

거리 변화는 스프링 암과 `ShipDeck` 충돌을, 남은 가림 효과는 `Reveal`의 `UpdateView`와 `ClearView`를 확인한다.

## 관련 파일

- [SWPlayerCameraZoomComponent.cpp](../../Source/ClassFeature/Private/Camera/SWPlayerCameraZoomComponent.cpp)
- [SWCameraSpringArmComponent.cpp](../../Source/ClassFeature/Private/Camera/SWCameraSpringArmComponent.cpp)
- [SWCameraRevealComponent.cpp](../../Source/ClassFeature/Private/Camera/SWCameraRevealComponent.cpp)

[전체 목차](../README.md) · [승선과 갑판 이동](../04_Ship/Boarding.md)
