using UnrealBuildTool;
using System.IO;

public class SurvivorEditor : ModuleRules
{
    public SurvivorEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false;
        // The existing runtime module uses Model/... includes at its module root.
        PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "..", "EmptyProject"));
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "EmptyProject", "UnrealEd", "ToolMenus",
            "Slate", "SlateCore", "InputCore", "Json", "JsonUtilities", "UMG", "Projects", "PropertyEditor"
        });
    }
}
