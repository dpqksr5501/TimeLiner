# 포트포워딩 호스팅 및 접속 체크리스트

- **작성자** wonkii
- **작성일 / 최종 갱신** 2026-12-22 / 2026-12-22
- **기준 브랜치 / 커밋** `jwj-bugfix-projectile` / `0de8eee2`
- **상태** 완료
- **관련 경로** [로비와 접속 준비](../../../09_Network/SessionAndLobby.md), [서버 빌드 가이드](../../../../Scripts/SERVER_BUILD.md), [온라인 안내문](../../../../Scripts/Online/ONLINE_README.txt), [서버·클라이언트 시작 스크립트](../../../../Scripts/Online/Start_Server_and_Client.bat), [Room 서브시스템](../../../../Source/ArtisticSW2026/Network/Lobby/SWRoomSubsystem.cpp), [방 코드](../../../../Source/ArtisticSW2026/Network/Lobby/SWRoomCode.cpp), [개인 목차](../README.md)

현재 구현된 포트포워딩 기반 멀티플레이를 호스팅하고 원격 참가자가 접속하기 위해 **직접 수행해야 하는 작업**을 순서대로 정리한 체크리스트다.

---

## 어떤 방식을 쓸지 먼저 선택

| 구분 | 방식 A: 인터넷 전시용 (권장) | 방식 B: 일반 로비 (방 코드) |
| --- | --- | --- |
| 용도 | 2인 원격 플레이 / 시연 | 방 저장·이어하기가 필요한 일반 온라인 방 |
| 호스트 접속 방식 | `127.0.0.1:7777` 자동 접속 (**NAT Loopback 불필요**) | `공인IPv4:7777` 접속 (공유기 NAT Loopback 필요) |
| 원격 접속 입력값 | 서버 공유기의 **공인 IPv4**만 입력 | 15자리 **방 코드** (`XXXXX-XXXXX-XXXXX`) 입력 |
| 서버 실행 방식 | 개발 PC의 UE 5.8 `UnrealEditor-Cmd.exe -server` | 패키징 전용 서버(`ArtisticSW2026Server.exe`) 또는 에디터 서버 |
| 현재 로컬 산출물 | `Packaged\TimeLiner-Online-20261222\` 및 `Packaged\TimeLiner-Online-20261222-Client.zip` 존재 | 서버 패키지 별도 빌드·경로 지정 필요(`sw.Room.ServerExe` 등) |

---

## 1단계. 호스트 PC 네트워크·방화벽 설정 (공통 필수)

포트포워딩을 쓰는 두 방식 모두 호스트 PC에서 아래 4가지를 먼저 완료해야 한다.

- [ ] **1-1. 호스트 PC 내부 IPv4 확인 및 고정**
  - PowerShell에서 `ipconfig` 실행 후 현재 사용 중인 어댑터의 `IPv4 주소`(예: `192.168.0.10`)를 확인한다.
  - 공유기 관리자 페이지의 **DHCP 고정 할당(IP 예약)**으로 이 PC의 내부 IPv4가 바뀌지 않게 고정한다.
- [ ] **1-2. 공유기 WAN 공인 IPv4 확인**
  - 공유기 관리자 페이지의 **WAN / 인터넷 연결 정보**에 표시된 IPv4와 외부 조회(`https://api4.ipify.org`) 결과가 같은지 확인한다.
  - 아래 대역이면 사설망·이중 NAT·CGNAT 상태이므로 상위 공유기 추가 포워딩이나 통신사 공인 IP 확인이 필요하다.
    - `10.x.x.x`, `100.64.x.x ~ 100.127.x.x`, `172.16.x.x ~ 172.31.x.x`, `192.168.x.x`
- [ ] **1-3. 공유기 포트포워딩 규칙 추가**
  - 프로토콜: **UDP**
  - 외부 포트: **7777**
  - 내부 IP: **호스트 PC의 내부 고정 IPv4**
  - 내부 포트: **7777**
- [ ] **1-4. Windows Defender 방화벽 인바운드 규칙 추가**
  - 현재 네트워크 프로필(개인/공용)에서 아래 프로그램의 **UDP 7777 인바운드**를 허용한다.
    - 방식 A 사용 시: `C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe`
    - 방식 B (패키징 서버) 사용 시: 지정한 내부 `...\WindowsServer\ArtisticSW2026\Binaries\Win64\ArtisticSW2026Server.exe`
    - 방식 B (에디터 서버) 사용 시: `C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe`
  - **보안 권장**: 방식 A는 별도 참가자 인증이 없으므로, 방화벽 규칙의 **범위 → 원격 IP 주소**를 상대방 PC의 공인 IPv4로 제한한다.

