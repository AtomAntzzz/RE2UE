#include "Misc/AutomationTest.h"
#include "Import/REMaterialRoute.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "MaterialShared.h"
#include "ShaderCompiler.h"
#include "RHI.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "RenderingThread.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialV3ShaderTest, "RE2UE.Materials.V3CompiledRoutes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialV3ShaderTest::RunTest(const FString&)
{
	if (GUsingNullRHI)
	{
		AddWarning(TEXT("V3 shader compilation requires a rendering RHI; run this test with D3D12."));
		return true;
	}
	const FString Folder = TEXT("/Game/RE2UEAcceptance/V3ShaderRoutes_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	AddInfo(TEXT("Compiled route artifacts: ") + Folder);
	TArray<UMaterialInstanceConstant*> Routes;
	for (const FString& Family : {FString(), FString(TEXT("Layered")), FString(TEXT("Foliage")), FString(TEXT("Skin")), FString(TEXT("Hair")),
	         FString(TEXT("Eye")), FString(TEXT("Water")), FString(TEXT("Decal")), FString(TEXT("Unlit"))})
	{
		RE2UE::FREMaterialRoute Config;
		Config.Parent = TEXT("M_DD2SurfaceV3") + (Family.IsEmpty() ? FString() : TEXT("_") + Family);
		auto* Parent = LoadObject<UMaterial>(nullptr, *(TEXT("/RE2UE/Materials/") + Config.Parent + TEXT(".") + Config.Parent));
		if (!TestNotNull(TEXT("V3 family asset exists: ") + Family, Parent)) return false;
		Config.BlendMode = Family == TEXT("Water") || Family == TEXT("Decal") ? BLEND_Translucent : BLEND_Masked;
		Config.bTwoSided = Family == TEXT("Foliage") || Family == TEXT("Hair");
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		Parent->GetAllStaticSwitchParameterInfo(Infos, Ids);
		// Exercise optional function branches, not just all-disabled parent defaults.
		for (const auto& Info : Infos) Config.Switches.Add(Info.Name, true);
		Config.Switches.Add(TEXT("NormalRG"), false); // AG and RG are alternative decoders.
		Config.Switches.Add(TEXT("UseBaseOpacity"), false);
		Config.Switches.Add(TEXT("UsePackedOpacity"), false); // Use the independent opacity mask.
		Config.Switches.Add(TEXT("UseLayerVertexColor"), false); // Compile the layer texture branch.
		const FString PackageName = Folder / Config.Name();
		auto* Route = NewObject<UMaterialInstanceConstant>(CreatePackage(*PackageName), FName(Config.Name()), RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Route);
		RE2UE::ApplyMaterialRoute(Route, Parent, Config);
		{
			FMaterialUpdateContext Update;
			Update.AddMaterialInstance(Route);
			Route->ForceRecompileForRendering(EMaterialShaderPrecompileMode::Default);
		}
		Routes.Add(Route);
	}
	GShaderCompilingManager->FinishAllCompilation();
	for (auto* Route : Routes)
	{
		const FMaterialResource* Resource = Route->GetMaterialResource(GMaxRHIShaderPlatform);
		if (!TestNotNull(TEXT("Material resource exists: ") + Route->GetName(), Resource)) return false;
		for (const FString& Error : Resource->GetCompileErrors()) AddError(Route->GetName() + TEXT(": ") + Error);
		TestTrue(TEXT("Shader map completed: ") + Route->GetName(), Resource->IsGameThreadShaderMapComplete());
		TestTrue(TEXT("Compiled shader map is available: ") + Route->GetName(), Resource->GetGameThreadShaderMap() != nullptr);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		TestTrue(TEXT("Compiled route is saved"), UPackage::SavePackage(Route->GetOutermost(), Route,
		    *FPackageName::LongPackageNameToFilename(Route->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()), Args));
	}
	return true;
}

// Uses existing imported MI -> MR -> M assets, not newly created all-switch fixture routes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRERealMaterialShaderTest, "RE2UE.Materials.RealCompiledInstances", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRERealMaterialShaderTest::RunTest(const FString&)
{
	if (!TestFalse(TEXT("Real material shader acceptance requires a rendering RHI"), GUsingNullRHI)) return false;
	if (!TestEqual(TEXT("Real material shader acceptance uses SM6"), GMaxRHIFeatureLevel, ERHIFeatureLevel::SM6)) return false;
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_REAL_MATERIAL_MANIFEST"));
	FString Text;
	if (!TestTrue(TEXT("Read explicit imported-material manifest"), FFileHelper::LoadFileToString(Text, *Manifest))) return false;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Parse imported-material manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input))) return false;
	TMap<FString, UMaterialInstanceConstant*> Routes;
	TArray<UMaterialInstanceConstant*> Instances;
	for (const auto& ModelValue : Input->GetArrayField(TEXT("models")))
	{
		for (const auto& SlotValue : ModelValue->AsObject()->GetArrayField(TEXT("slots")))
		{
			const auto& Slot = SlotValue->AsObject();
			const FString MIPath = Slot->GetStringField(TEXT("mi")), MRPath = Slot->GetStringField(TEXT("mr"));
			auto* Instance = LoadObject<UMaterialInstanceConstant>(nullptr, *MIPath);
			if (!TestNotNull(TEXT("Imported MI exists: ") + MIPath, Instance)) continue;
			auto* Route = Cast<UMaterialInstanceConstant>(Instance->Parent);
			if (!TestNotNull(TEXT("Imported MI has an MR instance parent: ") + MIPath, Route)) continue;
			TestEqual(TEXT("Actual MR identity: ") + MIPath, Route->GetPathName(), MRPath);
			if (!TestNotNull(TEXT("MR has a source-family parent"), Route->Parent.Get())) continue;
			TestEqual(TEXT("Actual family parent: ") + MRPath, Route->Parent->GetPathName(), Slot->GetStringField(TEXT("parent")));
			TestFalse(TEXT("MI keeps static switches and base overrides in its MR: ") + MIPath, bool(Instance->bHasStaticPermutationResource));
			Instances.AddUnique(Instance);
			Routes.Add(MRPath, Route);
		}
	}
	// A reimport can leave saved MR packages which no current MI references.
	TArray<FString> AdditionalRoutes;
	Input->TryGetStringArrayField(TEXT("additionalRoutes"), AdditionalRoutes);
	for (const FString& Path : AdditionalRoutes)
	{
		auto* Route = LoadObject<UMaterialInstanceConstant>(nullptr, *Path);
		if (TestNotNull(Path, Route)) Routes.Add(Route->GetPathName(), Route);
	}
	if (!TestTrue(TEXT("Manifest contains actual imported materials"), !Instances.IsEmpty())) return false;
	for (const auto& Pair : Routes)
	{
		auto* Route = Pair.Value;
		FMaterialUpdateContext Update;
		Update.AddMaterialInstance(Route);
		Route->ForceRecompileForRendering(EMaterialShaderPrecompileMode::Default);
		FMaterialResource* Resource = Route->GetMaterialResource(GMaxRHIShaderPlatform);
		if (TestNotNull(TEXT("Actual MR resource for current quality: ") + Pair.Key, Resource))
			TestTrue(TEXT("Cache actual MR shader permutation: ") + Pair.Key, Resource->CacheShaders(EMaterialShaderPrecompileMode::Default));
	}
	GShaderCompilingManager->FinishAllCompilation();
	FlushRenderingCommands();
	TArray<TSharedPtr<FJsonValue>> Results;
	for (const auto& Pair : Routes)
	{
		auto* Route = Pair.Value;
		FMaterialResource* Resource = Route->GetMaterialResource(GMaxRHIShaderPlatform);
		if (!TestNotNull(TEXT("MR resource survives compilation: ") + Pair.Key, Resource)) continue;
		TestTrue(TEXT("MR compilation finished: ") + Pair.Key, Resource->IsCompilationFinished());
		for (const FString& Error : Resource->GetCompileErrors()) AddError(Pair.Key + TEXT(": ") + Error);
		TestEqual(TEXT("MR has zero compile errors: ") + Pair.Key, Resource->GetCompileErrors().Num(), 0);
		const bool bComplete = Resource->IsGameThreadShaderMapComplete();
		TestTrue(TEXT("Actual MR shader map is complete: ") + Pair.Key, bComplete);
		const FMaterialShaderMap* ShaderMap = Resource->GetGameThreadShaderMap();
		if (!TestNotNull(TEXT("Actual MR shader map exists: ") + Pair.Key, ShaderMap)) continue;
		const bool bRenderable = ShaderMap->IsValidForRendering(false);
		TestTrue(TEXT("Actual MR shader map is renderable: ") + Pair.Key, bRenderable);
		int32 Shaders = 0, Pipelines = 0;
		if (bRenderable) ShaderMap->CountNumShaders(Shaders, Pipelines);
		TestTrue(TEXT("Actual MR contains compiled shaders: ") + Pair.Key, Shaders > 0);
		if (Route->bHasStaticPermutationResource)
			TestTrue(TEXT("Resource belongs to actual MR rather than its parent graph: ") + Pair.Key, Resource->GetMaterialInstance() == Route);
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("mr"), Pair.Key);
		Row->SetStringField(TEXT("resourceOwner"), Resource->GetMaterialInterface()->GetPathName());
		Row->SetNumberField(TEXT("shaderPlatform"), int32(Resource->GetShaderPlatform()));
		Row->SetNumberField(TEXT("qualityLevel"), int32(Resource->GetQualityLevel()));
		Row->SetNumberField(TEXT("shaders"), Shaders);
		Row->SetNumberField(TEXT("pipelines"), Pipelines);
		Row->SetBoolField(TEXT("shaderMapComplete"), bComplete);
		Row->SetBoolField(TEXT("renderable"), bRenderable);
		Row->SetBoolField(TEXT("isCompilationFinished"), Resource->IsCompilationFinished());
		Results.Add(MakeShared<FJsonValueObject>(Row));
	}
	for (auto* Instance : Instances)
	{
		const FMaterialResource* Resource = Instance->GetMaterialResource(GMaxRHIShaderPlatform);
		TestTrue(TEXT("Real MI uses its MR compiled resource: ") + Instance->GetPathName(), Resource == Instance->Parent->GetMaterialResource(GMaxRHIShaderPlatform));
		if (TestNotNull(TEXT("Real MI rendering resource exists"), Resource)) TestTrue(TEXT("Real MI sees a complete shader map: ") + Instance->GetPathName(), Resource->IsGameThreadShaderMapComplete());
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("instances"), Instances.Num());
	Report->SetNumberField(TEXT("routes"), Routes.Num());
	Report->SetArrayField(TEXT("results"), Results);
	FString Output;
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Output));
	TestTrue(TEXT("Write real-RHI material evidence"), FFileHelper::SaveStringToFile(Output, *(Manifest + TEXT(".shaders.json"))));
	return true;
}
