# Unreal MCP와 Codex 로컬 연동

- **작성자** wonkii
- **작성일 / 최종 갱신** 2026-12-13 / 2026-12-14
- **기준 브랜치 / 커밋** `jwj-gamebuild` / `405f4f67`
- **상태** 완료
- **관련 경로** [프로젝트 설정](../../../../ArtisticSW2026.uproject), [개발 환경](../../../../README.md), [개인 목차](../README.md)

같은 Windows PC의 Codex에서 실행 중인 TimeLiner 에디터에 연결하는 절차다. UE가 HTTP 서버를 제공하므로 별도 Node.js 서버, Python 브리지, 전용 게임 서버는 필요 없다. 내장 Unreal MCP는 실험 기능이다.

## 2026-12-14 로컬 검증 결과

현재 PC에서는 8000번을 다른 프로세스가 사용해 에디터와 프로젝트 Codex 설정을 모두 **8001**로 맞췄다. Editor Preferences → General → Model Context Protocol에서 Auto Start Server가 켜져 있고 Server Port Number는 8001이다. 프로젝트의 `.codex/config.toml` 주소는 `http://127.0.0.1:8001/mcp`다. 이 설정이 유지되면 평소처럼 프로젝트를 열고 에디터 로딩 후 새 Codex 세션을 시작하면 된다.

UE 5.8.3에서 별도 Codex 세션으로 `list_toolsets`, `describe_toolset`, `call_tool`을 실행했다. `editor_toolset.toolsets.scene.SceneTools`의 `get_current_level`이 반환한 `/Game/GameplayAbilitySystem/Lv_SampleBuild`가 에디터와 일치했다. 도구 집합은 목록에 표시된 전체 이름을 사용한다. 에디터 재시작 후 자동 연결은 미검증이다.

## 다른 PC에서 최초 1회 준비 (기본 포트 8000 예시)

1. 프로젝트가 평소처럼 열리는지 확인한다. 권장 엔진은 Launcher UE 5.8.4이며 프로젝트의 `EngineAssociation`은 `5.8`로 유지한다.
2. Codex 사용자 설정 `%USERPROFILE%\.codex\config.toml`에 아래 항목을 추가한다. 같은 이름이 있으면 기존 항목을 수정한다. 사용자 설정은 다른 프로젝트에도 적용되므로 여러 에디터를 쓰면 포트와 대상 프로젝트를 확인한다.

```toml
[mcp_servers.unreal-mcp]
url = "http://127.0.0.1:8000/mcp"
```

TimeLiner에만 적용하려면 위 항목을 저장소 루트의 `.codex/config.toml`에만 둔다. Codex에서 신뢰한 프로젝트여야 하며 개인 설정은 커밋에서 제외한다. Launcher 엔진의 콘솔 명령 `ModelContextProtocol.GenerateClientConfig Codex`도 이 파일을 생성할 수 있다. 기존 설정이 있다면 수동으로 병합한다.

## 자동 시작을 설정하지 않은 경우

1. 열려 있는 같은 프로젝트는 저장 후 닫는다. 저장소 루트에서 PowerShell로 아래 명령을 실행한다. 설치 위치가 다르면 실행 파일 경로만 맞춘다.

```powershell
$editor = Join-Path $env:ProgramFiles 'Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe'
$project = (Resolve-Path .\ArtisticSW2026.uproject).Path
& $editor $project '-EnablePlugins=ModelContextProtocol,EditorToolset' -ModelContextProtocolStartServer
```

2. 에디터 로딩이 끝나면 Output Log에서 MCP 시작 오류가 없는지 확인한다. 위 옵션은 해당 실행에만 적용된다. `ModelContextProtocol`은 서버를, `EditorToolset`은 블루프린트와 액터 조회 등의 도구를 제공한다. 프로젝트 파일에 플러그인을 추가할 필요가 없다.
3. Codex를 다시 열고 새 대화에서 다음과 같이 요청한다.

   > unreal-mcp로 사용 가능한 도구를 조회하고 현재 열린 레벨의 이름을 알려줘. 변경이나 저장은 하지 마.

4. 도구 호출 결과와 에디터의 레벨 이름이 일치하는지 확인한다. 작업이 끝나면 에디터 콘솔에서 `ModelContextProtocol.StopServer`를 실행하거나 에디터를 닫는다.

## 연결이 안 될 때

| 증상 | 확인할 내용 |
| --- | --- |
| 서버가 시작되지 않음 | 에디터의 Output Log에서 Cmd 모드로 `ModelContextProtocol.StartServer 8000`을 실행한다. 명령 자체를 인식하지 못하면 Unreal MCP 플러그인 로드 여부를 확인한다. |
| 포트 충돌 또는 다른 프로젝트에 연결됨 | `Get-NetTCPConnection -LocalPort 8000 -State Listen`으로 주소와 소유 PID를 확인한다. 다른 포트를 쓰려면 실행 인수에 `-ModelContextProtocolPort=8001`을 추가하고 Codex URL도 8001로 맞춘다. |
| 연결되지만 BP 도구가 안 보임 | 도구 검색이 켜져 있으면 `list_toolsets`와 `describe_toolset`으로 `BlueprintTools`를 찾는다. 없으면 `EditorToolset`과 의존 플러그인 로드 로그를 확인한다. |
| Codex CLI에서 Node.js 버전 오류 | 사용자 TOML을 직접 편집하고 Codex 앱을 다시 연다. CLI 실행 환경은 별도로 점검한다. |

## 확인 범위

기준 커밋에는 Unreal MCP 활성화가 명시되어 있지 않다. 검증 당시 로컬 프로젝트에서는 ModelContextProtocol, AllToolsets, ToolsetRegistry가 활성화되어 있었다. 로컬 Launcher UE **5.8.3**의 `Engine/Build/Build.version`, `Engine/Source/Runtime/Projects/Private/PluginManager.cpp`, `Engine/Plugins/Experimental/` 아래 ModelContextProtocol과 EditorToolset 구현을 확인했다. 5.8.4 실행은 검증하지 않았다.

[Codex MCP 설정](https://developers.openai.com/codex/mcp/)과 [Epic 커뮤니티의 UE 5.8 설정 예시](https://dev.epicgames.com/community/learning/tutorials/l0R8y/unreal-engine-unreal-mcp-and-claude-code-in-ue-5-8-setup-and-a-python-bridge)를 참고했다.
