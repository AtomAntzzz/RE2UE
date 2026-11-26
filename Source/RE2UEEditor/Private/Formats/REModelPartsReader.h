#pragma once
#include "CoreMinimal.h"

struct FREModelPartRule
{
	FGuid Group;
	bool bAllInvisible = false;
	TArray<FGuid> Sets;
};
struct FREModelPartsInfo
{
	FString Definitions;
	TArray<FREModelPartRule> DefaultRules;
};
struct FREModelPart
{
	int32 Part = INDEX_NONE;
	FGuid Group, Set;
};
namespace RE2UE
{
	// PFB18 owner component association, not resource-table co-occurrence.
	bool ReadChainOwner(TConstArrayView<uint8> Bytes, const FString& Source, const FString& MeshResource, TArray<FString>& References, FString& Error, bool bChain2 = true);
	bool ReadModelPartsOwner(TConstArrayView<uint8> Bytes, const FString& Source, const FString& MeshResource, TArray<FString>& Infos, FString& Error);
	bool ReadModelPartsInfo(TConstArrayView<uint8> Bytes, const FString& Source, FREModelPartsInfo& Out, FString& Error);
	bool ReadModelPartDefinitions(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FREModelPart>& Out, FString& Error);
	bool ResolveModelPartDefaults(const FREModelPartsInfo& Info, const TArray<FREModelPart>& Parts, TMap<int32, bool>& Out, FString& Error);
	// Only the proven ModelPartsManager2 -> ModelPartsInfo2 -> definitions chain.
	bool ReadModelPartsDependencies(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FString>& Out, FString& Error);
} // namespace RE2UE
