# 빌드용 축소 바다 레벨 제작 및 설정 가이드

- **기준 프로젝트**: `ArtisticSW2026` (`TimeLiner`, **UE 5.8**)
- **목표**: `Lvl_CY`의 바다 환경을 축소해 새 빌드용 레벨(예: `/Game/Level/Lvl_BuildOcean`)을 만들고, 바다 위 플레이어 배에서 시작하여 **일반 AI 배 2척**과 **보스 배 2척(로그형 / 사무라이)**을 서로 충분한 거리를 두고 배치·연동한다.
- **대상**: 언리얼 에디터 수동 작업자 또는 에디터 자동화/작업 지시용 명세서

---

## 0. 작업 전 반드시 지켜야 하는 프로젝트 제약 사항

아래 조건 중 하나라도 어기면 에디터에서는 돌아가더라도 **패키징 빌드 / 호스트 룸 진입 시 실패하거나 보스가 스폰되지 않는다.**

1. **플레이어 함선(`BP_PlayerShip_Kelvin`)은 레벨에 정확히 1척만 배치**해야 한다 (`Enemy` 태그 없음, `Player` 태그 포함).
2. **호스트 룸 진입점(`BP_LevelEntryPoint`)은 `Host`, `Guest`, `Ship` 3개 역할을 정확히 1개씩 배치**해야 한다.
3. **적 함선의 `Squad ID`에 `Final`을 사용하지 않는다.** (`Final`은 `UldolmokBattleQuestAccepted` 스토리 게이트에 걸려 숨김/비활성화된다.)
4. **보스 배의 `BossEncounterComponent`에서 `Required Story Node = GameStarted`로 변경**해야 한다. (C++ 기본값 `ReconQuestAccepted` 상태에서는 새 게임 시작 시 보스가 스폰되지 않는다.)
5. **보스 배 2척의 `Stop After Story Node`는 서로 다르게 설정**한다 (`MiddleBoss1Defeated` / `MiddleBoss3Defeated`).
6. **맵 저장 후 `SWRoomAssetSetup` Commandlet을 실행**해 모든 영속 액터의 고유 `SWRoomStableId` 태그를 할당·검증한다.
7. **`DefaultEngine.ini`(`ServerDefaultMap`)와 `DefaultGame.ini`(`MapsToCook`)에 새 레벨 경로를 등록**한다.

---

## 1단계. 새 레벨 생성 및 `Lvl_CY` 조명·날씨·오디오 이식

`Lvl_CY.umap`(약 386MB)을 통째로 복제하지 않고, 빈 레벨에 필요한 환경 액터만 이식한 뒤 바다를 축소 생성한다.

1. **새 레벨 생성**
   - 상단 메뉴 `File → New Level → Empty Level` 선택
   - `/Game/Level/Lvl_BuildOcean` (또는 원하는 이름)으로 저장
2. **`Lvl_CY`에서 환경 액터 복사**
   - `/Game/Level/Lvl_CY`를 열고 **Outliner**에서 아래 액터를 선택해 복사(`Ctrl+C`) → 새 레벨에 붙여넣기(`Ctrl+V`):
     - `BP_StylizedWeather_Network` (`/Game/StylizedWeather/Blueprint/BP_StylizedWeather_Network`)
     - `BP_WeatherEvent_Effect` (`/Game/StylizedWeather/Blueprint/BP_WeatherEvent_Effect`)
     - `DirectionalLight`, `SkyAtmosphere`, `SkyLight`, `ExponentialHeightFog`, `PostProcessVolume`
     - *(선택)* `SWOceanAudioDirector` 1개
       - **필수 수정**: 섬이 없는 순수 바다 맵이므로 Details → `Ocean Audio → Shore Points` 배열을 **비워 둔다** (해안 파도음 오작동 방지).

---

## 2단계. 축소 해저 `Landscape` 생성

`WaterBodyOcean`과 부력/파도 감쇠(`WaterSurfaceQueryLibrary`)가 수심(`WaterDepth`)을 정상 계산하려면 수면 아래 해저면이 필요하다.

> **UE 5.6 / 5.7 / 5.8 참고**: 새 `Landscape` 생성 시 **Edit Layers는 기본으로 자동 활성화**되며, 구버전의 `Enable Edit Layers` 체크박스는 UI에 표시되지 않는다. 별도 체크 없이 아래 순서대로 생성하면 된다.

