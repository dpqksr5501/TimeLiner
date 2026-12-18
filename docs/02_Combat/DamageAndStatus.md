# 피해 계산·피격과 상태이상

`Strength` 기반 피해는 효과 Spec 생성 시 공격자의 `Strength`를 캡처한다. 실행 시 공격 계수와 차지 배율을 검증하고 `CalculateStrengthDamage`로 계산한다.

## 처리 흐름

피격 대상 판정과 화면 표현은 별도 컴포넌트가 담당한다. 상태 컴포넌트는 적용 가능 여부를 검사하고 기절과 사망 태그 변화에 반응한다.

## 확인할 사항

장비 교체 전후의 차이는 Spec 생성 시점부터 확인한다. 실제 체력 변화와 피격 연출 발생 횟수를 분리해 점검한다.

## 관련 파일

- [GASAttributeDamageExecution.cpp](../../Source/GASCore/Private/GASAttributeDamageExecution.cpp)
- [GASCombatLibrary.cpp](../../Source/GASCore/Private/GASCombatLibrary.cpp)
- [CombatHitResolverComponent.cpp](../../Source/GASCore/Private/Components/CombatHitResolverComponent.cpp)
- [CombatPresentationComponent.cpp](../../Source/GASCore/Private/Components/CombatPresentationComponent.cpp)
- [StatusComponent.cpp](../../Source/GASCore/Private/Components/StatusComponent.cpp)

[전체 목차](../README.md) · [장비 전환과 공격 처리](../02_Combat/Weapon.md) · [밸런스 데이터 위치](../07_Progression/Balance.md)
