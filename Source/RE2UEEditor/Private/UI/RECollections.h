#pragma once
#include "CoreMinimal.h"

struct FRECollection
{
	FString Name;
	FString LibraryId;
	TSet<FString> AssetKeys;
};

class FRECollectionStore
{
public:
	FString Load(const FString& Path);

	TArray<TSharedPtr<FRECollection>> GetForLibrary(const FString& LibraryId) const;
	TSharedPtr<FRECollection> Find(const FString& LibraryId, const FString& Name) const;
	TArray<FString> GetCollectionsForAsset(const FString& LibraryId, const FString& Key) const;

	bool Create(const FString& LibraryId, const FString& Name, const TArray<FString>& Keys, FString& Error);
	bool Rename(const FString& LibraryId, const FString& OldName, const FString& NewName, FString& Error);
	bool Remove(const FString& LibraryId, const FString& Name, FString& Error);
	bool SetMembership(const FString& LibraryId, const FString& Name, const TArray<FString>& Keys, bool bAdd, FString& Error);

private:
	bool Save(TArray<TSharedPtr<FRECollection>> Updated, FString& Error);
	FString Filename;
	FString LoadError;
	TArray<TSharedPtr<FRECollection>> Collections;
};