**클릭 순서:**
1. 에디터 왼쪽 상단 툴바에서 **`Selection Mode` (선택 모드)** 드롭다운 클릭 → **`Landscape` (랜드스케이프)** 선택 *(단축키: `Shift + 2`)*
2. 왼쪽 Landscape 패널에서 **`Manage` (관리)** 탭 → **`New` (신규)** 확인
3. 아래 값 입력 (약 **2 km × 2 km**, 수심 **20 m**):
   - **Location**: `X = -100000`, `Y = -100000`, `Z = -2000`
   - **Scale**: `X = 400`, `Y = 400`, `Z = 100`
   - **Section Size**: `63x63 Quads`
   - **Sections Per Component**: `1x1 Section`
   - **Number of Components**: `8` × `8`
4. 패널 맨 아래 **`Create` (생성)** 클릭
5. *(확인용)* **`Sculpt` (스컬프팅)** 탭 하단의 **`Edit Layers`** 섹션에 기본 레이어가 생성되어 있는지 확인
6. 왼쪽 상단 모드 드롭다운에서 **`Selection Mode` (선택 모드)**로 복귀 *(단축키: `Shift + 1`)*

---

## 3단계. 축소 `WaterZone` 및 `WaterBodyOcean` 배치·설정

**배치 클릭 순서 (둘 중 한 방법 사용):**
- **방법 A (`Place Actors` 패널)**: 최상단 메뉴 **`Window` (창) → `Place Actors` (액터 배치)** 클릭 → 패널 상단 검색창에 **`Water Body Ocean`** 입력 → 뷰포트로 드래그 & 드롭
- **방법 B (상단 툴바 빠른 추가)**: 상단 메인 툴바 왼쪽의 **큐브+플러스(`Quickly add to the project` / `프로젝트에 빠르게 추가`)** 클릭 → 검색창에 **`Water Body Ocean`** 입력 → 클릭 또는 뷰포트로 드래그

배치하면 Outliner에 `WaterBodyOcean`, `WaterZone`, `WaterBrushManager`가 함께 생성된다.

1. **`WaterZone` Details 설정**
   - `Location`: `(0, 0, 0)`
   - `Zone Extent`: **`(220000, 220000)`** (약 2.2 km × 2.2 km)
2. **`WaterBodyOcean` Details 설정**
   - `Location`: **`(0, 0, 0)`** (본 프로젝트 수면 기준 높이 `Z = 0`)
   - `Water Material`: **`/Game/Blueprints/Water/M_Realistic_Water_Ocean`**
   - `Water Waves`: **`/Game/Blueprints/Water/Waves_Realistic_Water`**
     - *(필수: `USWRippleWaterWaves` 에셋을 연결해야 부력·파도 동기화·포탄 파문 `RippleSubsystem`이 정상 작동한다.)*
   - `Collision Extents`: 전체 바다(`Zone Extent`)를 덮도록 확인하고 Collision Profile이 **`WaterBodyCollision`**인지 확인
   - 스플라인(섬 구멍): 중앙에 불필요한 섬/얕은 수심이 생기지 않도록 `Affects Landscape`를 끄거나, 스플라인을 작게 축소해 플레이 구역 외곽으로 이동

---

## 4단계. World Settings 및 GameMode 설정

- 상단 메뉴 `Window → World Settings` → `GameMode Override`:
  - **`BP_ThirdPersonGameMode`** (`/Game/ThirdPerson/Blueprints/BP_ThirdPersonGameMode`) 지정 (또는 `None` 유지 시 `DefaultEngine.ini`의 `GlobalDefaultGameMode`로 동일하게 적용됨).

---

## 5단계. 바다 위 시작 구성 (플레이어 배 · 진입점 · 스폰 · 루트 매니저)

1. **플레이어 함선 배치 (`BP_PlayerShip_Kelvin`)**
   - 에셋 경로: `/Game/Blueprints/Ship/Blueprints/BP_PlayerShip_Kelvin`
   - 배치 위치: **`(0, 0, 0)`**, 회전 `(0, 0, 0)` — **레벨에 정확히 1척만 배치**
   - Details → `Actor → Tags`: **`Player`** 태그 존재 확인 (`Enemy` 태그 금지)
2. **호스트 룸 진입점 3개 배치 (`BP_LevelEntryPoint`)**
   - 에셋 경로: `/Game/Blueprints/Campaign/Blueprints/BP_LevelEntryPoint`
   - 아래 3개를 중복 없이 1개씩 배치하고, 각 Details → `Room Entry → Entry Role` 지정:

   | 액터 용도 | `Entry Role` | 배치 위치 |
   | --- | --- | --- |
   | 플레이어 함선 기준점 | **`Ship`** | `BP_PlayerShip_Kelvin`과 동일한 `(0, 0, 0)` |
   | 1P(호스트) 시작점 | **`Host`** | `BP_PlayerShip_Kelvin` 갑판 위 (`Player0RespawnPoint` 위치) |
   | 2P(게스트) 시작점 | **`Guest`** | `BP_PlayerShip_Kelvin` 갑판 위 (`Player1RespawnPoint` 위치) |

