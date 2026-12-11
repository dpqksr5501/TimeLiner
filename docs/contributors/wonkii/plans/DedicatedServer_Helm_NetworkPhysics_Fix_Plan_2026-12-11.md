# Dedicated Server 조타(Helm) Network Physics 추진력 미적용 원인 분석 및 해결 계획

- **작성자**: `wonkii`
- **작성일 / 최종 갱신**: `2026-12-11`
- **기준 브랜치 / 커밋**: `jwj-gamebuild` (`b7ce3597`)
- **상태**: `초안`
- **관련 경로**:
  - [`Source/WaterAndShip/Private/Ship.cpp`](../../../../Source/WaterAndShip/Private/Ship.cpp)
  - [`Source/WaterAndShip/Public/Ship.h`](../../../../Source/WaterAndShip/Public/Ship.h)
  - [`Source/WaterAndShip/Private/ShipPhysicsAsync.cpp`](../../../../Source/WaterAndShip/Private/ShipPhysicsAsync.cpp)
  - [`Source/WaterAndShip/Public/ShipPhysicsAsync.h`](../../../../Source/WaterAndShip/Public/ShipPhysicsAsync.h)
  - [`Source/WaterAndShip/Private/Tests/ShipNetworkPhysicsInputTests.cpp`](../../../../Source/WaterAndShip/Private/Tests/ShipNetworkPhysicsInputTests.cpp)
  - [`Saved/BuildOceanSetup/helm-dedicated-diagnostic.json`](../../../../Saved/BuildOceanSetup/helm-dedicated-diagnostic.json)
  - [`Saved/BuildOceanSetup/diagnose_helm.py`](../../../../Saved/BuildOceanSetup/diagnose_helm.py)
  - [전용 문서 목차](../README.md)

---

## 1. 증상 및 재현 근거

`Lv_SampleBuild`를 Client PIE(Dedicated Server 1 + Client 2)로 실행해 플레이어 함선(`BP_PlayerShip_Kelvin`) 조타석에 탑승한 뒤 `W`를 4초간 입력했을 때([`helm-dedicated-diagnostic.json`](../../../../Saved/BuildOceanSetup/helm-dedicated-diagnostic.json)):

| 피어 | `authority` | `local` | `controller` | `anchor` | `move` (`CurrentMoveInput`) | 수평 속도 (`Vx, Vy`) | 관찰 결과 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Dedicated Server (`UEDPIE_0`) | `true` | `false` | `BP_BasePlayerController_C_0` | `false` | `1.0` | `0.0, 0.0` cm/s (전 구간) | 수직 부력(`Vz`)만 동작, 전진 추진력 미적용 |
| 조종 클라이언트 (`UEDPIE_1`) | `false` | `true` | `BP_BasePlayerController_C_0` | `false` | `1.0` | 최대 `208.44, 0.0` cm/s | 로컬 예측으로 전진하다 서버 권위 위치로 반복 복귀 |
| 관전 클라이언트 (`UEDPIE_2`) | `false` | `false` | `null` | `false` | `0.0` | `0.0, 0.0` cm/s (전 구간) | 서버와 동일하게 제자리 부유 |

- Standalone 및 Host 로컬 제어 환경에서는 `AShip::IsLocallyControlled() == true`이므로 `AShip::Tick()`에서 `FAsyncInputShip`으로 `MovementInput`을 직접 주입해 배가 정상 전진한다.
- Dedicated Server에서 원격 플레이어가 조종할 때는 서버의 `IsLocallyControlled()`가 `false`이므로 `UNetworkPhysicsComponent` 입력 복제 경로에 의존하는데, 이 경로가 전혀 작동하지 않고 있다.

---

## 2. 근본 원인 분석 (UE 5.8.4 엔진 소스 기준 확인)

### 2.1 핵심 원인 (P0): `AShip::BeginPlay()` 호출 순서로 인해 Physics Thread의 `ImplementationInterface_Internal`이 영구 `nullptr`

