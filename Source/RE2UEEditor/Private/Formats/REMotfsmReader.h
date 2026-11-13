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
	// Full structural and schema-decoded RSZ data. Game-specific action execution is not implied.
	TSharedPtr<FJsonObject> Metadata;
};

namespace RE2UE
{
	bool ReadMotfsm(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionFsm& Out, FString& Error);
}
