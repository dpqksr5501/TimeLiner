# Git과 LFS 점검

에셋 추적 형식은 `.gitattributes`에서 확인한다. 새 체크아웃은 루트 `README` 순서로 LFS 객체를 내려받고 검증한다.

## 작업 순서

`git config --local --get lfs.storage`와 `git config --local --get filter.lfs.process`로 로컬 재정의를 확인한다. `git lfs env`의 `LocalMediaDir`가 실제 객체 위치다.

## 확인할 사항

공간이 부족해도 객체 저장소나 `LfsDiffFilter` 설정을 임의로 지우지 않는다. `git lfs fsck --objects --pointers HEAD`로 검증하고 `git diff --cached --name-status`로 커밋 범위를 확인한다.

## 관련 파일

- [.gitattributes](../../.gitattributes)
- [.gitignore](../../.gitignore)
- [AGENTS.md](../../AGENTS.md)

[전체 목차](../README.md) · [에셋과 검증 자료 관리](../11_Development/AssetManagement.md)
