# `wonkii` 전용 문서 분리 및 AI 규칙(`AGENTS.md`) 적용 계획

- **작성자**: `wonkii`
- **작성일 / 최종 갱신**: `2026-12-11`
- **기준 브랜치 / 커밋**: `main` (`b7ce3597`)
- **상태**: `완료`
- **관련 경로**: [`AGENTS.md`](../../../../AGENTS.md), [`.gitignore`](../../../../.gitignore), [전용 문서 목차](../README.md)
- **대상 AI 도구**: `Antigravity`, `Codex`
- **변경 범위**: 문서 및 AI 규칙 파일 구성 전용 (**`Source/` 코드 및 `Content/` 에셋 변경 없음**)

---

## 1. 목적 및 범위

### 목적
- `TimeLiner` 저장소에서 기존에 유지되고 있던 프로젝트·엔진·Git LFS·문서 규칙을 최우선으로 계승한다.
- `wonkii`의 신규 문서 작업을 `docs/contributors/wonkii/` 아래로 분리 관리하여 기존 공용 문서 및 다른 작업과의 혼선·충돌을 방지한다.
- `Antigravity`와 `Codex`가 동일한 루트 `AGENTS.md`를 참조해 일관된 경로와 형식으로 문서를 작성·갱신하도록 한다.

### 제외 범위 (Non-Goals)
- **다른 기여자 영역 미생성**: 다른 작업자의 전용 폴더, 식별자 매핑, 규칙 강제는 이번 계획에서 제외한다.
- **코드·에셋 변경 없음**: `Source/`, `Content/`, `Config/`, `Shaders/`, `Scripts/` 등 코드·에셋·설정은 일절 수정하지 않는다.
- **검증 단계 및 검증 스크린샷 제외**: `validation/` 하위 폴더, 검증 스크린샷 관리, `.gitattributes`의 PNG LFS 규칙 추가, 별도 검증 실행 단계는 포함하지 않는다.
- **미사용 AI 도구 파일 제외**: `CLAUDE.md`, `.cursorrules` 등은 생성하지 않고, `Antigravity`와 `Codex`가 공통으로 사용하는 루트 `AGENTS.md`만 관리한다.

---

## 2. 계승할 기존 저장소 규칙 (최우선 유지)

현재 저장소 문서와 설정에서 유지되고 있는 아래 규칙을 그대로 승계한다.

1. **프로젝트·엔진 호환성** (`README.md`, `ArtisticSW2026.uproject`):
   - 저장소 이름은 `TimeLiner`이지만 Unreal 프로젝트, 모듈, 빌드 타깃(`ArtisticSW2026Editor`, `ArtisticSW2026Server`, `ArtisticSW2026Server.exe`) 명칭은 `ArtisticSW2026`을 유지한다.
   - 개발 대상 엔진은 **Launcher UE 5.8.4**(`EngineAssociation: "5.8"`)이며, 전용 서버 패키징은 소스 빌드 UE 5.8.4를 사용한다.
2. **빌드·서버 패키징 절차** (`README.md`, `Scripts/SERVER_BUILD.md`):
   - 명령줄 에디터 빌드 전 실행 중인 Unreal Editor 및 빌드 프로세스를 종료하고, `UnrealBuildTool.exe`를 `-WaitMutex`로 직접 실행해 완료까지 대기한다. 진행 중인 언리얼 빌드를 강제 종료하지 않는다.
   - 서버 패키징/컴파일은 `Scripts/BuildServer.bat` 절차를 따르며, 패키징 후 Launcher 에디터 복구 빌드 완료 여부를 확인한다.
3. **코드 포맷** (`.editorconfig.txt`):
   - `*.{cpp,h,cs,inl}` 파일은 `UTF-8 with BOM`, `CRLF`, 줄 끝 공백 제거, 마지막 개행 포함을 유지한다.
4. **Git LFS 및 로컬 산출물 보호** (`.gitattributes`, `.gitignore`, `docs/Git_LFS_Disk_Recovery.md`):
   - `.uasset`, `.umap` 및 지정된 바이너리는 Git LFS 추적을 유지한다.
   - 로컬 `lfs.storage` 및 `filter.lfs.process`(`LfsDiffFilter`) 설정과 LFS 객체 저장소를 임의로 삭제·초기화하지 않는다.
   - `Saved/`, `Intermediate/`, `Binaries/`, `DerivedDataCache/`, `Report/`, `Packaged/`는 커밋하지 않으며, 병행 작업으로 생긴 무관한 미추적 파일·에셋 변경을 커밋에 섞지 않는다.
