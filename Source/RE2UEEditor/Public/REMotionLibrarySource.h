#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "REMotionLibrarySource.generated.h"

// Inspectable source data, distinct from playable AnimSequence assets.
UCLASS(BlueprintType)
class RE2UEEDITOR_API UREMotionLibrarySource : public UDataAsset
{
	GENERATED_BODY()
public:
	virtual bool IsEditorOnly() const override
	{
		return true;
	}
	UPROPERTY(VisibleAnywhere, Category = "RE Engine")
	FString SourcePath;
	UPROPERTY(VisibleAnywhere, Category = "RE Engine", meta = (MultiLine = true))
	FString LibraryJson;
	UPROPERTY(VisibleAnywhere, Category = "RE Engine", meta = (MultiLine = true))
	FString ImportNotes;
};
