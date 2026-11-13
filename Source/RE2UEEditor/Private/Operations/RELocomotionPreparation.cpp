#include "RELocomotionPreparation.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"

bool RE2UE::IsCh00Locomotion(const FString& Path)
{
	return Path.Equals(TEXT("appsystem/ch/ch000/motionfsm/ch000000.motfsm2"), ESearchCase::IgnoreCase);
}

void RE2UE::PrepareLocomotion(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding)
{
	FString Error;
	auto Fail = [&](const FString& Path, const FString& Message)
	{
		Issue(Out.Result,
		    TEXT("LocomotionDependency"),
		    TEXT("Validate"),
		    Path,
		    Message,
		    NSLOCTEXT("RE2UE", "ExtractLocomotionDependencies", "Extract the ch00 profile dependencies and validate again.").ToString());
	};
	auto Read = [&](const FString& Logical, const FString& Type, TArray<uint8>& Bytes, FString& Source)
	{
		FREAssetEntry Entry;
		Entry.Path = Entry.Key = Logical;
		Entry.Type = Type;
		if (!Library.SourcePath(Entry, Binding.Root, Binding.Platform, Source, Error))
		{
			Fail(Logical, Error);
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
			Fail(Source, TEXT("Could not read required profile dependency"));
			return false;
		}
		const FString VersionKey = Type.ToUpper() + TEXT("_VERSION");
		Out.Result.UsedVersions.Add(VersionKey, Library.Versions.FindChecked(VersionKey));
		return true;
	};
	TArray<uint8> Bytes;
	FString Source;
	if (!Read(TEXT("appsystem/ch/ch000/motionfsm/ch000000_upperbody.motfsm2"), TEXT("motfsm2"), Bytes, Source))
	{
		return;
	}
	FREMotionFsm Upper;
	if (!ReadMotfsm(Bytes, Source, Upper, Error))
	{
		Fail(Source, Error);
		return;
	}
	Out.MotionFsm.Metadata->SetObjectField(TEXT("upperBody"), Upper.Metadata);
	if (!Read(TEXT("appsystem/ch/common/human/motionbank/humancommon.motbank"), TEXT("motbank"), Bytes, Source))
	{
		return;
	}
	if (!ReadMotbank(Bytes, Source, Out.MotionBank, Error))
	{
		Fail(Source, Error);
		return;
	}
	struct FRole
	{
		const TCHAR* Name;
		uint32 MotionID;
	};
	const TArray<FRole> Normal{{TEXT("Idle"), 0},
	    {TEXT("Walk"), 100},
	    {TEXT("Run"), 200},
	    {TEXT("Dash"), 300},
	    {TEXT("Start"), 106},
	    {TEXT("Stop"), 112},
	    {TEXT("TurnLeft"), 452},
	    {TEXT("TurnRight"), 453},
	    {TEXT("Jump"), 421},
	    {TEXT("Fall"), 415},
	    {TEXT("Land"), 400}};
	const TArray<FRole> Directions{{TEXT("WalkForward"), 140},
	    {TEXT("WalkBackward"), 141},
	    {TEXT("WalkLeft"), 142},
	    {TEXT("WalkRight"), 143},
	    {TEXT("RunForward"), 240},
	    {TEXT("RunBackward"), 241},
	    {TEXT("RunLeft"), 242},
	    {TEXT("RunRight"), 243}};
	const TArray<FRole> Weapon{{TEXT("WeaponIdle"), 0}, {TEXT("WeaponWalk"), 100}, {TEXT("WeaponRun"), 200}, {TEXT("WeaponTurnLeft"), 452}, {TEXT("WeaponTurnRight"), 453}};
	auto ReadRoles = [&](const FString& Logical, const TArray<FRole>& Roles)
	{
		if (!Out.MotionBank.Entries.ContainsByPredicate([&](const FREMotionBankEntry& E) { return E.Path.Equals(Logical, ESearchCase::IgnoreCase); }))
		{
			Fail(Logical, TEXT("The required profile MOTLIST is not referenced by humancommon.motbank"));
			return false;
		}
		if (!Read(Logical, TEXT("motlist"), Bytes, Source))
		{
			return false;
		}
		FREMotionList List;
		if (!ReadMotlist(Bytes, Source, List, Error))
		{
			Fail(Source, Error);
			return false;
		}
		for (const auto& Role : Roles)
		{
			const int32 Index = List.Clips.IndexOfByPredicate([&](const FREMotionClip& C) { return C.MotionId == Role.MotionID; });
			if (Index == INDEX_NONE)
			{
				Fail(Source, FString::Printf(TEXT("Required locomotion role %s (motion %u) is not decodable"), Role.Name, Role.MotionID));
				return false;
			}
			FREMotionClip Clip = MoveTemp(List.Clips[Index]);
			Clip.MotlistSource = Source;
			Out.LocomotionRoles.Add(Role.Name, Out.Motions.Clips.Add(MoveTemp(Clip)));
		}
		return true;
	};
	TArray<FRole> NormalRoles = Normal;
	NormalRoles.Append(Directions);
	if (!ReadRoles(TEXT("animation/ch/ch00/motlist/ch00_000_com.motlist"), NormalRoles) || !ReadRoles(TEXT("animation/ch/ch00/motlist/ch00_000_comBM.motlist"), Weapon))
	{
		return;
	}
	// The battle bank has no dedicated dash/start/stop clip. Keep the real normal
	// motion, with the battle upper-body layer supplied by the generated graph.
	Out.LocomotionRoles.Add(TEXT("WeaponDash"), Out.LocomotionRoles.FindChecked(TEXT("Dash")));
	Out.LocomotionRoles.Add(TEXT("WeaponStart"), Out.LocomotionRoles.FindChecked(TEXT("Start")));
	Out.LocomotionRoles.Add(TEXT("WeaponStop"), Out.LocomotionRoles.FindChecked(TEXT("Stop")));
}
