# 승선과 갑판 이동

승선 지점이 활성 상호작용 형태와 소속 선박을 결정한다. 해상 승선은 `IsWithinSeaBoardingReach`에서 접근 가능 범위를 검사한다.

## 처리 흐름

승선 후 보행 모드는 움직이는 갑판을 이동 베이스로 추적한다. 검증 라이브러리의 위치 재배치와 실제 승선 요청은 별도 경로다.

## 갑판 사이 계단

`AShip::BeginPlay`는 선박의 `Stair_Front`(60도)와 `Stair_Back`(64도) 경사판에만 보행 허용 각도 75도를 적용한다. 배의 기울기를 고려한 값이며 캐릭터의 기본 보행 각도는 유지한다. 계단 컴포넌트 이름을 변경하면 `AShip::IsStairRamp`도 함께 갱신한다.

`USWMoverWalkingMode`는 이 경사판에서 캡슐 옆면의 접촉 높이로 침투 깊이를 추정하면 정상 보행 중에도 캐릭터가 들릴 수 있어 Mover가 계산한 바닥 거리를 사용한다.

## 갑판 위 발 접지

남녀 플레이어의 Mover 애니메이션은 [CR_Biped_FootPlacement](../../Content/Blueprints/ControlRigs/CR_Biped_FootPlacement.uasset)를 공유한다. `Do Scene Query` 함수의 두 구체 검사에 모두 `FootPlacement` 채널을 사용한다. [ShipDeck 프로파일](../../Config/DefaultEngine.ini)은 `Pawn`과 `FootPlacement`를 차단하고 `Visibility`를 무시한다.

캡슐은 정상인데 발이 잠기면 1층의 `DeckMesh_Complex`와 상층의 `DeckMesh_Simple`에서 발 접지 검사가 실제 바닥을 찾는지 확인한다. 리그를 바꾼 뒤에는 일반 지면에서도 남녀 캐릭터의 정지 자세를 확인한다.

## 확인할 사항

접근 실패는 활성 영역과 거리, 승선 직후 미끄러짐은 바닥 결과와 이동 베이스를 확인한다. 정박·항해 중 상황을 나눠 점검한다.

## 관련 파일

- [ShipBoardingPoint.cpp](../../Source/WaterAndShip/Private/ShipBoardingPoint.cpp)
- [Ship.cpp](../../Source/WaterAndShip/Private/Ship.cpp)
- [BasePlayer.Mover.cpp](../../Source/ClassFeature/Private/BasePlayer.Mover.cpp)
- [SWMoverWalkingMode.cpp](../../Source/ClassFeature/Private/Movement/SWMoverWalkingMode.cpp)
- [SWShipBoardingValidationLibrary.cpp](../../Source/ClassFeatureEditor/Private/SWShipBoardingValidationLibrary.cpp)

[전체 목차](../README.md) · [이동·점프·구르기·수영](../01_Player/Movement.md) · [카메라 거리와 가림 처리](../01_Player/Camera.md)
