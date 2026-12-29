using UnrealBuildTool;

public class BreakLab : ModuleRules
{
    public BreakLab(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent",
            "BurstLite", "Slate", "SlateCore", "RHI", "RenderCore"
        });
        PrivateDependencyModuleNames.AddRange(new[] { "GeometryFramework","GeometryCore","PhysicsCore" });
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new[] { "MeshDescription", "StaticMeshDescription","AssetRegistry" });
        }
    }
}
