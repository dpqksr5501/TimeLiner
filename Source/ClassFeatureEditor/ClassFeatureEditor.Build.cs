using UnrealBuildTool;

public class ClassFeatureEditor : ModuleRules
{
	public ClassFeatureEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"AssetTools",
			"Niagara",
			"BehaviorTreeEditor",
			"AIGraph",
			"AIModule",
			"AudioEditor",
			"RenderCore",
			"RHI",
			"PhysicsCore",
			"Json",
			"Core",
			"CoreUObject",
			"Engine",
			"EngineSettings",
			"HTTP",
			"DeveloperToolSettings",
			"EnhancedInput",
			"InputCore",
			"GameplayTags",
			"GameplayAbilities",
			"UnrealEd",
			"Kismet",
			"BlueprintGraph",
			"KismetCompiler",
			"Slate",
			"SlateCore",
			"UMG",
			"UMGEditor",
			"LevelEditor",
			"AnimationBlueprintLibrary",
			"AnimationModifiers",
			"AnimGraph",
			"AnimationWarpingRuntime",
			"AnimGraphRuntime",
			"PoseSearch",
			"Mover",
			"BlendStack",
			"Chooser",
			"PhysicsUtilities",
			"ArtisticSWCore",
			"ClassFeature",
			"ClassFeatureAnimGraph",
			"Enemy",
			"NPCDialogue",
			"Story",
			"GASCore",
			"WaterAndShip",
			"Water",
			"Landscape",
			"GeometryCore",
			"MeshConversion",
			"MeshDescription",
			"StaticMeshDescription",
			"AssetRegistry",
			"PropertyEditor",
			"ImageCore",
			"MaterialEditor",
			"RHI"
		});

		PublicIncludePaths.AddRange(new string[]
		{
			"ClassFeatureEditor/Public"
		});
	}
}
