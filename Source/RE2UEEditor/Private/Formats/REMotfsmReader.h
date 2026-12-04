#pragma once
#include "CoreMinimal.h"

class FJsonObject;

struct FREMotionFsmNode
{
	// Node identity is the low ID word followed by its high extension word.
	uint64 ID = 0, ParentID = 0;
	FString Name, Path, ReferenceTree;
	TArray<uint64> Children;
	// Exact source fields, action object indexes, entry rules and transition references.
	TSharedPtr<FJsonObject> Data;
};

struct FREMotionFsm
{
	uint32 Version = 0;
	TArray<FREMotionFsmNode> Nodes;
	TArray<FString> ResourcePaths;
	TArray<uint32> UnresolvedTransitionMaps;
	// Full structural and schema-decoded RSZ data. Game-specific action execution is not implied.
	TSharedPtr<FJsonObject> Metadata;
};

namespace RE2UE
{
	bool ReadRe9FsmUser(TConstArrayView<uint8> Bytes, const FString& Source, TSharedPtr<FJsonObject>& Object, TArray<FString>& Resources, FString& Error);
	// FSMV2 stores a bare BHVT; its version comes from the validated source suffix.
	bool ReadFsmv2(TConstArrayView<uint8> Bytes, const FString& Source, uint32 Version, const FString& Game, FREMotionFsm& Out, FString& Error);
	bool ReadMotfsm(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionFsm& Out, FString& Error, const FString& Game = {});
} // namespace RE2UE
