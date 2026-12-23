# 전시용 LAN 멀티플레이와 Windows 배포

- 작성자 `wonkii`
- 작성일 / 최종 갱신 2026-12-22
- 기준 브랜치 / 커밋 `jwj-bugfix-projectile` / `0de8eee2` 및 작업 중인 맵과 게임 코드
- 상태 완료
- 관련 경로 [로비](../../../../Source/ArtisticSW2026/Network/Lobby/), [맵 설정](../../../../Config/DefaultEngine.ini), [접속 안내](../../../09_Network/SessionAndLobby.md)

## 목표와 범위

두 PC에 같은 패키지를 배포한다. 평소에는 기존 로비에서 온라인 방 만들기·이어하기·참가·싱글을 유지한다. 전시 실행 시 첫 PC가 플레이와 서버를 겸하고 두 번째 PC가 사설 IPv4로 참가한다. 이 PC의 설치 엔진은 Launcher 5.8.3이며 소스 엔진이 없어 사용자가 설치 엔진을 이용한 리슨 서버 배포를 선택했다. 기존 전용 서버 빌드 절차와 EngineAssociation은 유지한다.

## 구현 순서

1. 전시 실행 옵션과 주소 유효성 검사를 분리한다. 기존 공인 IP 방 코드의 사설 주소 거부 규칙을 유지한다.
2. ConnectionLobby 진입 후 호스트는 서버 기본 맵 Lv_SampleBuild를 listen으로 열고 게스트는 포트 7777로 접속한다. 접속 오류를 표시하고 재시도 경로를 제공한다. Room 저장 파일과 공인 IP 조회는 사용하지 않는다.
3. 맵의 게임 모드·진입점·함선과 2인 준비 조건을 확인한다. 일반 실행, 호스트, 게스트용 실행 파일을 패키지에 동봉한다.
4. 에디터 빌드, 자동화, 맵 검사, Windows Development Cook·Stage·Pak·IoStore·Archive, 패키지 두 프로세스 검증을 순서대로 진행한다. 실제 두 PC 간 유선 통신과 조타·함포는 현장 검증으로 구분한다.

## 구현과 검증 결과

- [전시 실행과 재시도 방법](../../../09_Network/SessionAndLobby.md#2인-lan-전시)을 공용 문서에 반영했다. 서버 기본 맵과 Cook 목록은 이미 지정되어 있어 기존 맵과 설정을 유지했다. 온라인 방 저장과 분리한 리슨 서버를 사용하며 전시 ESC 메뉴에서는 저장과 코드 복사를 숨긴다.
- Launcher 5.8.3 에디터 빌드 성공. `Saved/LANFinalAutomation.log`에서 접속·방 코드·복귀 타임아웃, 기존 개발 명령 비활성, 싱글 플레이 영역 총 8건 통과. `Saved/LANMapCheck.log`에서 게임 모드와 컨트롤러, 세 진입 지점, PlayerStart 2개와 플레이어 함선 1척 확인.
- `Saved/LANPackage.log`에서 전체 Cook 5,996개 완료, 오류 0건, 경고 0건. 메뉴 및 접속 재시도 코드 보완 후 동일 Cook 데이터로 빌드·Stage·Pak·IoStore·Archive를 다시 수행했다. `Saved/LANFinalPackage.log` 종료 코드 0. `Packaged/TimeLiner-LAN-20261222.zip`의 52개 파일 크기와 CRC 확인. 같은 위치에 SHA-256 기록을 두었다.
- `Saved/ExhibitionTests/20261222_152226_832`에서 일반 실행의 로비 유지, 전시 호스트의 Lv_SampleBuild 리슨 시작과 게스트 접속, 슬롯 0·1의 빙의, 등록 2명, 게스트 준비 완료와 양방향 패킷 송수신 확인. 동일 PC에서 127.0.0.1로 접속했고 양쪽 960×540 오프스크린 화면에서 갑판과 캐릭터가 보였다.
- 런타임에 두 경로의 `CR_UEFN_Mannequin_FullBodyIK` 에디터 데이터에서 ControlRigDeveloper·RigVMDeveloper 클래스 로딩 오류가 발생했다. 12월 14일 패키지에도 같은 유형의 오류가 있다. 별도 리그 에셋은 수정하지 않았다. 실제 두 PC의 네트워크와 입력·조타·함포, 연결 중단 후 복구, 장시간 안정성, 기존 공인 IP 전용 서버 접속은 미검증이다.
