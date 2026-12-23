# 플레이어 스킬

스킬 컴포넌트가 스토리 조건과 인벤토리를 반영해 해금 및 사용 가능 횟수를 판단한다. 공통 능력이 사용 횟수 차감과 쿨다운을 처리한다.

## 처리 흐름

구현 경로는 포격 요청, 중력 소용돌이 투척, 범위 감속, 물폭탄 대포 모드로 나뉜다. 각 능력의 진입점은 아래 파일에서 확인한다.

## 시작 시 전체 스킬 테스트

[DefaultGame.ini](../../Config/DefaultGame.ini)의 `bStartWithAllSkills=True`가 기본값이다. 에디터와 Development 패키지에서는 서버가 플레이어의 스킬 사용 권한을 클라이언트에 복제한다. 해금이나 재료 소모 없이 사용할 수 있고, 저장된 해금 상태와 제작 조건, 쿨다운은 유지된다. Shipping과 Test 빌드에서는 이 옵션이 적용되지 않는다.

| 조작 상태 | 입력 | 능력 |
| --- | --- | --- |
| 도보 | E | 중력 소용돌이 |
| 도보 | V | 범위 감속 |
| 대포 조작 | E | 물폭탄 모드 전환 |
| 함선 조타 | E | 포격 조준 |

일반 진행을 확인하려면 프로젝트 설정의 **Game → SW Development Tests → Debug Skills**에서 **Start With All Skills**를 끄고 새로 시작한다. `SW.DevTest.Session`을 별도로 켜면 해당 세션의 `SW.DevTest.SkillFree` 값이 우선한다.

## 확인할 사항

UI 표시 여부, 능력 부여, 사용 가능 횟수, 쿨다운을 구분해 확인한다. 실제 슬롯 배정은 해당 플레이어의 데이터와 `Blueprint`에서 대조한다.

## 관련 파일

- [PlayerSkillComponent.cpp](../../Source/ClassFeature/Private/Skills/PlayerSkillComponent.cpp)
- [SWDevelopmentSettings.h](../../Source/ClassFeature/Public/Development/SWDevelopmentSettings.h)
- [PlayerSkillGameplayAbility.cpp](../../Source/ClassFeature/Private/Skills/PlayerSkillGameplayAbility.cpp)
- [GA_Bombardment.cpp](../../Source/ClassFeature/Private/Skills/Abilities/GA_Bombardment.cpp)
- [GA_GravityVortexThrow.cpp](../../Source/ClassFeature/Private/Skills/Abilities/GA_GravityVortexThrow.cpp)
- [GA_PlayerAreaSlow.cpp](../../Source/ClassFeature/Private/Skills/Abilities/GA_PlayerAreaSlow.cpp)
- [GA_WaterBombCannonMode.cpp](../../Source/ClassFeature/Private/Skills/Abilities/GA_WaterBombCannonMode.cpp)

[전체 목차](../README.md) · [능력·속성과 효과](../02_Combat/GAS.md) · [함포 조작과 탑승 포즈](../04_Ship/Cannon.md)
