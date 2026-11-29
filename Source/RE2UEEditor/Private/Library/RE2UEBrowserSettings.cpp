#include "RE2UEBrowserSettings.h"

URE2UEBrowserSettings::URE2UEBrowserSettings()
{
	CategoryName = TEXT("Plugins");
	SectionName = TEXT("RE2UE");
	DefaultVisibleAssetTypes = {TEXT("mesh"), TEXT("stmesh"), TEXT("strands"), TEXT("scn"), TEXT("mov"), TEXT("motlist"), TEXT("motbank")};
}

TArray<FString> URE2UEBrowserSettings::VisibleTypes() const
{
	TArray<FString> Result;
	for (const FString& Value : DefaultVisibleAssetTypes)
	{
		FString Type = Value.TrimStartAndEnd().ToLower();
		if (!Type.IsEmpty()) Result.AddUnique(MoveTemp(Type));
	}
	return Result;
}

FText URE2UEBrowserSettings::GetSectionDescription() const
{
	return NSLOCTEXT("UObjectToolTips", "RE2UEBrowserSettings:DefaultVisibleAssetTypes", "File extensions shown in every RE asset library in this project. Hidden types remain available to import dependencies.");
}
