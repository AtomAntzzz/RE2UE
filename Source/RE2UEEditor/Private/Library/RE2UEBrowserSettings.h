#pragma once

#include "Engine/DeveloperSettings.h"
#include "RE2UEBrowserSettings.generated.h"

UCLASS(Config=Editor, DefaultConfig, meta=(DisplayName="RE2UE"))
class URE2UEBrowserSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	URE2UEBrowserSettings();

	UPROPERTY(Config, EditAnywhere, Category="Asset Browser", meta=(GetOptions="GetVisibleAssetTypeOptions", ToolTip="File extensions shown in every RE asset library in this project. Hidden types remain available to import dependencies."))
	TArray<FString> DefaultVisibleAssetTypes;

	UFUNCTION()
	TArray<FString> GetVisibleAssetTypeOptions() const;

	// Accept extension names entered with surrounding spaces or upper-case letters.
	TArray<FString> VisibleTypes() const;
	virtual FText GetSectionDescription() const override;
};
