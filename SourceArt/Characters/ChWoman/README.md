# ChWoman UE5 작업본 — 2026-10-31

전용 PhysicsAsset 후속 제작과 시체 시스템의 현재 적용·검증 범위는 [시체 통합 보고서](../../../docs/Legacy/docs/Player_Ragdoll_Integration_2026-10-31.md)를 따른다. 아래 초기 자동 피팅 설명을 갱신한다.

Desktop `SKM_Player_Woman.FBX`를 보존하고 Blender MCP로 만든 별도 리그다. 실제 프로젝트 Quinn Simple을 직접 export해 축·계층·기본 A포즈를 비교했다. 체형과 신발의 세계 방향은 유지했다. 원본의 신발 텍스처 이름에 `Pump_shoes`가 포함돼 있지만 실제 메시 형태를 기준으로 작업했다.

## 파일과 게임 연결

- `ChWoman_UE5_Rig.blend`: 원본, Quinn 기준, 게임용 골격, 제작 컨트롤, 위젯과 리뷰 카메라를 분리한 제작본. 사용 텍스처 14개를 패킹했다.
- `FBX/SKM_ChWoman_UE5.fbx`: 122본 게임용 메시. 컨트롤·위젯은 포함하지 않는다.
- `FBX/AS_ChWoman_Baked.fbx`: 루트·FK·IK·foot roll·손가락을 포함하는 **8프레임 export 검증용 예제**다. 게임용 완성 모션이 아니다.
- `/Game/jiwon/Characters/ChWomanUE5/SKM_ChWoman_UE5`: 전용 Skeleton, `PA_ChWoman_UE5`, `ABP_ChWoman_FinalMarkers`를 사용한다.
- 실제 `BP_Player_Woman`은 이 메시와 운영 `ABP_Player_Woman`을 사용한다. 기존 component scale 1.1과 상대 위치·회전은 유지한다.
- `Review/01_Quinn_Apose.png`, `02_Arms_Raised.png`: 기본 자세·팔 올림 확인. `PIE_*`는 실제 UE 평가 본을 Blender에서 렌더한 자료이며 게임 화면 캡처는 아니다.

전체 런타임 수치와 미검증 범위는 [통합 검증 보고서](../../../docs/Legacy/docs/ChWoman_Runtime_Integration_2026-10-31.md)를 참조한다.

## 양갈래 흔들림

- `Woman_EXPORT`의 `head` 아래에 `hair_braid_l/r`를 추가했다. Blender 5.3에서 저장한 현재 제작본의 게임용 골격은 122본이다. `Woman_CTRL`의 **Hair** 컬렉션에 있는 `FK_hair_braid_l/r`로 좌우 묶음을 회전시킬 수 있다.
- 두 묶음의 정점 3,356개에 묶음 끝 방향으로 증가하는 가중치를 적용했다. 메시의 위치·토폴로지·UV·재질 배치와 기존 FBX 본의 기준 자세를 비교했다. 각 컨트롤을 10° 돌렸을 때 해당 묶음의 최대 정점 이동은 약 2.7cm였다.
- `ABP_ChWoman_FinalMarkers`의 손발 마커 보정 뒤에 좌우 단일 본 `AnimDynamics`를 연결했다. 머리 본 기준 공간에서 묶인 위치를 제약하고, 제한된 가속도와 회전으로 끝이 따라오게 한다. 리슨 호스트와 클라이언트의 각 메시가 계산하고, 전용 서버에서는 초기화 시 두 노드의 알파를 끈다. 이 효과의 복제 데이터와 RPC는 추가하지 않는다.
- 헤어 노드의 LOD 임계값은 0이다. 현재 여성 메시에는 LOD0만 있으므로 거리별 비용 절감은 추가 LOD가 생길 때 적용된다. 머리카락에는 래그돌 강체를 추가하지 않았다.
- UE 5.8.4에서 연속 재임포트 두 번을 검사했다. 매번 122본과 기존 메시 소켓 13개를 확인했다. 초기 설정의 전용 서버 PIE에서는 두 여성 캐릭터 모두 헤어 노드의 알파와 바디 수가 0이었다. 초기 설정의 리슨 서버 PIE에서 노드 한 번의 평가 시간은 평균 약 0.004ms였다.
- 초기 설정은 지연 90ms·패킷 손실 5%의 2인 PIE에서 검사했다. 이후 실제 플레이 화면에서 너무 미세하다는 피드백을 반영해 가속도 반응과 각도 범위를 키우고 스프링·감쇠를 조정했다. 새 설정은 `Lvl_CY` 2인 PIE의 질주→정지·회전·점프와 착지에서 검사했다. 파도·수영과 사망·부활 전환은 이번 헤어 검사 범위 밖이다.