3. **에디터 PIE 테스트용 `PlayerStart` 2개 배치**
   - `Place Actors`에서 `Player Start` 2개를 `Host` / `Guest` 진입점 위치(배 갑판 위)에 각각 배치
   - 각 Details → `Object → Player Start Tag`를 **`Player_0`**, **`Player_1`**로 설정
4. **보상 상자 매니저 배치 (`BP_GlobalLootSpawnManager`)**
   - 에셋 경로: `/Game/Blueprints/Item/BP/LootSpawn/BP_GlobalLootSpawnManager`
   - 레벨에 1개 배치 (`Lvl_CY`에서 복사하면 `ShipUpgradeTree`, `BossGuaranteedLootData = /Game/Blueprints/Item/Data/DA_BossChestGuaranteedLoot` 연결이 유지됨)

---

## 6단계. 함선 4척 배치 거리 및 추천 좌표

적 함선 아키타입 공통 기준:
- 탐지 거리 `DetectionDistance = 30,000 cm` (300 m)
- 선회 거리 `IdealDistance = 10,000 ~ 20,000 cm` (100 ~ 200 m), 허용 오차 `5,000 cm` (50 m)
- 거리 최적화 범위 `DistanceOptimizationRange = 100,000 cm` (1 km)

시작 직후 어그로 및 교전 중 타 함선 합류를 막기 위해 **플레이어 ↔ 적 배 450 m 이상**, **적 배 ↔ 적 배 600 m 이상** 이격한다.

| Outliner 권장 이름 | 역할 | 배치할 Blueprint 경로 | World 위치 (cm) | 플레이어 기준 거리 |
| --- | --- | --- | --- | --- |
| `BP_PlayerShip_Kelvin` | 플레이어 배 | `/Game/Blueprints/Ship/Blueprints/BP_PlayerShip_Kelvin` | `(0, 0, 0)` | 0 m |
| `BP_ES_Normal_1` | 일반 AI 배 1 | `/Game/GameplayAbilitySystem/Enemy/Balancing/Final/N1/BP_ES_Normal_MMR` | `(50000, 45000, 0)` | 약 670 m (북동) |
| `BP_ES_Normal_2` | 일반 AI 배 2 | `/Game/GameplayAbilitySystem/Enemy/Balancing/Final/N2/BP_ES_Normal_MRR` | `(50000, -45000, 0)` | 약 670 m (남동) |
| `BP_ES_Boss_Rogue` | 보스 배 1 (로그형) | `/Game/GameplayAbilitySystem/Enemy/Balancing/Final/BP_ES_Mid_1` | `(-55000, 50000, 0)` | 약 740 m (북서) |
| `BP_ES_Boss_Samurai` | 보스 배 2 (사무라이) | `/Game/GameplayAbilitySystem/Enemy/Balancing/Final/BP_ES_Mid_3` | `(-55000, -50000, 0)` | 약 740 m (남서) |

> **참고**:
> - 모든 적 배의 `Z`는 **`0`**으로 배치한다. 초기 배치 위치가 AI의 복귀 지점(Return Point)이 된다.
> - 일반 AI 배의 갑판 승무원 구성(`DeckEnemySpawnerComponent.SpawnPlan`)은 `EditDefaultsOnly`이므로, 원하는 난이도·구성에 따라 `/Game/GameplayAbilitySystem/Enemy/Balancing/Final/N1~N4/` 아래의 `MMR`(근접2+원거리1) / `MRR`(근접1+원거리2) / `RRR`(원거리3) 중 골라 배치한다.

---

## 7단계. 일반 AI 배 2척 인스턴스 상세 설정

배치한 `BP_ES_Normal_1`, `BP_ES_Normal_2` 각각의 Details에서 아래 항목을 설정한다.