---

## 2단계-A. 인터넷 전시용 방식으로 실행하기 (공인 IP 직접 입력)

개발 PC에 UE 5.8과 이 프로젝트가 설치되어 있고, `Packaged\TimeLiner-Online-20261222\` 패키지를 사용하는 절차다.

### 호스트(개발 PC)가 할 일

- [ ] **A-1. 원격 참가자에게 클라이언트 ZIP 전달**
  - 로컬 산출물 `Packaged\TimeLiner-Online-20261222-Client.zip`(또는 `Packaged\TimeLiner-Online-20261222\Windows\` 폴더 전체)을 상대방에게 전달한다.
- [ ] **A-2. UDP 7777 사용 여부 확인**
  - 다른 게임/서버/LAN 호스트가 7777 포트를 점유하고 있지 않은지 확인한다.
  ```powershell
  Get-NetUDPEndpoint -LocalPort 7777 -ErrorAction SilentlyContinue
  ```
- [ ] **A-3. 서버 및 로컬 클라이언트 실행**
  - `Packaged\TimeLiner-Online-20261222\Start_Server_and_Client.bat`을 더블클릭한다.
  - 기본 UE 경로(`C:\Program Files\Epic Games\UE_5.8`)가 다르면 실행 전 환경 변수 `SW_UE_LAUNCHER_ROOT`를 설정한다.
  - 새 콘솔 창(`TimeLiner Dedicated Server - UDP 7777`)이 열리고 `Lv_SampleBuild` 로딩이 끝나면 첫 번째 클라이언트가 `127.0.0.1:7777`(0번 자리)로 자동 접속한다.
  - **서버 콘솔 창은 플레이가 끝날 때까지 닫지 않는다.** (호스트 클라이언트만 닫았을 때는 `Windows\Start_LocalClient.bat`으로 재접속)
- [ ] **A-4. 상대방에게 공인 IPv4 공유**
  - 공유기의 현재 **공인 IPv4**만 알려준다(`127.0.0.1`, `192.168.x.x`, 포트 번호, 방 코드 제외).

### 원격 참가자 PC가 할 일

- [ ] **A-5. 압축 해제**
  - 전달받은 ZIP을 새 폴더에 전부 푼다(`Windows\` 폴더 전체 구조 유지).
- [ ] **A-6. 원격 클라이언트 실행 및 접속**
  - 호스트 서버가 준비되면 `Windows\Start_RemoteClient.bat`을 더블클릭한다.
  - 프롬프트에 **호스트 공유기의 공인 IPv4만 입력**하고 Enter를 누른다(포트·`http://`·방 코드 입력 금지).
  - 자동으로 7777 포트(1번 자리)에 접속한다.

### 선택: 외부 접속 전 호스트 PC에서 단독 사전 점검

호스트 PC 한 대에서 서버 + 로컬/원격 역할 2클라이언트 기동을 먼저 확인할 수 있다(단, 공유기 포트포워딩 자체는 외부망에서 별도 확인 필요).

```powershell
.\Scripts\Diagnostics\Test-ExhibitionOnline.ps1 -WindowsFolder '.\Packaged\TimeLiner-Online-20261222\Windows'
```

---

## 2단계-B. 일반 로비(방 코드) 방식으로 실행하기 (저장·이어하기 지원)

일반 `ArtisticSW2026.exe` 또는 에디터 Standalone Game의 `ConnectionLobby`에서 방 코드를 발급·공유하는 절차다.

### 호스트 PC 사전 준비 (서버 백엔드 선택)

로비의 **방 만들기 / 이어하기** 버튼이 활성화되려면 호스트에서 사용할 서버 실행 파일이 유효해야 한다.

- **옵션 1. 패키징 전용 서버 사용 (기본값 `sw.Room.ServerBackend 1`)**
  - [ ] Unreal Editor를 닫은 뒤 `.\Scripts\BuildServer.bat`으로 UE 5.8 전용 서버를 빌드·패키징한다([서버 빌드 가이드](../../../../Scripts/SERVER_BUILD.md)).
  - [ ] 결과 폴더의 **내부 서버 EXE**(`...\WindowsServer\ArtisticSW2026\Binaries\Win64\ArtisticSW2026Server.exe`, 루트 bootstrap exe 아님·`Content\Paks` 유지) 경로를 아래 중 한 곳에 지정한다.
    - 실행 인자 예시:
      ```powershell
      .\ArtisticSW2026.exe -ExecCmds="sw.Room.ServerBackend 1" -SWRoomServerExe="C:\UnrealBuilds\ArtisticSW2026Server-UE58\<빌드폴더>\WindowsServer\ArtisticSW2026\Binaries\Win64\ArtisticSW2026Server.exe"
      ```
    - 또는 콘솔: `sw.Room.ServerExe "<내부 ArtisticSW2026Server.exe 경로>"`
    - 또는 [DefaultGame.ini](../../../../Config/DefaultGame.ini)의 `[SWLocalPackagedServer] ServerExecutable=`