## 눈·기본 대기 자세 후속

- `Lvl_CY` 대기 중 눈 본의 로컬 위치는 기준 자세와 같았지만 부모인 `cc_base_facialbone`이 머리 기준으로 약 8° 돌아가 있었다. 후처리에서 이 본의 부모 공간 회전만 메시 기준값으로 복원했다. 각 눈과 턱의 로컬 포즈는 유지한다.
- 여캐 전용 `ChWoman/Standing/M_Neutral_Stand_Idle_Loop`의 상체를 3° 세웠다. 클립 샘플에서 윗가슴 기준 머리의 전방 거리가 약 0.9cm 줄었고 머리 방향·골반·발 자세는 유지됐다. 이 보정은 기본 대기 클립에 적용된다.
- Relaxed 대기 변주 8개와 프리뷰용 Relaxed 루프의 `spine_04`, `spine_05` 자세 키를 클립에서 직접 정리했다. 원본 자세의 전방 기울기에 맞춰 상체를 세우고, 머리와 쇄골의 방향을 유지하도록 같은 키에서 로컬 회전을 계산했다. 루프에서 윗가슴 대비 머리 전방 거리의 중앙값은 4.94→2.55cm, 변주 8개의 중앙값 범위는 2.23–3.52→1.72–1.96cm였다. 1,729개 키에서 머리·눈 회전과 양발·발볼·발 IK 자세를 비교하고, `Lvl_CY` 2인 PIE에서 교정된 변주 v03·v05·v08이 재생되는 것을 확인했다.

## Relaxed 지상 자세 제작

- UEFN 원본과 Manny·여캐에서 같은 회전과 전방 이동 클립을 평가했다. 윗가슴 대비 머리의 전방 거리는 좌 90° 회전에서 7.10→6.94→5.72cm, 전방 걷기에서 6.35→6.25→4.84cm였다. 원본의 스타일이 이어진 구간은 여캐 지상 애니메이션의 자세 키에서 교정한다.
- 운영 Relaxed DB와 여캐 Strafe Chooser를 함께 조사해 대기·제자리 회전 13개, 걷기 141개, 달리기 85개에 적용했다. 대기·회전은 같은 자세 기준을 사용한다. 걷기와 달리기의 교정량은 작고, 스프린트 루프·기본 대기·교정한 Relaxed 대기 변주는 기존 키를 사용한다. 변경한 다섯 트랙은 상부 척추 두 개, 머리, 쇄골 두 개다. 30,948개 키를 확인해 루트·하체·양발 위치와 회전이 같고, 머리·쇄골·손의 최대 방향 차이가 0.066° 이내였다.
- 저장한 239개 클립을 새 에디터에서 다시 평가했다. `Lvl_CY` 렌더링 2인 PIE에서 좌우 90°·180° 회전 클립을 확인하고, 양쪽 화면에서 걷기와 달리기 루프를 거쳐 정지 자세로 돌아오는 것을 확인했다. 회전 클립의 비교 구간에서 윗가슴 대비 머리 전방 거리의 중앙값이 약 2.5–2.7cm 줄었다. 회전이 끝날 때 캡슐 방향의 중앙값은 양쪽 화면에서 전후 동일했다.
- 새 클립을 연결한 뒤 Unreal Python으로 [자세 검사](../../../Scripts/Editor/audit_woman_ground_posture.py)를 실행한다. 이미 굽지 않은 신규·재리타깃 패키지만 JSON 배열로 적고 `SW_POSTURE_TARGETS`로 지정한다. `SW_POSTURE_WORK`에 이번 작업의 새 폴더를 지정하고 [자세 베이크](../../../Scripts/Editor/bake_woman_ground_posture.py)를 `SW_POSTURE_MODE=plan`, `apply`, `verify` 순서로 실행한다. 검사와 계획에서 스코프를 확인하고, 저장 후 새 에디터 프로세스에서 `verify`를 실행한다.
- 베이크 전 패키지는 작업 폴더의 `BeforeGroundPosture`에 있다. 복원 시 에디터를 닫고 계획 파일에 표시된 패키지를 같은 `Content` 상대 경로로 되돌린다. 운영 Chooser·DB·AnimBP 연결과 추가 네트워크 데이터 없이 기존 클립을 사용한다.

