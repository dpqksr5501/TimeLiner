# 에셋과 검증 자료 관리

런타임 에셋은 `Content`, 제작 원본과 복구 기록은 `SourceArt`에서 확인한다. 외부 리소스의 라이선스와 고지는 루트 고지 문서를 따른다.

## 작업 순서

카메라 검증은 `docs/validation`의 JSON을 읽는다. 래그돌 보고서는 `docs/images`를 사용하며 적 함선 보고서는 `Planning/EnemyShip/Lvl_CY_Backup_Extraction` 아래의 스냅샷을 읽고 결과를 쓴다.

## 확인할 사항

자동 생성 자료 경로는 스크립트와 함께 관리한다. 에셋 복구 시 LFS 객체 상태와 패키지 참조를 확인한 뒤 에디터에서 로드와 저장 결과를 검증한다.

## 관련 파일

- [SourceArt/AssetRecovery/README.md](../../SourceArt/AssetRecovery/README.md)
- [SourceArt/Characters/Physics/README.md](../../SourceArt/Characters/Physics/README.md)
- [geometry_validation.py](../../Scripts/Editor/CameraValidation/geometry_validation.py)
- [build_lvl_cy_enemyship_report.py](../../Scripts/Editor/build_lvl_cy_enemyship_report.py)
- [THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md)

[전체 목차](../README.md) · [Git과 LFS 점검](../00_Project/GitWorkflow.md)
