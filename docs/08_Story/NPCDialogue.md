# NPC 대화와 선택 결과

NPC 쪽에서 가용 규칙을 선택하고 대화 상대를 예약한다. 대화 소스에 예약 해제와 시간 초과 처리가 있다.

## 처리 흐름

플레이어 컴포넌트가 진행·응답·취소 요청을 처리한다. 서버는 대화 세션을 검증한 뒤 결과를 확정한다.

## 확인할 사항

동시에 접근한 경우 예약 주체와 해제 시점을 확인한다. 선택 결과는 화면 이동과 실제 서버 상태 변화를 나눠 확인한다.

## 관련 파일

- [NPCDialogueSourceComponent.cpp](../../Source/NPCDialogue/Private/NPCDialogueSourceComponent.cpp)
- [PlayerDialogueComponent.cpp](../../Source/NPCDialogue/Private/PlayerDialogueComponent.cpp)
- [NPCDialogueData.cpp](../../Source/NPCDialogue/Private/NPCDialogueData.cpp)
- [NPCDialogueWidget.cpp](../../Source/NPCDialogue/Private/UI/NPCDialogueWidget.cpp)

[전체 목차](../README.md) · [스토리 조건과 복제](../08_Story/Story.md) · [아이템·인벤토리·소모품](../06_Item/ItemAndInventory.md)
