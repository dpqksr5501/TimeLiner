# 플레이어 스킬

스킬 컴포넌트가 스토리 조건과 인벤토리를 반영해 해금 및 사용 가능 횟수를 판단한다. 공통 능력이 사용 횟수 차감과 쿨다운을 처리한다.

## 처리 흐름

구현 경로는 포격 요청, 중력 소용돌이 투척, 범위 감속, 물폭탄 대포 모드로 나뉜다. 각 능력의 진입점은 아래 파일에서 확인한다.

## 확인할 사항

UI 표시 여부, 능력 부여, 사용 가능 횟수, 쿨다운을 구분해 확인한다. 실제 슬롯 배정은 해당 플레이어의 데이터와 `Blueprint`에서 대조한다.

## 관련 파일

- [PlayerSkillComponent.cpp](../../Source/ClassFeature/Private/Skills/PlayerSkillComponent.cpp)
- [PlayerSkillGameplayAbility.cpp](../../Source/ClassFeature/Private/Skills/PlayerSkillGameplayAbility.cpp)
- [GA_Bombardment.cpp](../../Source/ClassFeature/Private/Skills/Abilities/GA_Bombardment.cpp)
- [GA_GravityVortexThrow.cpp](../../Source/ClassFeature/Private/Skills/Abilities/GA_GravityVortexThrow.cpp)
- [GA_PlayerAreaSlow.cpp](../../Source/ClassFeature/Private/Skills/Abilities/GA_PlayerAreaSlow.cpp)
- [GA_WaterBombCannonMode.cpp](../../Source/ClassFeature/Private/Skills/Abilities/GA_WaterBombCannonMode.cpp)

[전체 목차](../README.md) · [능력·속성과 효과](../02_Combat/GAS.md) · [함포 조작과 탑승 포즈](../04_Ship/Cannon.md)
