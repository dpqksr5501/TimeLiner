# 장비 전환과 공격 처리

장비 컴포넌트가 인벤토리 아이템의 장착·해제와 전환 상태를 관리한다. 소유 클라이언트는 장착 정보 복제를 통해 화면을 갱신한다.

## 처리 흐름

기본 공격은 공격 능력과 애니메이션 판정 구간을 함께 사용한다. 활은 조준 능력과 발사 준비 코드에서 입력과 발사 정보를 처리한다.

## 움직이는 갑판에서 활 쏘기

발사 시 화면 중앙의 시선으로 `WeaponAim`과 `ArrowObstacle`을 검사한다. 활 소켓 앞에서 먼저 보이는 지점이 조준점이다. 서버가 실제 피격면과 발사자·적의 이동 베이스 또는 부착 부모를 확인해 비행 방식을 정한다. 같은 배의 서로 다른 갑판 부품에 서 있어도 선체가 같으면 된다.

| 발사 시 조건 | 화살의 움직임 |
| --- | --- |
| 같은 배에 있는 적의 피격면이 선택됨 | `DeckLine`으로 활 소켓부터 조준한 표면까지 선체 기준 직선을 일정한 속력으로 이동한다. 이 구간에는 중력이나 선체 속도를 더하지 않는다. |
| 빈 공간, 먼저 보이는 엄폐물, 다른 배의 적, 지상 또는 공중 사격 | `PhysicalInheritance`로 발사한다. 지지 선박이 있으면 소켓 지점의 선속도와 회전에 따른 속도를 한 번 더하고, 이후 월드에서 중력을 적용한다. |

직선 구간에서는 선체의 현재 위치와 회전으로 이전 지점과 다음 지점을 함께 변환한다. 선회하거나 파도에 기울어도 갑판에서 본 사선이 유지된다. 비행 중 적의 위치는 다시 읽지 않는다. 적이 피하면 빗나갈 수 있고, 카메라에서 보이지 않던 소켓 앞 난간도 화살을 막는다. 조준 거리를 지나거나 선체가 사라지면 마지막으로 계산한 월드 속도와 설정된 중력으로 독립 비행한다.

원격 플레이어가 같은 배의 적이나 현재 선박 자체를 조준하면 선체 참조와 선체 기준 카메라 시선 하나를 전송한다. 선체 구조물이 먼저 보이면 시선만 배를 기준으로 유지하고, 서버가 구조물을 다시 선택하면 일반 물리 비행을 사용한다. 그 외에는 월드 시선을 전송한다. 서버는 발사 ID, 시각, 시선의 거리·각도와 상대 좌표에 사용한 선체를 검사하고 발사 확정 시 다시 충돌을 조회한다. 선체가 일치하지 않는 상대 시선은 거절한다. 서버만 화살 충돌과 피해를 확정하고 클라이언트에는 이동을 복제한다. `FPlayerShotView` 형식이 바뀌었으므로 서버와 클라이언트는 같은 빌드를 사용한다.

조준을 유지한 채 다시 활을 당기면 직전 화살의 발사가 확정된 경우에만 반동을 끝내고 다음 장전을 시작한다. 아직 발사 알림이나 서버 응답을 기다리는 동안 들어온 추가 입력은 이전 발사를 취소하거나 대체하지 않는다.

### 점검 방법

- `sw.Projectile.DebugLaunch 1`로 같은 `ShotId`의 조준 결과, `[ProjectileShot]`의 `Policy`와 `Carrier`, `[PlayerBowHit]`의 최초 충돌을 대조한다. 점검 후 값을 `0`으로 되돌린다.
- 같은 배에서 직선이 선택되지 않으면 양쪽의 실제 이동 베이스, 적의 `Team.Enemy` 태그, 피격면의 `WeaponAim`·`Arrow` 차단 응답을 확인한다. 자세가 달라진 경우 서버가 선택한 본과 충돌 시점을 확인한다.
- 에디터 자동화에서 `ArtisticSW.PlayerBow`, `ArtisticSW.Item.Arrow`, `ArtisticSW.Item.Bow`를 함께 실행한다.

## 확인할 사항

교체 중 공격이 중단되면 전환 상태와 애니메이션 알림을 확인한다. 밸런스 행과 장비 정의가 같은 대상을 가리키는지도 대조한다.

## 관련 파일

- [PlayerEquipmentComponent.cpp](../../Source/ClassFeature/Private/Equipment/PlayerEquipmentComponent.cpp)
- [GA_PlayerBasicAttack.cpp](../../Source/ClassFeature/Private/Attacker/GA_PlayerBasicAttack.cpp)
- [ANS_HitScanWindow.cpp](../../Source/ArtisticSWCore/Private/AnimNotify/ANS_HitScanWindow.cpp)
- [GA_BowAimFire.cpp](../../Source/ClassFeature/Private/Attacker/GA_BowAimFire.cpp)
- [PlayerAimComponent.cpp](../../Source/ClassFeature/Private/Combat/PlayerAimComponent.cpp)
- [PlayerBowAimResolver.cpp](../../Source/ClassFeature/Private/Combat/PlayerBowAimResolver.cpp)
- [PlayerBowShotPreparation.cpp](../../Source/ClassFeature/Private/Combat/PlayerBowShotPreparation.cpp)
- [ArrowProjectileMovementComponent.cpp](../../Source/ArtisticSWCore/Private/Item/Projectiles/ArrowProjectileMovementComponent.cpp)
- [ArrowCollisionQuery.cpp](../../Source/ArtisticSWCore/Private/Item/Projectiles/ArrowCollisionQuery.cpp)
- [WeaponBalance.csv](../../DataTable/WeaponBalance.csv)

[전체 목차](../README.md) · [아이템·인벤토리·소모품](../06_Item/ItemAndInventory.md) · [모션 매칭과 상체 전투 오버레이](../01_Player/Animation.md)
