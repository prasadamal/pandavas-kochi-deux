using UnrealBuildTool;

public class KochiRush : ModuleRules
{
	public KochiRush(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "Json", "PhysicsCore",
			"ProceduralMeshComponent", "RenderCore"
		});
	}
}
