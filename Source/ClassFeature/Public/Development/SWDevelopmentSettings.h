#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "SWDevelopmentSettings.generated.h"

/** One item type and its desired count in a fresh inventory. */
USTRUCT(BlueprintType)
struct FStartingInventoryItemForTest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Testing|Inventory",
		meta = (Categories = "Item.Id"))
	FGameplayTag ItemTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Testing|Inventory",
		meta = (ClampMin = "1", UIMin = "1"))
	int32 Count = 1;
};


/** Shared startup settings for the editor and packaged games. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="SW Development Tests"))
class CLASSFEATURE_API USWDevelopmentSettings : public UDeveloperSettings
{
 GENERATED_BODY()
public:
 virtual FName GetCategoryName() const override { return TEXT("Game"); }
 /** Allow all player skills without unlocks or charges. Ignored in Shipping and Test. */
 UPROPERTY(Config, EditAnywhere, Category="Debug Skills")
 bool bStartWithAllSkills = false;

 /** Applies on authority to fresh inventories in editor and packaged games. Restored inventories are preserved. */
 UPROPERTY(Config, EditAnywhere, Category="Starting Inventory")
 bool bGiveStartingItems = false;
 UPROPERTY(Config, EditAnywhere, Category="Starting Inventory", meta=(EditCondition="bGiveStartingItems", TitleProperty="ItemTag"))
 TArray<FStartingInventoryItemForTest> StartingItems;
};
