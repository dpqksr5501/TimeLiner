# 성능 측정과 비교

`Insights` 캡처 서브시스템은 캡처 시작·구간 표시·종료와 메타데이터 기록을 담당한다. 레벨 및 잔물결 측정에는 각각 별도 컨트롤러가 있다.

## 작업 순서

비교할 때 맵, 카메라, 적 수, 네트워크 인원과 품질 설정을 맞춘다. 서버의 적 처리 비용과 클라이언트의 렌더링 비용을 따로 측정한다.

## 확인할 사항

워밍업 이후 같은 구간을 비교하고 측정 조건과 결과는 작업자 로그에 남긴다. 과거 프로파일의 수치를 현재 성능 기준으로 사용하지 않는다.

## 관련 파일

- [SWInsightsCaptureSubsystem.cpp](../../Source/WaterAndShip/Private/Profiling/SWInsightsCaptureSubsystem.cpp)
- [SWLevelProfileController.cpp](../../Source/WaterAndShip/Private/Profiling/SWLevelProfileController.cpp)
- [SWRippleProfileController.cpp](../../Source/WaterAndShip/Private/Profiling/SWRippleProfileController.cpp)
- [EnemyNetworkProfileSubsystem.cpp](../../Source/Enemy/Private/Profiling/EnemyNetworkProfileSubsystem.cpp)

[전체 목차](../README.md) · [자동화와 플레이 검증](../11_Development/Testing.md) · [수면·항적·거품과 선실](../05_World/Ocean.md)
