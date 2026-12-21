using UnrealBuildTool;

public class EmptyProjectEditorTarget : TargetRules
{
    public EmptyProjectEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("EmptyProject");
        ExtraModuleNames.Add("SurvivorEditor");
    }
}
