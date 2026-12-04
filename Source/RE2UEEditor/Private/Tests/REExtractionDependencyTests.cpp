#include "Operations/REValidation.h"
#include "Misc/AutomationTest.h"
#include "REMotbankFixture.h"
#include "Operations/REExtractionDependencies.h"
#include "Operations/REExtractionCatalog.h"
#include "Formats/REFormats.h"
#include "Formats/REDependencyReader.h"
#include "Library/REAssetLibrary.h"
#include "RE2UETypes.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	template <typename T> void PutDependencyFixture(TArray<uint8>& Bytes, int32 Offset, T Value)
	{
		FMemory::Memcpy(Bytes.GetData() + Offset, &Value, sizeof(T));
	}

	uint64 AppendDependencyWide(TArray<uint8>& Bytes, const FString& Text)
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

	TArray<uint8> DependencyMesh(const TArray<FString>& Names)
	{
		TArray<uint8> Bytes;
		Bytes.AddZeroed(256 + Names.Num() * 10);
		PutDependencyFixture<uint32>(Bytes, 0, 0x4853454d);
		PutDependencyFixture<uint32>(Bytes, 4, 251205828);
		PutDependencyFixture<uint16>(Bytes, 20, Names.Num());
		PutDependencyFixture<uint64>(Bytes, 48, 176);
		Bytes[177] = uint8(Names.Num());
		PutDependencyFixture<uint64>(Bytes, 128, 256);
		const int32 NameTable = 256 + Names.Num() * 2;
		PutDependencyFixture<uint64>(Bytes, 152, NameTable);
		for (int32 I = 0; I < Names.Num(); ++I)
		{
			PutDependencyFixture<uint16>(Bytes, 256 + I * 2, I);
			PutDependencyFixture<uint64>(Bytes, NameTable + I * 8, Bytes.Num());
			FTCHARToUTF8 Utf8(*Names[I]);
			Bytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length() + 1);
		}
		PutDependencyFixture<uint32>(Bytes, 8, Bytes.Num());
		return Bytes; // Deliberately no geometry: extraction only needs material slots.
	}

	TArray<uint8> DependencyMdf(const TArray<FREMaterial>& Materials)
	{
		TArray<uint8> Bytes;
		Bytes.AddZeroed(16 + Materials.Num() * 108);
		PutDependencyFixture<uint32>(Bytes, 0, 0x0046444d);
		PutDependencyFixture<uint16>(Bytes, 4, 1);
		PutDependencyFixture<uint16>(Bytes, 6, Materials.Num());
		for (int32 I = 0; I < Materials.Num(); ++I)
		{
			const FREMaterial& Material = Materials[I];
			const int32 H = 16 + I * 108;
			PutDependencyFixture<uint32>(Bytes, H + 20, Material.Textures.Num());
			const int32 Textures = Bytes.AddZeroed(Material.Textures.Num() * 32);
			PutDependencyFixture<uint64>(Bytes, H + 60, Bytes.Num());
			PutDependencyFixture<uint64>(Bytes, H + 68, Textures);
			PutDependencyFixture<uint64>(Bytes, H + 84, Bytes.Num());
			int32 J = 0;
			for (const auto& Texture : Material.Textures)
			{
				const uint64 Slot = AppendDependencyWide(Bytes, Texture.Key);
				const uint64 File = AppendDependencyWide(Bytes, Texture.Value);
				PutDependencyFixture<uint64>(Bytes, Textures + J * 32, Slot);
				PutDependencyFixture<uint64>(Bytes, Textures + J++ * 32 + 16, File);
			}
			const uint64 Name = AppendDependencyWide(Bytes, Material.Name);
			const uint64 Master = AppendDependencyWide(Bytes, Material.Master);
			PutDependencyFixture<uint64>(Bytes, H, Name);
			PutDependencyFixture<uint64>(Bytes, H + 92, Master);
		}
		return Bytes;
	}

	bool SaveDependencyPak(const FString& Path, const TMap<FString, TArray<uint8>>& Resources)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		uint32 Magic = 0x414b504b, Version = 4, Count = Resources.Num(), Reserved = 0;
		Writer << Magic << Version << Count << Reserved;
		uint64 Offset = 16 + Resources.Num() * 48;
		for (const auto& Resource : Resources)
		{
			const uint64 Hash = FREPakArchive::HashPath(Resource.Key);
			uint32 Upper = uint32(Hash >> 32), Lower = uint32(Hash);
			uint64 Size = Resource.Value.Num(), Flags = 0, Checksum = 0;
			Writer << Upper << Lower << Offset << Size << Size << Flags << Checksum;
			Offset += Size;
		}
		for (const auto& Resource : Resources)
		{
			Writer.Serialize(const_cast<uint8*>(Resource.Value.GetData()), Resource.Value.Num());
		}
		Writer.Close();
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Bytes, *Path);
	}

	bool ParseDependencyCatalog(FREAssetLibrary& Library, const TArray<FString>& Paths, FString& Error)
	{
		Library.Id = TEXT("DD2");
		Library.Game = TEXT("DD2");
		Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")},
		    {TEXT("MDF2_VERSION"), TEXT("51")},
		    {TEXT("TEX_VERSION"), TEXT("251211553")},
		    {TEXT("SCN_VERSION"), TEXT("21")},
		    {TEXT("PFB_VERSION"), TEXT("18")}};
		FString Catalog = TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\n");
		for (const FString& Path : Paths)
		{
			Catalog += Path + TEXT("\tFixture\tTests\t\t\t\n");
		}
		return Library.ParseCatalog(Catalog, Error);
	}

	bool HasDependency(const FREPakExtractPlan& Plan, const FString& Path)
	{
		return Plan.Items.ContainsByPredicate([&](const FREPakExtractItem& Item) { return Item.ResourcePath == Path; });
	}

	FREMaterial DependencyMaterial(const FString& Name, const FString& Texture = FString())
	{
		FREMaterial Material;
		Material.Name = Name;
		Material.Master = TEXT("MaterialShader/Master/Env_Default.mmtr");
		if (!Texture.IsEmpty())
		{
			Material.Textures.Add(TEXT("BaseMap"), Texture);
		}
		return Material;
	}

	TArray<uint8> DependencyResources(const TArray<FString>& Paths, bool bScene)
	{
		const int32 HeaderSize = bScene ? 64 : 56;
		TArray<uint8> Bytes;
		Bytes.AddZeroed(HeaderSize + Paths.Num() * 8);
		PutDependencyFixture<uint32>(Bytes, 0, bScene ? 0x004e4353 : 0x00424650);
		PutDependencyFixture<uint32>(Bytes, 8, Paths.Num());
		PutDependencyFixture<uint64>(Bytes, 32, HeaderSize);
		for (int32 I = 0; I < Paths.Num(); ++I)
		{
			const uint64 Offset = AppendDependencyWide(Bytes, Paths[I]);
			PutDependencyFixture<uint64>(Bytes, HeaderSize + I * 8, Offset);
		}
		PutDependencyFixture<uint64>(Bytes, bScene ? 56 : 48, Bytes.Num());
		return Bytes;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionSceneRecursiveTest, "RE2UE.Pak.DependencySceneRecursive", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionSceneRecursiveTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/DependencyScene") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	const FString Main = TEXT("natives/stm/scene/main.scn.21"), Child = TEXT("natives/stm/scene/child.scn.21");
	const FString Mesh = TEXT("natives/stm/props/item.mesh.260421070"), Mdf = TEXT("natives/stm/props/item.mdf2.51");
	const FString Tex = TEXT("natives/stm/props/item.tex.251211553");
	const TMap<FString, TArray<uint8>> Resources{
	    {Main, DependencyResources({TEXT("scene/child.scn")}, true)},
	    {Child, DependencyResources({TEXT("scene/main.scn"), TEXT("props/item.mesh"), TEXT("props/item.mdf2"), TEXT("scene/missing.scn")}, true)},
	    {Mesh, DependencyMesh({TEXT("Item")})},
	    {Mdf, DependencyMdf({DependencyMaterial(TEXT("Item"), TEXT("props/item.tex"))})}, {Tex, {1}}};
	FREAssetLibrary Library;
	FString Error;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREPakWorkState State;
	FREExtractionDependencyReport Report;
	if (!TestTrue(TEXT("Scene catalog"), ParseDependencyCatalog(Library, {TEXT("scene/main.scn")}, Error)) ||
	    !TestTrue(TEXT("Scene dependency PAK"), SaveDependencyPak(Root / TEXT("fixture.pak"), Resources)) ||
	    !TestTrue(TEXT("Open scene PAK"), Archives.Open({Root / TEXT("fixture.pak")}, Error)) ||
	    !TestTrue(TEXT("Select only root scene"), Archives.MakePlan({Main}, Plan, Error))) return false;
	FRESourceBinding Binding;
	Binding.Game = TEXT("DD2"); Binding.Platform = TEXT("stm"); Binding.Root = Root / TEXT("Extracted");
	TestTrue(TEXT("Expand scene recursively"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error));
	for (const FString& Path : {Main, Child, Mesh, Mdf, Tex}) TestTrue(TEXT("Included scene dependency: ") + Path, HasDependency(Plan, Path));
	TestEqual(TEXT("Cycle does not duplicate resources"), Plan.Items.Num(), 5);
	TestEqual(TEXT("Missing child remains explicit"), Report.MissingFiles, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionMotbankTest, "RE2UE.Pak.DependencyMotbank", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionMotbankTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/DependencyMotbank") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Bank = TEXT("natives/stm/test.motbank.4");
	const FString Motion = TEXT("natives/stm/animation/test.motlist.1057");
	auto Bytes = REMotbankTest::Bank({TEXT("@Animation/Test.motlist"), TEXT("animation/test.motlist"), TEXT("animation/missing.motlist")});
	REMotbankTest::Put<uint64>(Bytes, 24, AppendDependencyWide(Bytes, TEXT("variables/test.uvar")));
	REMotbankTest::Put<uint64>(Bytes, 32, AppendDependencyWide(Bytes, TEXT("skeleton/test.jmap")));
	const FString Uvar = TEXT("natives/stm/variables/test.uvar.3"), Jmap = TEXT("natives/stm/skeleton/test.jmap.29");
	const TMap<FString, TArray<uint8>> Resources{{Bank, Bytes}, {Motion, {1}}, {Uvar, {2}}, {Jmap, {3}}};
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MOTBANK_VERSION"), TEXT("4")}, {TEXT("MOTLIST_VERSION"), TEXT("1057")}, {TEXT("UVAR_VERSION"), TEXT("3")}, {TEXT("JMAP_VERSION"), TEXT("29")}};
	FString Error;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREPakWorkState State;
	FREExtractionDependencyReport Report;
	if (!TestTrue(TEXT("Save dependency bank PAK"), SaveDependencyPak(Root / TEXT("fixture.pak"), Resources)) ||
	    !TestTrue(TEXT("Open dependency PAK"), Archives.Open({Root / TEXT("fixture.pak")}, Error)) || !TestTrue(TEXT("Plan only bank"), Archives.MakePlan({Bank}, Plan, Error)))
	{
		return false;
	}
	FRESourceBinding Binding;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = Root / TEXT("Extracted");
	TestTrue(TEXT("Expand bank references"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error));
	TestTrue(TEXT("MOTLIST dependency included"), HasDependency(Plan, Motion));
	TestTrue(TEXT("UVAR dependency included"), HasDependency(Plan, Uvar));
	TestTrue(TEXT("JMAP dependency included"), HasDependency(Plan, Jmap));
	TestEqual(TEXT("Marked and unmarked references resolve to one extracted file"), Plan.Items.Num(), 4);
	TestEqual(TEXT("Absent reference remains explicit"), Report.MissingFiles, 1);
	TestTrue(TEXT("Absent reference uses exact declared version"), Plan.MissingPaths.Contains(TEXT("natives/stm/animation/missing.motlist.1057")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionPlayerProfilesTest, "RE2UE.Pak.DependencyPlayerProfiles", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionPlayerProfilesTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/DependencyPlayerProfiles") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	struct FProfile
	{
		FString Game, Version, Bank;
		TArray<FString> BankReferences, ProfileReferences;
	};
	const FProfile Profiles[] = {
	    {TEXT("PRAGMATA"), TEXT("1057"), TEXT("character/animation/ch/ch00/ch0000/motbank/ch0000_emp.motbank"),
	        {TEXT("character/animation/ch/ch00/ch0000/motlist/ch0000_general.motlist"), TEXT("character/animation/ch/ch00/ch0000/motlist/ch0000_damage.motlist")},
	        {TEXT("character/animation/ch/ch00/ch0000/motlist/ch0000_wp0000h.motlist")}},
	    {TEXT("ONIMUSHA"), TEXT("1036"), TEXT("motion/player/common/common.motbank"),
	        {TEXT("motion/player/common/plc_basemove/plc_basemove.motlist"), TEXT("motion/player/common/plc_baseblend/plc_baseblend.motlist")},
	        {TEXT("motion/player/weapon/plw_katatemove/plw_katatemove.motlist"), TEXT("motion/player/weapon/plw_ryotemove/plw_ryotemove.motlist")}},
	    {TEXT("MHWILDS"), TEXT("992"), TEXT("motion/player/common/common.motbank"),
	        {TEXT("motion/player/common/plc_basemove/plc_basemove.motlist")},
	        {TEXT("motion/player/weapon/wp00/wp00_00/wp00_00.motlist"), TEXT("motion/player/weapon/wp03/wp03_00/wp03_00.motlist")}}};
	for (const FProfile& Profile : Profiles)
	{
		for (bool bPlayerBank : {true, false})
		{
			const FString Bank = TEXT("natives/stm/") + (bPlayerBank ? Profile.Bank : TEXT("motion/unrelated.motbank")) + TEXT(".4");
			TMap<FString, TArray<uint8>> Resources{{Bank, REMotbankTest::Bank(Profile.BankReferences)}};
			TArray<FString> AllReferences = Profile.BankReferences;
			AllReferences.Append(Profile.ProfileReferences);
			for (const FString& Reference : AllReferences)
			{
				Resources.Add(TEXT("natives/stm/") + Reference + TEXT(".") + Profile.Version, TArray<uint8>{1});
			}
			const FString WrongVersion = TEXT("natives/stm/") + Profile.ProfileReferences[0] + TEXT(".999999");
			Resources.Add(WrongVersion, TArray<uint8>{1});
			FREAssetLibrary Library;
			Library.Id = Library.Game = Profile.Game;
			Library.Versions = {{TEXT("MOTBANK_VERSION"), TEXT("4")}, {TEXT("MOTLIST_VERSION"), Profile.Version}};
			FString Error;
			FREPakSet Archives;
			FREPakExtractPlan Plan;
			FREPakWorkState State;
			FREExtractionDependencyReport Report;
			const FString CaseRoot = Root / (Profile.Game + (bPlayerBank ? TEXT("_player") : TEXT("_unrelated")));
			if (!TestTrue(TEXT("Write isolated player dependency archive"), SaveDependencyPak(CaseRoot / TEXT("fixture.pak"), Resources)) ||
			    !TestTrue(TEXT("Open isolated player dependency archive"), Archives.Open({CaseRoot / TEXT("fixture.pak")}, Error)) ||
			    !TestTrue(TEXT("Select only source bank"), Archives.MakePlan({Bank}, Plan, Error))) return false;
			FRESourceBinding Binding;
			Binding.Game = Profile.Game;
			Binding.Platform = TEXT("stm");
			Binding.Root = CaseRoot / TEXT("Extracted");
			TestTrue(TEXT("Expand player profile dependencies"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error));
			for (const FString& Reference : Profile.ProfileReferences)
			{
				TestEqual(TEXT("Only the exact player bank adds its explicit profile source: ") + Reference,
				    HasDependency(Plan, TEXT("natives/stm/") + Reference + TEXT(".") + Profile.Version), bPlayerBank);
			}
			TestFalse(TEXT("Profile source resolves its own declared MOTLIST version"), HasDependency(Plan, WrongVersion));
			TestEqual(TEXT("No synthetic profile dependency is missing"), Report.MissingFiles, 0);
			TestEqual(TEXT("Each profile source occurs once"), Plan.Items.Num(), 1 + Profile.BankReferences.Num() + (bPlayerBank ? Profile.ProfileReferences.Num() : 0));
		}
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionMotfsmTest, "RE2UE.Pak.DependencyMotfsm", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionMotfsmTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/DependencyMotfsm") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString SourceRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	const FString Main = TEXT("natives/stm/appsystem/ch/ch000/motionfsm/ch000000.motfsm2.45");
	const FString Upper = TEXT("natives/stm/appsystem/ch/ch000/motionfsm/ch000000_upperbody.motfsm2.45");
	const FString Bank = TEXT("natives/stm/appsystem/ch/common/human/motionbank/humancommon.motbank.4");
	const FString Motion = TEXT("natives/stm/animation/test.motlist.1057");
	TArray<uint8> MainBytes, UpperBytes;
	if (!TestTrue(TEXT("Read actual main FSM"), FFileHelper::LoadFileToArray(MainBytes, *(SourceRoot / Main))) ||
	    !TestTrue(TEXT("Read actual upper-body FSM"), FFileHelper::LoadFileToArray(UpperBytes, *(SourceRoot / Upper))))
	{
		return false;
	}
	const TMap<FString, TArray<uint8>> Resources{{Main, MainBytes},
	    {Upper, UpperBytes},
	    {Bank, REMotbankTest::Bank({TEXT("animation/test.motlist"), TEXT("animation/missing.motlist")})},
	    {Motion, {1}},
	    {TEXT("natives/stm/unrelated.motfsm2.45"), MainBytes},
	    {TEXT("natives/stm/broken.motfsm2.45"), {0}}};
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MOTFSM2_VERSION"), TEXT("45")}, {TEXT("MOTBANK_VERSION"), TEXT("4")}, {TEXT("MOTLIST_VERSION"), TEXT("1057")}};
	FString Error;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREPakWorkState State;
	FREExtractionDependencyReport Report;
	if (!TestTrue(TEXT("Save FSM dependency PAK"), SaveDependencyPak(Root / TEXT("fixture.pak"), Resources)) ||
	    !TestTrue(TEXT("Open FSM dependency PAK"), Archives.Open({Root / TEXT("fixture.pak")}, Error)) || !TestTrue(TEXT("Plan main FSM only"), Archives.MakePlan({Main}, Plan, Error)))
	{
		return false;
	}
	FRESourceBinding Binding;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = Root / TEXT("Extracted");
	TestTrue(TEXT("Expand ch00 profile dependencies"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error));
	TestTrue(TEXT("Main graph includes profile upper-body graph"), HasDependency(Plan, Upper));
	TestTrue(TEXT("Main graph includes profile human motion bank"), HasDependency(Plan, Bank));
	TestTrue(TEXT("Discovered bank expands into MOTLIST dependencies"), HasDependency(Plan, Motion));
	TestTrue(TEXT("Missing nested bank reference remains explicit"), Plan.MissingPaths.Contains(TEXT("natives/stm/animation/missing.motlist.1057")));
	TestTrue(TEXT("Plan unrelated graph"), Archives.MakePlan({TEXT("natives/stm/unrelated.motfsm2.45")}, Plan, Error));
	TestTrue(TEXT("Expand unrelated graph"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error));
	TestFalse(TEXT("Profile dependencies are not applied to arbitrary graph paths"), HasDependency(Plan, Bank));
	TestTrue(TEXT("Plan malformed graph"), Archives.MakePlan({TEXT("natives/stm/broken.motfsm2.45")}, Plan, Error));
	TestTrue(TEXT("Malformed graph remains an explicit per-file issue"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error));
	TestTrue(TEXT("Malformed graph is diagnosed"), Plan.Issues.ContainsByPredicate([](const FREPakIssue& Issue) { return Issue.ResourcePath == TEXT("natives/stm/broken.motfsm2.45"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionMeshOnlyTest, "RE2UE.Pak.DependencyMeshOnly", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionMeshOnlyTest::RunTest(const FString&)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/DependencyMeshOnly") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	const FString Mesh = TEXT("natives/stm/props/box.mesh.260421070");
	const FString Mdf = TEXT("natives/stm/props/box.mdf2.51");
	const FString Base = TEXT("natives/stm/textures/box.tex.251211553");
	const FString Stream = TEXT("natives/stm/streaming/textures/box.tex.251211553");
	FREMaterial Material;
	Material.Name = TEXT("box");
	Material.Master = TEXT("MaterialShader/Master/Env_Default.mmtr");
	Material.Textures.Add(TEXT("BaseMap"), TEXT("textures/box.tex"));
	const TMap<FString, TArray<uint8>> Resources{{Mesh, DependencyMesh({Material.Name})}, {Mdf, DependencyMdf({Material})}, {Base, {1, 2, 3}}, {Stream, {4, 5}}};
	const FString PakPath = Root / TEXT("fixture.pak");
	FREAssetLibrary Library;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREPakWorkState State;
	FREExtractionDependencyReport Report;
	FString Error;
	if (!TestTrue(TEXT("Write actual uncompressed PAK"), SaveDependencyPak(PakPath, Resources)) || !TestTrue(TEXT("Open fixture PAK"), Archives.Open({PakPath}, Error)) ||
	    !TestTrue(TEXT("Catalog deliberately contains only mesh"), ParseDependencyCatalog(Library, {TEXT("props/box.mesh")}, Error)) ||
	    !TestTrue(TEXT("Plan only selected mesh"), Archives.MakePlan({Mesh}, Plan, Error)))
	{
		return false;
	}
	FRESourceBinding Binding;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = Root / TEXT("Extracted");
	TestTrue(TEXT("Mesh dependency preview completes"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error));
	TestTrue(TEXT("Mesh-only catalog recovers same-name MDF from PAK"), HasDependency(Plan, Mdf));
	TestTrue(TEXT("Recovered MDF adds base texture"), HasDependency(Plan, Base));
	TestTrue(TEXT("Recovered MDF adds streaming texture"), HasDependency(Plan, Stream));
	TestEqual(TEXT("No unrelated files are planned"), Plan.Items.Num(), 4);
	TestTrue(TEXT("Missing catalog material is recorded for supplementation"), Report.DiscoveredPaths.Contains(Mdf));
	TestTrue(TEXT("Missing catalog texture is recorded for supplementation"), Report.DiscoveredPaths.Contains(Base));
	TestEqual(TEXT("Three dependencies added"), Report.AddedFiles, 3);
	TestEqual(TEXT("All required dependencies found"), Report.MissingFiles, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionCandidateTest, "RE2UE.Pak.DependencyCandidates", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionCandidateTest::RunTest(const FString&)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/DependencyCandidates") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	const FString Prefix = TEXT("natives/stm/");
	const FString Sibling = Prefix + TEXT("siblings/object.mesh.260421070");
	const FString Female = Prefix + TEXT("character/equipment/armor_f.mesh.260421070");
	const FString SceneMesh = Prefix + TEXT("generated/road.mesh.260421070");
	const FString PrefabMesh = Prefix + TEXT("generated/bridge.mesh.260421070");
	const FString AmbiguousMesh = Prefix + TEXT("variants/object.mesh.260421070");
	const FString EquivalentMesh = Prefix + TEXT("equivalent/object.mesh.260421070");
	const FString EquivalentFirst = Prefix + TEXT("equivalent/first.mdf2.51");
	const FString EquivalentSecond = Prefix + TEXT("equivalent/second.mdf2.51");
	const FString Complete = Prefix + TEXT("siblings/complete.mdf2.51");
	const FString Partial = Prefix + TEXT("siblings/partial.mdf2.51");
	const FString Male = Prefix + TEXT("character/equipment/armor_m.mdf2.51");
	const FString Road = Prefix + TEXT("remote/road.mdf2.51");
	const FString Bridge = Prefix + TEXT("remote/bridge.mdf2.51");
	const FString Scene = Prefix + TEXT("scene/world.scn.21");
	const FString Prefab = Prefix + TEXT("prefab/bridge.pfb.18");
	const FString First = Prefix + TEXT("variants/first.mdf2.51");
	const FString Second = Prefix + TEXT("variants/second.mdf2.51");
	const FString QualifiedMesh = Prefix + TEXT("qualified/object.mesh.260421070.stm.en");
	const FString QualifiedMdf = Prefix + TEXT("qualified/assigned.mdf2.51.stm.en");
	const FString WrongVersion = Prefix + TEXT("qualified/unrelated.mdf2.51.stm.en");
	const FREMaterial Stone = DependencyMaterial(TEXT("stone"));
	const FREMaterial Wood = DependencyMaterial(TEXT("wood"));
	FREMaterial Variant = Stone;
	Variant.Master = TEXT("MaterialShader/Master/Env_Variant.mmtr");
	const TMap<FString, TArray<uint8>> Resources{{Sibling, DependencyMesh({Stone.Name, Wood.Name})},
	    {QualifiedMesh, DependencyMesh({Stone.Name})},
	    {QualifiedMdf, DependencyMdf({Stone})},
	    {WrongVersion, DependencyMdf({Variant})},
	    {Complete, DependencyMdf({Stone, Wood})},
	    {Partial, DependencyMdf({Stone})},
	    {Female, DependencyMesh({TEXT("armor")})},
	    {Male, DependencyMdf({DependencyMaterial(TEXT("armor"))})},
	    {SceneMesh, DependencyMesh({Stone.Name})},
	    {Road, DependencyMdf({Stone})},
	    {PrefabMesh, DependencyMesh({Wood.Name})},
	    {Bridge, DependencyMdf({Wood})},
	    {Scene, DependencyResources({TEXT("@Generated\\Road.mesh"), TEXT("@Remote\\Road.mdf2")}, true)},
	    {Prefab, DependencyResources({TEXT("Generated/Bridge.mesh"), TEXT("Remote/Bridge.mdf2")}, false)},
	    {AmbiguousMesh, DependencyMesh({Stone.Name})},
	    {First, DependencyMdf({Stone})},
	    {Second, DependencyMdf({Variant})},
	    {EquivalentMesh, DependencyMesh({Wood.Name})},
	    {EquivalentFirst, DependencyMdf({Wood})},
	    {EquivalentSecond, DependencyMdf({Wood})}};
	FREAssetLibrary Library;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREPakWorkState State;
	FREExtractionDependencyReport Report;
	FString Error;
	const FString PakPath = Root / TEXT("fixture.pak");
	if (!TestTrue(TEXT("Write candidate archive"), SaveDependencyPak(PakPath, Resources)) || !TestTrue(TEXT("Open candidate archive"), Archives.Open({PakPath}, Error)) ||
	    !TestTrue(TEXT("Parse candidate names and resource evidence"),
	        ParseDependencyCatalog(Library,
	            {TEXT("siblings/object.mesh"),
	                TEXT("siblings/complete.mdf2"),
	                TEXT("siblings/partial.mdf2"),
	                TEXT("character/equipment/armor_f.mesh"),
	                TEXT("generated/road.mesh"),
	                TEXT("generated/bridge.mesh"),
	                TEXT("scene/world.scn"),
	                TEXT("prefab/bridge.pfb"),
	                TEXT("variants/object.mesh"),
	                TEXT("variants/first.mdf2"),
	                TEXT("variants/second.mdf2"),
	                TEXT("equivalent/object.mesh")},
	            Error)) ||
	    !TestTrue(TEXT("Plan six selected meshes"), Archives.MakePlan({Sibling, Female, SceneMesh, PrefabMesh, AmbiguousMesh, EquivalentMesh}, Plan, Error)))
	{
		return false;
	}
	FRESourceBinding Binding;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = Root / TEXT("Extracted");
	TestTrue(TEXT("Candidate ambiguity does not reject extraction preview"),
	    RE2UE::AddExtractionDependencies(Archives, Library, Binding, {EquivalentFirst, EquivalentSecond}, Plan, State, Report, Error));
	TestTrue(TEXT("Same-directory candidate covering every mesh slot is selected"), HasDependency(Plan, Complete));
	TestFalse(TEXT("Partial material-name collision is not selected"), HasDependency(Plan, Partial));
	TestTrue(TEXT("Female mesh recovers male material variant"), HasDependency(Plan, Male));
	TestTrue(TEXT("Scene co-reference recovers remote material"), HasDependency(Plan, Road));
	TestTrue(TEXT("Prefab co-reference recovers remote material"), HasDependency(Plan, Bridge));
	TestTrue(TEXT("Scene evidence is extracted for later material association"), HasDependency(Plan, Scene));
	TestTrue(TEXT("Prefab evidence is extracted for later material association"), HasDependency(Plan, Prefab));
	TestTrue(TEXT("Both conflicting material candidates remain extractable"), HasDependency(Plan, First) && HasDependency(Plan, Second));
	TestTrue(TEXT("Supplement-only material candidates are discovered"), HasDependency(Plan, EquivalentFirst) && HasDependency(Plan, EquivalentSecond));
	TestEqual(TEXT("Only differing complete candidates are ambiguous"), Report.AmbiguousMeshes, 1);
	TestEqual(TEXT("All six meshes have material candidates"), Report.UnresolvedMeshes, 0);

	// The sibling overrides the library's default for this platform and language.
	Library.Versions[TEXT("MDF2_VERSION")] = TEXT("40");
	const FString Catalog = TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\tVersion\n")
	    TEXT("qualified/object.mesh\tObject\tTests\t\tstm\ten\t260421070\n")
	    TEXT("qualified/assigned.mdf2\tAssigned\tTests\t\tstm\ten\t51\n");
	if (!TestTrue(TEXT("Parse qualified catalog entries"), Library.ParseCatalog(Catalog, Error)) ||
	    !TestTrue(TEXT("Select a platform and language qualified mesh"), Archives.MakePlan({QualifiedMesh}, Plan, Error))) return false;
	TestTrue(TEXT("Expand qualified dependencies"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {WrongVersion}, Plan, State, Report, Error));
	TestTrue(TEXT("The qualified per-entry MDF version is eligible"), HasDependency(Plan, QualifiedMdf));
	TestFalse(TEXT("An undeclared qualified version cannot compete for the slot"), HasDependency(Plan, WrongVersion));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionGenericSiblingTest, "RE2UE.Pak.DependencyGenericSiblingAssociation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionGenericSiblingTest::RunTest(const FString&)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/DependencyGenericSibling") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	const FString Mesh = TEXT("natives/stm/generated/road.mesh.260421070");
	const FString Unrelated = TEXT("natives/stm/generated/unrelated.mdf2.51");
	const FString Actual = TEXT("natives/stm/remote/road_material.mdf2.51");
	const FString Scene = TEXT("natives/stm/scene/road.scn.21");
	const FREMaterial Material = DependencyMaterial(TEXT("lambert1"));
	FREMaterial Wrong = Material;
	Wrong.Master = TEXT("MaterialShader/Master/Unrelated.mmtr");
	const TMap<FString, TArray<uint8>> Resources{{Mesh, DependencyMesh({Material.Name})},
	    {Unrelated, DependencyMdf({Wrong})},
	    {Actual, DependencyMdf({Material})},
	    {Scene, DependencyResources({TEXT("Generated/Road.mesh"), TEXT("Remote/Road_Material.mdf2")}, true)}};
	FREAssetLibrary Library;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREPakWorkState State;
	FREExtractionDependencyReport Report;
	FString Error;
	const FString PakPath = Root / TEXT("fixture.pak");
	if (!TestTrue(TEXT("Write generic-name collision archive"), SaveDependencyPak(PakPath, Resources)) || !TestTrue(TEXT("Open generic-name collision archive"), Archives.Open({PakPath}, Error)) ||
	    !TestTrue(TEXT("Catalog supplies unrelated sibling and scene evidence"),
	        ParseDependencyCatalog(Library, {TEXT("generated/road.mesh"), TEXT("generated/unrelated.mdf2"), TEXT("scene/road.scn")}, Error)) ||
	    !TestTrue(TEXT("Plan generic-name mesh"), Archives.MakePlan({Mesh}, Plan, Error)))
	{
		return false;
	}
	FRESourceBinding Binding;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = Root / TEXT("Extracted");
	TestTrue(TEXT("Generic sibling does not prevent dependency preview"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error));
	TestTrue(TEXT("Generic sibling cannot suppress discovery of actual scene-associated MDF"), HasDependency(Plan, Actual));
	TestTrue(TEXT("Actual material association evidence is extracted"), HasDependency(Plan, Scene));
	TestFalse(TEXT("Unrelated sibling matching only lambert1 is not extracted"), HasDependency(Plan, Unrelated));
	TestEqual(TEXT("Scene resolves the selected mesh"), Report.UnresolvedMeshes, 0);
	TestEqual(TEXT("Unrelated generic-name collision is not a material variant"), Report.AmbiguousMeshes, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionFailureTest, "RE2UE.Pak.DependencyFailuresAndRepeat", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionFailureTest::RunTest(const FString&)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/DependencyFailures") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	const FString Mesh = TEXT("natives/stm/props/good.mesh.260421070");
	const FString Good = TEXT("natives/stm/props/good.mdf2.51");
	const FString Bad = TEXT("natives/stm/props/bad.mdf2.51");
	const FString Base = TEXT("natives/stm/textures/present.tex.251211553");
	const FString RenderTexture = TEXT("natives/stm/textures/dynamic.rtex.6");
	const FString Missing = TEXT("natives/stm/textures/absent.tex.251211553");
	FREMaterial Material = DependencyMaterial(TEXT("good"), TEXT("textures/present.tex"));
	Material.Textures.Add(TEXT("NormalMap"), TEXT("textures/absent.tex"));
	Material.Textures.Add(TEXT("MaskMap"), TEXT("textures/absent.tex"));
	Material.Textures.Add(TEXT("RenderTexture"), TEXT("textures/dynamic.rtex"));
	const TMap<FString, TArray<uint8>> Resources{{Mesh, DependencyMesh({Material.Name})}, {Good, DependencyMdf({Material})}, {Bad, {0xde, 0xad}}, {Base, {1, 2}}, {RenderTexture, {3, 4}}};
	FREAssetLibrary Library;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREPakWorkState State;
	FREExtractionDependencyReport Report;
	FString Error;
	const FString PakPath = Root / TEXT("fixture.pak");
	if (!TestTrue(TEXT("Write partial dependency archive"), SaveDependencyPak(PakPath, Resources)) || !TestTrue(TEXT("Open partial dependency archive"), Archives.Open({PakPath}, Error)) ||
	    !TestTrue(TEXT("Parse partial dependency catalog"), ParseDependencyCatalog(Library, {TEXT("props/good.mesh"), TEXT("props/bad.mdf2")}, Error)) ||
	    !TestTrue(TEXT("Bad material precedes usable mesh"), Archives.MakePlan({Bad, Mesh}, Plan, Error)))
	{
		return false;
	}
	FRESourceBinding Binding;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = Root / TEXT("Extracted");
	Library.Versions.Add(TEXT("RTEX_VERSION"), TEXT("6"));
	TestTrue(TEXT("Unreadable material and missing texture do not discard usable files"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error));
	TestTrue(TEXT("Dynamic texture uses its own format version"), HasDependency(Plan, RenderTexture));
	TestTrue(TEXT("Later usable material and texture still planned"), HasDependency(Plan, Good) && HasDependency(Plan, Base));
	TestTrue(TEXT("Missing base appears in plan report"), Plan.MissingPaths.Contains(Missing));
	TestEqual(TEXT("Repeated absent texture reference counts once; optional streams do not count"), Report.MissingFiles, 1);
	TestFalse(TEXT("Optional stream is not reported missing"), Plan.MissingPaths.Contains(TEXT("natives/stm/streaming/textures/present.tex.251211553")));
	TestTrue(TEXT("Malformed MDF diagnostic retained"), Plan.Issues.ContainsByPredicate([&](const FREPakIssue& Issue) { return Issue.ResourcePath == Bad; }));
	const int32 Count = Plan.Items.Num();
	const uint64 Bytes = Plan.TotalBytes;
	FREExtractionDependencyReport Repeated;
	TestTrue(TEXT("Repeated extension succeeds"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Repeated, Error));
	TestEqual(TEXT("Repeated extension does not duplicate files"), Plan.Items.Num(), Count);
	TestEqual(TEXT("Repeated extension does not duplicate bytes"), Plan.TotalBytes, Bytes);
	FREPakExtractPlan CancelledPlan;
	TestTrue(TEXT("Create cancellable plan"), Archives.MakePlan({Mesh}, CancelledPlan, Error));
	FREPakWorkState Cancelled;
	Cancelled.bCancel = true;
	TestFalse(TEXT("Cancellation stops dependency preview"), RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, CancelledPlan, Cancelled, Report, Error));
	TestFalse(TEXT("Cancellation explains why preview stopped"), Error.IsEmpty());
	return true;
}

static bool SurveyExtractionDependencies(FAutomationTestBase& Test, bool bRe4)
{
	const FString Mode = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DEPENDENCY_SURVEY_MODE"));
	if (Mode.IsEmpty())
	{
		Test.AddInfo(TEXT("Set RE2UE_DEPENDENCY_SURVEY_MODE=sample or all to survey the installed library against real PAK files."));
		return true;
	}
	if (!Test.TestTrue(TEXT("Survey mode is sample or all"), Mode == TEXT("sample") || Mode == TEXT("all")))
	{
		return false;
	}
	const FString Re4Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE4_DEPENDENCY_PATHS"));
	const FString Game = bRe4 ? TEXT("RE4") : TEXT("DD2");
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE") / (Game + TEXT("DependencySurvey")) / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	FString ReportPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DEPENDENCY_SURVEY_REPORT"));
	if (ReportPath.IsEmpty())
	{
		ReportPath = Root / TEXT("report.json");
	}
	const FString LibraryPath = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA")) / TEXT("RE2UE/Libraries") / (Game + TEXT(".reassetlib"));
	const FString GameRoot = bRe4 ? FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DEPENDENCY_GAME_ROOT")) : TEXT("F:/Program Files (x86)/Steam/steamapps/common/Dragons Dogma 2");
	FREAssetLibrary Library;
	FRESourceBinding Binding;
	Binding.Game = Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = Root / TEXT("Extracted");
	Binding.GameExecutable = GameRoot / (bRe4 ? TEXT("re4.exe") : TEXT("DD2.exe"));
	FString Error;
	if (!Test.TestTrue(TEXT("Load installed game library"), Library.Load(LibraryPath, Game, Error)))
	{
		Test.AddError(Error);
		return false;
	}
	// Fixed evidence-driven sample from Saved/Acceptance/materials-2026-11-04:
	// the reported sm82 failure, female variants, sibling candidates, serialized resource
	// associations, and known missing definitions. Versions always come from the installed library.
	TArray<FString> SamplePaths{TEXT("environment/props/sm8x/sm82/sm82_046/sm82_046_00.mesh"),
	    TEXT("character/_kit/_equipment/helm/035/helm_035_f.mesh"),
	    TEXT("character/_kit/_equipment/helm/035/helm_035_m.mesh"),
	    TEXT("environment/props/sm8x/sm80/sm80_253/sm80_253_00.mesh"),
	    TEXT("environment/props/sm1x/sm19/sm19_010/sm19_010_01.mesh"),
	    TEXT("environment/props/sm8x/sm83/sm83_128/sm83_128_00.mesh"),
	    TEXT("appdata/extracontents/contents_0014/nrddata/field/env_967/newroad/roadmesh967_65084.mesh"),
	    TEXT("appdata/extracontents/contents_0014/app/field/env_1934/newsplinemesh/rivermeshrdl071934t0_126065.mesh"),
	    TEXT("appdata/field/env_1130/newroad/roadmesh1130_70480.mesh"),
	    TEXT("appdata/field/env_2262/newroad/roadmesh2262_145075.mesh"),
	    TEXT("appdata/field/env_1381/newroad/roadmesh1381_87341.mesh"),
	    TEXT("appdata/field/env_2384/mesh/rivermesh2384_sm62_401_01_waterfall_02.mesh"),
	    TEXT("vfx/mesh/environment/fogwall/13_env_fogwall_000_130.mesh"),
	    TEXT("vfx/mesh/player/ch03/13_frostspikecsv_001_00.mesh"),
	    TEXT("vfx/mesh/enemy/ch50/101/13_ch50_001_hornr_s_b00.mesh"),
	    TEXT("vfx/mesh/enemy/ch58/40/13_ch58_100_head_0_c.mesh"),
	    TEXT("character/ch/ch26_000/wp26_000_08/wp26_000_08.mesh"),
	    TEXT("vfx/mesh/enemy/ch60/100/13_ch60_100_tail_1.mesh"),
	    TEXT("appdata/extracontents/contents_0014/nrddata/field/env_580/mesh/rivermesh580_sm62_318_00_sm62_318_09.mesh"),
	    TEXT("appdata/field/env_992/mesh/rivermesh992_sm62_401_01_waterfall_00_1.mesh")};
	if (bRe4 && !Test.TestTrue(TEXT("Read RE4 evidence paths"), FFileHelper::LoadFileToStringArray(SamplePaths, *Re4Manifest))) return false;
	TArray<FString> Selected;
	TSet<FString> SelectedLogical;
	for (const auto& Entry : Library.Entries)
	{
		if ((Entry->Type != TEXT("mesh") && !(bRe4 && Entry->Type == TEXT("stmesh"))) || (Mode == TEXT("sample") && !SamplePaths.Contains(Entry->Path)))
		{
			continue;
		}
		FString Path;
		if (!Library.SourcePath(*Entry, Binding.Root, Binding.Platform, Path, Error))
		{
			Test.AddError(Error);
			return false;
		}
		FPaths::MakePathRelativeTo(Path, *(Binding.Root / TEXT("")));
		Selected.AddUnique(Path);
		SelectedLogical.Add(Entry->Path);
	}
	if (Mode == TEXT("sample"))
	{
		for (const FString& Path : SamplePaths)
		{
			Test.TestTrue(TEXT("Evidence sample exists in installed catalog: ") + Path, SelectedLogical.Contains(Path));
		}
		Test.TestEqual(TEXT("Every representative mesh selected"), Selected.Num(), SamplePaths.Num());
	}
	if (!Test.TestTrue(TEXT("Survey has selected meshes"), !Selected.IsEmpty()))
	{
		return false;
	}
	TArray<FString> PakPaths;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREPakWorkState State;
	FREExtractionDependencyReport Report;
	if (!Test.TestTrue(TEXT("Discover real game archives"), FREPakSet::ScanDirectory(GameRoot, PakPaths, Error)) || !Test.TestTrue(TEXT("Open real game archives"), Archives.Open(PakPaths, Error, &State)) ||
	    !Test.TestTrue(TEXT("Plan selected meshes using installed versions"), Archives.MakePlan(Selected, Plan, Error)))
	{
		Test.AddError(Error);
		return false;
	}
	const int32 InitiallyMissing = Plan.MissingPaths.Num();
	const bool bSaveCatalog = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DEPENDENCY_SAVE_CATALOG")) == TEXT("1");
	const FString CatalogPath = RE2UE::ExtractionCatalogPath(Library, Binding);
	TArray<FString> SupplementalPaths;
	if (bSaveCatalog && !Test.TestTrue(TEXT("Load the existing supplemental catalog before repair"), RE2UE::LoadExtractionCatalog(CatalogPath, Library, Binding, SupplementalPaths, Error)))
	{
		Test.AddError(Error);
		return false;
	}
	const bool bPreview = RE2UE::AddExtractionDependencies(Archives, Library, Binding, SupplementalPaths, Plan, State, Report, Error);
	Test.TestTrue(TEXT("Real PAK dependency preview completes: ") + Error, bPreview);
	if (bPreview && bSaveCatalog)
	{
		SupplementalPaths.Append(Report.DiscoveredPaths);
		Test.TestTrue(TEXT("Persist discovered dependencies for subsequent extraction previews"), RE2UE::SaveExtractionCatalog(CatalogPath, Library, Binding, SupplementalPaths, Error));
	}
	int32 ComparedFiles = 0;
	uint64 ComparedBytes = 0;
	bool bExtracted = false;
	FREPakWorkState ExtractState;
	if (bPreview && Mode == TEXT("sample"))
	{
		const FString Sm82Mdf = TEXT("natives/stm/environment/props/sm8x/sm82/sm82_046/sm82_046_00.mdf2.") + Library.Versions.FindChecked(TEXT("MDF2_VERSION"));
		if (!bRe4) Test.TestTrue(TEXT("Original sm82 missing material is recovered from real PAK"), HasDependency(Plan, Sm82Mdf));
		else Test.TestTrue(TEXT("Steam SpeedTree material recovered"), Plan.Items.ContainsByPredicate([](const FREPakExtractItem& Item) { return Item.ResourcePath.EndsWith(TEXT("sm15_518_02_mat.mdf2.32")); }));
		Test.TestTrue(TEXT("Sample includes recovered texture dependencies"), Plan.Items.ContainsByPredicate([](const FREPakExtractItem& Item) { return Item.ResourcePath.Contains(TEXT(".tex.")); }));
		bExtracted = FREPakSet::Extract(Plan, Binding.Root, ExtractState, Error);
		Test.TestTrue(TEXT("Extract representative meshes and dependencies into isolated Saved output: ") + Error, bExtracted);
		Test.TestEqual(TEXT("No planned sample file fails extraction"), ExtractState.FailedFiles.load(), 0);
		for (const FREPakExtractItem& Item : Plan.Items)
		{
			TArray<uint8> NativeBytes, ExtractedBytes;
			if (Test.TestTrue(TEXT("Read native PAK payload: ") + Item.ResourcePath, Archives.Read(Item.ResourcePath, NativeBytes, Error)) &&
			    Test.TestTrue(TEXT("Read extracted payload: ") + Item.ResourcePath, FFileHelper::LoadFileToArray(ExtractedBytes, *(Binding.Root / Item.ResourcePath))) &&
			    Test.TestTrue(TEXT("Extracted bytes equal native PAK read: ") + Item.ResourcePath, NativeBytes == ExtractedBytes))
			{
				++ComparedFiles;
				ComparedBytes += NativeBytes.Num();
				if (Selected.Contains(Item.ResourcePath))
				{
					TArray<FString> Names;
					FREMesh ParsedMesh;
					uint32 Magic;
					FMemory::Memcpy(&Magic, NativeBytes.GetData(), sizeof(Magic));
					const FString Source = Binding.Root / Item.ResourcePath;
					const bool bMeshRead = Source.Contains(TEXT(".stmesh.")) ? RE2UE::ReadStmesh(NativeBytes, Source, ParsedMesh, Error) : Magic == 0x594c504d ? RE2UE::ReadMply(NativeBytes, Source, ParsedMesh, Error) : RE2UE::ReadMesh(NativeBytes, Source, ParsedMesh, Error);
					Test.TestTrue(TEXT("Read extracted sample geometry: ") + Source, bMeshRead);
					Test.TestTrue(TEXT("Read lightweight sample material names"), RE2UE::ReadMeshMaterialNames(NativeBytes, Source, Names, Error));
					Test.TestTrue(TEXT("Dependency names match the full geometry reader: ") + Item.ResourcePath, Names == ParsedMesh.Materials);
				}
			}
		}
		Test.TestEqual(TEXT("Every planned sample file byte-compared"), ComparedFiles, Plan.Items.Num());
	}
	auto Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("mode"), Mode);
	Json->SetStringField(TEXT("supplemental_catalog"), bSaveCatalog ? CatalogPath : FString());
	Json->SetStringField(TEXT("library"), LibraryPath);
	Json->SetStringField(TEXT("output_root"), Binding.Root);
	Json->SetBoolField(TEXT("preview_completed"), bPreview);
	Json->SetStringField(TEXT("error"), Error);
	Json->SetNumberField(TEXT("archives"), PakPaths.Num());
	Json->SetNumberField(TEXT("selected_meshes"), Selected.Num());
	Json->SetNumberField(TEXT("initial_missing"), InitiallyMissing);
	Json->SetNumberField(TEXT("planned_files"), Plan.Items.Num());
	Json->SetNumberField(TEXT("planned_bytes"), double(Plan.TotalBytes));
	Json->SetNumberField(TEXT("added_files"), Report.AddedFiles);
	Json->SetNumberField(TEXT("missing_dependencies"), Report.MissingFiles);
	Json->SetNumberField(TEXT("unresolved_meshes"), Report.UnresolvedMeshes);
	Json->SetNumberField(TEXT("ambiguous_meshes"), Report.AmbiguousMeshes);
	Json->SetBoolField(TEXT("extracted"), bExtracted);
	Json->SetNumberField(TEXT("failed_files"), ExtractState.FailedFiles.load());
	Json->SetNumberField(TEXT("compared_files"), ComparedFiles);
	Json->SetNumberField(TEXT("compared_bytes"), double(ComparedBytes));
	for (const auto& Pair : TMap<FString, TArray<FString>>{{TEXT("selected_paths"), Selected}, {TEXT("missing_paths"), Plan.MissingPaths}, {TEXT("discovered_paths"), Report.DiscoveredPaths}})
	{
		TArray<TSharedPtr<FJsonValue>> Values;
		for (const FString& Path : Pair.Value)
		{
			Values.Add(MakeShared<FJsonValueString>(Path));
		}
		Json->SetArrayField(Pair.Key, Values);
	}
	TArray<TSharedPtr<FJsonValue>> Records;
	for (const FREExtractionDependency& Record : Report.Records)
	{
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("path"), Record.ResourcePath);
		Row->SetStringField(TEXT("referenced_by"), Record.ReferencedBy);
		Row->SetStringField(TEXT("kind"), Record.Kind);
		Row->SetStringField(TEXT("status"), Record.Status);
		Row->SetBoolField(TEXT("in_catalog"), Record.bInCatalog);
		Records.Add(MakeShared<FJsonValueObject>(Row));
	}
	Json->SetArrayField(TEXT("dependencies"), Records);
	TArray<TSharedPtr<FJsonValue>> Issues;
	for (const FREPakIssue& Issue : Plan.Issues)
	{
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("path"), Issue.ResourcePath);
		Row->SetStringField(TEXT("message"), Issue.Message);
		Issues.Add(MakeShared<FJsonValueObject>(Row));
	}
	Json->SetArrayField(TEXT("issues"), Issues);
	FString Text;
	FJsonSerializer::Serialize(Json, TJsonWriterFactory<>::Create(&Text));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(ReportPath), true);
	Test.TestTrue(TEXT("Save complete dependency survey report"), FFileHelper::SaveStringToFile(Text, *ReportPath));
	Test.AddInfo(FString::Printf(TEXT("%s %s survey: %d meshes, %d planned, %d added, %d missing, %d unresolved, %d ambiguous, %d compared. Report: %s"),
	    *Game, *Mode,
	    Selected.Num(),
	    Plan.Items.Num(),
	    Report.AddedFiles,
	    Report.MissingFiles,
	    Report.UnresolvedMeshes,
	    Report.AmbiguousMeshes,
	    ComparedFiles,
	    *ReportPath));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionDD2SurveyTest, "RE2UE.Pak.DD2DependencySurvey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionDD2SurveyTest::RunTest(const FString&)
{
	return SurveyExtractionDependencies(*this, false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionRE4SurveyTest, "RE2UE.RE4.Pak.DependencySurvey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionRE4SurveyTest::RunTest(const FString&)
{
	return SurveyExtractionDependencies(*this, true);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE4ExtractedDependencyReload, "RE2UE.RE4.Pak.ReloadExtractedModels", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE4ExtractedDependencyReload::RunTest(const FString&)
{
	FREAssetLibrary Library;
	FString Error;
	const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE4_LIBRARY"));
	if (!TestTrue(TEXT("Load formal RE4 catalog"), Library.Load(Package, TEXT("RE4"), Error)))
	{
		AddError(Error);
		return false;
	}
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE4_EXTRACTED"));
	TArray<FString> Paths;
	if (!TestTrue(TEXT("Read small extraction sample"), FFileHelper::LoadFileToStringArray(Paths, *FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE4_DEPENDENCY_PATHS"))))) return false;
	for (const FString& Path : Paths)
	{
		const auto* Entry = Library.ByKey.Find(TEXT("RE4|RE4|") + Path + TEXT("||"));
		if (!TestNotNull(Path, Entry)) return false;
		const auto Asset = RE2UE::Prepare(Library, **Entry, Binding, false);
		if (!TestTrue(TEXT("Fresh process validates extracted geometry: ") + Path, Asset.Result.Check != ERECheckState::Blocked))
			for (const auto& Issue : Asset.Result.Issues) AddError(Issue.Code + TEXT(": ") + Issue.Message);
		if (Path.EndsWith(TEXT("sm15_518_02.stmesh")))
		{
			TestFalse(TEXT("Rehydrated tree has source materials"), Asset.Materials.IsEmpty());
			for (const auto& Issue : Asset.Result.Issues)
				TestFalse(TEXT("No missing or ambiguous material in isolated tree"), Issue.Code == TEXT("MissingMaterial") || Issue.Code == TEXT("AmbiguousMaterial"));
		}
	}
	return TestEqual(TEXT("All representative sources checked"), Paths.Num(), 20);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionGroomTest, "RE2UE.Pak.DependencyGroom", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionGroomTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/GroomExtract") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	const FString Mesh = TEXT("natives/stm/character/ch/ch01/ch0100/10/ch0100_10.mesh.251121828");
	TMap<FString, TArray<uint8>> Resources{{Mesh, DependencyMesh({})}};
	for (const FString Id : {TEXT("ch0100"), TEXT("ch0103"), TEXT("ch0106"), TEXT("ch0110")})
	{
		const FString Part = TEXT("natives/stm/character/ch/ch01/") + Id + TEXT("/22/") + Id + TEXT("_22");
		Resources.Add(Part + TEXT(".strands.31"), {1});
		Resources.Add(Part + TEXT("_strandsbindingdata.sbd.251121870"), {2});
	}
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("PRAGMATA");
	Library.Versions = {{TEXT("STRANDS_VERSION"), TEXT("31")}, {TEXT("SBD_VERSION"), TEXT("251121870")}};
	FRESourceBinding Binding;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = Root;
	FREPakWorkState State;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREExtractionDependencyReport Report;
	FString Error;
	if (!SaveDependencyPak(Root / TEXT("hair.pak"), Resources) || !Archives.Open({Root / TEXT("hair.pak")}, Error)
	    || !Archives.MakePlan({Mesh}, Plan, Error) || !RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error))
	{
		AddError(Error);
		return false;
	}
	for (const auto& Resource : Resources) TestTrue(*Resource.Key, HasDependency(Plan, Resource.Key));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionGroomProfileTest, "RE2UE.Pak.DependencyGroomProfile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionGroomProfileTest::RunTest(const FString&)
{
	const FString SourceRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_GROOM_SOURCE_PRAGMATA"));
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/GroomExtract") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	const FString Part = TEXT("natives/stm/character/ch/ch09/ch0900/22/ch0900_22");
	const FString Hair = Part + TEXT("_strand.strands.31");
	const FString Gradient = TEXT("natives/stm/character/ch/ch01/ch0100/22/ch0100_22_strand_gradienttexture_");
	const TArray<FString> Paths = {Hair, Part + TEXT("_strandsbindingdata.sbd.251121870"), Part + TEXT("_strand_mat.mdf2.51"),
	    Part + TEXT("_default.gpus.13"), TEXT("natives/stm/character/prefab/ch09000/ch09000_hair_strands.pfb.18"),
	    Gradient + TEXT("a_v3.tex.251111100"), Gradient + TEXT("b_v3.tex.251111100"), Gradient + TEXT("c_v3.tex.251111100"),
	    TEXT("natives/stm/systems/rendering/nullwhite.tex.251111100")};
	TMap<FString, TArray<uint8>> Resources;
	for (const FString& Path : Paths)
		if (!TestTrue(*Path, FFileHelper::LoadFileToArray(Resources.Add(Path), *(SourceRoot / Path)))) return false;
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("PRAGMATA");
	Library.Versions = {{TEXT("STRANDS_VERSION"), TEXT("31")}, {TEXT("PFB_VERSION"), TEXT("18")}, {TEXT("SBD_VERSION"), TEXT("251121870")},
	    {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("GPUS_VERSION"), TEXT("13")}, {TEXT("TEX_VERSION"), TEXT("251111100")}};
	FRESourceBinding Binding;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = Root;
	FREPakWorkState State;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREExtractionDependencyReport Report;
	FString Error;
	if (!SaveDependencyPak(Root / TEXT("profile.pak"), Resources) || !Archives.Open({Root / TEXT("profile.pak")}, Error)
	    || !Archives.MakePlan({Hair}, Plan, Error) || !RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error))
	{
		AddError(Error);
		return false;
	}
	for (const auto& Path : Paths) TestTrue(*Path, HasDependency(Plan, Path));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRERE9DependencyTest, "RE2UE.RE9.CoreDependencies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRERE9DependencyTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_DEPENDENCIES"));
	if (Manifest.IsEmpty())
	{
		AddInfo(TEXT("Set RE2UE_TEST_RE9_DEPENDENCIES to run the RE9 real-game checks."));
		return true;
	}
	FString Text, Error;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Read independent RE9 sample manifest"), FFileHelper::LoadFileToString(Text, *Manifest)) ||
	    !TestTrue(TEXT("Parse manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input)))
	{
		return false;
	}
	FREAssetLibrary Library;
	Library.Game = TEXT("RE9");
	Library.Id = Library.Game;
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("250925211")},
	    {TEXT("MDF2_VERSION"), TEXT("51")},
	    {TEXT("TEX_VERSION"), TEXT("250813143")},
	    {TEXT("MOTLIST_VERSION"), TEXT("1047")},
	    {TEXT("MOTBANK_VERSION"), TEXT("4")},
	    {TEXT("MOT_VERSION"), TEXT("983")},
	    {TEXT("JMAP_VERSION"), TEXT("28")},
	    {TEXT("UVAR_VERSION"), TEXT("3")},
	    {TEXT("MOTFSM2_VERSION"), TEXT("45")},
	    {TEXT("FSMV2_VERSION"), TEXT("42")},
	    {TEXT("MABA_VERSION"), TEXT("4")},
	    {TEXT("USER_VERSION"), TEXT("3")}};
	const TSharedPtr<FJsonObject>* Versions;
	if (Input->TryGetObjectField(TEXT("versions"), Versions))
		for (const auto& Pair : (*Versions)->Values) Library.Versions.Add(FString(Pair.Key), Pair.Value->AsString());
	FRESourceBinding Binding;
	Binding.Game = Library.Game;
	Binding.LibraryId = Library.Id;
	Binding.Platform = TEXT("stm");
	TArray<FString> Paks, MaterialPaths;
	for (const auto& Path : Input->GetArrayField(TEXT("paks")))
	{
		Paks.Add(Path->AsString());
	}
	for (const auto& Path : Input->GetArrayField(TEXT("materials")))
	{
		MaterialPaths.Add(Path->AsString());
	}
	FREPakSet Archives;
	if (!Archives.Open(Paks, Error))
	{
		AddError(Error);
		return false;
	}
	const FString Root = Input->GetStringField(TEXT("output")) / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	int32 Index = 0;
	for (const auto& Value : Input->GetArrayField(TEXT("cases")))
	{
		const auto& Row = Value->AsObject();
		const FString Path = Row->GetStringField(TEXT("path"));
		Binding.Root = Root / FString::FromInt(Index++);
		FREPakExtractPlan Plan;
		FREPakWorkState State;
		FREExtractionDependencyReport Report;
		if (!Archives.MakePlan({Path}, Plan, Error) || !RE2UE::AddExtractionDependencies(Archives, Library, Binding, MaterialPaths, Plan, State, Report, Error))
		{
			AddError(Error);
			return false;
		}
		const auto& Expected = Row->GetObjectField(TEXT("files"));
		TestEqual(Path + TEXT(" extraction count"), Plan.Items.Num(), Expected->Values.Num());
		for (const auto& Item : Plan.Items)
		{
			TestTrue(Item.ResourcePath, Expected->HasField(Item.ResourcePath));
		}
		TestEqual(Path + TEXT(" missing count"), Plan.MissingPaths.Num(), Row->GetArrayField(TEXT("missing")).Num());
		for (const auto& Missing : Row->GetArrayField(TEXT("missing")))
		{
			TestTrue(Missing->AsString(), Plan.MissingPaths.Contains(Missing->AsString()));
		}
		AddInfo(FString::Printf(TEXT("%s files=%d missing=%d unresolved=%d ambiguous=%d"), *Path, Plan.Items.Num(), Plan.MissingPaths.Num(), Report.UnresolvedMeshes, Report.AmbiguousMeshes));
		for (const FREPakIssue& Issue : Plan.Issues)
		{
			AddInfo(Issue.ResourcePath + TEXT(" ") + Issue.Message);
		}
		if (!FREPakSet::Extract(Plan, Binding.Root, State, Error))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("No write failures"), State.FailedFiles.load(), 0);
		for (const auto& Source : Row->GetArrayField(TEXT("validate")))
		{
			FREAssetEntry Entry;
			FString Logical = FPaths::GetPath(Source->AsString()) / FPaths::GetBaseFilename(Source->AsString());
			Logical.RemoveFromStart(TEXT("natives/stm/"));
			Entry.Path = Logical;
			Entry.Type = FPaths::GetExtension(Logical);
			const FREPreparedAsset Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
			TestTrue(TEXT("Validate from extracted files: ") + Logical, Prepared.Result.Outcome == EREItemOutcome::Validated);
			AddInfo(FString::Printf(TEXT("Validate %s outcome=%d issues=%d"), *Logical, int32(Prepared.Result.Outcome), Prepared.Result.Issues.Num()));
			for (const auto& Issue : Prepared.Result.Issues)
			{
				AddInfo(Logical + TEXT(" ") + Issue.Code + TEXT(" ") + Issue.Path + TEXT(" ") + Issue.Message);
			}
		}
	}
	TestTrue(TEXT("Record directories for independent SHA-256 verification"), FFileHelper::SaveStringToFile(Root, *(Manifest + TEXT(".output"))));
	return true;
}