## 컨트롤 사용

1. blend를 열고 `Woman_CTRL`을 선택한 뒤 Pose Mode로 들어간다. `Woman_EXPORT`는 숨겨진 결과 골격이며 직접 포즈를 잡는 입구가 아니다.
2. Text Editor에서 내장 `ChWoman_Rig_UI.py`를 한 번 Run Script한다. 3D View의 N 패널 → **ChWoman**에 조작 패널이 나타난다. 세션마다 한 번 실행하며 전역 자동 스크립트 실행 허용을 요구하지 않는다.
3. `FK_root`는 전체 이동·회전, `FK_pelvis`는 몸체 이동, `FK_spine_*`, 목·머리·쇄골은 개별 FK다. 팔·다리 FK와 손가락 마디, weighted twist/추가 가지 컨트롤을 분리했다. 위치·배율을 잠근 컨트롤은 회전 용도다.
4. 사지마다 **0=FK, 1=IK**다. 숫자만 바꾸면 포즈가 달라질 수 있다. **Match IK / Match FK** 버튼으로 현재 결과를 맞춘 후 전환한다. IK 결과의 축 방향 회전은 숨겨진 RES adapter에 보존한다. 키 버튼은 이 회전 adapter와 모드 값도 함께 기록한다.
5. `IK_arm_l/r`, `IK_leg_l/r`는 손목·발목 목표다. `POLE_arm_*`, `POLE_leg_*`는 팔꿈치·무릎 방향이다. stretch는 사용하지 않는다. 목표는 root 공간이며 도달 거리 밖에서는 사지 길이를 늘리지 않는다.
6. 발 IK에서는 `FOOT_l/r`로 전체 발을 이동하고 `ROLL_heel_*`, `ROLL_toe_*`로 실제 신발의 낮은 지지 영역을 기준으로 회전한다. `IK_leg_*`는 발목 목표의 추가 조정이다. 이 컨트롤이 게임의 환경 접지 solver를 대신하지는 않는다.
7. `LOOK_eyes` 회전은 두 눈, `FK_cc_base_l_eye/r_eye`는 개별 눈 조작이다. 원래 머리에 고정돼 있던 분리된 눈 818정점만 각각 눈 본에 연결했다. 원본에는 입·턱 가중치와 표정 Shape Key가 없다. 나머지 얼굴 본은 숨긴 **Face Reference (unweighted)** 컬렉션에 보존했으며, 립싱크·눈 깜빡임·표정 리그 제작을 뜻하지 않는다.
8. **Snap independent weapon**은 현재 `ik_hand_gun` 결과를 보존한 독립 기준으로 전환한다. **Follow wrist**는 의도적으로 오른손 기준으로 돌아간다. 모드 값과 관련 컨트롤에 키를 기록한다. 애니메이션의 독립 무기 기준을 항상 손으로 강제하는 방식이 아니다.
9. 선택한 컨트롤을 키로 기록한다. 모드 전환에서 스위치 키의 보간은 의도에 맞게 Constant/Linear로 정한다. 일반 키 버튼은 선택한 컨트롤과 스위치/IK adapter를 기록하며, 선택하지 않은 목표나 pole의 애니메이션까지 자동으로 추측하지 않는다.

