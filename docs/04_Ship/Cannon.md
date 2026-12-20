# 함포 조작과 탑승 포즈

함포는 소속 선박과 플레이어 조작 가능 여부에 따라 상호작용을 갱신한다. 로컬 빙의 시 입력을 연결하고 빙의 해제 시 정리한다.

## 처리 흐름

발사 정보는 함포에서 해석한다. 조작자 포즈는 전용 애니메이션 노드가 척추와 머리 방향을 보정한다.

## 확인할 사항

재탑승 후 입력이 없으면 `PawnClientRestart`와 로컬 입력 연결을 확인한다. 포즈 문제는 캐릭터별 애니메이션 노드와 소켓 배치를 대조한다.

## 관련 파일

- [Cannon.cpp](../../Source/WaterAndShip/Private/Cannon.cpp)
- [Cannonball.cpp](../../Source/WaterAndShip/Private/Cannonball.cpp)
- [AnimNode_SWCannonOperator.cpp](../../Source/ClassFeature/Private/Animation/AnimNode_SWCannonOperator.cpp)
- [CannonOperatorSpineSolver.cpp](../../Source/ClassFeature/Private/Animation/CannonOperatorSpineSolver.cpp)
- [CannonOperatorHeadAim.cpp](../../Source/ClassFeature/Private/Animation/CannonOperatorHeadAim.cpp)

[전체 목차](../README.md) · [모션 매칭과 상체 전투 오버레이](../01_Player/Animation.md) · [플레이어 스킬](../02_Combat/Skills.md)
