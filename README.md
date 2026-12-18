# TimeLiner

TimeLiner는 Unreal Engine 5.8.4 기반의 Windows 게임 프로젝트입니다. 이동하는 선박 위의 캐릭터 이동, 멀티플레이와 선박 전투를 포함합니다. 이 저장소의 첫 커밋에는 ArtisticSW2026의 UE 5.8 작업본을 담았습니다.

## 시작하기

1. Git LFS, Unreal Engine 5.8.4 및 언리얼 C++용 Visual Studio 도구를 준비합니다.
2. 원격에서 받은 체크아웃이라면 저장소 루트에서 에셋을 내려받고 검증합니다.

   ```
   git lfs install --local
   git lfs pull
   git lfs fsck --objects --pointers HEAD
   ```

3. [ArtisticSW2026.uproject](ArtisticSW2026.uproject)를 엽니다. 이 저장소는 `TimeLiner`로 이관되었으나, 호환성을 위해 Unreal 프로젝트(`.uproject`), 모듈명, 빌드 타깃(`ArtisticSW2026Editor`, `ArtisticSW2026Server`), 패키징 서버 바이너리(`ArtisticSW2026Server.exe`)에는 기존 `ArtisticSW2026` 이름을 유지합니다.

Windows에서 에디터 타깃을 명령줄로 빌드할 때는 UnrealBuildTool을 직접 실행하고 완료까지 기다립니다. `$engineRoot`에는 설치한 Unreal Engine 경로를 지정합니다.

```powershell
$projectPath = (Resolve-Path -LiteralPath '.\ArtisticSW2026.uproject').Path
$ubtPath = Join-Path $engineRoot 'Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe'
& $ubtPath ArtisticSW2026Editor Win64 Development "-Project=$projectPath" -WaitMutex
```

## 문서 및 라이선스

- [프로젝트 문서](docs/README.md)
- [서버 빌드 및 패키징 가이드](Scripts/SERVER_BUILD.md)
- [Git LFS 저장 경로와 점검 방법](docs/00_Project/GitWorkflow.md)
- [라이선스 및 서드파티 고지](THIRD_PARTY_NOTICES.md)
