# Dedicated Server 조타 Network Physics 수정

- **작성자**: `wonkii`
- **작성일 / 최종 갱신**: `2026-12-12`
- **기준 브랜치 / 커밋**: `jwj-gamebuild` (`b7ce3597`)
- **상태**: `완료`
- **관련 경로**: [수정 계획](../plans/DedicatedServer_Helm_NetworkPhysics_Fix_Plan_2026-12-11.md), [선박 구현](../../../../Source/WaterAndShip/Private/Ship.cpp), [비동기 물리](../../../../Source/WaterAndShip/Private/ShipPhysicsAsync.cpp), [연결 종료 처리](../../../../Source/ClassFeature/Private/BasePlayerController.cpp), [자동화 테스트](../../../../Source/WaterAndShip/Private/Tests/ShipNetworkPhysicsInputTests.cpp)

## 원인과 변경

UE 5.8.4의 `UNetworkPhysicsComponent::BeginPlay()`는 입력·상태 콜백을 물리 스레드에 전달한다. 기존 `AShip`은 컴포넌트 BeginPlay가 끝난 뒤 콜백을 등록했다. 전용 서버의 원격 조종 경로에는 이 콜백이 필요해, 조타 RPC가 도착해도 선체에 추진력이 적용되지 않았다.

- `AShip`은 `Super::BeginPlay()` 전에 콜백과 입력·상태 이력을 등록한다. 원격 플레이어의 선체 물리는 Network Physics 이력의 스로틀·조타를 사용한다.
- 미탑승 상태로 전환하면 서버가 중립 입력을 기록한다. 연결이 종료되면 플레이어 컨트롤러가 공유 선박의 조타석을 해제하고, 엔진은 해당 접속의 캐릭터를 정리한다.
- 서버의 추진 억제는 실시간 물리 스텝에서 스로틀과 조타 토크를 차단한다. 런타임 물리 토글은 선체 콜백과 Network Physics 컴포넌트에 같은 Chaos 바디를 연결한다.

## 검증

| 항목 | 관측 결과 |
| --- | --- |
| UE 5.8.4 Editor 빌드 | `ArtisticSW2026Editor Win64 Development` 성공 |
| 선박 자동화 | 전용 조타 입력과 점유 상태 전환을 포함해 17개 성공 |
| `Lv_SampleBuild` Client PIE | 서버와 클라이언트 2개에서 `W` 전진, `W+A`·`W+D` 선회 확인. 서버는 4초 전진 구간에서 약 22.3m 이동했고 최고 수평 속도는 875cm/s였다. |
| Standalone 및 Listen Server | Standalone, 호스트, 게스트 각각 전진·선회 확인. 일반 적선 2척의 이동·선회 관측 |
| 닻·하차·접속 종료 | 닻 정착 후 `W+D`를 유지한 3초 동안 서버의 순수평 변위는 0.8cm, 선회 각도는 0.05°였다. 닻을 올리면 다시 가속했다. `W`를 누른 채 `F`로 하차하거나 접속을 종료하면 선박이 서버와 관전 클라이언트에 남았고, 약 9초 뒤 두 피어의 수평 속도는 1cm/s 미만이었다. |

PIE는 `UnrealEditor-Cmd.exe`의 `-NullRHI`로 실행했다. 선박 물리와 복제는 측정했고, 패키징된 전용 서버와 실제 배포 환경은 미검증이다.

- [Client PIE 계측](../../../../Saved/BuildOceanSetup/helm-network-physics-final.json)
- [Listen Server 계측](../../../../Saved/BuildOceanSetup/helm-listen-pie.json)
- [Standalone 계측](../../../../Saved/BuildOceanSetup/helm-standalone-pie.json)
- [자동화 로그](../../../../Saved/BuildOceanSetup/helm-ship-automation-final.log)
