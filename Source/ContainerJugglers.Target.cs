using UnrealBuildTool;

public class ContainerJugglersTarget : TargetRules
{
	public ContainerJugglersTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("ContainerJugglers");
	}
}
