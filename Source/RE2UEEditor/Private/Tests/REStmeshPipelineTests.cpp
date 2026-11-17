#include "Import/REAssetBuilder.h"
#include "Library/RELibraryCreation.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREStmeshPipelineTest, "RE2UE.Stmesh.Pipeline", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREStmeshPipelineTest::RunTest(const FString&)
{
	const FString ManifestPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_STMESH_PIPELINE"));
	if (ManifestPath.IsEmpty())
	{
		AddInfo(TEXT("Set RE2UE_TEST_STMESH_PIPELINE to actual STM8 samples with independent LOD/material expectations. No real import was performed."));
		return true;
	}
	FString Text;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read STM8 pipeline manifest"), FFileHelper::LoadFileToString(Text, *ManifestPath)) ||
	    !TestTrue(TEXT("Parse STM8 pipeline manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Manifest))) return false;
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString SavedRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/StmeshPipeline") / Token);
	IFileManager::Get().MakeDirectory(*SavedRoot, true);
	TestTrue(TEXT("New libraries expose STM8 models by default"), FRELibraryCreationRequest().FileTypeWhiteList.Contains(TEXT("stmesh")));
	TArray<TSharedPtr<FJsonValue>> Outputs;
	for (const TSharedPtr<FJsonValue>& Value : Manifest->GetArrayField(TEXT("samples")))
	{
		const TSharedPtr<FJsonObject> Spec = Value->AsObject();
		const FString Game = Spec->GetStringField(TEXT("game"));
		const FString Source = Spec->GetStringField(TEXT("path"));
		const FString Package = SavedRoot / (Game + TEXT(".reassetlib"));
		if (!TestEqual(Game + TEXT(" isolate library cache"), IFileManager::Get().Copy(*Package, *Spec->GetStringField(TEXT("library"))), uint32(0))) return false;
		FREAssetLibrary Library;
		FString Error;
		if (!TestTrue(Game + TEXT(" load real library"), Library.Load(Package, Game + TEXT("-StmeshAcceptance"), Error)))
		{
			AddError(Error);
			return false;
		}
		FRESourceBinding Binding;
		Binding.Id = Game + Token;
		Binding.LibraryId = Library.Id;
		Binding.Game = Library.Game;
		Binding.Platform = TEXT("stm");
		Binding.Root = Spec->GetStringField(TEXT("root"));
		FREAssetEntry Entry;
		Entry.Type = TEXT("stmesh");
		Entry.Version = FPaths::GetExtension(Source);
		Entry.Path = FPaths::ChangeExtension(Source, TEXT(""));
		Entry.Path.RemoveFromStart(Binding.Root + TEXT("/natives/stm/"));
		Entry.Key = Entry.Path;
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(Game + TEXT(" stmesh goes through ordinary decoded Prepare"), Prepared.Result.Outcome, EREItemOutcome::Validated))
		{
			for (const FREIssue& Issue : Prepared.Result.Issues) AddInfo(Issue.Message);
			return false;
		}
		TestTrue(Game + TEXT(" static source has no skeleton"), Prepared.Mesh.Bones.IsEmpty());
		TestTrue(Game + TEXT(" streaming source participates in validation cache"), Prepared.Files.ContainsByPredicate([](const FREFileStamp& File)
		{
			return File.Path.Contains(TEXT("/streaming/")) && File.Path.Contains(TEXT(".stmesh."));
		}));
		const auto& ExpectedLODs = Spec->GetArrayField(TEXT("lods"));
		if (!TestEqual(Game + TEXT(" prepared LOD count matches independent REasy"), Prepared.Mesh.LODs.Num(), ExpectedLODs.Num())) return false;
		for (int32 Index = 0; Index < ExpectedLODs.Num(); ++Index)
		{
			const auto Expected = ExpectedLODs[Index]->AsObject();
			TestEqual(Game + FString::Printf(TEXT(" source vertices LOD%d"), Index), Prepared.Mesh.LODs[Index].Vertices.Num(), int32(Expected->GetNumberField(TEXT("vertices"))));
			int32 Triangles = 0;
			for (const FRESubMesh& Section : Prepared.Mesh.LODs[Index].SubMeshes) Triangles += Section.Indices.Num() / 3;
			TestEqual(Game + FString::Printf(TEXT(" source triangles LOD%d"), Index), Triangles, int32(Expected->GetNumberField(TEXT("triangles"))));
		}
		FREOperationRequest Request;
		Request.LibraryId = Library.Id;
		Request.BindingId = Binding.Id;
		Request.Mode = EREImportMode::Flat;
		Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Stmesh_") + Token + TEXT("/") + Game;
		const auto Targets = RE2UE::Targets(Prepared, Request);
		if (!TestTrue(Game + TEXT(" target plan contains native StaticMesh"), Targets.ContainsByPredicate([](const FREAssetTarget& Target) { return Target.Class == UStaticMesh::StaticClass(); }))) return false;
		TSet<FString> Completed;
		FREItemResult Result = Prepared.Result;
		if (!TestTrue(Game + TEXT(" ImportPrepared builds and saves STM8"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
		{
			for (const FREIssue& Issue : Result.Issues) AddInfo(Issue.Message);
			return false;
		}
		auto* Asset = Cast<UStaticMesh>(RE2UE::ExistingAsset(Result.MainAsset));
		if (!TestNotNull(Game + TEXT(" native StaticMesh published"), Asset)) return false;
		const auto* Render = Asset->GetRenderData();
		if (!TestTrue(Game + TEXT(" all native render LODs built"), Render && Render->LODResources.Num() == ExpectedLODs.Num())) return false;
		for (int32 Index = 0; Index < ExpectedLODs.Num(); ++Index)
		{
			TestEqual(Game + FString::Printf(TEXT(" native triangles LOD%d"), Index), Render->LODResources[Index].GetNumTriangles(), uint32(ExpectedLODs[Index]->AsObject()->GetNumberField(TEXT("triangles"))));
		}
		const auto& ExpectedMaterials = Spec->GetArrayField(TEXT("materials"));
		if (!TestEqual(Game + TEXT(" material slots retained"), Asset->GetStaticMaterials().Num(), ExpectedMaterials.Num())) return false;
		for (int32 Index = 0; Index < ExpectedMaterials.Num(); ++Index)
		{
			TestEqual(Game + FString::Printf(TEXT(" original material slot %d"), Index), Asset->GetStaticMaterials()[Index].MaterialSlotName.ToString(), ExpectedMaterials[Index]->AsString());
		}
		TestTrue(Game + TEXT(" native package saved"), IFileManager::Get().FileExists(*FPackageName::LongPackageNameToFilename(Result.MainAsset, FPackageName::GetAssetPackageExtension())));
		auto Output = MakeShared<FJsonObject>();
		Output->SetStringField(TEXT("game"), Game);
		Output->SetStringField(TEXT("source"), Source);
		Output->SetStringField(TEXT("asset"), Result.MainAsset);
		Output->SetNumberField(TEXT("lods"), ExpectedLODs.Num());
		Output->SetNumberField(TEXT("material_slots"), ExpectedMaterials.Num());
		Outputs.Add(MakeShared<FJsonValueObject>(Output));
		AddInfo(Game + TEXT(" STM8 native output: ") + Result.MainAsset);
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetArrayField(TEXT("outputs"), Outputs);
	FString ReportText;
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&ReportText));
	TestTrue(TEXT("Save STM8 pipeline evidence"), FFileHelper::SaveStringToFile(ReportText, *(SavedRoot / TEXT("result.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	AddInfo(TEXT("STM8 pipeline evidence: ") + SavedRoot);
	return true;
}
