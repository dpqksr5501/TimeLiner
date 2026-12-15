# TimeLiner 구현 문서
기능별로 현재 동작과 점검 순서, 구현 파일을 모았다. 처음 참여한다면 [빌드 환경](00_Project/BuildAndSetup.md)과 [모듈 구성](00_Project/Architecture.md)부터 확인한다.

최신 갱신일은 2026-12-15이다. 문서마다 검증 시점과 범위가 다르다. 사운드 통합·적 발 접촉·함선/물/날씨 음향 검증 요약은 2026-10-28, 갑판 적 생명주기·저장/복제·근접 전투·PCG·함선 편성의 기존 대조 기록은 2026-10-08 기준이다.

## 2026-12-15 승선과 선박 이동

- [플레이어 배와 적선의 공통 승선](Ship_Boarding_Roll.md)에서 수영 중 F 입력 판정, 연속 승선 시 착지 위치, 움직이는 갑판의 보행 검사 결과를 확인할 수 있다.
- [적선의 대기·복귀와 풀 재사용](EnemyShip_CommonBundlePool_Runtime_Test.md)에서 활성 선체의 충돌 규칙과 복귀 경로가 막힌 경우의 확인 절차를 다룬다.

**기준** 2026-12-12 · `jwj-gamebuild` · `2a5f3639` · UE 5.8.4

이번 정리는 코드·설정·추적 파일을 대조했다. 각 문서의 점검 항목은 확인 방법이다. Blueprint 내부 배선과 맵별 활성화, 빌드·PIE·멀티플레이 결과는 이번에 재검증하지 않았다.

## 기능별 안내

| 분야 | 문서 |
| --- | --- |
| 프로젝트 | [모듈과 실행 흐름](00_Project/Architecture.md) · [에디터와 서버 빌드](00_Project/BuildAndSetup.md) · [Git과 LFS 점검](00_Project/GitWorkflow.md) |
| 플레이어 | [이동·점프·구르기·수영](01_Player/Movement.md) · [모션 매칭과 상체 전투 오버레이](01_Player/Animation.md) · [카메라 거리와 가림 처리](01_Player/Camera.md) · [사망·부활과 끼임 복구](01_Player/LifeAndRecovery.md) |
| 전투 | [능력·속성과 효과](02_Combat/GAS.md) · [피해 계산·피격과 상태이상](02_Combat/DamageAndStatus.md) · [장비 전환과 공격 처리](02_Combat/Weapon.md) · [플레이어 스킬](02_Combat/Skills.md) |
| 적과 보스 | [일반 적과 지상 스폰](03_Enemy/Enemy.md) · [갑판 적의 생성·이동·전투](03_Enemy/DeckEnemy.md) · [보스 행동과 복귀](03_Enemy/Boss.md) · [적 함선과 편성 관리](03_Enemy/EnemyShip.md) |
| 함선 | [조타·부력과 네트워크 물리](04_Ship/ShipMovement.md) · [승선과 갑판 이동](04_Ship/Boarding.md) · [함포 조작과 탑승 포즈](04_Ship/Cannon.md) · [함선 강화 트리와 공유 상태](04_Ship/ShipUpgrade.md) |
| 월드와 환경 | [수면·항적·거품과 선실](05_World/Ocean.md) · [날씨와 시간 동기화](05_World/Weather.md) · [레벨 진입과 PCG 경계](05_World/LevelAndPCG.md) |
| 아이템과 제작 | [아이템·인벤토리·소모품](06_Item/ItemAndInventory.md) · [제작과 시설 접근](06_Item/Crafting.md) · [상호작용과 보관함](06_Item/InteractionAndStorage.md) |
| 진행도와 보상 | [진행 단계와 플레이어 복귀](07_Progression/Progression.md) · [상자 보상과 고정 드롭](07_Progression/Rewards.md) · [밸런스 데이터 위치](07_Progression/Balance.md) |
| 스토리와 NPC | [스토리 조건과 복제](08_Story/Story.md) · [NPC 대화와 선택 결과](08_Story/NPCDialogue.md) |
| 멀티플레이 | [로비와 접속 준비](09_Network/SessionAndLobby.md) · [Room 저장과 복원](09_Network/RoomAndSave.md) · [기능별 복제 책임](09_Network/Replication.md) |
| UI와 음향 | [로딩 화면과 플레이어 HUD](10_Presentation/UI.md) · [환경음·발소리와 선박 음향](10_Presentation/Audio.md) |
| 개발과 검증 | [자동화와 플레이 검증](11_Development/Testing.md) · [상태 진단과 개발 옵션](11_Development/Debugging.md) · [성능 측정과 비교](11_Development/Profiling.md) · [에셋과 검증 자료 관리](11_Development/AssetManagement.md) |

## 문서 관리

- 공용 기능 변경은 [공용 규칙](../AGENTS.md)에 따라 해당 페이지에 반영한다. 기획·진단·일지는 [작업자별 공간](contributors/)에 둔다. [wonkii 작업 목차](contributors/wonkii/README.md)에서 해당 작업 기록을 찾을 수 있다.
- [Legacy](Legacy/README.md)에는 정리 전 문서와 참조 자료가 있다. 기존 구현의 의도와 당시 검증 범위를 조사할 때 사용한다.
- [검증 데이터](validation/)와 [이미지](images/), [엔진 패치](patches/), [적 함선 보고서](../Planning/EnemyShip/Lvl_CY_Backup_Extraction/)는 기존 도구와 경로를 공유한다.
