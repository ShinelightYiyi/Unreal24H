using UnrealBuildTool;

public class EmptyProjectTarget : TargetRules
{
    public EmptyProjectTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("EmptyProject");
    }
}
