#pragma once
#include "RE2UETypes.h"
#include "REImportDialogModel.generated.h"

// The details view edits this transient batch. Cancel discards it.
UCLASS(Transient)
class UREImportDialogModel : public UObject
{
	GENERATED_BODY()
public:
	UREImportDialogModel() { Request.bReplaceExisting = true; }
	UPROPERTY(EditAnywhere, Category="Import")
	FREOperationRequest Request;
};
