#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "REMotionFsmSource.generated.h"

// Editor reference data. Generated gameplay blueprints do not depend on this asset.
UCLASS(BlueprintType)
class RE2UEEDITOR_API UREMotionFsmSource : public UDataAsset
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
	FString GraphJson;
	UPROPERTY(VisibleAnywhere, Category = "RE Engine", meta = (MultiLine = true))
	FString ImportNotes;
};
