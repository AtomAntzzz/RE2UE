#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformMisc.h"
#include "Formats/REModelPartsReader.h"
#include "Formats/REFormats.h"
#include "Import/REMeshBuilder.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Materials/Material.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "UObject/StrongObjectPtr.h"
#include "Operations/REModelPartsPreparation.h"
#include "Operations/REMaterialResolver.h"
#include "HAL/FileManager.h"
#include "Misc/ScopeExit.h"
#include "Misc/SecureHash.h"
#include "HAL/PlatformProcess.h"
#include "AssetCompilingManager.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "MeshDescription.h"
#include "Materials/MaterialInstanceConstant.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREModelPartsDefaultsTest, "RE2UE.ModelParts.DefaultRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREModelPartsDefaultsTest::RunTest(const FString&)
{
	const FGuid Visible(1, 2, 3, 4), Hidden(5, 6, 7, 8), Set(9, 10, 11, 12);
	FREModelPartsInfo Info;
	Info.DefaultRules = {{Visible, false, {Set}}, {Hidden, true, {}}};
	TArray<FREModelPart> Parts = {{0, Visible, Set}, {17, Hidden, Set}};
	TMap<int32, bool> Actual;
	FString Error;
	TestTrue(TEXT("Resolve source rules"), RE2UE::ResolveModelPartDefaults(Info, Parts, Actual, Error));
	TestTrue(TEXT("Selected set visible"), Actual.FindChecked(0));
	TestFalse(TEXT("Hidden ID comes from source, not magic 250"), Actual.FindChecked(17));
	Parts.Add({0, Hidden, Set});
	TestFalse(TEXT("Conflicting part definitions rejected"), RE2UE::ResolveModelPartDefaults(Info, Parts, Actual, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREModelPartsRealTest, "RE2UE.ModelParts.OnimushaHead", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREModelPartsRealTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_ONIMUSHA_ROOT"));
	if (Root.IsEmpty())
	{
		AddWarning(TEXT("Set RE2UE_TEST_ONIMUSHA_ROOT to the actual natives/stm directory; real fixture not executed."));
		return true;
	}
	const FString MeshPath = TEXT("art/model/character/ch0/ch001_00/10/ch001_00_10.mesh");
	TArray<uint8> Bytes;
	FString Error;
	TArray<FString> Infos;
	const FString Owner = Root / TEXT("gamedesign/action/player/_prefab/partslist/head/ch001_00_10.pfb.18");
	if (!TestTrue(TEXT("Read actual owner"), FFileHelper::LoadFileToArray(Bytes, *Owner)) ||
	    !TestTrue(TEXT("Read same-object manager"), RE2UE::ReadModelPartsOwner(Bytes, Owner, MeshPath, Infos, Error)))
	{
		return false;
	}
	TestEqual(TEXT("One source manager"), Infos.Num(), 1);
	if (Infos.Num() != 1)
	{
		return false;
	}
	TestEqual(TEXT("Exact source MPI"), Infos[0], FString(TEXT("Art/Model/Character/ch0/ch001_00/10/ch001_00_10_mpi.user")));
	TArray<FString> Dependencies;
	TestTrue(TEXT("PFB extraction follows manager reference"), RE2UE::ReadModelPartsDependencies(Bytes, Owner, Dependencies, Error));
	TestTrue(TEXT("PFB exact extracted dependency"), Dependencies == Infos);
	TArray<uint8> NotSameObject = Bytes;
	const int32 ElevenComponents = 11;
	FMemory::Memcpy(NotSameObject.GetData() + 64, &ElevenComponents, 4);
	TArray<FString> Unrelated;
	TestTrue(TEXT("Unassociated manager data remains readable"), RE2UE::ReadModelPartsOwner(NotSameObject, Owner, MeshPath, Unrelated, Error));
	TestTrue(TEXT("A manager outside this object's component range is not applied"), Unrelated.IsEmpty());
	TArray<uint8> Unknown = Bytes;
	uint64 Base = 0, Table = 0;
	FMemory::Memcpy(&Base, Unknown.GetData() + 48, 8);
	FMemory::Memcpy(&Table, Unknown.GetData() + Base + 24, 8);
	const uint32 BadCRC = 0;
	FMemory::Memcpy(Unknown.GetData() + Base + Table + 31 * 8 + 4, &BadCRC, 4);
	TestFalse(TEXT("Unknown manager CRC cannot masquerade as no manager"), RE2UE::ReadModelPartsOwner(Unknown, Owner, MeshPath, Unrelated, Error));

	FREModelPartsInfo Info;
	const FString Mpi = Root / (Infos[0] + TEXT(".3"));
	if (!FFileHelper::LoadFileToArray(Bytes, *Mpi) || !TestTrue(TEXT("MPI exact schema"), RE2UE::ReadModelPartsInfo(Bytes, Mpi, Info, Error)))
	{
		return false;
	}
	Unrelated.Reset();
	TestFalse(TEXT("USER with no manager cannot stand in for a model-parts owner"), RE2UE::ReadModelPartsOwner(Bytes, Owner, MeshPath, Unrelated, Error));
	TestFalse(TEXT("USER with no chain cannot stand in for a chain owner"), RE2UE::ReadChainOwner(Bytes, Owner, MeshPath, Unrelated, Error));
	TestTrue(TEXT("Wrong container contributes no owner evidence"), Unrelated.IsEmpty());
	Dependencies.Reset();
	TestTrue(TEXT("USER extraction follows exact external definitions"), RE2UE::ReadModelPartsDependencies(Bytes, Mpi, Dependencies, Error));
	TestEqual(TEXT("One definitions dependency"), Dependencies.Num(), 1);
	if (Dependencies.Num() == 1)
	{
		TestEqual(TEXT("Exact definitions resource"), Dependencies[0], Info.Definitions);
	}

	const FString Mpgd = Root / (Info.Definitions + TEXT(".3"));
	TArray<FREModelPart> Parts;
	if (!FFileHelper::LoadFileToArray(Bytes, *Mpgd) || !TestTrue(TEXT("MPGD exact schema"), RE2UE::ReadModelPartDefinitions(Bytes, Mpgd, Parts, Error)))
	{
		return false;
	}
	TMap<int32, bool> Visibility;
	if (!TestTrue(TEXT("Default source visibility"), RE2UE::ResolveModelPartDefaults(Info, Parts, Visibility, Error)))
	{
		return false;
	}
	TestTrue(TEXT("Part 0 visible"), Visibility.FindChecked(0));
	TestFalse(TEXT("Part 250 hidden"), Visibility.FindChecked(250));
	Bytes.Pop();
	TestFalse(TEXT("Truncated layout rejected"), RE2UE::ReadModelPartDefinitions(Bytes, Mpgd, Parts, Error));
	FREMesh Mesh;
	const FString Source = Root / (MeshPath + TEXT(".260209350"));
	if (!FFileHelper::LoadFileToArray(Bytes, *Source) || !TestTrue(TEXT("Source mesh"), RE2UE::ReadMesh(Bytes, Source, Mesh, Error)))
	{
		return false;
	}
	TestEqual(TEXT("All six LODs"), Mesh.LODs.Num(), 6);
	const int32 Triangles[] = {40348, 20173, 10085, 5042, 2521, 885}, Shell[] = {301, 301, 296, 284, 284, 278};
	for (int32 L = 0; L < Mesh.LODs.Num() && L < 6; ++L)
	{
		int32 Total = 0, HiddenCount = 0;
		for (const auto& Sub : Mesh.LODs[L].SubMeshes)
		{
			Total += Sub.Indices.Num() / 3;
			if (Sub.PartId == 250)
			{
				HiddenCount += Sub.Indices.Num() / 3;
			}
		}
		TestEqual(*FString::Printf(TEXT("LOD%d full geometry"), L), Total, Triangles[L]);
		TestEqual(*FString::Printf(TEXT("LOD%d retained shell"), L), HiddenCount, Shell[L]);
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREModelPartsSectionsTest, "RE2UE.ModelParts.SameMaterialSections", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREModelPartsSectionsTest::RunTest(const FString&)
{
	FREMesh Mesh;
	Mesh.Materials.Add(TEXT("SharedSourceMaterial"));
	Mesh.Bones.Add({TEXT("root"), -1, FMatrix44f::Identity});
	Mesh.SourceLODCount = 2;
	for (int32 L = 0; L < 2; ++L)
	{
		auto& LOD = Mesh.LODs.AddDefaulted_GetRef();
		for (int32 P = 0; P < 2; ++P)
		{
			FRESubMesh Sub;
			Sub.Material = 0;
			Sub.PartId = P ? 17 : 0;
			Sub.FirstVertex = LOD.Vertices.Num();
			Sub.VertexCount = 3;
			for (int32 V = 0; V < 3; ++V)
			{
				FREVertex Vertex{};
				Vertex.Position = FVector3f(P * 2.f + (V == 1 ? 1.f : 0.f), V == 2 ? 1.f : 0.f, 0);
				Vertex.Normal = FVector3f(0, 0, 1);
				Vertex.Tangent = FVector3f(1, 0, 0);
				Vertex.Weights[0] = 1;
				Sub.Indices.Add(LOD.Vertices.Add(Vertex));
			}
			LOD.SubMeshes.Add(MoveTemp(Sub));
		}
	}
	Mesh.DefaultPartVisibility.Add(0, true);
	Mesh.DefaultPartVisibility.Add(17, false);
	TStrongObjectPtr<USkeletalMesh> Asset(NewObject<USkeletalMesh>(GetTransientPackage()));
	TStrongObjectPtr<USkeleton> Skeleton(NewObject<USkeleton>(GetTransientPackage()));
	TArray<UMaterialInterface*> Materials = {UMaterial::GetDefaultMaterial(MD_Surface)};
	FString Error;
	if (!TestTrue(TEXT("Build preserves distinct source parts"), RE2UE::BuildSkeletal(Asset.Get(), Skeleton.Get(), Mesh, Materials, TEXT("PartsFixture.mesh"), Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Same source material has two build slots"), Asset->GetMaterials().Num(), 2);
	TestTrue(TEXT("Aliases share actual MI"), Asset->GetMaterials()[0].MaterialInterface == Asset->GetMaterials()[1].MaterialInterface);
	for (int32 L = 0; L < 2; ++L)
	{
		const auto& Model = Asset->GetImportedModel()->LODModels[L];
		const auto& Render = Asset->GetResourceForRendering()->LODRenderData[L];
		TestEqual(TEXT("Two independent sections"), Model.Sections.Num(), 2);
		TestEqual(TEXT("All source triangles retained"), Model.IndexBuffer.Num(), 6);
		for (int32 S = 0; S < Model.Sections.Num(); ++S)
		{
			const bool bHidden = Model.Sections[S].MaterialIndex == 1;
			TestEqual(TEXT("Imported default visibility"), Model.Sections[S].bDisabled, bHidden);
			TestEqual(TEXT("Persistent user section visibility"), Model.UserSectionsData.FindChecked(Model.Sections[S].OriginalDataSectionIndex).bDisabled, bHidden);
			TestEqual(TEXT("Native render visibility"), Render.RenderSections[S].bDisabled, bHidden);
		}
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREModelPartsPreparationTest, "RE2UE.ModelParts.Preparation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREModelPartsPreparationTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_ONIMUSHA_ROOT"));
	if (Root.IsEmpty())
	{
		AddWarning(TEXT("Real source fixture not executed: set RE2UE_TEST_ONIMUSHA_ROOT"));
		return true;
	}
	const FString Fixture = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/ModelParts") / FGuid::NewGuid().ToString();
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Fixture, false, true);
	};
	const FString Platform = Fixture / TEXT("natives/stm");
	const FString MeshRelative = TEXT("art/model/character/ch0/ch001_00/10/ch001_00_10.mesh.260209350");
	const FString PfbRelative = TEXT("gamedesign/action/player/_prefab/partslist/head/ch001_00_10.pfb.18");
	const FString MpiRelative = TEXT("art/model/character/ch0/ch001_00/10/ch001_00_10_mpi.user.3");
	const FString MpgdRelative = TEXT("art/model/character/ch0/ch001_00/10/ch001_00_10_mpgd.user.3");
	FREAssetLibrary Library;
	Library.Game = TEXT("ONIMUSHA");
	Library.Versions.Add(TEXT("USER_VERSION"), TEXT("3"));
	Library.Versions.Add(TEXT("MDF2_VERSION"), TEXT("51"));
	FRESourceBinding Binding;
	Binding.Root = Fixture;
	Binding.Platform = TEXT("stm");
	Binding.Game = Library.Game;
	FREPreparedAsset Raw;
	Raw.Source = Platform / MeshRelative;
	Raw.Type = TEXT("mesh");
	TArray<uint8> Bytes;
	FString Error;
	if (!FFileHelper::LoadFileToArray(Bytes, *(Root / MeshRelative)) || !RE2UE::ReadMesh(Bytes, Root / MeshRelative, Raw.Mesh, Error))
	{
		AddError(Error);
		return false;
	}
	{
		FREMaterialResolver Resolver(Platform, Library);
		auto Empty = Raw;
		RE2UE::PrepareModelParts(Empty, Library, Binding, &Resolver, false);
		TestTrue(TEXT("No owner leaves full geometry"), Empty.Mesh.DefaultPartVisibility.IsEmpty());
		TestTrue(TEXT("Negative owner lookup also requires recheck"), Empty.Result.Issues.ContainsByPredicate([](const auto& I) { return I.Code == TEXT("ModelPartsContextChecked"); }));
	}
	for (const FString& Relative : {PfbRelative, MpiRelative, MpgdRelative})
	{
		const FString Destination = Platform / Relative;
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
		if (!TestTrue(TEXT("Copy fixture only"), IFileManager::Get().Copy(*Destination, *(Root / Relative)) == COPY_OK))
		{
			return false;
		}
	}
	FREMaterialResolver Resolver(Platform, Library);
	auto Prepared = Raw;
	RE2UE::PrepareModelParts(Prepared, Library, Binding, &Resolver, false);
	if (!TestTrue(TEXT("Actual owner default applied"), Prepared.Mesh.DefaultPartVisibility.Contains(250)))
	{
		return false;
	}
	TestFalse(TEXT("Source part250 disabled"), Prepared.Mesh.DefaultPartVisibility.FindChecked(250));
	TestTrue(TEXT("Source part0 remains visible"), Prepared.Mesh.DefaultPartVisibility.FindChecked(0));
	TestEqual(TEXT("All context sources stamped"), Prepared.Files.Num(), 3);
	auto Scene = Raw;
	RE2UE::PrepareModelParts(Scene, Library, Binding, &Resolver, true);
	TestTrue(TEXT("Uninterpreted scene never inherits global prefab policy"), Scene.Mesh.DefaultPartVisibility.IsEmpty());
	TestTrue(TEXT("Scene context diagnostic"), Scene.Result.Issues.ContainsByPredicate([](const auto& I) { return I.Code == TEXT("ModelPartsSceneContext"); }));
	TestFalse(TEXT("Scene mesh remains available"), Scene.Result.Check == ERECheckState::Blocked);
	TArray<uint8> OriginalInfo, OriginalDefinitions;
	FFileHelper::LoadFileToArray(OriginalInfo, *(Root / MpiRelative));
	FFileHelper::LoadFileToArray(OriginalDefinitions, *(Root / MpgdRelative));
	TArray<uint8> NoDefault = OriginalInfo;
	NoDefault[528] = 0; // Independent oracle: _IsDefault byte.
	FFileHelper::SaveArrayToFile(NoDefault, *(Platform / MpiRelative));
	auto Unresolved = Raw;
	RE2UE::PrepareModelParts(Unresolved, Library, Binding, &Resolver, false);
	TestTrue(TEXT("No default does not invent visibility"), Unresolved.Mesh.DefaultPartVisibility.IsEmpty());
	TestFalse(TEXT("No default preserves usable mesh"), Unresolved.Result.Check == ERECheckState::Blocked);
	TestTrue(TEXT("No default is reported"), Unresolved.Result.Issues.ContainsByPredicate([](const auto& I) { return I.Code == TEXT("ModelPartsInvalid"); }));
	FFileHelper::SaveArrayToFile(OriginalInfo, *(Platform / MpiRelative));
	TArray<uint8> BadDefinitions = OriginalDefinitions;
	BadDefinitions.SetNum(BadDefinitions.Num() - 1);
	FFileHelper::SaveArrayToFile(BadDefinitions, *(Platform / MpgdRelative));
	auto Bad = Raw;
	RE2UE::PrepareModelParts(Bad, Library, Binding, &Resolver, false);
	TestTrue(TEXT("Corrupt optional USER applies no policy"), Bad.Mesh.DefaultPartVisibility.IsEmpty());
	TestFalse(TEXT("Corrupt optional USER preserves usable mesh"), Bad.Result.Check == ERECheckState::Blocked);
	TestTrue(TEXT("Corrupt optional USER reported"), Bad.Result.Issues.ContainsByPredicate([](const auto& I) { return I.Code == TEXT("ModelPartsInvalid"); }));
	FFileHelper::SaveArrayToFile(OriginalDefinitions, *(Platform / MpgdRelative));
	// Test-only equal-length edits create two real owner chains with conflicting defaults.
	auto ReplaceFixtureText = [&](TArray<uint8>& Data, const FString& Old, const FString& New)
	{
		check(Old.Len() == New.Len());
		int32 Replaced = 0;
		const int32 Size = Old.Len() * sizeof(TCHAR);
		for (int32 At = 0; At + Size <= Data.Num(); At += 2)
		{
			if (!FMemory::Memcmp(Data.GetData() + At, *Old, Size))
			{
				FMemory::Memcpy(Data.GetData() + At, *New, Size);
				++Replaced;
			}
		}
		return Replaced > 0;
	};
	TArray<uint8> AlternativeOwner;
	FFileHelper::LoadFileToArray(AlternativeOwner, *(Root / PfbRelative));
	TestTrue(TEXT("Fixture owner explicit reference replaced"), ReplaceFixtureText(AlternativeOwner, TEXT("ch001_00_10_mpi.user"), TEXT("ch001_00_10_mpj.user")));
	TArray<uint8> AlternativeInfo = OriginalInfo;
	TestTrue(TEXT("Fixture info explicit reference replaced"), ReplaceFixtureText(AlternativeInfo, TEXT("ch001_00_10_mpgd.user"), TEXT("ch001_00_10_mpge.user")));
	TArray<uint8> AlternativeDefinitions = OriginalDefinitions;
	const int32 OtherPart = 17;
	FMemory::Memcpy(AlternativeDefinitions.GetData() + 176, &OtherPart, 4);
	const FString AltOwner = Platform / FPaths::GetPath(PfbRelative) / TEXT("conflicting-owner.pfb.18");
	FFileHelper::SaveArrayToFile(AlternativeOwner, *AltOwner);
	FFileHelper::SaveArrayToFile(AlternativeInfo, *(Platform / FPaths::GetPath(MpiRelative) / TEXT("ch001_00_10_mpj.user.3")));
	FFileHelper::SaveArrayToFile(AlternativeDefinitions, *(Platform / FPaths::GetPath(MpgdRelative) / TEXT("ch001_00_10_mpge.user.3")));
	FREMaterialResolver ConflictingResolver(Platform, Library);
	auto Conflict = Raw;
	RE2UE::PrepareModelParts(Conflict, Library, Binding, &ConflictingResolver, false);
	TestTrue(TEXT("Conflicting owners apply no partial policy"), Conflict.Mesh.DefaultPartVisibility.IsEmpty());
	TestFalse(TEXT("Conflicting optional visibility preserves geometry"), Conflict.Result.Check == ERECheckState::Blocked);
	TestTrue(TEXT("Conflicting owners explicitly reported"), Conflict.Result.Issues.ContainsByPredicate([](const auto& I) { return I.Code == TEXT("ModelPartsAmbiguous"); }));

	IFileManager::Get().Delete(*(Platform / MpgdRelative));
	auto Missing = Raw;
	RE2UE::PrepareModelParts(Missing, Library, Binding, &Resolver, false);
	TestTrue(TEXT("Missing optional definitions do not guess visibility"), Missing.Mesh.DefaultPartVisibility.IsEmpty());
	TestFalse(TEXT("Missing optional definitions preserve mesh"), Missing.Result.Check == ERECheckState::Blocked);
	TestTrue(TEXT("Missing definitions reported"), Missing.Result.Issues.ContainsByPredicate([](const auto& I) { return I.Code == TEXT("ModelPartsDependencyMissing"); }));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREModelPartsReloadTest, "RE2UE.ModelParts.ReloadOnimushaHead", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREModelPartsReloadTest::RunTest(const FString&)
{
	// Intentionally pinned to the independently audited head, not a general model validator.
	const FString ManifestPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_MODELPARTS_RELOAD_MANIFEST"));
	FString Text;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestFalse(TEXT("Saved service manifest configured"), ManifestPath.IsEmpty()) || !TestTrue(TEXT("Read saved service manifest"), FFileHelper::LoadFileToString(Text, *ManifestPath)) ||
	    !TestTrue(TEXT("Parse saved service manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Manifest)))
	{
		return false;
	}
	double PID = 0;
	FString SourcePath, ObjectPath;
	if (!TestTrue(TEXT("Saving PID field"), Manifest->TryGetNumberField(TEXT("sourcePID"), PID)) || !TestTrue(TEXT("Source mesh field"), Manifest->TryGetStringField(TEXT("sourceMesh"), SourcePath)) ||
	    !TestTrue(TEXT("Saved asset field"), Manifest->TryGetStringField(TEXT("savedAsset"), ObjectPath)))
	{
		return false;
	}
	const uint32 SourcePID = uint32(PID), ReloadPID = FPlatformProcess::GetCurrentProcessId();
	if (!TestTrue(TEXT("Saving process recorded"), PID > 0 && PID == double(SourcePID)) || !TestNotEqual(TEXT("Reload is a different Editor process"), SourcePID, ReloadPID) ||
	    !TestTrue(TEXT("Actual persistent service asset"), ObjectPath.StartsWith(TEXT("/Game/"))))
	{
		return false;
	}
	FPaths::NormalizeFilename(SourcePath);
	const FString SourceSuffix = TEXT("art/model/character/ch0/ch001_00/10/ch001_00_10.mesh.260209350");
	if (!TestTrue(TEXT("Exact audited head source"), SourcePath.EndsWith(SourceSuffix)))
	{
		return false;
	}
	const FString Root = SourcePath.LeftChop(SourceSuffix.Len());
	TArray<uint8> Bytes;
	FString Error;
	FREMesh Source;
	if (!TestTrue(TEXT("Read source geometry"), FFileHelper::LoadFileToArray(Bytes, *SourcePath)))
	{
		return false;
	}
	const FSHAHash SourceHash = FSHA1::HashBuffer(Bytes.GetData(), Bytes.Num());
	if (!TestTrue(TEXT("Independent source byte identity"), SourceHash.ToString().Equals(TEXT("0155656a72a306e7cee2974a43fd13cbd15abd2b"), ESearchCase::IgnoreCase)) ||
	    !TestTrue(TEXT("Parse original geometry"), RE2UE::ReadMesh(Bytes, SourcePath, Source, Error)))
	{
		AddError(Error);
		return false;
	}
	const FString Owner = Root / TEXT("gamedesign/action/player/_prefab/partslist/head/ch001_00_10.pfb.18");
	TArray<FString> Infos;
	if (!TestTrue(TEXT("Read actual owning PFB"), FFileHelper::LoadFileToArray(Bytes, *Owner)) ||
	    !TestTrue(TEXT("Same-object manager source"), RE2UE::ReadModelPartsOwner(Bytes, Owner, FPaths::GetBaseFilename(SourceSuffix, false), Infos, Error)) ||
	    !TestEqual(TEXT("One actual parts info"), Infos.Num(), 1))
	{
		return false;
	}
	const FString InfoPath = Root / (Infos[0] + TEXT(".3"));
	FREModelPartsInfo Info;
	if (!TestTrue(TEXT("Read actual MPI"), FFileHelper::LoadFileToArray(Bytes, *InfoPath)) || !TestTrue(TEXT("Exact MPI"), RE2UE::ReadModelPartsInfo(Bytes, InfoPath, Info, Error)))
	{
		return false;
	}
	const FString DefPath = Root / (Info.Definitions + TEXT(".3"));
	TArray<FREModelPart> Definitions;
	if (!TestTrue(TEXT("Read actual MPGD"), FFileHelper::LoadFileToArray(Bytes, *DefPath)) || !TestTrue(TEXT("Exact MPGD"), RE2UE::ReadModelPartDefinitions(Bytes, DefPath, Definitions, Error)))
	{
		return false;
	}
	TMap<int32, bool> Defaults;
	if (!TestTrue(TEXT("Resolve actual default rules"), RE2UE::ResolveModelPartDefaults(Info, Definitions, Defaults, Error)) || !TestEqual(TEXT("Two source default groups"), Defaults.Num(), 2) ||
	    !TestTrue(TEXT("Source visible part0"), Defaults.Contains(0) && Defaults.FindChecked(0)) || !TestTrue(TEXT("Source hidden part250"), Defaults.Contains(250) && !Defaults.FindChecked(250)))
	{
		return false;
	}
	TStrongObjectPtr<USkeletalMesh> Asset(LoadObject<USkeletalMesh>(nullptr, *ObjectPath));
	if (!TestNotNull(TEXT("Load saved service SkeletalMesh"), Asset.Get()) || !TestEqual(TEXT("Pinned saved identity"), Asset->GetPathName(), ObjectPath))
	{
		return false;
	}
	FAssetCompilingManager::Get().FinishCompilationForObjects({Asset.Get()});
	const auto* Imported = Asset->GetImportedModel();
	const auto* Render = Asset->GetResourceForRendering();
	if (!TestNotNull(TEXT("Imported model survives reload"), Imported) || !TestNotNull(TEXT("Native render data survives reload"), Render) ||
	    !TestEqual(TEXT("Source six LODs"), Source.LODs.Num(), 6) || !TestEqual(TEXT("Saved six imported LODs"), Imported->LODModels.Num(), 6) ||
	    !TestEqual(TEXT("Saved six render LODs"), Render->LODRenderData.Num(), 6) || !TestEqual(TEXT("Source nine materials"), Source.Materials.Num(), 9) ||
	    !TestEqual(TEXT("Saved ten slots including independent shell"), Asset->GetMaterials().Num(), 10))
	{
		return false;
	}
	for (int32 M = 0; M < Source.Materials.Num(); ++M)
	{
		TestEqual(TEXT("Original material slots retained"), Asset->GetMaterials()[M].ImportedMaterialSlotName, FName(Source.Materials[M]));
	}
	TestEqual(TEXT("Independent part250 material alias"), Asset->GetMaterials()[9].ImportedMaterialSlotName, FName(Source.Materials[0] + TEXT("__REPart_250")));
	TestNotNull(TEXT("Real eyelash material instance"), Cast<UMaterialInstanceConstant>(Asset->GetMaterials()[0].MaterialInterface));
	TestTrue(TEXT("Part0 and part250 use the same MI"), Asset->GetMaterials()[0].MaterialInterface == Asset->GetMaterials()[9].MaterialInterface);
	const FString Metadata = Asset->GetOutermost()->GetMetaData().GetValue(Asset.Get(), TEXT("RE2UE.ModelParts"));
	TArray<FString> MetadataLines;
	Metadata.ParseIntoArrayLines(MetadataLines, true);
	int32 ExpectedMetadataLines = 0;
	const int32 ExpectedTriangles[] = {40348, 20173, 10085, 5042, 2521, 885}, ExpectedShell[] = {301, 301, 296, 284, 284, 278};
	for (int32 L = 0; L < 6; ++L)
	{
		const auto& Model = Imported->LODModels[L];
		const auto& Native = Render->LODRenderData[L];
		const auto* Description = Asset->GetMeshDescription(L);
		if (!TestNotNull(TEXT("Original mesh description retained"), Description) || !TestEqual(TEXT("Imported/render section counts agree"), Model.Sections.Num(), Native.RenderSections.Num()))
		{
			return false;
		}
		TestEqual(*FString::Printf(TEXT("LOD%d authored triangle count"), L), Description->Triangles().Num(), ExpectedTriangles[L]);
		TestEqual(*FString::Printf(TEXT("LOD%d imported triangle count"), L), Model.IndexBuffer.Num() / 3, ExpectedTriangles[L]);
		int32 SourceTriangles = 0, SourceEyelashes = 0, SourceShell = 0;
		for (const auto& Sub : Source.LODs[L].SubMeshes)
		{
			SourceTriangles += Sub.Indices.Num() / 3;
			if (Sub.PartId == 250)
			{
				SourceShell += Sub.Indices.Num() / 3;
			}
			if (Sub.PartId == 0 && Sub.Material == 0)
			{
				SourceEyelashes += Sub.Indices.Num() / 3;
			}
		}
		TestEqual(TEXT("Independent full source geometry"), SourceTriangles, ExpectedTriangles[L]);
		TestEqual(TEXT("Independent shell geometry"), SourceShell, ExpectedShell[L]);
		int32 NativeTriangles = 0, HiddenTriangles = 0, EyelashTriangles = 0;
		for (int32 S = 0; S < Model.Sections.Num(); ++S)
		{
			const auto& Section = Model.Sections[S];
			const auto& RenderSection = Native.RenderSections[S];
			if (!TestTrue(TEXT("Section material maps to retained slots"), Section.MaterialIndex < 10))
			{
				return false;
			}
			const bool bShell = Section.MaterialIndex == 9;
			const int32 Part = bShell ? 250 : 0, OriginalMaterial = bShell ? 0 : Section.MaterialIndex;
			TestEqual(TEXT("Imported section default"), Section.bDisabled, !Defaults.FindChecked(Part));
			const auto* User = Model.UserSectionsData.Find(Section.OriginalDataSectionIndex);
			if (!TestNotNull(TEXT("Saved user section record"), User))
			{
				return false;
			}
			TestEqual(TEXT("Saved user default"), User->bDisabled, bShell);
			TestEqual(TEXT("Render default"), RenderSection.bDisabled, bShell);
			TestEqual(TEXT("Render material identity"), RenderSection.MaterialIndex, Section.MaterialIndex);
			TestEqual(TEXT("Render triangles match imported section"), RenderSection.NumTriangles, Section.NumTriangles);
			NativeTriangles += RenderSection.NumTriangles;
			if (bShell)
			{
				HiddenTriangles += RenderSection.NumTriangles;
			}
			if (Section.MaterialIndex == 0)
			{
				EyelashTriangles += RenderSection.NumTriangles;
			}
			const FString Expected = FString::Printf(TEXT("RE2UE.Part.LOD%d.Section%d=Part=%d;Material=%d;DefaultVisible=%d"), L, S, Part, OriginalMaterial, !bShell);
			TestTrue(TEXT("Saved metadata matches source part and section"), MetadataLines.Contains(Expected));
			++ExpectedMetadataLines;
		}
		TestEqual(TEXT("Complete native triangle count"), NativeTriangles, ExpectedTriangles[L]);
		TestEqual(TEXT("Only source shell triangles disabled"), HiddenTriangles, ExpectedShell[L]);
		TestEqual(TEXT("Real eyelashes retained and enabled"), EyelashTriangles, SourceEyelashes);
	}
	TestEqual(TEXT("No stale metadata sections"), MetadataLines.Num(), ExpectedMetadataLines);
	AddInfo(FString::Printf(TEXT("ModelParts independent reload: saved PID %u, reload PID %u, asset %s; source default0/250, six LODs, original/user/render visibility and same-MI aliases checked"),
	    SourcePID,
	    ReloadPID,
	    *ObjectPath));
	return !HasAnyErrors();
}
#endif
