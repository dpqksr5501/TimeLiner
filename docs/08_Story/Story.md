# 스토리 조건과 복제

스토리 서브시스템이 정의를 읽고 사실과 카운터를 관리한다. 조건 판정은 게이트와 조건부 스폰의 기준이 된다.

## 처리 흐름

진행 상태는 저장 슬롯과 Room 진행 데이터로 변환할 수 있다. 복제 액터는 `OnRep_Snapshot`에서 받은 상태를 로컬 서브시스템에 반영한다.

## 확인할 사항

조건이 열리지 않으면 정의와 권한 측 상태를 확인하고 복제된 사실·카운터를 비교한다.

## 관련 파일

- [StorySubsystem.cpp](../../Source/Story/Private/StorySubsystem.cpp)
- [StoryDefinition.cpp](../../Source/Story/Private/StoryDefinition.cpp)
- [StoryStateReplicator.cpp](../../Source/Story/Private/StoryStateReplicator.cpp)
- [StoryStateGateComponent.cpp](../../Source/Story/Private/StoryStateGateComponent.cpp)
- [StoryConditionalSpawner.cpp](../../Source/Story/Private/StoryConditionalSpawner.cpp)

[전체 목차](../README.md) · [NPC 대화와 선택 결과](../08_Story/NPCDialogue.md) · [진행 단계와 플레이어 복귀](../07_Progression/Progression.md)
