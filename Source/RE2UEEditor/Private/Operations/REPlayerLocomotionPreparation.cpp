#include "RELocomotionPreparation.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"

bool RE2UE::IsPlayerLocomotionBank(const FString& LogicalPath)
{
	return LogicalPath.Equals(TEXT("animation/ch/ch01/ch0100/motbank/ch0100.motbank"), ESearchCase::IgnoreCase) ||
	       LogicalPath.Equals(TEXT("_chainsaw/animation/ch/cha0/motbank/cha0.motbank"), ESearchCase::IgnoreCase) ||
	       LogicalPath.Equals(TEXT("animation/player/pl0000/pl0000.motbank"), ESearchCase::IgnoreCase) ||
	       LogicalPath.Equals(TEXT("character/animation/ch/ch00/ch0000/motbank/ch0000_emp.motbank"), ESearchCase::IgnoreCase) ||
	       LogicalPath.Equals(TEXT("motion/player/common/common.motbank"), ESearchCase::IgnoreCase);
}

void RE2UE::PreparePlayerLocomotion(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding, bool bRequired)
{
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
		Dependency.bRequired = bRequired;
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
	const FString Version = Library.Versions.FindRef(TEXT("MOTLIST_VERSION"));
	const bool bRE9 = Library.Game == TEXT("RE9") && Version == TEXT("1047") && Out.LogicalPath.Equals(TEXT("animation/ch/ch01/ch0100/motbank/ch0100.motbank"), ESearchCase::IgnoreCase);
	const bool bRE4 = Out.LogicalPath.Equals(TEXT("_chainsaw/animation/ch/cha0/motbank/cha0.motbank"), ESearchCase::IgnoreCase) && Version == TEXT("663");
	const bool bPragmata = Out.LogicalPath.Equals(TEXT("character/animation/ch/ch00/ch0000/motbank/ch0000_emp.motbank"), ESearchCase::IgnoreCase) && Version == TEXT("1057");
	const bool bCommonBank = Out.LogicalPath.Equals(TEXT("motion/player/common/common.motbank"), ESearchCase::IgnoreCase);
	const bool bOnimusha = bCommonBank && Version == TEXT("1036");
	const bool bMHW = bCommonBank && Version == TEXT("992");
	const bool bDmc5 = Out.LogicalPath.Equals(TEXT("animation/player/pl0000/pl0000.motbank"), ESearchCase::IgnoreCase) && Version == TEXT("85");
	FString NormalPath, WeaponPath, DirectionPath, CarrierPath;
	if (bRE9)
	{
		const FString Root = TEXT("animation/ch/ch01/ch0100/motlist/ch0100_");
		NormalPath = Root + TEXT("generalm.motlist");
		WeaponPath = Root + TEXT("handgun00h.motlist");
		DirectionPath = Root + TEXT("gimmick.motlist");
		CarrierPath = Root + TEXT("damage.motlist");
	}
	else if (bRE4)
	{
		const FString Root = TEXT("_chainsaw/animation/ch/cha0/motlist/");
		NormalPath = Root + TEXT("cha0_general.motlist");
		WeaponPath = Root + TEXT("cha0_wp4000h.motlist");
		CarrierPath = Root + TEXT("cha0_torture.motlist");
	}
	else if (bPragmata)
	{
		const FString Root = TEXT("character/animation/ch/ch00/ch0000/motlist/");
		NormalPath = Root + TEXT("ch0000_general.motlist");
		WeaponPath = Root + TEXT("ch0000_wp0000h.motlist");
		CarrierPath = Root + TEXT("ch0000_damage.motlist");
	}
	else if (bDmc5)
	{
		const FString Root = TEXT("animation/player/pl0000/motlist/");
		NormalPath = Root + TEXT("pl0000_move.motlist");
		WeaponPath = Root + TEXT("pl0000_rq.motlist");
		DirectionPath = Root + TEXT("pl0000_basic.motlist");
	}
	else if (bOnimusha)
	{
		NormalPath = TEXT("motion/player/common/plc_basemove/plc_basemove.motlist");
		WeaponPath = TEXT("motion/player/weapon/plw_katatemove/plw_katatemove.motlist");
		DirectionPath = TEXT("motion/player/weapon/plw_ryotemove/plw_ryotemove.motlist");
		CarrierPath = TEXT("motion/player/common/plc_baseblend/plc_baseblend.motlist");
	}
	else if (bMHW)
	{
		NormalPath = TEXT("motion/player/common/plc_basemove/plc_basemove.motlist");
		WeaponPath = TEXT("motion/player/weapon/wp00/wp00_00/wp00_00.motlist");
		DirectionPath = TEXT("motion/player/weapon/wp03/wp03_00/wp03_00.motlist");
	}
	else
	{
		Error = TEXT("No player locomotion profile for this motion bank and MOTLIST version");
		return;
	}
	FREMotionList Normal, Weapon, Direction, Carrier;
	if (!Read(NormalPath, Normal) || !Read(WeaponPath, Weapon) || (!DirectionPath.IsEmpty() && !Read(DirectionPath, Direction)))
	{
		return;
	}
	TArray<FREMotionClip> Carriers;
	if (!CarrierPath.IsEmpty())
	{
		if (!Read(CarrierPath, Carrier))
		{
			return;
		}
		// Leon stores the LightPoint attachment and its L_Shoulder parent in slot 1.
		const int32 CarrierSlot = bRE4 ? 1 : 0;
		const auto* CarrierPose = Carrier.Clips.FindByPredicate([CarrierSlot](const FREMotionClip& C) { return C.SlotIndex == CarrierSlot; });
		if (!CarrierPose)
		{
			Error = FString::Printf(TEXT("The explicit player source carrier has no bone table in slot %d"), CarrierSlot);
			return;
		}
		Carriers.Add(*CarrierPose);
	}
	auto AddRole = [&](FName Name, uint32 MotionID, const FREMotionList& List, const TOptional<FVector2f>& Range)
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
			if (Existing.MotlistSource == Source->MotlistSource && Existing.SlotIndex == Source->SlotIndex && Existing.ImportFrameRange == Range)
			{
				Out.LocomotionRoles.Add(Name, I);
				return true;
			}
		}
		FREMotionClip Clip = *Source;
		Clip.ImportFrameRange = Range;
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
		int32 Source;
		float StartFrame = 0;
		float EndFrame = -1;
	};
	const FRole RE9Roles[] = {{TEXT("Idle"), 1, 0},
	    {TEXT("Walk"), 2202, 0},
	    {TEXT("Run"), 5102, 0},
	    {TEXT("Dash"), 5102, 0},
	    {TEXT("Start"), 2002, 0},
	    {TEXT("Stop"), 2502, 0},
	    {TEXT("TurnLeft"), 314, 0},
	    {TEXT("TurnRight"), 315, 0},
	    {TEXT("Jump"), 2001, 2},
	    {TEXT("Fall"), 2010, 2},
	    {TEXT("Land"), 2020, 2},
	    {TEXT("WalkForward"), 2202, 0},
	    {TEXT("WalkBackward"), 2200, 0},
	    {TEXT("WalkLeft"), 2203, 0},
	    {TEXT("WalkRight"), 2201, 0},
	    {TEXT("RunForward"), 5102, 0},
	    {TEXT("RunBackward"), 2200, 0},
	    {TEXT("RunLeft"), 5103, 0},
	    {TEXT("RunRight"), 5101, 0},
	    {TEXT("WeaponIdle"), 160, 1},
	    {TEXT("WeaponWalk"), 120, 1},
	    {TEXT("WeaponRun"), 120, 1},
	    {TEXT("WeaponDash"), 120, 1},
	    {TEXT("WeaponTurnLeft"), 165, 1},
	    {TEXT("WeaponTurnRight"), 167, 1}};
	const FRole RE4Roles[] = {
	    {TEXT("Idle"), 160, 0},
	    {TEXT("Walk"), 403, 0},
	    {TEXT("Run"), 520, 0},
	    {TEXT("Dash"), 720, 0},
	    {TEXT("Start"), 400, 0},
	    {TEXT("Stop"), 406, 0},
	    {TEXT("TurnLeft"), 174, 0},
	    {TEXT("TurnRight"), 175, 0},
	    {TEXT("Jump"), 320, 0},
	    {TEXT("Fall"), 310, 0},
	    {TEXT("Land"), 323, 0},
	    {TEXT("WalkForward"), 403, 0},
	    {TEXT("WalkBackward"), 443, 0},
	    {TEXT("WalkLeft"), 433, 0},
	    {TEXT("WalkRight"), 473, 0},
	    {TEXT("RunForward"), 520, 0},
	    {TEXT("RunBackward"), 443, 0},
	    {TEXT("RunLeft"), 433, 0},
	    {TEXT("RunRight"), 473, 0},
	    {TEXT("WeaponIdle"), 160, 1},
	    {TEXT("WeaponWalk"), 403, 1},
	    {TEXT("WeaponRun"), 403, 1},
	    {TEXT("WeaponDash"), 403, 1},
	    {TEXT("WeaponTurnLeft"), 174, 0},
	    {TEXT("WeaponTurnRight"), 175, 0}};
	const FRole PragmataRoles[] = {{TEXT("Idle"), 100, 0},
	    {TEXT("Walk"), 320, 0},
	    {TEXT("Run"), 420, 0},
	    {TEXT("Dash"), 520, 0},
	    {TEXT("Start"), 300, 0},
	    {TEXT("Stop"), 340, 0},
	    {TEXT("TurnLeft"), 124, 0},
	    {TEXT("TurnRight"), 121, 0},
	    {TEXT("Jump"), 180, 0},
	    {TEXT("Fall"), 181, 0},
	    {TEXT("Land"), 183, 0},
	    {TEXT("WalkForward"), 430, 1},
	    {TEXT("WalkBackward"), 442, 1},
	    {TEXT("WalkLeft"), 448, 1},
	    {TEXT("WalkRight"), 436, 1},
	    {TEXT("RunForward"), 630, 1},
	    {TEXT("RunBackward"), 642, 1},
	    {TEXT("RunLeft"), 648, 1},
	    {TEXT("RunRight"), 636, 1},
	    {TEXT("WeaponIdle"), 170, 1},
	    {TEXT("WeaponWalk"), 430, 1},
	    {TEXT("WeaponRun"), 630, 1},
	    {TEXT("WeaponDash"), 520, 0},
	    {TEXT("WeaponTurnLeft"), 124, 1},
	    {TEXT("WeaponTurnRight"), 121, 1}};
	const FRole OnimushaRoles[] = {
	    {TEXT("Idle"), 0, 0},
	    {TEXT("Walk"), 5, 0},
	    {TEXT("Run"), 15, 0},
	    {TEXT("Dash"), 25, 0},
	    {TEXT("Start"), 6, 0},
	    {TEXT("Stop"), 10, 0},
	    {TEXT("TurnLeft"), 58, 0},
	    {TEXT("TurnRight"), 57, 0},
	    {TEXT("Jump"), 240, 0, 22, 66},
	    {TEXT("Fall"), 238, 0, 49, 98},
	    {TEXT("Land"), 235, 0},
	    {TEXT("WalkForward"), 500, 2},
	    {TEXT("WalkBackward"), 503, 2},
	    {TEXT("WalkLeft"), 502, 2},
	    {TEXT("WalkRight"), 501, 2},
	    {TEXT("RunForward"), 518, 2},
	    {TEXT("RunBackward"), 521, 2},
	    {TEXT("RunLeft"), 523, 2},
	    {TEXT("RunRight"), 520, 2},
	    {TEXT("WeaponIdle"), 0, 1},
	    {TEXT("WeaponWalk"), 5, 1},
	    {TEXT("WeaponRun"), 18, 1},
	    {TEXT("WeaponDash"), 30, 1}};
	const FRole MHWRoles[] = {
	    {TEXT("Idle"), 0, 0},
	    {TEXT("Walk"), 5, 0},
	    {TEXT("Run"), 15, 0},
	    {TEXT("Dash"), 25, 0},
	    {TEXT("Start"), 6, 0},
	    {TEXT("Stop"), 10, 0},
	    {TEXT("TurnLeft"), 33, 1},
	    {TEXT("TurnRight"), 35, 1},
	    {TEXT("Jump"), 69, 0, 34, 69},
	    {TEXT("Fall"), 69, 0, 69, 103},
	    {TEXT("Land"), 100, 0},
	    {TEXT("WalkForward"), 275, 2},
	    {TEXT("WalkBackward"), 278, 2},
	    {TEXT("WalkLeft"), 277, 2},
	    {TEXT("WalkRight"), 276, 2},
	    {TEXT("RunForward"), 430, 2},
	    {TEXT("RunBackward"), 433, 2},
	    {TEXT("RunLeft"), 432, 2},
	    {TEXT("RunRight"), 431, 2},
	    {TEXT("WeaponIdle"), 0, 2},
	    {TEXT("WeaponWalk"), 275, 2},
	    {TEXT("WeaponRun"), 430, 2},
	    {TEXT("WeaponDash"), 25, 0},
	    {TEXT("WeaponTurnLeft"), 33, 1},
	    {TEXT("WeaponTurnRight"), 35, 1}};
	const FRole Dmc5Roles[] = {
	    {TEXT("Idle"), 0, 2},
	    {TEXT("Walk"), 0, 0},
	    {TEXT("Start"), 10, 0},
	    {TEXT("Stop"), 20, 0},
	    {TEXT("Run"), 1000, 0},
	    {TEXT("Dash"), 2000, 0},
	    {TEXT("TurnLeft"), 8000, 0},
	    {TEXT("TurnRight"), 8010, 0},
	    {TEXT("Jump"), 1000, 2},
	    {TEXT("Fall"), 1010, 2},
	    {TEXT("Land"), 1020, 2},
	    {TEXT("WalkForward"), 0, 0},
	    {TEXT("WalkBackward"), 3200, 0},
	    {TEXT("WalkLeft"), 3100, 0},
	    {TEXT("WalkRight"), 3300, 0},
	    {TEXT("RunForward"), 1000, 0},
	    {TEXT("RunBackward"), 3200, 0},
	    {TEXT("RunLeft"), 3100, 0},
	    {TEXT("RunRight"), 3300, 0},
	    {TEXT("WeaponIdle"), 0, 1},
	    {TEXT("WeaponWalk"), 2010, 1},
	    {TEXT("WeaponRun"), 2110, 1},
	    {TEXT("WeaponDash"), 2000, 0},
	    {TEXT("WeaponTurnLeft"), 8000, 0},
	    {TEXT("WeaponTurnRight"), 8010, 0}};
	const TConstArrayView<FRole> Roles = bRE9        ? MakeArrayView(RE9Roles)
	                                     : bRE4      ? MakeArrayView(RE4Roles)
	                                     : bDmc5     ? MakeArrayView(Dmc5Roles)
	                                     : bPragmata ? MakeArrayView(PragmataRoles)
	                                     : bOnimusha ? MakeArrayView(OnimushaRoles)
	                                                 : MakeArrayView(MHWRoles);
	for (const auto& Role : Roles)
	{
		const TOptional<FVector2f> Range = Role.EndFrame < 0 ? TOptional<FVector2f>() : TOptional<FVector2f>(FVector2f(Role.StartFrame, Role.EndFrame));
		if (!AddRole(Role.Name, Role.ID, Role.Source == 0 ? Normal : Role.Source == 1 ? Weapon : Direction, Range))
		{
			return;
		}
	}
	if (bRE9)
	{
		Out.PlayerLocomotionNotes = TEXT(
		    "ch0100 uses GeneralM movement, Gimmick LongJump and the Handgun00H upper body. Sprint reuses forward run, backward run reuses backward walk. CharacterMovement supplies translation, gravity and ground contact.");
	}
	else if (bRE4)
	{
		Out.PlayerLocomotionNotes = TEXT(
		    "Leon's movement uses cha0_general and the handgun stance from cha0_wp4000H. Sideways and backward runs reuse directional walk loops. Weapon run and dash reuse the handgun walk. Turns use the normal 90-degree clips; jumping uses the authored two-metre jump. CharacterMovement drives translation. The source weapon prop and game action logic are outside this profile.");
	}
	else if (bDmc5)
	{
		Out.PlayerLocomotionNotes = NSLOCTEXT("RE2UE", "Dmc5NeroMovementProfile", "Nero movement uses pl0000_move, pl0000_basic and Red Queen pl0000_rq. Sideways and backward running reuse the matching strafe loops. CharacterMovement controls speed, facing and vertical motion. Weapon stance uses the Red Queen upper body; no weapon prop or game action code is executed.").ToString();
	}
	else if (bPragmata)
	{
		Out.PlayerLocomotionNotes = TEXT(
		    "PRAGMATA ch0000 UE approximation from named source motion IDs. Eight directional lower-body motions come from the wp0000H stance; normal movement uses those real directional poses. Weapon dash/start/stop share normal motions. CharacterMovement drives translation and clips lock root motion. Source game action code, MTRE evaluation, weapons and companion behavior are not translated. Missing source identities are supplied only by the explicit ch0000_damage source carrier; target reference poses are not substituted.");
	}
	else if (bOnimusha)
	{
		Out.PlayerLocomotionNotes = TEXT(
		    "Onimusha WOTS player UE approximation from explicit source motion IDs. Normal direction poses use the Ryote stance, while WeaponMode uses Katate movement; this is a generic stance demo, not original weapon switching. Turns lock moving source roots while CharacterMovement supplies actor rotation. Weapon start/stop/turn/air share normal motions. Jump uses source motion 240 frames 22..66, Fall uses 238 frames 49..98 and Land uses full 235, selected from actual five-phase mesh observation as a UE approximation; original source keys and timing remain intact. Sampled air clips lock the root to zero to remove the original cliff-height offset. Missing source identities come only from the explicit plc_baseblend source carrier. Source game action code and motion-tree evaluation are not translated.");
	}
	else
	{
		Out.PlayerLocomotionNotes = TEXT(
		    "Monster Hunter Wilds player UE approximation from explicit source motion IDs. Normal direction walk/run and WeaponMode use wp03 poses. Both normal and weapon turns use the observed standing wp00 33/35 poses; normal turning therefore also uses a weapon stance. This is a generic stance demo, not original weapon switching. Weapon dash/start/stop/air share normal motions. Jump uses motion 69 frames 34..69, Fall uses 69 frames 69..103 and Land uses full 100, chosen from actual whole-body RHI observation as airborne/recovery poses, not original game-action semantics. Source keys and timing remain intact. CharacterMovement supplies translation; sampled air clips lock the root to zero to remove the original cliff-height offset. Source game action code, motion-tree evaluation and weapon props are not translated.");
	}
}
