# 자동화와 플레이 검증

에디터의 `Automation`에서 `ArtisticSW.Crafting.FullPipeline` 또는 `ArtisticSW.Ship.NetworkPhysicsBuoyancyInput`을 검색해 해당 기능의 자동화 테스트를 선택한다.

## 작업 순서

멀티플레이는 서버와 클라이언트를 구분해 초기 참가, 동시 사용, 연결 종료와 재접속을 확인한다. 전용 서버 조타는 원격 조종자와 관전자 양쪽에서 비교한다.

## 확인할 사항

커밋, 맵, 서버 방식, 인원, 테스트 이름과 통과·실패·미실행을 남긴다. 빌드 성공, 에셋 연결, PIE, 패키지 실행 결과를 각각 기록한다.

## 관련 파일

- [CraftingPipelineTests.cpp](../../Source/ClassFeature/Private/Tests/CraftingPipelineTests.cpp)
- [ShipNetworkPhysicsInputTests.cpp](../../Source/WaterAndShip/Private/Tests/ShipNetworkPhysicsInputTests.cpp)
- [PlayerArrowCollisionTests.cpp](../../Source/ArtisticSWCore/Private/Tests/PlayerArrowCollisionTests.cpp)
- [PlayerBowLaunchTests.cpp](../../Source/ClassFeature/Private/Tests/PlayerBowLaunchTests.cpp) · [갑판 조준과 비행 점검](../02_Combat/Weapon.md#움직이는-갑판에서-활-쏘기)
- [ChestProgressionPipelineTests.cpp](../../Source/ClassFeature/Private/Tests/ChestProgressionPipelineTests.cpp)

[전체 목차](../README.md) · [상태 진단과 개발 옵션](../11_Development/Debugging.md) · [성능 측정과 비교](../11_Development/Profiling.md)
