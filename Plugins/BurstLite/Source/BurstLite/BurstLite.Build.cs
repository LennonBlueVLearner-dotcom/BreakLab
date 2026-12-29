using UnrealBuildTool;

public class BurstLite : ModuleRules
{
    public BurstLite(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[] {
            "ProceduralMeshComponent", "RenderCore", "RHI", "PhysicsCore",
            "Chaos", "GeometryCore", "GeometryFramework"
        });
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new[] { "ToolMenus", "UnrealEd", "Slate", "SlateCore" });
        }
    }
}