| 위치 | 항목 | 일반 AI 배 1 | 일반 AI 배 2 | 비고 |
| --- | --- | --- | --- | --- |
| `Ship → AI → Data` | `Enemy Ship Archetype` | `DA_ES_Normal_1` | `DA_ES_Normal_2` | `/Game/Blueprints/Ship/Enemy_Ship/Data/Archetype/Normal/` (1~4 중 선택) |
| `Ship → AI` | `Squad ID` | `Normal_1` | `Normal_2` | 독립 교전 시 서로 다르게, 편대 선회 시 동일하게 설정 (**`Final` 금지**) |
| `BossEncounterComponent` | `Encounter Enabled` | **`false`** | **`false`** | 반드시 꺼 둘 것 |
| `Chest → Progression` | `Progression Zone` | `Mid1` | `Mid2` | 구역별 드롭 밸런스 |
| `Chest → Progression` | `Progression Kind` | `Ship Guarded` | `Ship Guarded` | |
| `Chest → Data Driven` | `Spawn Mode` | `Guarded` | `Guarded` | |
| `Chest → Spawn` | `Chest Class Override` | `BP_Storage_Chest` | `BP_Storage_Chest` | `/Game/Blueprints/Item/BP/Chest/BP_Storage_Chest` |
| `Actor` | `Tags` | `Enemy` | `Enemy` | 유지 (`SWRoomStableId`는 수동 복사 금지) |

---

## 8단계. 보스 배 2척 인스턴스 상세 설정 (로그형 / 사무라이)

> **주의**: `BP_ES_Mid_1`과 `BP_ES_Mid_3`의 BP 기본 `BossClass`는 현재 의도된 보스와 다르게 저장되어 있을 수 있으므로, **반드시 배치한 레벨 인스턴스의 `BossEncounterComponent`에서 직접 덮어써야 한다.**

### 8-1. 함선 본체 Details 설정

| 위치 | 항목 | 보스 배 1 (`BP_ES_Boss_Rogue`) | 보스 배 2 (`BP_ES_Boss_Samurai`) |
| --- | --- | --- | --- |
| `Ship → AI → Data` | `Enemy Ship Archetype` | `DA_ES_Charge` (`/Game/Blueprints/Ship/Enemy_Ship/Data/Archetype/Elite/DA_ES_Charge`) | `DA_ES_Torpedo_Obstacle` (`/Game/Blueprints/Ship/Enemy_Ship/Data/Archetype/Elite/DA_ES_Torpedo_Obstacle`) |
| `Ship → AI` | `Squad ID` | **`Boss_Rogue`** *(절대 `Final` 금지)* | **`Boss_Samurai`** *(절대 `Final` 금지)* |
| `Chest → Progression` | `Progression Zone` / `Kind` | `Mid1` / `Ship Guarded` | `Mid3` / `Ship Guarded` |
| `Chest → Data Driven` | `Spawn Mode` | `Guarded` | `Guarded` |
| `Chest → Spawn` | `Chest Class Override` | `BP_Storage_Chest` | `BP_Storage_Chest` |
| `Actor` | `Tags` | `Enemy` | `Enemy` |

### 8-2. `BossEncounterComponent` 설정 (필수)

각 보스 배의 Components 목록에서 **`BossEncounterComponent`**를 선택한 뒤 아래 표대로 설정한다.

| 항목 | 보스 배 1 (로그형 보스) | 보스 배 2 (사무라이 보스) |
| --- | --- | --- |
| **`Encounter Enabled`** | **`true`** | **`true`** |
| **`Boss Class`** | **`T2_BP_ShipBoss_Rogue`**<br>(`/Game/GameplayAbilitySystem/Enemy/Balancing/T2/T2_BP_ShipBoss_Rogue`) | **`T4_BP_ShipBoss_Samurai`**<br>(`/Game/GameplayAbilitySystem/Enemy/Balancing/T4/T4_BP_ShipBoss_Samurai`) |
| **`Boss Stats Row`** | DataTable: `DT_EnemyBaseStat`<br>(`/Game/GameplayAbilitySystem/Enemy/Data/DT_EnemyBaseStat`)<br>Row Name: **`T2_Boss`** | DataTable: `DT_EnemyBaseStat`<br>(`/Game/GameplayAbilitySystem/Enemy/Data/DT_EnemyBaseStat`)<br>Row Name: **`T4_Boss`** |
| **`Boss Spawn Point Id`** | **`20`** (`BossSpawnPoint`, UpperDeck) | **`20`** (`BossSpawnPoint`, UpperDeck) |
| **`Encounter Trigger`** | **`Player Ship Sight`** | **`Player Ship Sight`** |
| **`Required Story Node`** | **`GameStarted`** | **`GameStarted`** |
| **`Stop After Story Node`** | **`MiddleBoss1Defeated`** | **`MiddleBoss3Defeated`** |

> **선택 사항 (`Item Box Interaction` 트리거를 쓰고 싶은 경우)**:
> - `Encounter Trigger = Item Box Interaction`으로 바꾸고, `Trigger Chest Spawn Point Component`에 `TriggerBox`가 아닌 **`ChestSpawnPoint`**(실제 `AChestSpawnPoint` 소유 컴포넌트)를 지정한다. 별도 연출이 없으면 **`Player Ship Sight`**를 권장한다.

