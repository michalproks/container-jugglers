using UnrealBuildTool;

public class ContainerJugglersEditorTarget : TargetRules
{
	public ContainerJugglersEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("ContainerJugglers");
	}
}
