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

bool RE2UE::HasOwnedGrooms(const FString& Game, const FString& MeshEntryPath)
{
	for (const FOwner& Owner : Owners)
	{
		if (Game == Owner.Game && MeshEntryPath.Equals(Owner.Mesh, ESearchCase::IgnoreCase)) return true;
	}
	return false;
}

FString RE2UE::GroomOwnerMesh(const FString& Game, const FString& StrandsEntryPath)
{
	for (const FOwner& Owner : Owners)
	{
		if (Game == Owner.Game && StrandsEntryPath.Equals(Owner.Hair, ESearchCase::IgnoreCase)) return Owner.Mesh;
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

static const FRESceneMesh* FindGroomRenderer(const FREScene& Scene, const FString& Hair)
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
		if (!ReadScene(Bytes, Source, Scene, Error)) return;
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
