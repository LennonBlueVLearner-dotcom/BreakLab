using UnrealBuildTool;

public class BreakLabEditorTarget : TargetRules
{
    public BreakLabEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("BreakLab");
    }
}
