using UnrealBuildTool;

public class TemporalImporter : ModuleRules
{
    public TemporalImporter(ReadOnlyTargetRules Target) : base(Target)
    {
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "AssetRegistry", "ToolMenus", "Slate", "SlateCore",
            "InterchangeCore", "InterchangeEngine", "InterchangePipelines"
        });
    }
}