- **옵션 2. 개발용 에디터 서버 사용 (`sw.Room.ServerBackend 0`)**
  - [ ] 에디터 Standalone Game에서는 콘솔에 `sw.Room.ServerBackend 0`만 입력하면 현재 엔진과 `.uproject`를 자동 사용한다.
  - [ ] 패키징 클라이언트에서 쓰려면 `-ExecCmds="sw.Room.ServerBackend 0" -SWRoomEditorExe="C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" -SWRoomProject="<저장소경로>\ArtisticSW2026.uproject"`를 지정한다.

### 호스트 PC 로비 조작

- [ ] **B-1. 방 생성 또는 이어하기**
  - 로비에서 **방 만들기(Create)**(또는 **이어하기(Continue)**) 선택 → 닉네임(1~16자, UTF-8 48바이트 이하) 입력.
- [ ] **B-2. 공인 IP 확인 및 서버 시작**
  - 자동 호스트 버튼 클릭(`https://api4.ipify.org`로 공인 IPv4 자동 조회).
  - 자동 조회가 실패하면 표시되는 수동 입력칸에 공인 IPv4를 직접 입력해 다시 시작한다.
- [ ] **B-3. 방 코드 공유 및 호스트 입장**
  - 서버가 준비되면 표시되는 **15자리 방 코드**(`XXXXX-XXXXX-XXXXX`)를 복사해 참가자에게 전달한다.
  - **서버 접속** 버튼을 눌러 입장한다.
  - **주의**: 공유기가 NAT Loopback(헤어피닝)을 지원하지 않으면 호스트가 자기 공인 IP로 접속할 때 타임아웃될 수 있다. 동일 PC 개발 테스트 시에만 `-SWRoomLocalTest` 인자를 추가해 `127.0.0.1:7777`로 우회할 수 있다.

### 원격 참가자 PC 로비 조작

- [ ] **B-4. 방 코드로 참가**
  - 같은 버전의 게임을 실행해 로비에서 **참가(Join)** 선택.
  - 닉네임과 호스트에게 받은 **15자리 방 코드**를 입력하고 참가 버튼을 누른다(하이픈·공백·대소문자 무관).

---

## 3단계. 접속 실패 시 점검표

| 증상 | 확인할 항목 |
| --- | --- |
| 서버가 시작되지 않음 / `UDP 7777 is in use` | `Get-NetUDPEndpoint -LocalPort 7777`로 기존 프로세스 확인 후 종료. |
| 로비의 방 만들기·이어하기 버튼 비활성화 | `sw.Room.ServerBackend`와 서버 EXE 경로(`sw.Room.ServerExe` / `-SWRoomServerExe`) 및 `Content\Paks` 존재 여부 확인. |
| 원격 참가자만 연결 시간 초과 | 공유기 WAN이 실제 공인 IPv4인지(이중 NAT/CGNAT 아님), 공유기 **UDP** 7777 → 호스트 내부 IPv4 포워딩, Windows 방화벽의 대상 EXE·UDP 7777·원격 IP 범위 확인. |
| 방식 B에서 호스트만 접속 실패 | 공유기의 NAT Loopback 미지원 가능성 → 방식 A(인터넷 전시용) 사용 권장. |
| `버전 불일치` 거절 | 호스트 서버와 양쪽 클라이언트를 같은 소스·패키지 버전으로 맞춤. |
| 방 코드 `잘못된 코드` | 오타 확인, 호스트가 사설 IP가 아닌 실제 공인 IPv4로 방을 열었는지 확인. |

---

## 4단계. 세션 종료 후 정리

- [ ] 플레이 종료 후 호스트 PC의 서버 콘솔 창을 닫는다(방식 A는 두 클라이언트가 나가도 서버가 유지되므로 새 회차 전 닫고 다시 시작).
- [ ] 외부 테스트/전시가 끝나면 공유기의 **UDP 7777 포트포워딩**과 Windows 방화벽의 **임시 허용 규칙**을 비활성화하거나 삭제한다.