5. **기존 문서 자산 및 사실 기반 기록 원칙** (`docs/README.md`, `Planning/Animation/UpperBody_Combat_Overlay_AI_Guide.md` 등):
   - 기존 `docs/`, `Planning/`, `Documentation/` 문서는 그대로 보존하고 임의로 이동·삭제하지 않는다(기존 상대 링크 보호).
   - 과거 진단·계획 문서를 현재 구현 동작으로 단정하지 않고 실제 코드와 최신 구현 문서를 우선 확인한다.
   - 빌드·테스트·구현 결과 보고 시 확인한 사실과 확인하지 않은 범위를 명확히 구분하며, 테스트 기대값을 임의로 완화하지 않는다.

---

## 3. `wonkii` 전용 문서 디렉터리 구조

기존 `docs/`, `Planning/`, `Documentation/`은 공용·기존 자산으로 유지하고, `wonkii`의 신규 문서는 아래 구조로 통합 관리한다.

```text
docs/
├── README.md                          # 기존 공용 문서 안내 (유지)
├── <기존 공용 문서 및 하위 폴더>         # 기존 자산 그대로 보존
└── contributors/
    └── wonkii/                        # wonkii 전용 문서 루트
        ├── README.md                  # wonkii 작업 현황 대시보드 & 문서 목차
        ├── plans/                     # 기획·설계·구현 계획서
        ├── impl/                      # 구현 요약·에디터 설정·진단·핸드오프
        └── logs/                      # 일자별 작업 로그·트러블슈팅
```

### 파일 명명 규칙
- `plans/`, `impl/`: `<Topic>_YYYY-MM-DD.md` (기존 `docs/`·`Planning/` 관례 계승)
- `logs/`: `YYYY-MM-DD_<Topic>.md` (일자순 정렬 용이)

### 문서 상단 공통 메타데이터 형식
모든 신규 문서는 상단에 아래 정보를 기록한다.

```markdown
- **작성자**: `wonkii`
- **작성일 / 최종 갱신**: `YYYY-MM-DD`
- **기준 브랜치 / 커밋**: `<branch>` (`<short-hash>`)
- **상태**: `초안` | `진행 중` | `완료` | `대체됨`
- **관련 경로**: `<Source/..., Content/...>`
```

---

## 4. Antigravity & Codex 공용 규칙 구성 (`AGENTS.md`)

- `Antigravity`와 `Codex` 모두 저장소 루트의 `AGENTS.md`를 프로젝트 규칙으로 읽으므로 루트 `AGENTS.md`를 단일 규칙 파일로 사용한다.
- 기존 `.gitignore`에는 `AGENTS.md`와 `Agent`가 제외되어 있으므로, 규칙 반영 시 다음 중 하나로 정리한다:
  - **기본안**: `.gitignore`에서 `AGENTS.md` 제외를 해제해 저장소에서 버전 관리하고, 개인 PC 경로·로컬 메모는 `.gitignore`에 추가할 `AGENTS.local.md` 또는 기존 `Agent/`에 분리한다.
  - **대안 (로컬 전용 유지 시)**: `.gitignore`의 `AGENTS.md` 제외를 유지하고 `wonkii` 로컬 작업 트리에만 `AGENTS.md`를 배치한다.

### 적용 예정 `AGENTS.md` 초안

````markdown
# TimeLiner AI 및 문서 작업 규칙 (AGENTS.md)

이 파일은 `TimeLiner`(Unreal Engine 5.8.4) 저장소에서 `Antigravity`와 `Codex`가 공통으로 따르는 작업 규칙이다.
개인 PC 경로 및 로컬 메모는 Git 제외 파일인 `AGENTS.local.md` 또는 `Agent/`에 둔다.

## 1. 기존 프로젝트 규칙 우선 유지

- **엔진·타깃 호환성**: 저장소명은 `TimeLiner`이지만 `.uproject`, 모듈, 빌드 타깃(`ArtisticSW2026Editor`, `ArtisticSW2026Server`, `ArtisticSW2026Server.exe`)은 `ArtisticSW2026` 명칭을 유지한다. 기본 개발 엔진은 Launcher UE 5.8.4다.
- **빌드·서버 패키징**:
  - 명령줄 에디터 빌드 전 실행 중인 Unreal Editor와 빌드 프로세스를 종료하고, `UnrealBuildTool.exe ArtisticSW2026Editor Win64 Development "-Project=<uproject>" -WaitMutex`를 완료까지 대기한다. 진행 중인 빌드를 강제 종료하지 않는다.
  - 서버 패키징/컴파일은 `Scripts/BuildServer.bat` 및 `Scripts/SERVER_BUILD.md` 절차를 따른다.
