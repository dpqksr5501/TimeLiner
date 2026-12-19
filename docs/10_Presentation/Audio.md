# 환경음·발소리와 선박 음향

플레이어 Foley 알림과 적의 발 접촉 알림이 애니메이션 접촉 시점을 제공한다. Foley 서브시스템은 이벤트 유효성, 청취자 거리와 우선순위로 재생 대상을 고른다.

## 처리 흐름

해양 환경음은 오디오 디렉터에서, 함선과 누수 음향은 `WaterAndShip`의 음향 코드에서 추적한다.

## 확인할 사항

알림 발생, 프로필 준비, 청취자 위치, 이벤트 선별을 순서대로 확인한다. 사운드 에셋 연결과 실제 출력은 오디오가 활성화된 클라이언트에서 확인한다.

## 관련 파일

- [SWFoleySubsystem.cpp](../../Source/ClassFeature/Private/System/SWFoleySubsystem.cpp)
- [SWAnimNotify_FoleyEvent.cpp](../../Source/ClassFeature/Private/Animation/SWAnimNotify_FoleyEvent.cpp)
- [SWAnimNotify_EnemyFootContact.cpp](../../Source/Enemy/Private/Animation/SWAnimNotify_EnemyFootContact.cpp)
- [SWOceanAudioDirector.cpp](../../Source/ClassFeature/Private/Audio/SWOceanAudioDirector.cpp)
- [SWShipAudioSubsystem.cpp](../../Source/WaterAndShip/Private/Audio/SWShipAudioSubsystem.cpp)
- [SWShipLeakAudio.cpp](../../Source/WaterAndShip/Private/Audio/SWShipLeakAudio.cpp)

[전체 목차](../README.md) · [날씨와 시간 동기화](../05_World/Weather.md) · [모션 매칭과 상체 전투 오버레이](../01_Player/Animation.md)
