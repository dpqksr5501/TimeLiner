# 보스 행동과 복귀

선상 보스의 공통 상태와 조우 처리는 `ShipBossEnemy` 및 `BossEncounterComponent`에서 추적한다. 총잡이의 전투 설정은 전용 데이터로 분리되어 있다.

## 처리 흐름

연속 돌진과 연속 소멸은 개별 능력으로 구현되어 있다. 사무라이 돌진 실패 복구와 공통 갑판 복귀는 각각 별도의 컴포넌트가 담당한다.

## 갑판 패턴과 조총 지휘관

| 보스 | 전투 중 확인할 동작 |
| --- | --- |
| 로그 | 소멸 전후의 페인트와 도착 지점, 이동 흔적의 범위 표시를 실제 타격 위치와 비교한다. |
| 사무라이 | 방어와 반격, 고리형 공격을 구분한다. 돌진을 준비할 때 표적이 옆으로 지나가도 확정된 방향이 따라 돌지 않는지 확인한다. |
| 조총 지휘관 | 기본 사격과 연사, 소환병을 활용하는 신호 공격을 확인한다. 소환병이 없는 상황과 신호 도중 쓰러지는 상황도 시험한다. |

갑판 패턴의 위치와 방향은 선박 기준으로 기록한다. 배가 선회하는 동안 예고 범위와 판정이 일치하는지 확인한다. 지휘관 전용 설정은 bCommanderPatterns로 구분한다. 연사 횟수는 2~3발이며 발사 간격은 최소 0.19초다. 모델이나 무기를 교체할 때는 이동 중 총의 위치, 근접 피격 시 조준 방향, 발사 직전 조준선과 총구 화염의 시작점, 사격음의 거리 감쇠를 함께 확인한다.

싱글플레이에서는 [소환병의 목표 등록과 해제](DeckEnemy.md)를 함께 확인한다.

## T4 사무라이 외형