- **코드 포맷**: `*.{cpp,h,cs,inl}`는 `.editorconfig.txt` 기준(`UTF-8 with BOM`, `CRLF`, 끝 공백 제거, 마지막 개행)을 유지한다.
- **기존 도메인 가이드 존중**: 애니메이션 등 기존 AI/구현 가이드(`Planning/Animation/UpperBody_Combat_Overlay_AI_Guide.md` 등)가 있는 영역은 수정 전 해당 문서의 계약을 먼저 확인한다.
- **사실 기반 보고**: 확인한 동작과 미확인 범위를 구분해 기록한다. 빌드 성공을 에셋/PIE/멀티플레이 검증으로 과장하지 않고, 테스트 기대값을 임의로 완화하지 않는다.

## 2. `wonkii` 문서 저장 경로 규칙

- **전용 경로**: 사용자가 별도 경로를 지정하지 않는 한, `wonkii`가 요청한 모든 신규 문서(기획·계획·구현 정리·진단·작업 로그)는 `docs/contributors/wonkii/` 아래에 저장한다.
  - `docs/contributors/wonkii/README.md`: 작업 현황 대시보드 및 문서 목차
  - `docs/contributors/wonkii/plans/`: 기획·설계·구현 계획서 (`<Topic>_YYYY-MM-DD.md`)
  - `docs/contributors/wonkii/impl/`: 구현 요약·에디터 설정·진단·핸드오프 (`<Topic>_YYYY-MM-DD.md`)
  - `docs/contributors/wonkii/logs/`: 일자별 작업 로그·트러블슈팅 (`YYYY-MM-DD_<Topic>.md`)
- **인덱스 동기화**: `docs/contributors/wonkii/`에 문서를 추가하거나 상태를 변경하면 `docs/contributors/wonkii/README.md` 목록을 함께 갱신한다.
- **기존 공용 문서 보존**: 기존 `docs/`, `Planning/`, `Documentation/` 문서는 임의로 이동·삭제하지 않는다. 공용 빌드 절차나 기존 시스템 계약이 실제로 변경된 경우에만 최소 범위로 수정하며, 일반 개별 작업 기록을 위해 공용 `docs/README.md`를 매번 편집하지 않는다.
- **필수 헤더**: 신규 문서 상단에 작성자(`wonkii`), 작성일/갱신일, 기준 브랜치/커밋, 상태, 관련 경로를 기재한다.

## 3. Git 및 Git LFS 안전 규칙

- `Saved/`, `Intermediate/`, `Binaries/`, `DerivedDataCache/`, `Report/`, `Packaged/`는 커밋하지 않는다.
- `.uasset`, `.umap` 등 LFS 추적 파일은 `.gitattributes`를 따르며, 로컬 `lfs.storage` 및 `filter.lfs.process`(`LfsDiffFilter`) 설정과 객체 저장소를 임의로 삭제·덮어쓰지 않는다(`docs/Git_LFS_Disk_Recovery.md` 참고).
- 요청 범위 밖의 미추적 파일이나 무관한 에셋 수정은 커밋에 포함하지 않는다.
````

---

## 5. 실제 반영 단계별 작업 목록

계획 확정 후 아래 순서로 문서·규칙 파일만 반영한다(코드·에셋 변경 없음, 별도 검증 단계 제외).

| 단계 | 대상 파일 | 작업 내용 |
| --- | --- | --- |
| 1 | `.gitignore` | `AGENTS.md` 제외 해제 및 `AGENTS.local.md` 무시 항목 추가 (`Agent` 무시는 기존대로 유지). ※ 로컬 전용 유지 선택 시 생략 |
| 2 | `AGENTS.md` | 4절 초안을 기준으로 `Antigravity`·`Codex` 공용 루트 규칙 파일 생성 |
| 3 | `docs/contributors/wonkii/README.md` | `wonkii` 작업 현황 대시보드 및 `plans/`·`impl/`·`logs/` 목차 생성 |
| 4 | `docs/contributors/wonkii/{impl,logs}/` | 하위 디렉터리 구성을 위한 초기 안내 또는 첫 문서 배치 시 자동 생성 |
| 5 | `docs/README.md` *(선택)* | 상단에 `docs/contributors/wonkii/README.md` 진입 링크 1줄 추가 (공용 파일 편집을 피하려면 생략 가능) |