### 8-3. 빌드용 디버그 표시 끄기

- 각 적 함선(또는 부모 `BP_EnemyShip`)의 **`DeckWalkAreaComponent`**에서 `Draw Debug Area`, `Draw Debug Connections`가 켜져 있다면 **`false`**로 변경한다.

---

## 9단계. 패키징 및 호스트 룸 연동 설정 (필수)

### 9-1. Project Settings → Maps & Modes (`Config/DefaultEngine.ini`)

- **로비(`ConnectionLobby`)를 거쳐 방을 생성해 들어가는 정식 빌드 흐름 (권장)**:
  - `Game Default Map`: `/Game/Level/ConnectionLobby` 유지
  - **`Server Default Map`**: **`/Game/Level/Lvl_BuildOcean`** (새 빌드 레벨로 변경 — `USWRoomSubsystem`이 이 값을 읽어 방 맵으로 사용한다)
  - `Editor Startup Map`: 작업 편의에 따라 선택
- **로비 없이 실행 즉시 바다 레벨로 진입하는 단독 테스트 빌드**:
  - `Game Default Map`과 `Server Default Map` 모두 `/Game/Level/Lvl_BuildOcean`으로 변경

### 9-2. Project Settings → Packaging (`Config/DefaultGame.ini`)

- `Packaging → List of maps to include in a packaged build` (`MapsToCook`)에 **`/Game/Level/Lvl_BuildOcean`** 추가
- *(선택)* 패키징 용량·시간을 줄이고 싶다면 `MapsToCook`에서 `/Game/Level/Lvl_CY`를 임시 제외하고 `/Game/Level/ConnectionLobby`와 `/Game/Level/Lvl_BuildOcean`만 남긴다.

### 9-3. `SWRoomStableId` 자동 발급 및 레벨 검증 Commandlet 실행 (필수)

모든 설정과 맵을 저장한 뒤 **Unreal Editor를 종료**하고 PowerShell에서 아래 명령을 실행한다.

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  "c:\Users\wonkii\Documents\GitHub\TimeLiner\ArtisticSW2026.uproject" `
  -run=SWRoomAssetSetup -unattended -nop4
```

- 성공(종료 코드 `0`) 시 현재 `Server Default Map`에 대해 아래를 자동 검증·저장한다:
  1. `BP_PlayerShip_Kelvin` 1척 존재 확인
  2. `BP_LevelEntryPoint` 3개 역할(`Host`, `Guest`, `Ship`) 중복/누락 없음 확인
  3. 모든 영속 액터의 고유 `SWRoomStableId` 태그 할당 및 맵 저장
- *(전용 서버 패키지 갱신이 필요한 경우)* `Scripts/BuildServer.bat` 사용법은 [Scripts/SERVER_BUILD.md](../../../Scripts/SERVER_BUILD.md)를 참고한다.

---

## 10단계. 최종 검증 체크리스트 (패키징 전)

1. **갑판 앵커 정적 검증**: 에디터에서 각 적 함선 액터의 `Validate Deck Waypoints` 실행 → 중복 ID / 바닥 누락 오류 0건 확인.
2. **2인 Listen Server PIE 확인**:
   - [ ] 1P/2P 모두 물에 빠지지 않고 `BP_PlayerShip_Kelvin` 갑판 위에서 스폰됨
   - [ ] 배 부력·조타·포탄 발사·수면 파문(`Waves_Realistic_Water`) 및 오디오 정상 동작
   - [ ] 시작 위치에서 적 배 4척의 어그로가 즉시 끌리지 않음
   - [ ] 일반 AI 배 2척 접근 시 300 m 이내 탐지·선회·포격 및 갑판 적 3명 정상 스폰
   - [ ] 보스 배 1 접근 시 `T2_BP_ShipBoss_Rogue`가 20번 앵커(UpperDeck)에 스폰되고 은신/연속 은신 패턴 동작
   - [ ] 보스 배 1 처치 후 보스 배 2 접근 시 `T4_BP_ShipBoss_Samurai`가 20번 앵커에 스폰되고 돌진/연속 돌진 패턴 동작
3. **룸 생성 진입 확인**:
   - [ ] `SWRoomAssetSetup` 종료 코드 `0` 확인
   - [ ] `ConnectionLobby`에서 방 생성(Create Room) 시 새 빌드 레벨로 정상 진입 및 저장/종료 오류 없음
