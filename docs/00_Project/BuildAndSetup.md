# 에디터와 서버 빌드

저장소 이름은 `TimeLiner`다. 프로젝트와 빌드 타깃에는 `ArtisticSW2026`을 쓰며 `EngineAssociation`은 5.8이다.

## 작업 순서

`Launcher` UE 5.8.4에서 작업을 저장하고 에디터를 닫는다. 다른 빌드가 끝나면 루트 `README`의 `UnrealBuildTool` 명령으로 `ArtisticSW2026Editor Win64 Development`를 빌드하고 종료 결과를 확인한다.

## 확인할 사항

전용 서버는 소스 빌드 UE 5.8.4에서 `Scripts/BuildServer.bat`을 사용한다. 서버 패키징 결과와 `Launcher` 에디터 복구 빌드 결과를 각각 확인한다.

## 관련 파일

- [README.md](../../README.md)
- [SERVER_BUILD.md](../../Scripts/SERVER_BUILD.md)
- [BuildServer.bat](../../Scripts/BuildServer.bat)
- [ArtisticSW2026.uproject](../../ArtisticSW2026.uproject)

[전체 목차](../README.md) · [Git과 LFS 점검](../00_Project/GitWorkflow.md) · [자동화와 플레이 검증](../11_Development/Testing.md)
