using UnrealBuildTool;

public class RE2UEEditor : ModuleRules
{
    public RE2UEEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd" });
        PrivateDependencyModuleNames.AddRange(new[] {
            "Slate", "SlateCore", "InputCore", "ToolMenus", "ContentBrowser", "AssetRegistry",
            "AssetTools", "Projects", "Json", "JsonUtilities", "HTTP", "DesktopPlatform",
            "FileUtilities", "ImageCore", "TextureFormat", "TextureFormatOodle", "RenderCore", "RHI",
            "MeshDescription", "StaticMeshDescription", "SkeletalMeshDescription", "MeshBuilder"
        });
        AddEngineThirdPartyPrivateStaticDependencies(Target, "FreeImage");
    }
}
