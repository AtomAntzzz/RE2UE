#include "Misc/AutomationTest.h"
#include "Operations/REValidation.h"
#include "Import/REAssetBuilder.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceConstant.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETolerantValidationTest, "RE2UE.Operations.TolerantDependencies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETolerantValidationTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/TolerantFixtures") / Token);
	FREAssetEntry Entry;
	Entry.Type = TEXT("mesh");
	Entry.Path = TEXT("appdata/contents/nrd_07/env_2444/sm62_318_03_field_ori_color_8ff05fb4-d381-4b7a-a9ac-e59553495d0a.mesh");
	Entry.Key = Entry.Path;
	FString Source, Target, Error;
	Library.SourcePath(Entry, Root, Binding.Platform, Source, Error);
	Library.SourcePath(Entry, Binding.Root, Binding.Platform, Target, Error);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Target), true);
	if (!TestEqual(TEXT("Copy isolated geometry"), IFileManager::Get().Copy(*Target, *Source), COPY_OK))
	{
		return false;
	}
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	TestEqual(TEXT("Missing MDF preserves valid geometry"), Prepared.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Appearance warning remains explicit"), Prepared.Result.Check, ERECheckState::Warning);
	TestEqual(TEXT("Default material preserves every mesh slot"), Prepared.Materials.Num(), Prepared.Mesh.Materials.Num());
	TestEqual(TEXT("All original triangles preserved"), Prepared.Mesh.LODs[0].SubMeshes[0].Indices.Num(), 600);
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Tolerant_") + Token;
	TSet<FString> Completed;
	auto Result = Prepared.Result;
	if (TestTrue(TEXT("Geometry with missing MDF actually imports"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		auto* Mesh = Cast<UStaticMesh>(RE2UE::ExistingAsset(Result.MainAsset));
		if (TestNotNull(TEXT("Native static mesh exists"), Mesh))
		{
			TestEqual(TEXT("Native material slot retained"), Mesh->GetStaticMaterials().Num(), Prepared.Mesh.Materials.Num());
			auto* Material = Cast<UMaterialInstanceConstant>(Mesh->GetStaticMaterials()[0].MaterialInterface);
			if (TestNotNull(TEXT("Default material instance exists"), Material))
			{
				TestNotNull(TEXT("Parent defaults available"), Material->Parent.Get());
				TestTrue(TEXT("Absent textures do not write null overrides"), Material->TextureParameterValues.IsEmpty());
			}
		}
	}
	Entry.Type = TEXT("tex");
	Entry.Path = TEXT("environment/textures/sm82_032_nrmr.tex");
	Library.SourcePath(Entry, Root, Binding.Platform, Source, Error);
	Library.SourcePath(Entry, Binding.Root, Binding.Platform, Target, Error);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Target), true);
	if (!TestEqual(TEXT("Copy base texture"), IFileManager::Get().Copy(*Target, *Source), COPY_OK))
	{
		return false;
	}
	auto NoStream = RE2UE::Prepare(Library, Entry, Binding, true);
	TestEqual(TEXT("Missing optional streaming permits texture import"), NoStream.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Base source selected"), NoStream.Textures[0].UsedSource, Target);
	FREAssetEntry StreamEntry = Entry;
	StreamEntry.Path = TEXT("streaming") / Entry.Path;
	FString Stream;
	Library.SourcePath(StreamEntry, Binding.Root, Binding.Platform, Stream, Error);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Stream), true);
	TestTrue(TEXT("Create corrupt optional streaming companion"), FFileHelper::SaveArrayToFile(TArray<uint8>{1, 2, 3, 4}, *Stream));
	auto BadStream = RE2UE::Prepare(Library, Entry, Binding, true);
	TestEqual(TEXT("Corrupt optional streaming preserves usable base"), BadStream.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Corrupt companion is reported"), BadStream.Result.Check, ERECheckState::Warning);
	TestEqual(TEXT("Corrupt companion does not replace base"), BadStream.Textures[0].UsedSource, Target);
	TestTrue(TEXT("Corrupt companion recorded for cache invalidation"), BadStream.Files.ContainsByPredicate([&](const FREFileStamp& File) { return File.Path == Stream && File.Size == 4; }));
	TestTrue(TEXT("Corrupt required base fixture"), FFileHelper::SaveArrayToFile(TArray<uint8>{1, 2, 3, 4}, *Target));
	TestEqual(TEXT("Corrupt required primary source still fails"), RE2UE::Prepare(Library, Entry, Binding, false).Result.Outcome, EREItemOutcome::Failed);
	return true;
}