이 리그는 프로젝트 용도의 커스텀 컨트롤이며 Rigify 전체 기능이나 UE Control Rig Backwards Solve를 구현한 것은 아니다. 다중 공간 전환·자동 환경 접촉·의상 물리·표정 제작은 포함하지 않는다.

## 익스포트

패널의 **Export Bind FBX**는 컨트롤을 제외한 reference mesh/skeleton을 내보낸다. **Bake Range FBX**는 현재 scene의 FPS와 시작·끝 범위를 사용해 결과 골격의 임시 사본을 매 프레임 visual bake한다. 원본 컨트롤/Action은 평탄화하지 않는다. 파일 선택창에서 경로를 지정한다.

내장 `ChWoman_FBX_Export.py`와 `Work/export_woman_fbx.py`가 같은 구현이다. root/object의 100배 scale로 보정하지 않고 실제 cm 데이터를 잠시 만들어 `FBX_SCALE_NONE`, `-Y` forward / `Z` up, leaf bone 없음, 모든 필요한 본을 내보낸다. `Only Deform Bones`를 사용하면 표준 IK marker가 빠질 수 있다.

UE에서는 legacy FBX importer, 기존 전용 Skeleton, 애니메이션/재질/텍스처/새 PA 생성 끔으로 메시를 재임포트한다. 공용 Manny Skeleton reference를 덮어쓰지 않는다. Blueprint PhysicsAsset은 자동 피팅이며 래그돌 조율은 별도다.

## 제작 검사와 복원

초기 이관에서는 원본 117본을 120본으로 정리했고, 실제 표준 코어는 root 포함 89본이었다. 기존 weighted CC twist 16개를 표준 twist에 이관했다. 메시 정점 54,393개·토폴로지·UV를 유지하고 눈 818정점의 가중치를 추가했다. Weight sum은 약 1, 누락 0, 최대 6 influence였다. 기본 A포즈 방향 오차는 검사한 32구간에서 0도였다. 이후 추가한 양갈래 본과 가중치는 위 섹션에 기록했다.

`Work/control_validation.json`은 네 사지 굽힌 자세의 IK/FK 전환·목표 이동·길이 보존, root 이동·회전, 손발 marker, heel/toe·손가락·눈의 실제 스킨 변형과 독립 무기 기준 전환을 검사한다. `animation_bake_roundtrip_audit.json`은 8프레임 예제 중 3시점의 120본을 비교한다. 모든 극단 포즈와 임의 Action 전체를 승인하는 검사는 아니다.

`build_woman.py`와 `build_controls.py`는 초기 생성 단계다. 현재 제작본에 그대로 재실행해 수동 편집을 덮지 않는다. 이후 Quinn A포즈 bake/rebind, pole 각도 보정, foot/eye 컨트롤과 UI 추가 단계가 이어진다. 현재 blend를 편집할 때는 기존 리그와 export 버튼을 사용한다.

원본 Desktop FBX는 변경하지 않았다. 운영 BP/ABP 변경 전 파일은 `Saved/ChWomanRigValidation/Before`에 보존했다. 복원할 때 에디터를 종료하고 해당 콘텐츠 상대 경로의 BP/ABP를 되돌린다. 원래 메시·공용 Skeleton·공용 모션은 변경하지 않았다.