[CGTrader Samurai 원본](https://www.cgtrader.com/free-3d-models/character/man/samurai-77d7bb59-6abb-4a50-8361-be492b0d099a)을 바탕으로 체형과 분할 갑옷을 조정하고 프로젝트의 검술 애니메이션에 맞게 리깅했다.

`T4_BP_ShipBoss_Samurai`는 `Content/GameplayAbilitySystem/Enemy/Balancing/T4/Kabuto/`의 `SKM_Kabuto`와 `M_Kabuto`를 사용한다. 검집은 메시의 일부이며 실제 검은 기존 무기 시스템이 장착한다. 스켈레톤은 `SK_Mannequin`, 피격 물리 에셋은 `SKM_Samurai_PhysicsAsset`이다.

- 메시의 기준 자세에서 골반 높이는 약 90.6cm, 무릎은 49.9cm, 머리뼈는 161.4cm다. 뼈 계층과 회전축을 유지하고 FBX 재임포트 시 공용 스켈레톤의 기준 자세 갱신을 끈다. 체형 비교 기준은 T4 메시이며, 이전 사무라이 메시와 뼈의 로컬 이동값이 다르다.
- 전용 공격 9개와 이동 5개에 새 다리 길이를 적용했다. 재작업할 때는 이전 발 위치를 목표로 허벅지와 종아리 회전을 풀고 발목 방향을 복원한다. 루트 이동이 있는 클립에서도 발 목표는 ik_foot_root에 상대적인 좌표로 기록한다. 공용 대기 및 피격 클립은 이 메시를 미리 보기 대상으로 지정해서 확인한다.
- 검집은 발도 준비 시 왼손 안쪽에 둔다. 허리 갑옷은 허리띠 아래 앞뒤 중앙을 나눴다. 윗부분은 골반을 따라가고 밑단은 좌우 허벅지에 나눠 연결한다. 앞판은 뒷판보다 다리를 더 따라간다. 재임포트 시 갈라진 중앙 정점과 UV를 유지한다.
- `AM_Samurai_Death`는 `AS_Kabuto_Death`를 사용한다. 사망 자세에서 오른쪽 무릎을 낮춰 옆판과 정강이 보호대가 겹치는 것을 줄였다. 대기, 옆걸음, 베기, 사망 동작에서 어깨판과 안쪽 끈, 정강이 끈과 바지, 허리판과 허벅지를 각각 확인한다.
- T4 전용 `Animations/ABP_Samurai_Kabuto`는 공용 근접 보스 그래프를 복제한 에셋이다. 공용 그래프의 슬롯, 발 IK 또는 전환 규칙을 수정할 때 이 그래프도 비교한다.
- `BS_Kabuto_Sword`는 검을 든 대기, 네 방향 걷기(170 cm/s), 전방 달리기(365 cm/s)를 섞는다. 고속 옆걸음과 뒷걸음은 해당 방향 보행을 빠르게 재생한다. 이동은 캐릭터가 담당하므로 전용 이동 클립의 루트는 고정한다. 발소리는 가장 가중치가 높은 클립에서만 처리한다.
- 단발 돌진은 `BPGA_SlashDash`에서 발도 준비 후 횡베기를 한다. `BPGA_Samurai_SeqDashSlash`는 `Steps[].StepMontage`로 내려베기와 올려베기를 지정한다. 비어 있는 단계는 기본 몽타주를 사용한다. 모든 단계에 Windup, WindupHold, DashSlash, DashHold, Recover 구간이 필요하다. 연속 공격의 두 번째 타는 준비 구간을 건너뛴다.
- `AbilityTask_BossSlashDashExecution`은 WindupHold 구간을 대기 시간에 맞춰 느리게 재생한다. 속도를 0으로 설정하면 노티파이가 종료되고 대기 시간이 다음 구간에 누적된다. 돌진을 시작하면 DashSlash 구간이 이동 시간 + 0.06초 안에 재생되도록 속도를 계산하고 Recover 진입 시 원래 속도로 돌린다. 짧은 WindupHold를 반복하면 프레임에 따라 공격 앞부분이 생략될 수 있다.
- 단발 몽타주의 Iaido 트랙에 `SWAnimNotifyState_SwordDraw`를 둔다. 검은 손에 고정한 채 `M_Kabuto_Draw`의 DrawLengthCm으로 칼날의 노출 길이를 조절한다. 무기를 교체하면 silver 슬롯과 칼날 로컬 축, 준비 중 손과 검집 입구 위치, 중단 후 원래 재질 복귀를 확인한다.
- `GA_BossChainSlashDash`는 매 타격 직전 현재 발 위치에서 표적 너머까지 이동할 수 있는지 검사한다. 같은 직선 위에서 연장 거리를 줄여도 경로가 없으면 취소한다. 로그의 소멸과 후방 재배치는 호출하지 않는다. 갑판 이탈 복구는 공통 정책을 유지한다.
- `BossDeckPatternComponent`는 `DeckPatterns.SamuraiTrailMaterial`의 Opacity로 잔상을 최대 3개까지 소멸시킨다. 잔상은 갑판에 부착한 로컬 포즈이며 충돌과 피해 판정은 없다. 전용 서버는 생성하지 않는다.
- 기본 공격 1·2·3과 연타는 각각 SwordV2의 Slash3, Slash1, Combo3_1, Combo4를 편집한 T4 전용 클립이다. 기존 몽타주의 타격 구간과 루트 이동을 유지한다. 반격은 AS_Kabuto_Counter, 원형 베기는 AS_Samurai_RingStrike를 사용한다. 패턴 재생성 시 이 두 클립이 먼저 존재해야 한다.
- 공격을 다시 구울 때 각 발의 컴포넌트 공간 변환을 ik_foot_root 기준으로 변환해 ik_foot_l/r에도 반영한다. CR_Mannequin_FootIK가 이전 목표를 사용하면 에디터에서 보이는 자세와 실제 보폭이 달라진다. 단발 발도 준비 시 실제 갑판에서 오른발이 왼발보다 진행 방향으로 약 67cm 앞서는지, 검집과 양손 위치, 베기 시점과 판정을 확인한다.
- 달리기 원본의 Rate Scale(1.0)과 첫 프레임과 끝 프레임의 골반 위치를 확인한다.

- 재작업 시 원본 Rigify 그룹과 셰이프 키를 작업 사본에서 분리한다. 내보낸 FBX를 다시 열어 부위별 정점 좌표와 웨이트를 확인한다. 원본 기준 자세가 남으면 일부 부위가 발밑에 모일 수 있다.
- 텍스처는 한 슬롯에 컬러, 노멀, ORM(빨강 AO, 초록 거칠기, 파랑 금속성)을 연결한다. 각 LOD에서 투구와 검집, 어깨판이 유지되는지 확인한다.
- 갑판에서 방어와 반격, 원형 베기, 돌진과 피격을 재생하며 검 파지와 흉갑, 허리판과 허벅지, 투구와 어깨의 간격을 확인한다. 서버와 클라이언트에서 같은 메시와 피격 설정을 쓰는지도 확인한다.

[모델 출처 및 배포 조건](../../THIRD_PARTY_NOTICES.md#samurai-japanese)

## 확인할 사항

보스 유형별 실제 사용 패턴은 부여된 능력과 행동 트리에서 확인한다. 실패 후에는 이동 목표와 갑판 복귀 상태를 함께 점검한다.

## 관련 파일

- [BossDeckPatternComponent.cpp](../../Source/Enemy/Private/BossAI/BossDeckPatternComponent.cpp)
- [BossGunCombatComponent.cpp](../../Source/Enemy/Private/BossAI/BossGunCombatComponent.cpp)
- [BossGunAimLine.cpp](../../Source/Enemy/Private/BossAI/BossGunAimLine.cpp)
- [ShipBossEnemy.cpp](../../Source/Enemy/Private/BossAI/ShipBossEnemy.cpp)
- [BossEncounterComponent.cpp](../../Source/Enemy/Private/BossAI/BossEncounterComponent.cpp)
- [GunnerBossCombatData.cpp](../../Source/Enemy/Private/BossAI/GunnerBossCombatData.cpp)
- [GA_BossChainSlashDash.cpp](../../Source/Enemy/Private/GAS/Ability/Boss/GA_BossChainSlashDash.cpp)
- [GA_BossChainVanish.cpp](../../Source/Enemy/Private/GAS/Ability/Boss/GA_BossChainVanish.cpp)
- [SamuraiDashRecoveryComponent.cpp](../../Source/Enemy/Private/BossAI/SamuraiDashRecoveryComponent.cpp)
- [BossDeckRecoveryComponent.cpp](../../Source/Enemy/Private/BossAI/BossDeckRecoveryComponent.cpp)

[전체 목차](../README.md) · [갑판 적의 생성·이동·전투](../03_Enemy/DeckEnemy.md) · [상자 보상과 고정 드롭](../07_Progression/Rewards.md)
