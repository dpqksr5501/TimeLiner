# 제작과 시설 접근

제작 컴포넌트는 인벤토리의 보유량을 조회해 목록과 상세 화면에 제작 가능 여부를 제공한다.

## 처리 흐름

화면을 열 때 제작 문맥을 검사한다. 외부 수신 대상의 허용 여부는 접근 컴포넌트가 판단한다.

## 확인할 사항

목록이 비면 레시피 행과 아이템 식별자를 확인한다. 재료 소모와 결과 지급은 `ArtisticSW.Crafting.FullPipeline` 테스트를 기준으로 점검한다.

## 관련 파일

- [CraftingComponent.cpp](../../Source/ClassFeature/Private/Crafting/CraftingComponent.cpp)
- [CraftingAccessComponent.cpp](../../Source/ClassFeature/Private/Crafting/CraftingAccessComponent.cpp)
- [CraftingPanelWidget.cpp](../../Source/ClassFeature/Private/UI/Crafting/CraftingPanelWidget.cpp)
- [CraftingRecipes.csv](../../DataTable/CraftingRecipes.csv)
- [CraftingPipelineTests.cpp](../../Source/ClassFeature/Private/Tests/CraftingPipelineTests.cpp)

[전체 목차](../README.md) · [상호작용과 보관함](../06_Item/InteractionAndStorage.md) · [함선 강화 트리와 공유 상태](../04_Ship/ShipUpgrade.md)
