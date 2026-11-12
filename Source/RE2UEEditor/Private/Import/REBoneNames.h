#pragma once
#include "CoreMinimal.h"
#include "ReferenceSkeleton.h"

namespace RE2UE
{
    inline FName BoneNameToUE(const FString& Name)
    {
        const FName Parsed(*Name);
        // UE splits a numeric suffix from "_10", then discards the empty base.
        // Animation Control Rig also reparses names, so literal FNames are insufficient.
        return Parsed.IsNone() && Name.StartsWith(TEXT("_")) ? FName(*(TEXT("RE2UE") + Name)) : Parsed;
    }

    inline FString SourceBoneName(const FMeshBoneInfo& Bone)
    {
        // BuildSkeletal stores the original name in ExportName. Only undo our alias.
        const FString Name = Bone.Name.ToString();
        return Name.StartsWith(TEXT("RE2UE_")) && Name.Equals(TEXT("RE2UE") + Bone.ExportName, ESearchCase::CaseSensitive)
            ? Bone.ExportName : Name;
    }
}
