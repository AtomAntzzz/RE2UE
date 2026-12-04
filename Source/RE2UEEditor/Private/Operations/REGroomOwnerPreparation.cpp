#include "REGroomOwnerPreparation.h"
#include "Algo/Find.h"
#include "Algo/AnyOf.h"
#include "REValidation.h"
#include "Formats/REStrandsReader.h"
#include "Misc/FileHelper.h"

namespace
{
	// Mesh, curve and SBD references verified in the costume prefabs and binding records.
	struct FOwner { const TCHAR* Game; const TCHAR* Mesh; const TCHAR* Hair; const TCHAR* Binding; const TCHAR* Prefab; };
	const FOwner Owners[] = {
        {TEXT("RE9"), TEXT("character/ch/ch01/0100/10/00/ch0100_10_00.mesh"), TEXT("character/ch/ch01/0100/21/00/ch0100_21_00_strand_hair.strands"), TEXT("character/ch/ch01/0100/21/00/ch0100_21_00_strand_hair.sbd"), TEXT("character/ch/ch01/0100/21/ch0100_21_000.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch01/0100/10/00/ch0100_10_00.mesh"), TEXT("character/ch/ch01/0100/21/01/ch0100_21_01_strand_hair.strands"), TEXT("character/ch/ch01/0100/21/01/ch0100_21_01_strand_hair.sbd"), TEXT("character/ch/ch01/0100/21/ch0100_21_013.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch02/0200/10/00/ch0200_10_00.mesh"), TEXT("character/ch/ch02/0200/21/00/ch0200_21_00_strand_hair.strands"), TEXT("character/ch/ch02/0200/21/00/ch0200_21_00_strand_hair.sbd"), TEXT("character/ch/ch02/0200/21/ch0200_21_000.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch02/0200/10/00/ch0200_10_00.mesh"), TEXT("character/ch/ch02/0200/21/02/ch0200_21_02_strand_hair.strands"), TEXT("character/ch/ch02/0200/21/02/ch0200_21_02_strand_hair.sbd"), TEXT("character/ch/ch02/0200/21/ch0200_21_008.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch02/0200/10/00/ch0200_10_00.mesh"), TEXT("character/ch/ch02/0200/21/03/ch0200_21_03_strand_hair.strands"), TEXT("character/ch/ch02/0200/21/03/ch0200_21_03_strand_hair.sbd"), TEXT("character/ch/ch02/0200/21/ch0200_21_005.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch06/0600/10/00/ch0600_10_00.mesh"), TEXT("character/ch/ch06/0600/21/00/ch0600_21_00_strand_hair.strands"), TEXT("character/ch/ch06/0600/21/00/ch0600_21_00_strand_hair.sbd"), TEXT("character/ch/ch06/0600/21/ch0600_21_000.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch06/0600/10/00/ch0600_10_00.mesh"), TEXT("character/ch/ch06/0600/21/01/ch0600_21_01_strand_hair.strands"), TEXT("character/ch/ch06/0600/21/01/ch0600_21_01_strand_hair.sbd"), TEXT("character/ch/ch06/0600/21/ch0600_21_002.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch12/1210/10/02/ch1210_10_02.mesh"), TEXT("character/ch/ch12/1210/21/00/ch1210_21_00_strand_hair.strands"), TEXT("character/ch/ch12/1210/21/00/ch1210_21_00_strand_hair.sbd"), TEXT("character/ch/ch12/1210/21/ch1210_21_003.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch13/1300/10/00/ch1300_10_00.mesh"), TEXT("character/ch/ch13/1300/21/00/ch1300_21_00_strand_hair.strands"), TEXT("character/ch/ch13/1300/21/00/ch1300_21_00_strand_hair.sbd"), TEXT("character/ch/ch03/0300/21/ch0300_21_000.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch13/1300/10/10/ch1300_10_10.mesh"), TEXT("character/ch/ch13/1300/21/10/ch1300_21_10_strand_hair.strands"), TEXT("character/ch/ch13/1300/21/10/ch1300_21_10_strand_hair.sbd"), TEXT("character/ch/ch13/1300/21/ch1300_21_000.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch15/1500/10/00/ch1500_10_00.mesh"), TEXT("character/ch/ch15/1500/21/00/ch1500_21_00_strand_hair.strands"), TEXT("character/ch/ch15/1500/21/00/ch1500_21_00_strand_hair.sbd"), TEXT("character/ch/ch15/1500/21/ch1500_21_000.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch15/1510/10/00/ch1510_10_00.mesh"), TEXT("character/ch/ch15/1510/21/00/ch1510_21_00_strand_hair.strands"), TEXT("character/ch/ch15/1510/21/00/ch1510_21_00_strand_hair.sbd"), TEXT("character/ch/ch15/1510/21/ch1510_21_000.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch18/1800/10/00/ch1800_10_00.mesh"), TEXT("character/ch/ch18/1800/21/00/ch1800_21_00_strand_hair.strands"), TEXT("character/ch/ch18/1800/21/00/ch1800_21_00_strand_hair.sbd"), TEXT("character/ch/ch18/1800/21/ch1800_21_000.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch40/4000/10/58/ch4000_10_58.mesh"), TEXT("character/ch/ch40/4000/21/58/ch4000_21_58_strand_hair.strands"), TEXT("character/ch/ch40/4000/21/58/ch4000_21_58_strand_hair.sbd"), TEXT("character/ch/ch47/4710/21/ch4710_21_001.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch40/4000/10/60/ch4000_10_60.mesh"), TEXT("character/ch/ch40/4000/21/60/ch4000_21_60_strand_hair.strands"), TEXT("character/ch/ch40/4000/21/60/ch4000_21_60_strand_hair.sbd"), TEXT("character/ch/ch40/4050/21/ch4050_21_002.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch40/4000/10/62/ch4000_10_62.mesh"), TEXT("character/ch/ch40/4000/21/62/ch4000_21_62_strand_hair.strands"), TEXT("character/ch/ch40/4000/21/62/ch4000_21_62_strand_hair.sbd"), TEXT("character/ch/ch40/4010/21/ch4010_21_019.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch40/4000/10/64/ch4000_10_64.mesh"), TEXT("character/ch/ch40/4000/21/64/ch4000_21_64_strand_hair.strands"), TEXT("character/ch/ch40/4000/21/64/ch4000_21_64_strand_hair.sbd"), TEXT("character/ch/ch40/4030/21/ch4030_21_001.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch40/4000/10/64/ch4000_10_64.mesh"), TEXT("character/ch/ch40/4000/21/65/ch4000_21_65_strand_hair.strands"), TEXT("character/ch/ch40/4000/21/65/ch4000_21_65_strand_hair.sbd"), TEXT("character/ch/ch40/4030/21/ch4030_21_062.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch40/4000/10/67/ch4000_10_67.mesh"), TEXT("character/ch/ch40/4000/21/67/ch4000_21_67_strand_hair.strands"), TEXT("character/ch/ch40/4000/21/67/ch4000_21_67_strand_hair.sbd"), TEXT("character/ch/ch47/4750/21/ch4750_21_014.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch40/4000/10/68/ch4000_10_68.mesh"), TEXT("character/ch/ch40/4000/21/68/ch4000_21_68_strand_hair.strands"), TEXT("character/ch/ch40/4000/21/68/ch4000_21_68_strand_hair.sbd"), TEXT("character/ch/ch47/4750/21/ch4750_21_015.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch40/4000/10/69/ch4000_10_69.mesh"), TEXT("character/ch/ch40/4000/21/69/ch4000_21_69_strand_hair.strands"), TEXT("character/ch/ch40/4000/21/69/ch4000_21_69_strand_hair.sbd"), TEXT("character/ch/ch47/4710/21/ch4710_21_103.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch41/4100/10/60/ch4100_10_60.mesh"), TEXT("character/ch/ch41/4100/21/60/ch4100_21_60_strand_hair.strands"), TEXT("character/ch/ch41/4100/21/60/ch4100_21_60_strand_hair.sbd"), TEXT("character/ch/ch41/4155/21/ch4155_21_002.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch41/4100/10/61/ch4100_10_61.mesh"), TEXT("character/ch/ch41/4100/21/61/ch4100_21_61_strand_hair.strands"), TEXT("character/ch/ch41/4100/21/61/ch4100_21_61_strand_hair.sbd"), TEXT("character/ch/ch48/4810/21/ch4810_21_001.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch41/4100/10/63/ch4100_10_63.mesh"), TEXT("character/ch/ch41/4100/21/63/ch4100_21_63_strand_hair.strands"), TEXT("character/ch/ch41/4100/21/63/ch4100_21_63_strand_hair.sbd"), TEXT("character/ch/ch48/4810/21/ch4810_21_000.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch51/5100/10/00/ch5100_10_00.mesh"), TEXT("character/ch/ch51/5100/21/02/ch5100_21_02_strand_hair.strands"), TEXT("character/ch/ch51/5100/21/02/ch5100_21_02_strand_hair.sbd"), TEXT("character/ch/ch51/5100/21/ch5100_21_002.pfb")},
        {TEXT("RE9"), TEXT("character/ch/ch80/8000/21/00/ch8000_21_00_scalp.mesh"), TEXT("character/ch/ch80/8000/21/00/ch8000_21_00_strand_hair.strands"), TEXT("character/ch/ch80/8000/21/00/ch8000_21_00_scalp.sbd"), TEXT("character/ch/ch80/8000/21/ch8000_21_000.pfb")},
		{TEXT("PRAGMATA"), TEXT("character/ch/ch01/ch0100/10/ch0100_10.mesh"), TEXT("character/ch/ch01/ch0100/22/ch0100_22.strands"), TEXT("character/ch/ch01/ch0100/22/ch0100_22_strandsbindingdata.sbd"), TEXT("character/prefab/ch05000/cospa0000/ch05000_parts_hair_strand2.pfb")},
		{TEXT("PRAGMATA"), TEXT("character/ch/ch01/ch0100/10/ch0100_10.mesh"), TEXT("character/ch/ch01/ch0103/22/ch0103_22.strands"), TEXT("character/ch/ch01/ch0103/22/ch0103_22_strandsbindingdata.sbd"), TEXT("character/prefab/ch05000/cospa1010/ch05000_parts_hair_strand2hair_strand_cospa1010.pfb")},
		{TEXT("PRAGMATA"), TEXT("character/ch/ch01/ch0100/10/ch0100_10.mesh"), TEXT("character/ch/ch01/ch0106/22/ch0106_22.strands"), TEXT("character/ch/ch01/ch0106/22/ch0106_22_strandsbindingdata.sbd"), TEXT("character/prefab/ch05000/cospa0010/ch05000_parts_hair_strand2hair_strand_cospa0010.pfb")},
		{TEXT("PRAGMATA"), TEXT("character/ch/ch01/ch0100/10/ch0100_10.mesh"), TEXT("character/ch/ch01/ch0110/22/ch0110_22.strands"), TEXT("character/ch/ch01/ch0110/22/ch0110_22_strandsbindingdata.sbd"), TEXT("character/prefab/ch05000/cospa0040/ch05000_parts_hair_strand2hair_strand_cospa0040.pfb")},
		{TEXT("PRAGMATA"), TEXT("character/ch/ch09/ch0900/10/ch0900_10.mesh"), TEXT("character/ch/ch09/ch0900/22/ch0900_22_strand.strands"), TEXT("character/ch/ch09/ch0900/22/ch0900_22_strandsbindingdata.sbd"), TEXT("character/prefab/ch09000/ch09000_hair_strands.pfb")},
		{TEXT("PRAGMATA"), TEXT("character/ch/ch09/ch0950/10/ch0950_10.mesh"), TEXT("character/ch/ch09/ch0950/22/ch0950_22_strand.strands"), TEXT("character/ch/ch09/ch0950/22/ch0950_22_strandsbindingdata.sbd"), TEXT("character/prefab/ch09001/ch09001_hair_strands.pfb")},
		{TEXT("RE4"), TEXT("_chainsaw/character/ch/cha0/cha000/21/cha000_21.mesh"), TEXT("_chainsaw/character/ch/cha0/cha000/21/cha000_21_strand.strands"), TEXT("_chainsaw/character/ch/cha0/cha000/21/cha000_21.sbd"), TEXT("_chainsaw/appsystem/character/ch0a0z0/costume/cha000_21.pfb")},
		{TEXT("RE4"), TEXT("_chainsaw/character/ch/cha0/cha005/21/cha005_21.mesh"), TEXT("_chainsaw/character/ch/cha0/cha005/21/cha005_21_strand.strands"), TEXT("_chainsaw/character/ch/cha0/cha005/21/cha005_21.sbd"), TEXT("_chainsaw/appsystem/character/ch0a0z0/costume/cha005_21.pfb")},
		{TEXT("RE4"), TEXT("_chainsaw/character/ch/cha0/cha006/21/cha006_21.mesh"), TEXT("_chainsaw/character/ch/cha0/cha006/21/cha006_21_strand.strands"), TEXT("_chainsaw/character/ch/cha0/cha006/21/cha006_21.sbd"), TEXT("_chainsaw/appsystem/character/ch0a0z0/costume/cha006_21.pfb")},
		{TEXT("RE4"), TEXT("_chainsaw/character/ch/cha0/cha007/21/cha007_21.mesh"), TEXT("_chainsaw/character/ch/cha0/cha007/21/cha007_21_strand.strands"), TEXT("_chainsaw/character/ch/cha0/cha007/21/cha007_21.sbd"), TEXT("_chainsaw/appsystem/character/ch0a0z0/costume/cha007_21.pfb")},
		{TEXT("RE4"), TEXT("_chainsaw/character/ch/cha1/cha100/21/cha100_21.mesh"), TEXT("_chainsaw/character/ch/cha1/cha100/21/cha100_21_strand.strands"), TEXT("_chainsaw/character/ch/cha1/cha100/21/cha100_21.sbd"), TEXT("_chainsaw/appsystem/character/ch2a1z0/costume/cha100_21.pfb")},
		{TEXT("RE4"), TEXT("_chainsaw/character/ch/cha1/cha102/21/cha102_21.mesh"), TEXT("_chainsaw/character/ch/cha1/cha102/21/cha102_21_strand.strands"), TEXT("_chainsaw/character/ch/cha1/cha102/21/cha102_21.sbd"), TEXT("_chainsaw/appsystem/character/ch2a1z0/costume/cha102_21.pfb")},
		{TEXT("RE4"), TEXT("_chainsaw/character/ch/cha1/cha103/21/cha103_21.mesh"), TEXT("_chainsaw/character/ch/cha1/cha103/21/cha103_21_strand.strands"), TEXT("_chainsaw/character/ch/cha1/cha103/21/cha103_21.sbd"), TEXT("_chainsaw/appsystem/character/ch2a1z0/costume/cha103_21.pfb")},
		{TEXT("RE4"), TEXT("_chainsaw/character/ch/cha2/cha200/21/cha200_21.mesh"), TEXT("_chainsaw/character/ch/cha2/cha200/21/cha200_21_strand.strands"), TEXT("_chainsaw/character/ch/cha2/cha200/21/cha200_21.sbd"), TEXT("_chainsaw/appsystem/character/ch2a200/costume/cha200_21.pfb")},
		{TEXT("RE4"), TEXT("_chainsaw/character/ch/cha3/cha300/11/cha300_11.mesh"), TEXT("_chainsaw/character/ch/cha3/cha300/22/cha300_22_strand.strands"), TEXT("_chainsaw/character/ch/cha3/cha300/22/cha300_22.sbd"), TEXT("_chainsaw/appsystem/character/ch2a3z0/costume/cha300_11.pfb")},
		{TEXT("RE4"), TEXT("_chainsaw/character/ch/cha3/cha300/21/cha300_21.mesh"), TEXT("_chainsaw/character/ch/cha3/cha300/21/cha300_21_strand.strands"), TEXT("_chainsaw/character/ch/cha3/cha300/21/cha300_21.sbd"), TEXT("_chainsaw/appsystem/character/ch2a3z0/costume/cha300_21.pfb")},
		{TEXT("RE4"), TEXT("_mercenaries/character/ch/cha8/cha800/21/cha800_21.mesh"), TEXT("_mercenaries/character/ch/cha8/cha800/21/cha800_21_strand.strands"), TEXT("_mercenaries/character/ch/cha8/cha800/21/cha800_21.sbd"), TEXT("_mercenaries/appsystem/character/ch3a8z0/costume/cha800_21.pfb")},
		{TEXT("RE4"), TEXT("_mercenaries/character/ch/chj0/chj000/21/chj000_21.mesh"), TEXT("_mercenaries/character/ch/chj0/chj000/21/chj000_21_strand.strands"), TEXT("_mercenaries/character/ch/chj0/chj000/21/chj000_21.sbd"), TEXT("_anotherorder/appsystem/character/ch2a6z0/costume/chj000_21.pfb")},
	};
	template<typename Decoder>
	bool ReadGroomDependency(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding, const FString& Path, Decoder&& Decode)
	{
		FREAssetEntry Entry;
		Entry.Path = Path;
		Entry.Type = FPaths::GetExtension(Path);
		FString Source, Error;
		TArray<uint8> Bytes;
		if (Library.SourcePath(Entry, Binding.Root, Binding.Platform, Source, Error))
		{
			Out.Files.Add({Source, IFileManager::Get().FileSize(*Source), IFileManager::Get().GetTimeStamp(*Source)});
			if (!FFileHelper::LoadFileToArray(Bytes, *Source)) Error = TEXT("Cannot read the Groom source dependency.");
			else Decode(Bytes, Source, Error);
		}
		auto& Dep = Out.Result.Dependencies.AddDefaulted_GetRef();
		Dep.Path = Source.IsEmpty() ? Path : Source;
		Dep.bChecked = true;
		Dep.bRequired = false;
		Dep.bAvailable = Error.IsEmpty();
		Dep.Reason = Error.IsEmpty() ? TEXT("Groom profile") : Error;
		if (!Error.IsEmpty())
			RE2UE::Issue(Out.Result, TEXT("GroomProfileSource"), TEXT("Groom"), Path, Error,
				NSLOCTEXT("RE2UE", "CheckGroomProfileSource", "Extract the matching Groom profile and validate again.").ToString(), false);
		return Error.IsEmpty();
	}
}

