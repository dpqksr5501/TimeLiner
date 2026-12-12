# 이동·점프·구르기·수영

플레이어가 Mover 입력을 구성한다. 구르기는 컨트롤러 시점을 기준으로 이동 방향을 해석하며 정지 상태에서는 정면을 사용한다. 회전은 몽타주 루트 이동에서 처리한다.

## 처리 흐름

보행 모드는 이동하는 갑판의 바닥과 이동 베이스를 갱신한다. 수영 전환은 수영 컴포넌트와 Mover 수영 모드를 함께 추적한다.

## 확인할 사항

이동하는 배에서 점프 직전과 착지 후의 베이스를 비교한다. 구르기는 정지·측면 입력에서 서버와 소유 클라이언트 방향을 비교한다.

## 관련 파일

- [BasePlayer.Mover.cpp](../../Source/ClassFeature/Private/BasePlayer.Mover.cpp)
- [SWPlayerLocomotion.cpp](../../Source/ClassFeature/Private/Movement/SWPlayerLocomotion.cpp)
- [SWMoverWalkingMode.cpp](../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp)
- [SWMoverMontageRootMove.cpp](../../Source/ClassFeature/Private/Movement/SWMoverMontageRootMove.cpp)
- [SWMoverSwimmingMode.cpp](../../Source/ClassFeature/Private/Movement/SWMoverSwimmingMode.cpp)
- [SwimmingComponent.cpp](../../Source/ClassFeature/Private/SwimmingComponent.cpp)

[전체 목차](../README.md) · [모션 매칭과 상체 전투 오버레이](../01_Player/Animation.md) · [승선과 갑판 이동](../04_Ship/Boarding.md)
