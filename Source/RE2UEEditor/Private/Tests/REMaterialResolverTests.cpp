#include "Misc/AutomationTest.h"
#include "Operations/REMaterialResolver.h"
#include "Operations/REValidation.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

namespace
{
	template <typename T> void Put(TArray<uint8>& Bytes, int32 Offset, T Value)
	{
		FMemory::Memcpy(Bytes.GetData() + Offset, &Value, sizeof(T));
	}

	uint64 AppendWide(TArray<uint8>& Bytes, const FString& Text)
	{
		if (Bytes.Num() % 2)
		{
			Bytes.Add(0);
		}
		const uint64 Offset = Bytes.Num();
		for (TCHAR C : Text)
		{
			const uint16 Value = uint16(C);
			Bytes.Append(reinterpret_cast<const uint8*>(&Value), 2);
		}
		Bytes.AddZeroed(2);
		return Offset;
	}

	bool SaveMdf(const FString& Path, const TArray<FREMaterial>& Materials)
	{
		TArray<uint8> Bytes;
		Bytes.AddZeroed(16 + Materials.Num() * 108);
		Put<uint32>(Bytes, 0, 0x0046444d);
		Put<uint16>(Bytes, 4, 1);
		Put<uint16>(Bytes, 6, uint16(Materials.Num()));
		for (int32 I = 0; I < Materials.Num(); ++I)
		{
			const FREMaterial& Material = Materials[I];
			const int32 H = 16 + I * 108;
			Put<uint32>(Bytes, H + 16, Material.Parameters.Num());
			Put<uint32>(Bytes, H + 20, Material.Textures.Num());
			Put<uint32>(Bytes, H + 40, Material.Flags);
			// Real MDF51 records are immediately followed by the first texture table.
			const int32 Textures = Bytes.AddZeroed(Material.Textures.Num() * 32);
			const int32 Properties = Bytes.AddZeroed(Material.Parameters.Num() * 24);
			Put<uint64>(Bytes, H + 60, Properties);
			Put<uint64>(Bytes, H + 68, Textures);
			const int32 Data = Bytes.Num();
			Put<uint64>(Bytes, H + 84, Data);
			int32 J = 0;
			for (const auto& Parameter : Material.Parameters)
			{
				Put<uint32>(Bytes, Properties + J * 24 + 16, Bytes.Num() - Data);
				Put<uint32>(Bytes, Properties + J * 24 + 20, Parameter.Value.Num());
				Bytes.Append(reinterpret_cast<const uint8*>(Parameter.Value.GetData()), Parameter.Value.Num() * sizeof(float));
				++J;
			}
			Put<uint32>(Bytes, H + 12, Bytes.Num() - Data);
			J = 0;
			for (const auto& Parameter : Material.Parameters)
			{
				const uint64 Name = AppendWide(Bytes, Parameter.Key);
				Put<uint64>(Bytes, Properties + J++ * 24, Name);
			}
			J = 0;
			for (const auto& Texture : Material.Textures)
			{
				const uint64 Slot = AppendWide(Bytes, Texture.Key);
				const uint64 File = AppendWide(Bytes, Texture.Value);
				Put<uint64>(Bytes, Textures + J * 32, Slot);
				Put<uint64>(Bytes, Textures + J++ * 32 + 16, File);
			}
			const uint64 Name = AppendWide(Bytes, Material.Name);
			const uint64 Master = AppendWide(Bytes, Material.Master);
			Put<uint64>(Bytes, H, Name);
			Put<uint64>(Bytes, H + 92, Master);
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Bytes, *Path);
	}

