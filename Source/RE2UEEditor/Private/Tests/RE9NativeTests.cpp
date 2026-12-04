#include "Import/REAssetBuilder.h"
#include "Animation/Skeleton.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "AssetCompilingManager.h"
#include "StaticMeshResources.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Misc/AutomationTest.h"
#include "Misc/SecureHash.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace
{
TArray<TSharedPtr<FJsonValue>> JsonStrings(const TArray<FString>& Values)
{
	TArray<TSharedPtr<FJsonValue>> Array;
	for (const auto& Value : Values) Array.Add(MakeShared<FJsonValueString>(Value));
	return Array;
}

TArray<FString> DescribeSavedMesh(UObject* Asset)
{
	TArray<FString> Rows;
	FAssetCompilingManager::Get().FinishCompilationForObjects({Asset});
	if (auto* Mesh = Cast<USkeletalMesh>(Asset))
	{
		Rows.Add(Mesh->GetSkeleton()->GetPathName());
		for (const auto& Slot : Mesh->GetMaterials()) Rows.Add(Slot.MaterialSlotName.ToString() + TEXT("=") + GetPathNameSafe(Slot.MaterialInterface));
		for (const auto& LOD : Mesh->GetResourceForRendering()->LODRenderData)
		{
			Rows.Add(FString::Printf(TEXT("vertices=%u uv=%u"), LOD.GetNumVertices(), LOD.GetNumTexCoords()));
			const auto* Weights = LOD.GetSkinWeightVertexBuffer();
			FSHA1 Skin;
			uint32 WeightedVertices = 0;
			for (uint32 Vertex = 0; Vertex < Weights->GetNumVertices(); ++Vertex)
			{
				uint32 Total = 0;
				for (uint32 Influence = 0; Influence < Weights->GetMaxBoneInfluences(); ++Influence)
				{
					const uint32 Pair[] = { Weights->GetBoneIndex(Vertex, Influence), Weights->GetBoneWeight(Vertex, Influence) };
					Skin.Update(reinterpret_cast<const uint8*>(Pair), sizeof(Pair));
					Total += Pair[1];
				}
				WeightedVertices += Total > 0;
			}
			Skin.Final();
			FSHAHash Hash;
			Skin.GetHash(Hash.Hash);
			Rows.Add(FString::Printf(TEXT("weighted=%u/%u sha1=%s"), WeightedVertices, LOD.GetNumVertices(), *Hash.ToString()));
			for (const auto& Section : LOD.RenderSections) Rows.Add(FString::Printf(TEXT("slot=%d triangles=%u"), Section.MaterialIndex, Section.NumTriangles));
		}
	}
	else if (auto* Static = Cast<UStaticMesh>(Asset))
	{
		for (const auto& Slot : Static->GetStaticMaterials()) Rows.Add(Slot.MaterialSlotName.ToString() + TEXT("=") + GetPathNameSafe(Slot.MaterialInterface));
		for (const auto& LOD : Static->GetRenderData()->LODResources)
		{
			Rows.Add(FString::Printf(TEXT("vertices=%u uv=%u"), LOD.GetNumVertices(), LOD.GetNumTexCoords()));
			for (const auto& Section : LOD.Sections) Rows.Add(FString::Printf(TEXT("slot=%d triangles=%u"), Section.MaterialIndex, Section.NumTriangles));
		}
	}
	return Rows;
}
// Seed an incomplete output set using one real source record, then import the complete MDF.
bool ExerciseStandaloneMdf(FAutomationTestBase& Test, FREPreparedAsset& Prepared, FREOperationRequest Request)
{
	const int32 Beard = Prepared.Materials.IndexOfByPredicate([](const FREPreparedMaterial& M) { return M.Data.Name == TEXT("Beard_A_Mat"); });
	if (!Test.TestTrue(TEXT("Independent MDF has the reference beard and multiple slots"), Beard >= 0 && Prepared.Materials.Num() > 1)) return false;
	const auto& Material = Prepared.Materials[Beard];
	Test.TestEqual(TEXT("Standalone AO keeps source UV1"), Material.Scalars.FindChecked(TEXT("UseAOUV1")), 1.f);
	Test.TestEqual(TEXT("Standalone base keeps source UV0"), Material.Scalars.FindChecked(TEXT("UseBaseUV1")), 0.f);
	const float SourceRoughness = Material.Scalars.FindChecked(TEXT("RoughnessScale"));
	Request.FlatTarget /= TEXT("Workflow_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TArray<FREPreparedMaterial> Full = MoveTemp(Prepared.Materials);
	Prepared.Materials.Add(Full[Beard]);
	TSet<FString> Completed;
	auto Result = Prepared.Result;
	if (!Test.TestTrue(TEXT("Save first native material"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	auto* First = Cast<UMaterialInstanceConstant>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!Test.TestNotNull(TEXT("Saved first MI"), First)) return false;
	const FMaterialParameterInfo Parameter(TEXT("RoughnessScale"));
	First->SetScalarParameterValueEditorOnly(Parameter, .3721f);
	Prepared.Materials = MoveTemp(Full);
	Request.bReplaceExisting = false;
	Completed.Reset();
	Result = Prepared.Result;
	if (!Test.TestTrue(TEXT("Complete partial material set"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	for (const auto& Slot : Prepared.Materials)
	{
		const FString Package = RE2UE::MaterialTargetPackage(Request, Prepared.LogicalPath, Slot.Data.Name);
		Test.TestTrue(Package + TEXT(" saved"), FPackageName::DoesPackageExist(Package));
	}
	float Value = 0.f;
	Test.TestTrue(TEXT("Read user roughness"), First->GetScalarParameterValue(Parameter, Value));
	Test.TestEqual(TEXT("Keep existing user value"), Value, .3721f);
	Request.bReplaceExisting = true;
	Completed.Reset();
	Result = Prepared.Result;
	if (!Test.TestTrue(TEXT("Override independent MDF"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	Test.TestTrue(TEXT("Read refreshed roughness"), First->GetScalarParameterValue(Parameter, Value));
	Test.TestEqual(TEXT("Override restores actual source roughness"), Value, SourceRoughness);
	// No empty MDF exists in this release. Exercise the 16-byte empty MDF51 boundary.
	TArray<uint8> Header = { 'M', 'D', 'F', 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	TArray<FREMaterial> Empty;
	FString Error;
	if (!Test.TestTrue(TEXT("Empty MDF51 parses"), RE2UE::ReadMdf(Header, Prepared.Source, Empty, Error) && Empty.IsEmpty())) return false;
	Prepared.Materials.Reset();
	Result = Prepared.Result;
	Completed.Reset();
	Test.TestFalse(TEXT("Reject empty MDF51"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	return Test.TestTrue(TEXT("Return empty MDF diagnostic"), Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("EmptyMaterialFile"); }));
}

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9NativeImportTest, "RE2UE.RE9.Native.Import", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9NativeImportTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_NATIVE"));
	FString Text;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Read RE9 native fixtures"), FFileHelper::LoadFileToString(Text, *Manifest) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input))) return false;
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("RE9");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("250925211")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("250813143")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Binding.Id = Library.Id;
	Binding.Platform = TEXT("stm");
	Binding.Root = Input->GetStringField(TEXT("root"));
	TArray<TSharedPtr<FJsonValue>> Results;
	FString Skeleton;
	for (const auto& Value : Input->GetArrayField(TEXT("samples")))
	{
		const auto& Spec = Value->AsObject();
		FREAssetEntry Entry;
		Entry.Key = Entry.Path = Spec->GetStringField(TEXT("path"));
		Entry.Type = FPaths::GetExtension(Entry.Path);
		FREOperationRequest Request;
		Request.Mode = EREImportMode::Flat;
		Request.BindingId = Request.LibraryId = Library.Id;
		Request.FlatTarget = TEXT("/Game/RE9Acceptance") / Spec->GetStringField(TEXT("folder"));
		if (Spec->HasField(TEXT("originalPath")))
		{
			Request.Mode = EREImportMode::OriginalPath;
			Request.ImportRoot = Request.FlatTarget;
		}
		FString Mdf, Role;
		Spec->TryGetStringField(TEXT("mdf"), Mdf);
		Spec->TryGetStringField(TEXT("skeleton"), Role);
		Request.bReplaceExisting = true;
		if (Role == TEXT("share") || Role == TEXT("reject"))
		{
			if (!TestFalse(TEXT("Reference skeleton was saved"), Skeleton.IsEmpty())) continue;
			Request.MeshSkeleton = Skeleton;
		}
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, Mdf, false, EREMeshReadMode::Full, false, &Request);
		auto Result = Prepared.Result;
		TSet<FString> Completed;
		const bool bImported = Result.Outcome == EREItemOutcome::Validated && RE2UE::ImportPrepared(Prepared, Request, Completed, Result);
		TArray<FString> Issues;
		for (const auto& Issue : Result.Issues) Issues.Add(Issue.Code + TEXT(": ") + Issue.Message);
		if (Role == TEXT("reject"))
		{
			TestFalse(TEXT("Incompatible skeleton refused"), bImported);
			TestTrue(TEXT("Refused at skeleton preflight"), Result.Issues.ContainsByPredicate([](const FREIssue& I){ return I.Code == TEXT("InvalidMeshSkeleton") && I.Stage == TEXT("Preflight"); }));
			continue;
		}
		if (!TestTrue(Entry.Path + TEXT(" ") + FString::Join(Issues, TEXT(", ")), bImported)) continue;
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("path"), Entry.Path);
		Row->SetStringField(TEXT("asset"), Result.MainAsset);
		Row->SetArrayField(TEXT("issues"), JsonStrings(Issues));
		Row->SetArrayField(TEXT("assets"), JsonStrings(Result.Assets));
		if (Entry.Type == TEXT("mesh"))
		{
			auto* Mesh = RE2UE::ExistingAsset(Result.MainAsset);
			if (!TestNotNull(Entry.Path, Mesh)) continue;
			Row->SetArrayField(TEXT("mesh"), JsonStrings(DescribeSavedMesh(Mesh)));
			auto* Skinned = Cast<USkeletalMesh>(Mesh);
			if (!Role.IsEmpty() && TestNotNull(TEXT("Native skeletal mesh"), Skinned))
			{
				if (Role == TEXT("owner")) Skeleton = Skinned->GetSkeleton()->GetPathName();
				else
				{
					TestEqual(TEXT("Second mesh uses specified skeleton"), Skinned->GetSkeleton()->GetPathName(), Skeleton);
					TestFalse(TEXT("Second mesh generated no other skeleton"), Result.Assets.ContainsByPredicate([](const FString& Path) { return FPaths::GetCleanFilename(Path).StartsWith(TEXT("SKEL_")); }));
				}
			}
			TestEqual(TEXT("All source LODs"), Skinned ? Skinned->GetLODNum() : CastChecked<UStaticMesh>(Mesh)->GetNumLODs(), Prepared.Mesh.LODs.Num());
		}
		if (Spec->HasField(TEXT("workflow"))) ExerciseStandaloneMdf(*this, Prepared, Request);
		Results.Add(MakeShared<FJsonValueObject>(Row));
		FJsonSerializer::Serialize(Results, TJsonWriterFactory<>::Create(&Text));
		if (!TestTrue(TEXT("Save native import evidence"), FFileHelper::SaveStringToFile(Text, *(Manifest + TEXT(".results.json"))))) return false;
		CollectGarbage(RF_NoFlags);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9MeshReloadTest, "RE2UE.RE9.Native.Reload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9MeshReloadTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_NATIVE")) + TEXT(".results.json");
	FString Text;
	TArray<TSharedPtr<FJsonValue>> Rows;
	if (!TestTrue(TEXT("Read saved import results"), FFileHelper::LoadFileToString(Text, *Manifest) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rows))) return false;
	int32 Meshes = 0;
	for (const auto& Row : Rows)
	{
		TArray<FString> Expected;
		if (!Row->AsObject()->TryGetStringArrayField(TEXT("mesh"), Expected)) continue;
		const FString Package = Row->AsObject()->GetStringField(TEXT("asset"));
		auto* Mesh = RE2UE::ExistingAsset(Package);
		if (TestNotNull(Package, Mesh)) TestTrue(Package + TEXT(" full mesh snapshot"), DescribeSavedMesh(Mesh) == Expected);
		++Meshes;
	}
	return TestTrue(TEXT("Reloaded model collection"), Meshes > 0);
}
