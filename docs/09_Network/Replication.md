# 기능별 복제 책임

스토리는 스냅샷, 날씨는 재생 구간을 수신해 로컬 표현을 갱신한다. 강화는 공유 상태가 등록된 함선의 변경을 처리한다.

## 처리 흐름

선체 입력은 `Network Physics` 이력으로 전달한다. Room 재진입 시 지속 효과를 복원하는 경로는 실시간 입력 복제와 별도로 동작한다.

## 확인할 사항

서버 확정값, 소유 클라이언트와 관전자 표시를 비교한다. 늦은 참가와 저장 후 복귀는 별도 시나리오로 기록한다.

## 관련 파일

- [SWRoomAbilitySystemComponent.cpp](../../Source/GASCore/Private/SWRoomAbilitySystemComponent.cpp)
- [StoryStateReplicator.cpp](../../Source/Story/Private/StoryStateReplicator.cpp)
- [SharedShipUpgradeState.cpp](../../Source/WaterAndShip/Private/Upgrade/SharedShipUpgradeState.cpp)
- [SWNetworkWeatherActor.cpp](../../Source/WaterAndShip/Private/SWNetworkWeatherActor.cpp)
- [ShipPhysicsAsync.cpp](../../Source/WaterAndShip/Private/ShipPhysicsAsync.cpp)

[전체 목차](../README.md) · [조타·부력과 네트워크 물리](../04_Ship/ShipMovement.md) · [스토리 조건과 복제](../08_Story/Story.md)
