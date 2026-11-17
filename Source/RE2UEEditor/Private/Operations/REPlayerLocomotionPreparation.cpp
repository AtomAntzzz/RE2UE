#include "RELocomotionPreparation.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"

bool RE2UE::IsPlayerLocomotionBank(const FString& LogicalPath)
{
	return LogicalPath.Equals(TEXT("character/animation/ch/ch00/ch0000/motbank/ch0000_emp.motbank"), ESearchCase::IgnoreCase);
}

void RE2UE::PreparePlayerLocomotion(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding)
{
	const FString Root = TEXT("character/animation/ch/ch00/ch0000/motlist/");
	FString& Error = Out.PlayerLocomotionError;
	auto Read = [&](const FString& Logical, FREMotionList& List)
	{
		FREAssetEntry Entry;
		Entry.Path = Entry.Key = Logical;
		Entry.Type = TEXT("motlist");
		FString Source;
		TArray<uint8> Bytes;
		if (!Library.SourcePath(Entry, Binding.Root, Binding.Platform, Source, Error))
		{
			return false;
		}
		FREFileStamp Stamp{Source, IFileManager::Get().FileSize(*Source), IFileManager::Get().GetTimeStamp(*Source)};
		Out.Files.Add(Stamp);
		FREDependencyInfo Dependency;
		Dependency.Path = Source;
		Dependency.bChecked = true;
		Dependency.bAvailable = Stamp.Size >= 0;
		Out.Result.Dependencies.Add(Dependency);
		if (!FFileHelper::LoadFileToArray(Bytes, *Source))
		{
			Error = TEXT("Could not read player profile source: ") + Source;
			return false;
		}
		Out.Result.UsedVersions.Add(TEXT("MOTLIST_VERSION"), Library.Versions.FindChecked(TEXT("MOTLIST_VERSION")));
		return ReadMotlist(Bytes, Source, List, Error);
	};
	FREMotionList Normal, Weapon, Carrier;
	if (!Read(Root + TEXT("ch0000_general.motlist"), Normal) || !Read(Root + TEXT("ch0000_wp0000h.motlist"), Weapon) || !Read(Root + TEXT("ch0000_damage.motlist"), Carrier))
	{
		return;
	}
	const auto* CarrierPose = Carrier.Clips.FindByPredicate([](const FREMotionClip& C) { return C.SlotIndex == 0; });
	if (!CarrierPose)
	{
		Error = TEXT("The explicit player source carrier has no slot-zero bone table");
		return;
	}
	TArray<FREMotionClip> Carriers{*CarrierPose};
	auto AddRole = [&](FName Name, uint32 MotionID, const FREMotionList& List)
	{
		const FREMotionClip* Source = List.Clips.FindByPredicate([MotionID](const FREMotionClip& C) { return C.MotionId == MotionID; });
		if (!Source)
		{
			Source = List.UnboundActions.FindByPredicate([MotionID](const FREMotionClip& C) { return C.MotionId == MotionID; });
		}
		if (!Source)
		{
			Error = FString::Printf(TEXT("Required player role %s has no decoded motion %u"), *Name.ToString(), MotionID);
			return false;
		}
		for (int32 I = 0; I < Out.PlayerLocomotionClips.Num(); ++I)
		{
			const auto& Existing = Out.PlayerLocomotionClips[I];
			if (Existing.MotlistSource == Source->MotlistSource && Existing.SlotIndex == Source->SlotIndex)
			{
				Out.LocomotionRoles.Add(Name, I);
				return true;
			}
		}
		FREMotionClip Clip = *Source;
		if (Clip.Bones.IsEmpty())
		{
			const auto* DefaultPose = List.Clips.FindByPredicate([](const FREMotionClip& C) { return C.SlotIndex == 0; });
			if (!DefaultPose)
			{
				Error = TEXT("Player motion source has no slot-zero default pose");
				return false;
			}
			if (!BindMotionSourceRig(Clip, *DefaultPose, Carriers, Error))
			{
				return false;
			}
		}
		Out.LocomotionRoles.Add(Name, Out.PlayerLocomotionClips.Add(MoveTemp(Clip)));
		return true;
	};
	struct FRole
	{
		const TCHAR* Name;
		uint32 ID;
		bool Weapon;
	};
	const FRole Roles[] = {{TEXT("Idle"), 100, false},
	    {TEXT("Walk"), 320, false},
	    {TEXT("Run"), 420, false},
	    {TEXT("Dash"), 520, false},
	    {TEXT("Start"), 300, false},
	    {TEXT("Stop"), 340, false},
	    {TEXT("TurnLeft"), 124, false},
	    {TEXT("TurnRight"), 121, false},
	    {TEXT("Jump"), 180, false},
	    {TEXT("Fall"), 181, false},
	    {TEXT("Land"), 183, false},
	    {TEXT("WalkForward"), 430, true},
	    {TEXT("WalkBackward"), 442, true},
	    {TEXT("WalkLeft"), 448, true},
	    {TEXT("WalkRight"), 436, true},
	    {TEXT("RunForward"), 630, true},
	    {TEXT("RunBackward"), 642, true},
	    {TEXT("RunLeft"), 648, true},
	    {TEXT("RunRight"), 636, true},
	    {TEXT("WeaponIdle"), 170, true},
	    {TEXT("WeaponWalk"), 430, true},
	    {TEXT("WeaponRun"), 630, true},
	    {TEXT("WeaponDash"), 520, false},
	    {TEXT("WeaponTurnLeft"), 124, true},
	    {TEXT("WeaponTurnRight"), 121, true}};
	for (const auto& Role : Roles)
	{
		if (!AddRole(Role.Name, Role.ID, Role.Weapon ? Weapon : Normal))
		{
			return;
		}
	}
	Out.PlayerLocomotionNotes = TEXT(
	    "PRAGMATA ch0000 UE approximation from named source motion IDs. Eight directional lower-body motions come from the wp0000H stance; normal movement uses those real directional poses. Weapon dash/start/stop share normal motions. CharacterMovement drives translation and clips lock root motion. Source game action code, MTRE evaluation, weapons and companion behavior are not translated. Missing source identities are supplied only by the explicit ch0000_damage source carrier; target reference poses are not substituted.");
}
