# 날씨와 시간 동기화

네트워크 날씨 액터는 서버 시간과 날씨 데이터를 사용하고 클라이언트는 `OnRep_PlaybackWindow`에서 복제된 재생 구간을 반영한다.

## 처리 흐름

`SW.Weather.Set`을 인자 없이 호출하면 사용 가능한 날씨 ID를 조회할 수 있다. 설정 입력은 시각 0–23, 분 0–59, 날씨 ID 순이다.

## 확인할 사항

`sw.Weather.Diagnostics`로 상태를 확인한다. 서버와 클라이언트의 시각 차이와 환경 음향 적용 여부를 따로 점검한다.

## 관련 파일

- [SWNetworkWeatherActor.cpp](../../Source/WaterAndShip/Private/SWNetworkWeatherActor.cpp)
- [SWOceanAudioDirector.cpp](../../Source/ClassFeature/Private/Audio/SWOceanAudioDirector.cpp)

[전체 목차](../README.md) · [환경음·발소리와 선박 음향](../10_Presentation/Audio.md)