	bool SaveResources(const FString& Path, const TArray<FString>& Resources, bool bScene)
	{
		const int32 HeaderSize = bScene ? 64 : 56;
		TArray<uint8> Bytes;
		Bytes.AddZeroed(HeaderSize + Resources.Num() * 8);
		Put<uint32>(Bytes, 0, bScene ? 0x004e4353 : 0x00424650);
		Put<uint32>(Bytes, 8, Resources.Num());
		Put<uint64>(Bytes, 32, HeaderSize);
		for (int32 I = 0; I < Resources.Num(); ++I)
		{
			const uint64 Offset = AppendWide(Bytes, Resources[I]);
			Put<uint64>(Bytes, HeaderSize + I * 8, Offset);
		}
		Put<uint64>(Bytes, bScene ? 56 : 48, Bytes.Num());
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Bytes, *Path);
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialResolverTest, "RE2UE.Operations.MaterialResourceAssociation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialResolverTest::RunTest(const FString&)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/MaterialResolver") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	FREMaterial A;
	A.Name = TEXT("sm10_128_00___sm10_128_02___road");
	A.Master = TEXT("MaterialShader/Master/Env_Default.mmtr");
	A.Textures.Add(TEXT("BaseMap"), TEXT("environment/road.tex"));
	A.Parameters.Add(TEXT("Roughness"), {0.5f});
	A.Parameters.Add(TEXT("BaseColor"), {1, 0, 0, 1});
	FREMaterial B = A;
	B.Name = TEXT("stone");
	FREMaterial Reordered = A;
	Reordered.Parameters.Reset();
	Reordered.Parameters.Add(TEXT("BaseColor"), {1, 0, 0, 1});
	Reordered.Parameters.Add(TEXT("Roughness"), {0.5f});
	FREMaterial Different = A;
	Different.Parameters[TEXT("Roughness")][0] = 0.9f;
	const FString First = Root / TEXT("appdata/splinematerials/aaa.mdf2.51");
	const FString Second = Root / TEXT("appdata/splinematerials/bbb.mdf2.51");
	const FString Partial = Root / TEXT("appdata/splinematerials/partial.mdf2.51");
	const FString Variant = Root / TEXT("appdata/splinematerials/variant.mdf2.51");
	TestTrue(TEXT("Write shared material"), SaveMdf(First, {A, B}));
	TestTrue(TEXT("Write equivalent material with different parameter order"), SaveMdf(Second, {Reordered, B}));
	TestTrue(TEXT("Write partial name collision"), SaveMdf(Partial, {Different}));
	TestTrue(TEXT("Write actual variant"), SaveMdf(Variant, {Different, B}));
	TestTrue(TEXT("Write scene resource references"),
	    SaveResources(Root / TEXT("scene/road.scn.21"),
	        {TEXT("generated/road.mesh"), TEXT("appdata/splinematerials/aaa.mdf2"), TEXT("appdata/splinematerials/bbb.mdf2"), TEXT("appdata/splinematerials/partial.mdf2")},
	        true));
	TestTrue(TEXT("Write prefab with conflicting variants"),
	    SaveResources(Root / TEXT("prefab/variant.pfb.18"), {TEXT("generated/variant.mesh"), TEXT("appdata/splinematerials/aaa.mdf2"), TEXT("appdata/splinematerials/variant.mdf2")}, false));
	FREMaterial Generic = A;
	Generic.Name = TEXT("lambert6");
	TestTrue(TEXT("Write unrelated unique generic name"), SaveMdf(Root / TEXT("unrelated/only.mdf2.51"), {Generic}));
	FREAssetLibrary Library;
	Library.Versions.Add(TEXT("MDF2_VERSION"), TEXT("51"));
	FREMaterialResolver Resolver(Root, Library);
	TMap<FString, FREMaterial> Resolved;
	TArray<FString> Sources, Ambiguous;
	TestTrue(TEXT("Shared resources with complete matching names resolve"), Resolver.Resolve(Root / TEXT("generated/road.mesh.260421070"), {A.Name, B.Name}, Resolved, Sources, Ambiguous));
	TestEqual(TEXT("Both slots recovered"), Resolved.Num(), 2);
	TestEqual(TEXT("Equivalent candidates are not ambiguous"), Ambiguous.Num(), 0);
	if (const FREMaterial* Found = Resolved.Find(A.Name))
	{
		TestEqual(TEXT("Incomplete-name candidate cannot replace correct material"), Found->Parameters.FindChecked(TEXT("Roughness"))[0], 0.5f);
	}
	TestTrue(TEXT("At least one actual MDF source recorded"), Sources.Contains(First));
	TestTrue(TEXT("Unchanged slot can resolve despite another ambiguous slot"), Resolver.Resolve(Root / TEXT("generated/variant.mesh.260421070"), {A.Name, B.Name}, Resolved, Sources, Ambiguous));
	TestEqual(TEXT("Only unchanged slot recovered"), Resolved.Num(), 1);
	TestTrue(TEXT("Different parameter content remains ambiguous"), Ambiguous.Contains(A.Name));
	TestTrue(TEXT("Unchanged material retained"), Resolved.Contains(B.Name));
	TestFalse(TEXT("Unique global generic name without resource evidence is not used"), Resolver.Resolve(Root / TEXT("vfx/enchant.mesh.260421070"), {Generic.Name}, Resolved, Sources, Ambiguous));
	TestEqual(TEXT("Previous call results cleared"), Resolved.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialResolverBoundaryTest, "RE2UE.Operations.MaterialResourceBoundary", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialResolverBoundaryTest::RunTest(const FString&)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/MaterialResolverBoundary") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	TestTrue(TEXT("Write resource traversal fixture"), SaveResources(Root / TEXT("bad.pfb.18"), {TEXT("mesh/test.mesh"), TEXT("../outside.mdf2")}, false));
	TArray<uint8> Truncated;
	Truncated.AddZeroed(64);
	Put<uint32>(Truncated, 0, 0x004e4353);
	Put<uint32>(Truncated, 8, 2);
	Put<uint64>(Truncated, 32, 1000);
	Put<uint64>(Truncated, 56, 64);
	TestTrue(TEXT("Write truncated resource table"), FFileHelper::SaveArrayToFile(Truncated, *(Root / TEXT("truncated.scn.21"))));
	FREAssetLibrary Library;
	Library.Versions.Add(TEXT("MDF2_VERSION"), TEXT("51"));
	FREMaterialResolver Resolver(Root, Library);
	TMap<FString, FREMaterial> Resolved;
	TArray<FString> Sources, Ambiguous;
	TestFalse(TEXT("Invalid resource metadata cannot produce materials"), Resolver.Resolve(Root / TEXT("mesh/test.mesh.260421070"), {TEXT("Material")}, Resolved, Sources, Ambiguous));
	TestEqual(TEXT("Both boundary errors reported"), Resolver.GetDiagnostics().Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialResourceVersionTest, "RE2UE.Operations.MaterialResourceVersions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialResourceVersionTest::RunTest(const FString&)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/MaterialResourceVersions") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	FREMaterial Material;
	Material.Name = TEXT("OriginalMaterial");
	Material.Master = TEXT("MaterialShader/Master/Env_Default.mmtr");
	const FString Mdf = Root / TEXT("shared/original.mdf2.51");
	TestTrue(TEXT("Write original version material"), SaveMdf(Mdf, {Material}));
	TestTrue(TEXT("Write resource association"), SaveResources(Root / TEXT("scene/association.scn.21"), {TEXT("model/hero.mesh"), TEXT("shared/original.mdf2")}, true));
	FREAssetLibrary Library;
	Library.Id = TEXT("Mixed");
	Library.Game = TEXT("Mixed");
	Library.Versions.Add(TEXT("MDF2_VERSION"), TEXT("45"));
	const FString Header = TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\tVersion\n");
	const FString Original = TEXT("shared/original.mdf2\tOriginal\t\t\t\t\t51\n");
	FString Error;
	if (!TestTrue(TEXT("Catalog retains original material version"), Library.ParseCatalog(Header + Original, Error))) return false;
	FREMaterialResolver Resolver(Root, Library);
	TMap<FString, FREMaterial> Resolved;
	TArray<FString> Sources, Ambiguous;
	TestTrue(TEXT("Resource reference uses entry version despite different global suffix"), Resolver.Resolve(Root / TEXT("model/hero.mesh.241111606"), {Material.Name}, Resolved, Sources, Ambiguous));
	TestTrue(TEXT("Original material source recorded"), Sources.Contains(Mdf));
	TestEqual(TEXT("Version-aware association has no diagnostic"), Resolver.GetDiagnostics().Num(), 0);
	if (!TestTrue(TEXT("Two actual versions can coexist in the catalog"), Library.ParseCatalog(Header + Original + TEXT("shared/original.mdf2\tNew\t\t\t\t\t45\n"), Error))) return false;
	FREMaterialResolver AmbiguousResolver(Root, Library);
	TestFalse(TEXT("Unversioned resource with two versions cannot silently choose global suffix"), AmbiguousResolver.Resolve(Root / TEXT("model/hero.mesh.241111606"), {Material.Name}, Resolved, Sources, Ambiguous));
	TestTrue(TEXT("Version ambiguity is explicitly reported"), AmbiguousResolver.GetDiagnostics().ContainsByPredicate([](const FString& Message) { return Message.Contains(TEXT("Ambiguous source versions")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESiblingMaterialAmbiguityTest, "RE2UE.Operations.SiblingMaterialAmbiguity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESiblingMaterialAmbiguityTest::RunTest(const FString&)
{
	const FString SourceRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	const FString LogicalMesh = TEXT("environment/props/sm8x/sm80/sm80_253/sm80_253_00.mesh");
	TArray<uint8> MeshBytes;
	if (!TestTrue(TEXT("Read real one-slot sm80_253_00 mesh"), FFileHelper::LoadFileToArray(MeshBytes, *(SourceRoot / TEXT("natives/stm") / (LogicalMesh + TEXT(".260421070"))))))
	{
		return false;
	}
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/SiblingMaterial") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	const FString PlatformRoot = Root / TEXT("natives/stm");
	const FString Directory = PlatformRoot / FPaths::GetPath(LogicalMesh);
	IFileManager::Get().MakeDirectory(*Directory, true);
	TestTrue(TEXT("Write isolated mesh"), FFileHelper::SaveArrayToFile(MeshBytes, *(PlatformRoot / (LogicalMesh + TEXT(".260421070")))));
	FREMaterial A;
	A.Name = TEXT("tx_044");
	A.Master = TEXT("MaterialShader/Master/Env_Default.mmtr");
	A.Parameters.Add(TEXT("BaseColor"), {1, 0, 0, 1});
	A.Parameters.Add(TEXT("Roughness"), {0.2f});
	FREMaterial B = A;
	B.Parameters[TEXT("Roughness")][0] = 0.8f;
	const FString First = Directory / TEXT("sm80_253_01.mdf2.51");
	const FString Second = Directory / TEXT("sm80_253_02.mdf2.51");
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FREAssetEntry Entry;
	Entry.Key = LogicalMesh;
	Entry.Path = LogicalMesh;
	Entry.Type = TEXT("mesh");
	Entry.Version = TEXT("260421070");
	FRESourceBinding Binding;
	Binding.Id = TEXT("DD2");
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = Root;
	const auto MissingMdf = RE2UE::Prepare(Library, Entry, Binding, false);
	TestEqual(TEXT("Missing optional MDF still validates geometry"), MissingMdf.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Missing optional MDF retains an explicit warning"), MissingMdf.Result.Check, ERECheckState::Warning);
	TestEqual(TEXT("Missing optional MDF retains every material slot"), MissingMdf.Materials.Num(), MissingMdf.Mesh.Materials.Num());
	TestTrue(TEXT("Write first equally ranked sibling"), SaveMdf(First, {A}));
	TestTrue(TEXT("Write conflicting equally ranked sibling"), SaveMdf(Second, {B}));
	auto HasAmbiguity = [](const FREPreparedAsset& Asset) { return Asset.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("AmbiguousMaterial"); }); };
	FREAssetLibrary OverrideLibrary = Library;
	OverrideLibrary.Versions[TEXT("MDF2_VERSION")] = TEXT("40");
	FString OverrideError;
	const FString SiblingCatalog = TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\tVersion\n")
	    TEXT("environment/props/sm8x/sm80/sm80_253/sm80_253_01.mdf2\tAssigned\t\t\t\t\t51\n");
	if (!TestTrue(TEXT("Parse the sibling MDF override"), OverrideLibrary.ParseCatalog(SiblingCatalog, OverrideError))) return false;
	const auto VersionedSibling = RE2UE::Prepare(OverrideLibrary, Entry, Binding, false);
	TestEqual(TEXT("Report the selected MDF version instead of the global default"), VersionedSibling.Result.UsedVersions.FindRef(TEXT("MDF2_VERSION")), FString(TEXT("51")));
	TestFalse(TEXT("A sibling with the wrong version cannot cause slot ambiguity"), HasAmbiguity(VersionedSibling));
	TestTrue(TEXT("Record the eligible per-entry material file"), VersionedSibling.Files.ContainsByPredicate([&](const FREFileStamp& File) { return File.Path == First; }));
	if (!TestEqual(TEXT("Recovered one slot from the declared sibling"), VersionedSibling.Materials.Num(), 1)) return false;
	const auto* Authored = VersionedSibling.Materials[0].Data.Parameters.Find(TEXT("Roughness"));
	if (!TestNotNull(TEXT("Recovered the eligible material's authored roughness"), Authored)) return false;
	TestEqual(TEXT("Use the override material's value"), (*Authored)[0], .2f);
	auto Ambiguous = RE2UE::Prepare(Library, Entry, Binding, false);
	TestTrue(TEXT("Equal-score conflicting siblings are reported"), HasAmbiguity(Ambiguous));
	if (!TestEqual(TEXT("Mesh slot remains present"), Ambiguous.Materials.Num(), 1))
	{
		return false;
	}
	TestTrue(TEXT("Ambiguous sibling is not silently selected"), Ambiguous.Materials[0].Data.Master.IsEmpty());
	TestTrue(TEXT("Write equivalent sibling"), SaveMdf(Second, {A}));
	auto Equivalent = RE2UE::Prepare(Library, Entry, Binding, false);
	TestFalse(TEXT("Equivalent siblings remain usable"), HasAmbiguity(Equivalent));
	TestEqual(TEXT("Equivalent content recovered"), Equivalent.Materials[0].Data.Master, A.Master);
	TestTrue(TEXT("Restore conflicting variant"), SaveMdf(Second, {B}));
	TestTrue(TEXT("Resource evidence identifies one sibling"),
	    SaveResources(PlatformRoot / TEXT("scene/only_second.scn.21"), {LogicalMesh, TEXT("environment/props/sm8x/sm80/sm80_253/sm80_253_02.mdf2")}, true));
	auto Associated = RE2UE::Prepare(Library, Entry, Binding, false);
	TestFalse(TEXT("Resource-resolved sibling ambiguity is not left as a warning"), HasAmbiguity(Associated));
	const TArray<float>* AssociatedRoughness = Associated.Materials[0].Data.Parameters.Find(TEXT("Roughness"));
	if (TestNotNull(TEXT("Associated variant parameters recovered"), AssociatedRoughness))
	{
		TestEqual(TEXT("Resource evidence chooses actual variant"), (*AssociatedRoughness)[0], 0.8f);
	}
	TestTrue(TEXT("Write exact same-name definition"), SaveMdf(Directory / TEXT("sm80_253_00.mdf2.51"), {A}));
	auto Exact = RE2UE::Prepare(Library, Entry, Binding, false);
	TestFalse(TEXT("A mesh entry version must not leak into an MDF source"), Exact.Files.ContainsByPredicate([](const FREFileStamp& File) { return File.Path.EndsWith(TEXT(".mdf2.260421070")); }));
	TestFalse(TEXT("Exact MDF has priority over sibling variants"), HasAmbiguity(Exact));
	const TArray<float>* ExactRoughness = Exact.Materials[0].Data.Parameters.Find(TEXT("Roughness"));
	if (TestNotNull(TEXT("Exact material parameters recovered"), ExactRoughness))
	{
		TestEqual(TEXT("Exact definition retained"), (*ExactRoughness)[0], 0.2f);
	}
	const FString Catalog = TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\tVersion\n")
	    TEXT("environment/props/sm8x/sm80/sm80_253/sm80_253_00.mdf2\tOld\t\t\t\t\t32\n")
	    TEXT("environment/props/sm8x/sm80/sm80_253/sm80_253_00.mdf2\tCurrent\t\t\t\t\t51\n");
	FString CatalogError;
	if (!TestTrue(TEXT("Catalog retains both exact MDF versions"), Library.ParseCatalog(Catalog, CatalogError))) return false;
	const auto VersionAmbiguous = RE2UE::Prepare(Library, Entry, Binding, false);
	TestEqual(TEXT("Ambiguous MDF version is a failure, not pending cancellation"), VersionAmbiguous.Result.Outcome, EREItemOutcome::Failed);
	TestEqual(TEXT("Ambiguous MDF version explicitly blocks validation"), VersionAmbiguous.Result.Check, ERECheckState::Blocked);
	TestTrue(TEXT("Ambiguous MDF version reports the source selection problem"), VersionAmbiguous.Result.Issues.ContainsByPredicate([](const FREIssue& Issue)
	    { return Issue.Code == TEXT("SourcePath") && Issue.Message.Contains(TEXT("Ambiguous source versions")); }));
	return true;
}
