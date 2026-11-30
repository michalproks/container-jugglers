using UnrealBuildTool;

public class ContainerJugglers : ModuleRules
{
	public ContainerJugglers(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] {
			"Core", "CoreUObject", "Engine", "InputCore", "ContainerJugglersSim", "ProceduralMeshComponent"
		});
	}
}
