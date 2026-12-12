# TimeLiner AI 및 문서 작업 규칙

`Antigravity`와 `Codex`의 공용 저장소 규칙이다. 개인 PC 경로와 로컬 메모는 Git에서 제외되는 `AGENTS.local.md` 또는 `Agent/`에 둔다.

## 1. 기존 프로젝트 규칙

- **엔진과 타깃** — 저장소 이름은 `TimeLiner`다. `.uproject`, 모듈, 빌드 타깃(`ArtisticSW2026Editor`, `ArtisticSW2026Server`)과 패키징 서버 실행 파일(`ArtisticSW2026Server.exe`)에는 `ArtisticSW2026` 이름을 유지한다. 기본 개발 엔진은 Launcher UE 5.8.4이며 `ArtisticSW2026.uproject`의 `EngineAssociation`은 `5.8`을 유지한다. [프로젝트 안내](README.md)
- **에디터 빌드** — 명령줄 빌드 전에 프로젝트를 저장하고 Unreal Editor를 닫는다. 진행 중인 Unreal 빌드는 정상 종료할 때까지 기다린다. 다른 빌드가 끝난 후 `UnrealBuildTool.exe ArtisticSW2026Editor Win64 Development "-Project=<uproject>" -WaitMutex`를 직접 실행하고 완료까지 기다린다. [명령줄 빌드 절차](README.md#시작하기)
- **서버 빌드와 패키징** — 전용 서버 패키징에는 소스 빌드 UE 5.8.4를 사용한다. `Scripts/BuildServer.bat`을 사용하고, 패키징 후 Launcher 에디터 복구 빌드 결과까지 확인한다. [서버 빌드 가이드](Scripts/SERVER_BUILD.md)
- **코드 포맷** — `*.{cpp,h,cs,inl}`는 `.editorconfig.txt`에 따라 UTF-8 BOM, CRLF, 줄 끝 공백 제거, 마지막 개행을 유지한다.
- **기존 시스템 계약** — 해당 영역을 수정하기 전에 최신 구현 가이드와 실제 코드를 확인한다. 과거 진단과 계획은 작성 시점의 기록으로 읽는다. [공용 문서 안내](docs/README.md), [상체 전투 오버레이 가이드](docs/01_Player/Animation.md)
- **사실 기반 보고** — 확인한 결과와 미확인 범위를 구분한다. 빌드, 에셋, PIE, 멀티플레이 결과는 각각 실제로 확인한 범위를 기록한다. 테스트 기대값을 임의로 완화하지 않는다.

## 2. 팀 공용 문서 관리

- **최신 구현** — [공용 목차](docs/README.md)에서 기능을 찾아 `docs/00_Project/`부터 `docs/11_Development/`까지 해당 주제의 기존 문서를 먼저 갱신한다. 여러 기능에 걸친 내용은 담당 문서 한 곳에 정리하고 다른 곳에서는 상대 링크로 연결한다.
- **작성 기준** — 현재 동작, 필요한 설정, 주요 구현 경로, 변경 시 점검할 사항을 짧게 적는다. 코드·설정·데이터·에셋과 대조하고 불일치하면 구현을 확인해 문서를 바로잡는다. 구현되지 않은 계획은 공용 문서에서 제외하고 코드 확인과 실행 검증을 구분한다.
- **추가와 이동** — 기존 문서에 포함하기 어려운 독립 기능만 새 문서로 만든다. 공용 문서를 추가하거나 이동하면 같은 변경에서 목차와 참조 링크를 갱신한다. Git에서 추적되는 경로와 대소문자를 확인하고 개인 PC의 산출물은 상대 링크 대신 로컬 경로로 표시한다.
- **작업자 기록** — 개인 기획·진단·구현 과정·일지는 `docs/contributors/<작업자>/` 아래 `plans/`, `impl/`, `logs/`와 개인 목차에서 관리한다. 기능이 확정되면 공용 문서에 최종 결과를 반영한다. 루트 `Planning/`이나 `Documentation/`에 신규 기획 문서를 만들지 않는다.
- **과거 기록** — [Legacy](docs/Legacy/README.md)는 이력 조사용이다. 과거 제안·수치·검증 결과를 현재 동작으로 간주하지 않는다. 일반 작업 기록을 추가하거나 원본을 임의로 변경하지 않는다.
- **자동화 경로** — `docs/validation/`, `docs/images/`, `docs/patches/`, `Planning/EnemyShip/Lvl_CY_Backup_Extraction/`은 문서 정리 중 이동하지 않는다. 경로 변경은 의존 도구와 입출력을 확인하는 별도 작업으로 진행한다.

### `wonkii` 작업자 문서

사용자가 경로를 별도로 지정하지 않으면 `wonkii`가 요청한 개인 기획, 계획, 구현 정리, 진단, 작업 로그는 `docs/contributors/wonkii/`에 작성한다.

| 경로 | 용도 | 파일 이름 |
| --- | --- | --- |
| [`README.md`](docs/contributors/wonkii/README.md) | 작업 현황과 문서 목차 | `README.md` |
| [`plans/`](docs/contributors/wonkii/plans/) | 기획, 설계, 구현 계획 | `<Topic>_YYYY-MM-DD.md` |
| [`impl/`](docs/contributors/wonkii/impl/) | 구현 요약, 에디터 설정, 진단, 핸드오프 | `<Topic>_YYYY-MM-DD.md` |
| [`logs/`](docs/contributors/wonkii/logs/) | 일자별 작업 로그, 트러블슈팅 | `YYYY-MM-DD_<Topic>.md` |

- 신규 문서 상단에 작성자(`wonkii`), 작성일 / 최종 갱신, 기준 브랜치 / 커밋, 상태, 관련 경로를 기록한다. 상태는 `초안`, `진행 중`, `완료`, `대체됨` 중에서 선택한다.
- 전용 경로에 문서를 추가하거나 상태를 변경하면 [전용 문서 목차](docs/contributors/wonkii/README.md)를 함께 갱신한다.

## 3. Git 및 Git LFS

- `.uasset`, `.umap` 등 지정된 파일은 `.gitattributes`의 Git LFS 추적 규칙을 유지한다. 로컬 `lfs.storage`, `filter.lfs.process`(`LfsDiffFilter`) 설정과 LFS 객체 저장소를 임의로 삭제하거나 덮어쓰지 않는다. [Git LFS 저장 경로와 점검 방법](docs/00_Project/GitWorkflow.md)
- `Saved/`, `Intermediate/`, `Binaries/`, `DerivedDataCache/`, `Report/`, `Packaged/`는 커밋에서 제외한다.
- 병행 작업에서 생긴 미추적 파일과 요청 범위 밖의 에셋 변경은 커밋에서 제외한다.
