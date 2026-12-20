# 사망·부활과 끼임 복구

체력 컴포넌트가 사망 시작과 완료를 구분한다. 플레이어 래그돌은 사망 표현을 시작하고 생존 상태로 돌아올 때 표현을 복원한다.

## 처리 흐름

끼임 감지는 이동 입력과 위치 표본을 추적한다. 이동 모드나 몽타주로 감시가 중단된 경우도 있으므로 감시 상태부터 확인한다.

## 확인할 사항

부활 후에는 체력 초기화와 메시의 생존 포즈 복원을 따로 확인한다. 동적 갑판에서는 정상적인 베이스 이동을 끼임으로 감지하는지 점검한다.

## 관련 파일

- [BaseHealthComponent.cpp](../../Source/GASCore/Private/Components/BaseHealthComponent.cpp)
- [SWPlayerRagdollComponent.cpp](../../Source/ClassFeature/Private/Components/SWPlayerRagdollComponent.cpp)
- [SWCorpsePoseComponent.cpp](../../Source/ClassFeature/Private/Components/SWCorpsePoseComponent.cpp)
- [StuckRecoveryComponent.cpp](../../Source/ClassFeature/Private/Recovery/StuckRecoveryComponent.cpp)
- [AbilityTask_MonitorStuckRecovery.cpp](../../Source/ClassFeature/Private/Recovery/AbilityTask_MonitorStuckRecovery.cpp)

[전체 목차](../README.md) · [피해 계산·피격과 상태이상](../02_Combat/DamageAndStatus.md)