UE 5.8.4 엔진 소스(`Engine/Source/Runtime/Engine/Private/Actor.cpp`, `NetworkPhysicsComponent.h`, `NetworkPhysicsComponent.cpp`)와 `AShip::BeginPlay()`를 대조한 결과, Network Physics 입력/상태 콜백 인터페이스(`FShipPhysicsAsync`)가 Physics Thread의 `FAsyncNetworkPhysicsComponent`에 **한 번도 마샬링되지 않는 라이프사이클 버그**가 확인됐다.

1. `AShip::BeginPlay()`([`Ship.cpp:545`](../../../../Source/WaterAndShip/Private/Ship.cpp#L545))는 먼저 `Super::BeginPlay()`를 호출한다.
2. `AActor::BeginPlay()`(`Actor.cpp:4819-4827`)는 등록된 모든 컴포넌트의 `BeginPlay()`를 실행하므로, 이 시점에 `UNetworkPhysicsComponent::BeginPlay()`(`NetworkPhysicsComponent.cpp:999-1005`)가 호출된다.
3. `UNetworkPhysicsComponent::BeginPlay()`는 `UpdateAsyncComponent(true)`(`NetworkPhysicsComponent.cpp:1004`)를 호출해 Game Thread의 `ImplementationInterface_Internal`을 `FAsyncNetworkPhysicsComponentInput`으로 마샬링한다. **하지만 이 시점에는 아직 `AShip::BeginPlay()`의 658~666줄이 실행되기 전이므로 `ImplementationInterface_Internal == nullptr`가 전송된다.**
4. 이후 `AShip::BeginPlay()`([`Ship.cpp:658-666`](../../../../Source/WaterAndShip/Private/Ship.cpp#L658-L666))에서 `ShipPhysicsAsync`를 생성하고 `NetworkPhysicsComponent->CreateDataHistory(ShipPhysicsAsync)`를 호출한다.
5. `UNetworkPhysicsComponent::CreateDataHistory()`(`NetworkPhysicsComponent.h:2819-2831`)는 GT 멤버 `ImplementationInterface_Internal = ShipPhysicsAsync`를 기록한 뒤 `CreateAsyncDataHistory()`를 호출한다.
6. **결정적 원인**: `UNetworkPhysicsComponent::CreateAsyncDataHistory()`(`NetworkPhysicsComponent.cpp:2272-2291`)는 `AsyncInput->InputHelper`와 `AsyncInput->StateHelper`만 마샬링하며, **`AsyncInput->ImplementationInterface_Internal`을 마샬링하지 않고 `UpdateAsyncComponent(true)`도 호출하지 않는다.**
7. 매 틱 실행되는 `UNetworkPhysicsComponent::TickComponent()`(`NetworkPhysicsComponent.cpp:1099`)는 `UpdateAsyncComponent(false)`만 호출한다. `AsyncInput->ImplementationInterface_Internal`은 `UpdateAsyncComponent(const bool bFullUpdate)`의 `if (bFullUpdate)` 분기(`NetworkPhysicsComponent.cpp:2240-2267`) 안에서만 설정되므로, 이후 **전 수명 동안 PT의 `FAsyncNetworkPhysicsComponent::ImplementationInterface_Internal`은 `nullptr`로 유지된다.** (`AShip`에는 `UNetworkPhysicsSettingsComponent`가 없으므로 지연 full-update 플래그 `bNeedsFullAsyncComponentUpdate`도 켜지지 않는다.)

```text
AShip::BeginPlay()
 ├─ [Line 545] Super::BeginPlay()
 │    └─ UNetworkPhysicsComponent::BeginPlay()
 │         └─ UpdateAsyncComponent(true)  ──▶ PT에 ImplementationInterface_Internal = nullptr 전달
 └─ [Line 665] NetworkPhysicsComponent->CreateDataHistory(ShipPhysicsAsync)
      ├─ GT ImplementationInterface_Internal = ShipPhysicsAsync
      └─ CreateAsyncDataHistory()         ──▶ InputHelper / StateHelper만 전달 (인터페이스 누락)
매 Tick:
 └─ UNetworkPhysicsComponent::TickComponent()
      └─ UpdateAsyncComponent(false)      ──▶ bFullUpdate=false라 인터페이스 영구 미전달
```

#### 이 버그로 인해 실제로 무력화되는 경로 전체

`FAsyncNetworkPhysicsComponent` 내부에서 `if (ImplementationInterface_Internal)` 조건이 전부 `false`가 되므로 아래 5개 콜백이 **서버와 모든 클라이언트에서 단 한 번도 실행되지 않는다**:

| 콜백 | 실행 위치 (UE 5.8 `NetworkPhysicsComponent.cpp`) | 영향 |
| --- | --- | --- |
| `BuildInput_Internal` | `OnPostProcessInputs_Internal` (`L3516-3520`) | 조종 클라이언트(`UEDPIE_1`)가 `InputHistory`에 `MovementInput=0, SteeringInput=0` 기본값만 기록해 서버로 전송 |
| `ValidateInput_Internal` | `ConsumeAsyncInput_Internal` (`L2608-2611`) | 서버 입력 검증 미실행 |
| `ApplyInput_Internal` | `OnPreProcessInputs_Internal` (`L3443-3446`) | 서버(`UEDPIE_0`) 및 관전 클라이언트(`UEDPIE_2`)가 수신 입력을 `MovementInput_Internal`에 반영하지 못함 → **서버 추진력 0** |
| `BuildState_Internal` | `OnPostSolve_Internal` (`L3692-3696`) | 서버가 `FNetStatePhysicsShip`에 실제 `X/R/V/W`를 기록하지 못함 |
| `ApplyState_Internal` | `OnPreProcessInputs_Internal` (`L3231-3234`) | 클라이언트가 커스텀 상태 롤백 적용 불가 |

> 조종 화면에서 배가 앞으로 나가려다 제자리로 돌아온 이유는 `AShip` 생성자의 `SetReplicateMovement(true)`([`Ship.cpp:508`](../../../../Source/WaterAndShip/Private/Ship.cpp#L508)) + Chaos `EPhysicsReplicationMode::Resimulation`의 루트 리지드바디 기본 복제가 서버의 `X ≈ 0` 위치를 강제 복원하기 때문이다.

---

### 2.2 2차 구조 결함 (P1): P0 수정 직후 드러나는 후속 문제 3건

P0(`ImplementationInterface_Internal` 미전달)만 수정하면 조종 입력이 서버에 정상 도달하기 시작하지만, 그 직후 아래 3가지 결함이 연쇄적으로 드러난다. 이번 수정에 함께 포함해야 안전하다.

#### (A) 하차(`Disembark` / `UnPossessed`) 또는 연결 끊김 시 서버 무한 입력 외삽(폭주) 위험
- 현재 `AShip::UnPossessed()`([`Ship.cpp:1383-1407`](../../../../Source/WaterAndShip/Private/Ship.cpp#L1383-L1407))는 `CurrentMoveInput = 0; CurrentTurnInput = 0;`을 설정하고 `NetworkPhysicsComponent->SetIsRelayingLocalInputs(false)`를 호출한 뒤 `Controller = nullptr`로 만든다.
- 플레이어가 `W`를 누른 채 하차(`F`)하거나 접속이 끊기면, 서버는 `Controller == nullptr`가 되어 `IsLocallyControlled() == false`가 된다.
- 이때 `AShip::Tick()`([`Ship.cpp:989`](../../../../Source/WaterAndShip/Private/Ship.cpp#L989))은 `if (IsLocallyControlled())`에 걸려 `0.0f`를 PT에 넘기지 못하고, UE 5.8 `FAsyncNetworkPhysicsComponent::OnPreProcessInputs_Internal`(`L3251, L3336`)은 `bApplyServerInput = bIsServer && !IsLocallyControlled() == true`와 기본값 `bAllowInputExtrapolation = true` 때문에 **마지막 수신 입력(`MovementInput = 1.0f`)을 무한 외삽**한다.
- 결과적으로 조타수가 내린 뒤에도 배가 계속 전속력으로 폭주한다.

#### (B) 서버 측 `IsPropulsionSuppressed()`가 원격 플레이어 입력에 적용되지 않음
- [`Ship.cpp:993-995`](../../../../Source/WaterAndShip/Private/Ship.cpp#L993-L995)에서 `IsPropulsionSuppressed()`는 `if (IsLocallyControlled())` 블록 안에서만 적용된다.
- Dedicated Server에서 원격 플레이어가 조종할 때 `ApplyInput_Internal`로 들어온 `MovementInput_Internal` / `SteeringInput_Internal`을 서버 측 추진 억제 상태(`PropulsionSuppressionSources`, 침몰/충돌 정지/스킬 억제 등)가 덮어쓰지 못한다. (`bAnchorDropped_Internal`만 PT에서 강제 0 처리되고 있음 — [`ShipPhysicsAsync.cpp:471-474`](../../../../Source/WaterAndShip/Private/ShipPhysicsAsync.cpp#L471-L474).)

#### (C) `SetShipRuntimePhysicsEnabled(false -> true)` 전환 시 `NetworkPhysicsComponent`의 `PhysicsObject` 미재바인딩
- [`Ship.cpp:1215-1232`](../../../../Source/WaterAndShip/Private/Ship.cpp#L1215-L1232)에서 물리 비활성화 시 Chaos가 physics object를 해제하면 `FAsyncNetworkPhysicsComponent::OnPhysicsObjectUnregistered_Internal`(`NetworkPhysicsComponent.cpp:2419-2426`)이 내부 `PhysicsObject`를 `nullptr`로 비우고 rewind history 등록을 해제한다.
- 다시 `SetShipRuntimePhysicsEnabled(true)`를 호출할 때 `ShipPhysicsAsync->SetPhysicsObject(...)`만 복구하고 `NetworkPhysicsComponent->SetPhysicsObject(...)`를 호출하지 않아, 룸 복원 등 런타임 물리 재활성화 이후 Network Physics 바인딩이 끊어질 수 있다.

---

### 2.3 `if (IsLocallyControlled() || HasAuthority())` 단순 우회를 채택하지 않는 이유

서버에서 `ServerMove_Implementation()`이 갱신한 `CurrentMoveInput`을 `AShip::Tick()`에서 `if (IsLocallyControlled() || HasAuthority())`로 바로 `AsyncInput`에 밀어 넣는 임시 우회는 **채택하지 않는다**:

1. `FAsyncNetworkPhysicsComponent::ImplementationInterface_Internal == nullptr` 상태가 그대로 방치되어 `BuildInput / ValidateInput / ApplyInput / BuildState / ApplyState` 폐루프 전체가 죽은 채 남는다.
2. `ServerMove`는 `ServerFrame` 동기화가 없는 일반 GT RPC이므로, 지연 환경에서 클라이언트 예측 프레임과 서버 적용 프레임이 어긋나 롤백·러버밴딩이 반복된다.
3. 관전 클라이언트(`SimulatedProxy`)가 `ReplicatedRemoteInputCollection`을 통한 입력 복제를 받지 못해 예측 품질이 저하된다.

> 단, 기존 `ServerMove` / `ServerTurn` RPC와 GT `CurrentMoveInput` / `CurrentTurnInput`은 HUD, AI 안전 계층, 기존 진단 스크립트(`diagnose_helm.py`)의 `GetCurrentMoveInput()`과 연동되므로 이번 작업에서 제거하지 않고 그대로 유지한다.

---

## 3. 해결 설계 및 수정 계획

### 3.1 단계별 변경 범위

| 단계 | 대상 파일 | 변경 내용 |
| --- | --- | --- |
| **1 (P0 핵심)** | [`Source/WaterAndShip/Private/Ship.cpp`](../../../../Source/WaterAndShip/Private/Ship.cpp)<br>[`Source/WaterAndShip/Public/Ship.h`](../../../../Source/WaterAndShip/Public/Ship.h) | `ShipPhysicsAsync` 생성 및 `NetworkPhysicsComponent->CreateDataHistory(ShipPhysicsAsync)` 등록 로직을 헬퍼(예: `InitializeShipNetworkPhysics()`)로 분리하고, **`AShip::BeginPlay()`에서 `Super::BeginPlay()` 호출 직전에 실행**한다. |
| **2 (P1 하차 폭주 방지)** | [`Source/WaterAndShip/Private/Ship.cpp`](../../../../Source/WaterAndShip/Private/Ship.cpp) | 서버 권한(`HasAuthority()`)에서 원격 플레이어가 조종 중이 아닐 때(`!GetController()`, 즉 미탑승/하차/연결 해제 상태) 서버가 로컬 입력 릴레이 주체가 되도록 제어 상태를 동기화한다. |
| **3 (P1 서버 추진 억제 동기화)** | [`Source/WaterAndShip/Public/ShipPhysicsAsync.h`](../../../../Source/WaterAndShip/Public/ShipPhysicsAsync.h)<br>[`Source/WaterAndShip/Private/ShipPhysicsAsync.cpp`](../../../../Source/WaterAndShip/Private/ShipPhysicsAsync.cpp)<br>[`Source/WaterAndShip/Private/Ship.cpp`](../../../../Source/WaterAndShip/Private/Ship.cpp) | `FAsyncInputShip`에 서버 권위 추진 억제 플래그(`bSuppressPropulsion` + 기존 `HasAuthority()` 가드 활용)를 추가해, 원격 조종 중에도 서버 측 `IsPropulsionSuppressed()`가 PT 추진력/회전 토크를 확실히 차단하도록 한다. |
| **4 (P1 런타임 물리 토글 보호)** | [`Source/WaterAndShip/Private/Ship.cpp`](../../../../Source/WaterAndShip/Private/Ship.cpp) | `AShip::SetShipRuntimePhysicsEnabled()`에서 `ShipPhysicsAsync->SetPhysicsObject(...)`와 함께 `NetworkPhysicsComponent->SetPhysicsObject(...)`도 동기화한다. |
| **5 (검증 테스트 추가)** | [`Source/WaterAndShip/Private/Tests/ShipNetworkPhysicsInputTests.cpp`](../../../../Source/WaterAndShip/Private/Tests/ShipNetworkPhysicsInputTests.cpp) | Network Physics 초기화 순서/바인딩 및 서버 추진 억제·미탑승 정지 동작을 검증하는 자동화 테스트를 추가한다. |

---

### 3.2 세부 구현 명세

#### 1단계: `AShip::BeginPlay()`에서 `Super::BeginPlay()` 이전 `CreateDataHistory` 등록 (P0)

- `UNetworkPhysicsComponent`는 생성자에서 `bWantsInitializeComponent = true`를 설정하므로 `AShip::BeginPlay()` 진입 시점에 이미 `InitializeComponent()` → `InitializePhysicsReplication()`이 완료되어 `NetworkPhysicsComponent_Internal`이 생성된 상태다.
- 따라서 `AShip::BeginPlay()` 맨 앞에서 `Super::BeginPlay()` 호출 전에 아래를 수행한다:
  1. `UPhysicsSettings::Get()->PhysicsPrediction.bEnablePhysicsPrediction && NetworkPhysicsComponent` 확인.
  2. `Solver->CreateAndRegisterSimCallbackObject_External<FShipPhysicsAsync>()`로 `ShipPhysicsAsync` 생성.
  3. `BuoyancyRoot`가 유효하면 `ShipPhysicsAsync->SetPhysicsObject(...)` 및 `NetworkPhysicsComponent->SetPhysicsObject(...)` 호출.
  4. `ensureMsgf(!NetworkPhysicsComponent->HasBegunPlay(), ...)`로 엔진 `BeginPlay()` 이전 등록 계약을 보장.
  5. `NetworkPhysicsComponent->CreateDataHistory(ShipPhysicsAsync);`
  6. `NetworkPhysicsComponent->SetCompareStateToTriggerRewind(true, true);`
  7. 직후 호출되는 `Super::BeginPlay()` → `AActor::BeginPlay()` → `UNetworkPhysicsComponent::BeginPlay()` → `UpdateAsyncComponent(true)`가 `AsyncInput->ImplementationInterface_Internal = ShipPhysicsAsync`를 PT로 마샬링한다.
- 기존 `AShip::BeginPlay()` 중반부(`Ship.cpp:643-686`)의 중복 등록 블록은 제거한다.

#### 2단계: 서버 미탑승(Unpossessed) 상태의 입력 릴레이 및 0 입력 주입 (P1)

서버와 클라이언트의 `NetworkPhysicsComponent->SetIsRelayingLocalInputs(...)` 및 `AShip::Tick()` 입력 마샬링 정책을 아래 표로 일원화한다:

| 실행 피어 / 제어 상태 | `HasAuthority()` | `GetController()` | `IsLocallyControlled()` | `SetIsRelayingLocalInputs` | `AShip::Tick()`에서 `AsyncInput` 직접 주입 |
| --- | --- | --- | --- | --- | --- |
| Dedicated Server — 원격 플레이어 조종 | `true` | 원격 `APlayerController` | `false` | **`false`** | **안 함** (`ApplyInput_Internal` 수신값 사용) |
| Dedicated Server — 미탑승/하차/접속종료 | `true` | `nullptr` | `false` | **`true`** | **`0.0f / 0.0f` 주입** (`bHasLocalController = true`) |
| Dedicated Server / Listen Server — AI 조종 | `true` | `AAIController` | `true` | `false` (Controller가 로컬) | `CurrentMoveInput / CurrentTurnInput` 주입 |
| Listen Server — 호스트 플레이어 조종 | `true` | 로컬 `APlayerController` | `true` | `false` (Controller가 로컬) | `CurrentMoveInput / CurrentTurnInput` 주입 |
| Client — 조종 클라이언트 (Autonomous Proxy) | `false` | 로컬 `APlayerController` | `true` | `true` (`OnRep_Controller`) | `CurrentMoveInput / CurrentTurnInput` 주입 |
| Client — 관전 클라이언트 (Simulated Proxy) | `false` | `nullptr` | `false` | `false` (`OnRep_Controller`) | **안 함** (`ReplicatedRemoteInputCollection` 사용) |

- 헬퍼 함수 `AShip::SyncNetworkPhysicsLocalRelay()`를 도입해 `BeginPlay()`(등록 직후), `PossessedBy()`, `UnPossessed()`, `OnRep_Controller()`에서 일관되게 호출한다:
  - `HasAuthority()`일 때: `bRelay = (GetController() == nullptr);`
  - `!HasAuthority()`일 때: `bRelay = IsLocallyControlled();`
- `AShip::Tick()`([`Ship.cpp:989-998`](../../../../Source/WaterAndShip/Private/Ship.cpp#L989-L998)):
  ```cpp
  const bool bUseAuthoritativeIdleZero = HasAuthority() && GetController() == nullptr;
  if (IsLocallyControlled() || bUseAuthoritativeIdleZero)
  {
      if (FAsyncInputShip* AsyncInput = ShipPhysicsAsync->GetProducerInputData_External())
      {
          const bool bSuppressPropulsion = IsPropulsionSuppressed() || bUseAuthoritativeIdleZero;
          AsyncInput->MovementInput = bSuppressPropulsion ? 0.0f : CurrentMoveInput;
          AsyncInput->SteeringInput = bSuppressPropulsion ? 0.0f : CurrentTurnInput;
          AsyncInput->bHasLocalController = true;
      }
  }
  ```
- 동작 효과:
  - 원격 플레이어가 하차하거나 연결이 끊겨 `Controller == nullptr`가 되면 즉시 서버가 `bIsRelayingLocalInputs = true` + `MovementInput = 0, SteeringInput = 0`을 기록한다.
  - 서버 `FAsyncNetworkPhysicsComponent`는 `bApplyServerInput = false`, `bShouldCacheInputHistory = true`로 전환되어 외삽을 중단하고, `ReplicatedRemoteInputCollection`을 통해 관전 클라이언트에도 `0` 입력을 전파한다.
  - 다시 원격 플레이어가 탑승(`PossessedBy(RemotePC)`)하면 `bIsRelayingLocalInputs = false`로 전환되어 즉시 원격 클라이언트의 `ServerReceiveInputCollection`을 소비한다.

#### 3단계: 서버 권위 추진 억제(`IsPropulsionSuppressed`) PT 반영 (P1)

- `FAsyncInputShip`([`ShipPhysicsAsync.h`](../../../../Source/WaterAndShip/Public/ShipPhysicsAsync.h)):
  - `bool bSuppressPropulsion = false;` 추가 (`Reset()`에서도 `false`로 초기화).
- `AShip::Tick()`([`Ship.cpp:1133-1182`](../../../../Source/WaterAndShip/Private/Ship.cpp#L1133-L1182)):
  - `AsyncInput->bSuppressPropulsion = IsPropulsionSuppressed();` 전달.
- `FShipPhysicsAsync`([`ShipPhysicsAsync.h`](../../../../Source/WaterAndShip/Public/ShipPhysicsAsync.h), [`ShipPhysicsAsync.cpp`](../../../../Source/WaterAndShip/Private/ShipPhysicsAsync.cpp)):
  - 멤버 `bool bPropulsionSuppressed_Internal = false;` 추가.
  - `ProcessInputs_Internal()`에서 `if (AsyncInput->bApplyAuthoritativeAISafety || AsyncInput->bHasLocalController)`(서버 권위 또는 로컬 제어) 분기에 `bPropulsionSuppressed_Internal = AsyncInput->bSuppressPropulsion;` 갱신.
  - 추진력/회전 토크 적용 조건([`ShipPhysicsAsync.cpp:504`](../../../../Source/WaterAndShip/Private/ShipPhysicsAsync.cpp#L504))을 `!bAnchorDropped_Internal && !bPropulsionSuppressed_Internal && ...`로 보강하고, 억제 시 `MovementInput_Internal = 0.0f; SteeringInput_Internal = 0.0f;` 처리.

#### 4단계: `SetShipRuntimePhysicsEnabled()`의 `NetworkPhysicsComponent` 동기화 (P1)

- [`Ship.cpp:1215-1232`](../../../../Source/WaterAndShip/Private/Ship.cpp#L1215-L1232)에서 `bEnabled == false`일 때 `NetworkPhysicsComponent->SetPhysicsObject(nullptr)`, `bEnabled == true`일 때 `NetworkPhysicsComponent->SetPhysicsObject(BuoyancyRoot->GetPhysicsObjectByName(NAME_None))` 호출을 추가한다.

---

## 4. 빌드 및 검증 절차

### 4.1 코드 포맷 및 에디터 빌드

1. 수정하는 `*.{cpp,h}` 파일은 `.editorconfig.txt` 규칙(`UTF-8 with BOM`, `CRLF`, 줄 끝 공백 제거, 마지막 개행)을 유지한다.
2. 실행 중인 Unreal Editor를 저장·종료한 뒤 명령줄에서 Launcher UE 5.8.4로 에디터 타깃을 빌드한다:
   ```powershell
   & "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe" `
     ArtisticSW2026Editor Win64 Development `
     "-Project=c:\Users\wonkii\Documents\GitHub\TimeLiner\ArtisticSW2026.uproject" `
     -WaitMutex
   ```
3. 전용 서버 패키징이 필요한 경우 [`Scripts/SERVER_BUILD.md`](../../../../Scripts/SERVER_BUILD.md)에 따라 `Scripts/BuildServer.bat` 실행 및 Launcher 에디터 복구 빌드까지 확인한다.

### 4.2 자동화 테스트 및 PIE 검증 매트릭스

| 검증 항목 | 실행 방법 | 통과 기준 |
| --- | --- | --- |
| **1. C++ 자동화 테스트** | `ArtisticSW.Ship.*` 실행 (`ShipNetworkPhysicsInputTests.cpp`) | 기존 부력/직렬화/닻 테스트 통과 + 신규 초기화·추진억제·미탑승 정지 테스트 통과 |
| **2. Dedicated Server PIE 전진 (`W` 4초)** | `Lv_SampleBuild` Client PIE + [`diagnose_helm.py`](../../../../Saved/BuildOceanSetup/diagnose_helm.py) 재실행 | `UEDPIE_0`(서버), `UEDPIE_1`(조종), `UEDPIE_2`(관전) 모두 수평 속도 > 0, 전방 변위 지속 증가, 조종 클라이언트 원점 복귀(러버밴딩) 소멸 |
| **3. Dedicated Server PIE 선회 (`A`/`D`)** | Client PIE에서 조타석 탑승 후 `W+A` / `W+D` 입력 | 서버·조종·관전 클라이언트 모두 동일 방향으로 Yaw 회전 및 동기화 |
| **4. 하차(`F`) / 연결 해제 폭주 회귀** | Client PIE에서 `W` 유지 중 `F` 하차 | 하차 직후 서버와 관전 클라이언트의 `MovementInput_Internal`이 `0`으로 떨어지고 선체가 감속 정지 |
| **5. 닻 내림 / 추진 억제 회귀** | 닻 내린 상태에서 `W`/`A`/`D` 입력 | 서버 및 클라이언트 모두 수평 추진력 0 유지 |
| **6. Standalone & Listen Server & AI 배 회귀** | Standalone, Listen Server(Host/Guest 각각 조타), 적 AI 배 교전 | Host/Guest 조타 정상, 적 AI 배 이동·선회 정상 |

---

## 5. 현재 확인 사실과 미확인 범위

- **확인 완료**:
  - [`helm-dedicated-diagnostic.json`](../../../../Saved/BuildOceanSetup/helm-dedicated-diagnostic.json) 계측 데이터와 [`diagnose_helm.py`](../../../../Saved/BuildOceanSetup/diagnose_helm.py) 재현 스크립트.
  - [`Ship.cpp`](../../../../Source/WaterAndShip/Private/Ship.cpp), [`Ship.h`](../../../../Source/WaterAndShip/Public/Ship.h), [`ShipPhysicsAsync.cpp`](../../../../Source/WaterAndShip/Private/ShipPhysicsAsync.cpp), [`ShipPhysicsAsync.h`](../../../../Source/WaterAndShip/Public/ShipPhysicsAsync.h)의 현재 구현.
  - UE 5.8.4 엔진 소스(`Actor.cpp:4808-4833`, `NetworkPhysicsComponent.h:2819-2831`, `NetworkPhysicsComponent.cpp:999-1005, 1095-1112, 2225-2291, 3231-3524, 3692-3696`)의 실제 호출 순서와 `ImplementationInterface_Internal` 미마샬링 경로.
- **미확인 (구현 후 검증 필요)**:
  - 위 계획은 아직 `Source/`에 반영하지 않았으며, 빌드·자동화 테스트·Dedicated Server PIE 재계측 결과는 코드 반영 후 별도 `impl/` 또는 `logs/` 문서로 기록한다.
