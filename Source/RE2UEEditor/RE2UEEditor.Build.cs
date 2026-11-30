using UnrealBuildTool;

public class RE2UEEditor : ModuleRules
{
	public RE2UEEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd", "EditorSubsystem" });
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Slate", "SlateCore", "InputCore", "ToolMenus", "ToolWidgets", "Documentation", "ContentBrowser", "ContentBrowserData", "AssetRegistry",
			"AssetTools", "PropertyEditor", "Settings", "DeveloperSettings", "Projects", "Json", "JsonUtilities", "HTTP", "DesktopPlatform",
			"LevelEditor", "FileUtilities", "ImageCore", "TextureFormat", "TextureFormatOodle", "RenderCore", "RHI",
			"MeshDescription", "StaticMeshDescription", "SkeletalMeshDescription", "MeshBuilder", "AnimationCore",
			"AnimGraph", "AnimGraphRuntime", "BlueprintGraph", "KismetCompiler", "HairStrandsCore", "PhysicsCore", "Chaos", "AgentGraphTools"
		});
		PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "../ThirdParty/zstd"));
		PublicSystemLibraries.AddRange(new[] { "mfplat.lib", "mfreadwrite.lib", "mfuuid.lib" });
		RuntimeDependencies.Add("$(PluginDir)/Source/ThirdParty/GDeflate/Win64/pragmata_gdeflate_x64.dll");
		AddEngineThirdPartyPrivateStaticDependencies(Target, "FreeImage", "zlib", "OpenSSL");
	}
}