bool RE2UE::IsPragmataGroomPrefab(const FString& Path)
{
	FString Logical = Path.ToLower();
	if (Logical.RemoveFromEnd(TEXT(".18")))
	{
		FPaths::NormalizeFilename(Logical);
		const FString Prefix = TEXT("/natives/stm/");
		const int32 Platform = Logical.Find(Prefix, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		if (Platform != INDEX_NONE) Logical.RightChopInline(Platform + Prefix.Len());
	}
	// Two additional costumes reuse a hairstyle from the canonical owner table.
	if (Logical == TEXT("character/prefab/ch05000/cospa2000/ch05000_parts_hair_strand2hair_strand_cospa2000.pfb") ||
	    Logical == TEXT("character/prefab/ch05000/cospa2010/ch05000_parts_hair_strand2hair_strand_cospa2010.pfb")) return true;
	return Algo::AnyOf(Owners, [&](const FOwner& Owner) { return Logical == Owner.Prefab && FCString::Strcmp(Owner.Game, TEXT("PRAGMATA")) == 0; });
}

bool RE2UE::IsRE9GroomPrefab(const FString& Logical)
{
	static const TSet<FString> AdditionalCostumes = {
        TEXT("character/ch/ch01/0100/21/ch0100_21_001.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_003.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_004.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_005.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_006.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_007.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_008.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_009.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_010.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_011.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_012.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_014.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_015.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_016.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_017.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_018.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_019.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_020.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_100.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_102.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_401.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_403.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_404.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_408.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_409.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_410.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_415.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_416.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_417.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_500.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_601.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_603.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_604.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_608.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_609.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_610.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_615.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_616.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_617.pfb"),
        TEXT("character/ch/ch01/0100/21/ch0100_21_700.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_000.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_001.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_002.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_003.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_004.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_005.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_006.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_007.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_400.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_401.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_402.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_403.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_600.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_601.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_602.pfb"),
        TEXT("character/ch/ch01/0150/21/ch0150_21_603.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_000.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_001.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_002.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_003.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_004.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_005.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_006.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_007.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_008.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_400.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_401.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_402.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_403.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_600.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_601.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_602.pfb"),
        TEXT("character/ch/ch01/0151/21/ch0151_21_603.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_000.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_001.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_002.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_003.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_004.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_005.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_006.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_007.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_008.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_400.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_401.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_402.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_403.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_600.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_601.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_602.pfb"),
        TEXT("character/ch/ch01/0152/21/ch0152_21_603.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_000.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_001.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_002.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_003.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_004.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_005.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_006.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_007.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_008.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_400.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_401.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_402.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_403.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_600.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_601.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_602.pfb"),
        TEXT("character/ch/ch01/0153/21/ch0153_21_603.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_001.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_002.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_003.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_004.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_006.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_007.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_009.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_010.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_011.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_012.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_013.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_014.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_015.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_100.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_103.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_401.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_402.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_406.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_413.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_601.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_602.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_606.pfb"),
        TEXT("character/ch/ch02/0200/21/ch0200_21_613.pfb"),
        TEXT("character/ch/ch02/0250/21/ch0250_21_000.pfb"),
        TEXT("character/ch/ch02/0250/21/ch0250_21_001.pfb"),
        TEXT("character/ch/ch02/0250/21/ch0250_21_002.pfb"),
        TEXT("character/ch/ch02/0250/21/ch0250_21_401.pfb"),
        TEXT("character/ch/ch02/0250/21/ch0250_21_601.pfb"),
        TEXT("character/ch/ch02/0251/21/ch0251_21_000.pfb"),
        TEXT("character/ch/ch02/0251/21/ch0251_21_001.pfb"),
        TEXT("character/ch/ch02/0251/21/ch0251_21_400.pfb"),
        TEXT("character/ch/ch02/0251/21/ch0251_21_600.pfb"),
        TEXT("character/ch/ch02/0252/21/ch0252_21_000.pfb"),
        TEXT("character/ch/ch02/0252/21/ch0252_21_001.pfb"),
        TEXT("character/ch/ch02/0252/21/ch0252_21_002.pfb"),
        TEXT("character/ch/ch02/0252/21/ch0252_21_400.pfb"),
        TEXT("character/ch/ch02/0252/21/ch0252_21_600.pfb"),
        TEXT("character/ch/ch06/0600/21/ch0600_21_001.pfb"),
        TEXT("character/ch/ch12/1210/21/ch1210_21_004.pfb"),
        TEXT("character/ch/ch13/1300/21/ch1300_21_001.pfb"),
        TEXT("character/ch/ch13/1300/21/ch1300_21_013.pfb"),
        TEXT("character/ch/ch13/1300/21/ch1300_21_014.pfb"),
        TEXT("character/ch/ch40/4030/21/ch4030_21_002.pfb"),
        TEXT("character/ch/ch40/4030/21/ch4030_21_004.pfb"),
        TEXT("character/ch/ch47/4710/21/ch4710_21_019.pfb"),
        TEXT("character/ch/ch47/4730/21/ch4730_21_001.pfb"),
        TEXT("character/ch/ch47/4730/21/ch4730_21_002.pfb"),
        TEXT("character/ch/ch48/4855/21/ch4855_21_002.pfb"),
        TEXT("character/ch/ch51/5100/21/ch5100_21_003.pfb"),
        TEXT("character/ch/ch51/5100/21/ch5100_21_004.pfb"),
        TEXT("character/ch/ch80/8000/21/ch8000_21_001.pfb"),
        TEXT("character/ch/ch80/8000/21/ch8000_21_003.pfb"),
	};
	return AdditionalCostumes.Contains(Logical) || Algo::AnyOf(Owners, [&](const FOwner& Owner) { return Logical == Owner.Prefab && FCString::Strcmp(Owner.Game, TEXT("RE9")) == 0; });
}

bool RE2UE::HasOwnedGrooms(const FString& Game, const FString& MeshEntryPath)
{
	for (const FOwner& Owner : Owners)
	{
		if (Game == Owner.Game && MeshEntryPath.Equals(Owner.Mesh, ESearchCase::IgnoreCase)) return true;
	}
	return false;
}

FString RE2UE::GroomOwnerMesh(const FString& Game, const FString& StrandsEntryPath, const FString* CostumeBinding)
{
	for (const FOwner& Owner : Owners)
	{
		if (Game == Owner.Game && StrandsEntryPath.Equals(Owner.Hair, ESearchCase::IgnoreCase) &&
		    (!CostumeBinding || CostumeBinding->Equals(Owner.Binding, ESearchCase::IgnoreCase))) return Owner.Mesh;
	}
	return {};
}

TArray<FString> RE2UE::GroomDependencies(const FString& Game, const FString& LogicalPath)
{
	TArray<FString> Paths;
	for (const FOwner& Owner : Owners)
	{
		if (Game != Owner.Game) continue;
		if (LogicalPath.Equals(Owner.Mesh, ESearchCase::IgnoreCase))
		{
			Paths.Add(Owner.Hair);
			Paths.Add(Owner.Binding);
			Paths.AddUnique(Owner.Prefab);
		}
		else if (LogicalPath.Equals(Owner.Hair, ESearchCase::IgnoreCase))
		{
			Paths.Add(Owner.Binding);
			Paths.AddUnique(Owner.Prefab);
		}
	}
	return Paths;
}

const FRESceneMesh* RE2UE::FindGroomRenderer(const FREScene& Scene, const FString& Hair)
{
	for (const auto& Node : Scene.Nodes)
		for (const auto& Mesh : Node.Meshes)
			if (Mesh.Strands.Equals(Hair, ESearchCase::IgnoreCase)) return &Mesh;
	return nullptr;
}

void RE2UE::PrepareGroomProfile(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding)
{
	const FOwner* Owner = Algo::FindByPredicate(Owners, [&](const FOwner& Candidate)
		{ return Library.Game == Candidate.Game && Out.LogicalPath.Equals(Candidate.Hair, ESearchCase::IgnoreCase); });
	if (!Owner) return;


	ReadGroomDependency(Out, Library, Binding, Owner->Prefab, [&](const TArray<uint8>& Bytes, const FString& Source, FString& Error)
	{
		FREScene Scene;
		if (!ReadScene(Bytes, Source, Scene, Error, nullptr, Library.Game == TEXT("RE9"))) return;
		const auto* Renderer = FindGroomRenderer(Scene, Out.LogicalPath);
		if (!Renderer) { Error = TEXT("The costume has no renderer for this Groom."); return; }
		Out.GroomMaterialPath = Renderer->GroomMaterial;
		Out.GroomShading = Renderer->GroomShading;
		Out.GroomPhysics = Renderer->GroomPhysics;
	});
	PrepareGroomPhysicsPreset(Out, Library, Binding, Out.GroomPhysics);
}

void RE2UE::PrepareGroomPhysicsPreset(FREPreparedAsset& Out, const FREAssetLibrary& Library,
    const FRESourceBinding& Binding, FREGroomPhysics& Physics)
{
	if (Physics.Preset.IsEmpty()) return;
	if (!ReadGroomDependency(Out, Library, Binding, Physics.Preset,
	    [&](const TArray<uint8>& Bytes, const FString& Source, FString& Error) { ReadGroomPhysicsPreset(Bytes, Source, Physics, Error); }))
	{
		Physics.bEnabled = false;
	}
}

void RE2UE::PrepareOwnedGrooms(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding)
{
	for (const FOwner& Owner : Owners)
	{
		if (Library.Game != Owner.Game || !Out.LogicalPath.Equals(Owner.Mesh, ESearchCase::IgnoreCase)) continue;
		FREAssetEntry Sbd;
		Sbd.Path = Owner.Binding;
		Sbd.Type = TEXT("sbd");
		FString Source, Error;
		TArray<uint8> Bytes;
		if (Library.SourcePath(Sbd, Binding.Root, Binding.Platform, Source, Error))
		{
			Out.Files.Add({Source, IFileManager::Get().FileSize(*Source), IFileManager::Get().GetTimeStamp(*Source)});
			if (!FFileHelper::LoadFileToArray(Bytes, *Source))
				Error = TEXT("Could not read the source strand binding.");
			else ReadREStrandBinding(Bytes, Source, Owner.Mesh, Error);
		}
		auto& Dependency = Out.Result.Dependencies.AddDefaulted_GetRef();
		Dependency.Path = Source.IsEmpty() ? Sbd.Path : Source;
		Dependency.bRequired = false;
		Dependency.bChecked = true;
		Dependency.bAvailable = Error.IsEmpty();
		Dependency.Reason = Error.IsEmpty() ? TEXT("Validated source strand binding") : Error;
		if (!Error.IsEmpty())
		{
			Issue(Out.Result, TEXT("GroomBindingSource"), TEXT("Groom"), Sbd.Path, Error,
			    NSLOCTEXT("RE2UE", "CheckStrandBinding", "Extract the matching SBD and validate again.").ToString(), false);
			continue;
		}
		FREAssetEntry Entry;
		Entry.Key = Entry.Path = Owner.Hair;
		Entry.Type = TEXT("strands");
		auto Groom = MakeShared<FREPreparedAsset>(Prepare(Library, Entry, Binding, true));
		Out.Files.Append(Groom->Files);
		for (auto ChildDependency : Groom->Result.Dependencies)
		{
			ChildDependency.bRequired = false;
			Out.Result.Dependencies.Add(MoveTemp(ChildDependency));
		}
		for (const auto& Detail : Groom->Result.Issues)
		{
			Issue(Out.Result, Detail.Code, Detail.Stage, Detail.Path, Detail.Message, Detail.Action, false);
		}
		if (Groom->Result.Outcome == EREItemOutcome::Validated) Out.OwnedGrooms.Add(MoveTemp(Groom));
	}
}
