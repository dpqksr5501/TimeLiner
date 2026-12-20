# 능력·속성과 효과

`GASCore`의 공통 캐릭터·능력·속성 집합을 플레이어와 적의 전투 구현이 사용한다. 전투 문맥은 확장 `GameplayEffectContext`로 전달한다.

## 처리 흐름

지속 효과의 Room 저장과 복원은 `CaptureRoomEffects`와 `RestoreRoomEffects`에서 처리한다. 효과 제거 시 등록 정보도 정리한다.

## 확인할 사항

능력 발동 실패는 부여 여부, 태그 조건, 비용과 쿨다운을 순서대로 확인한다. 재접속 문제는 저장 대상 효과와 복원된 효과를 비교한다.

## 관련 파일

- [BaseCharacter.cpp](../../Source/GASCore/Private/BaseCharacter.cpp)
- [BaseGameplayAbility.cpp](../../Source/GASCore/Private/BaseGameplayAbility.cpp)
- [BaseAttributeSet.cpp](../../Source/GASCore/Private/BaseAttributeSet.cpp)
- [SWGameplayEffectContext.cpp](../../Source/ArtisticSWCore/Private/GAS/SWGameplayEffectContext.cpp)
- [SWRoomAbilitySystemComponent.cpp](../../Source/GASCore/Private/SWRoomAbilitySystemComponent.cpp)

[전체 목차](../README.md) · [피해 계산·피격과 상태이상](../02_Combat/DamageAndStatus.md) · [기능별 복제 책임](../09_Network/Replication.md)
