using UnrealBuildTool;

public class ContainerJugglersSim : ModuleRules
{
	public ContainerJugglersSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.Add("Core");
	}
}
