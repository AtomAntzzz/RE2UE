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
	void Load();
	bool Save() const;

	TArray<TSharedPtr<FRECollection>> GetForLibrary(const FString& LibraryId) const;
	TSharedPtr<FRECollection> Find(const FString& LibraryId, const FString& Name) const;
	TArray<FString> GetCollectionsForAsset(const FString& LibraryId, const FString& Key) const;

	bool Create(const FString& LibraryId, const FString& Name, FString& OutError);
	bool Rename(const FString& LibraryId, const FString& OldName, const FString& NewName, FString& OutError);
	void Remove(const FString& LibraryId, const FString& Name);
	void AddAssets(const FString& LibraryId, const FString& Name, const TArray<FString>& Keys);
	void RemoveAssets(const FString& LibraryId, const FString& Name, const TArray<FString>& Keys);

	static FString StoragePath();

private:
	TArray<TSharedPtr<FRECollection>> Collections;
};
