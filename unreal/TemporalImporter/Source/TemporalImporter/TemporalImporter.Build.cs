using UnrealBuildTool;

public class TemporalImporter : ModuleRules
{
    public TemporalImporter(ReadOnlyTargetRules Target) : base(Target)
    {
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "AssetRegistry", "ContentBrowser", "UnrealEd", "ToolMenus", "Slate", "SlateCore",
            "InterchangeNodes", "InterchangeCore", "InterchangeEngine", "InterchangePipelines"
        });
    }
}
