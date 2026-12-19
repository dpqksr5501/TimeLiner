# 모션 매칭과 상체 전투 오버레이

모션 매칭이 하체 이동 포즈를 제공한다. 무기 데이터의 상체 오버레이 사용 여부, 태그와 인덱스를 기준으로 장비 자세·조준·몽타주를 상체에 합성한다.

## 처리 흐름

게임 스레드에서 프록시의 `ThreadSafeData`에 상태를 복사한다. `AnimGraph`는 스레드 안전 `Getter`로 값을 읽고 `Layered Blend per Bone`의 시작 뼈를 기준으로 합성한다. 그래프에서 Pawn이나 장비를 직접 조회하지 않는다.

## 확인할 사항

구르기 몽타주가 방향을 소유할 때 `OffsetRootBone` 보정이 중복되지 않는지 확인한다. 장비 교체 후 하체 이동, 조준과 슬롯별 몽타주를 함께 점검한다.

## 관련 파일

- [MotionMatchingAnimInstance.cpp](../../Source/ClassFeature/Private/Animation/MotionMatchingAnimInstance.cpp)
- [SWMoverGroundAnimInstance.cpp](../../Source/ClassFeature/Private/Animation/SWMoverGroundAnimInstance.cpp)
- [WeaponAnimationDataAsset.cpp](../../Source/ArtisticSWCore/Private/Equipment/WeaponAnimationDataAsset.cpp)
- [AN_RollRecovery.cpp](../../Source/ClassFeature/Private/Animation/AN_RollRecovery.cpp)

[전체 목차](../README.md) · [장비 전환과 공격 처리](../02_Combat/Weapon.md) · [사망·부활과 끼임 복구](../01_Player/LifeAndRecovery.md)
