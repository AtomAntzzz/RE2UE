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

TArray<FString> URE2UEBrowserSettings::GetVisibleAssetTypeOptions() const
{
	TArray<FString> Options = VisibleTypes();
	for (const TCHAR* Type : {TEXT("chain"), TEXT("chain2"), TEXT("fbxskel"), TEXT("fsmv2"), TEXT("jmap"),
	         TEXT("mdf2"), TEXT("mesh"), TEXT("mot"), TEXT("motbank"), TEXT("motfsm2"), TEXT("motlist"), TEXT("mov"),
	         TEXT("pfb"), TEXT("refskel"), TEXT("rtex"), TEXT("sbd"), TEXT("scn"), TEXT("skeleton"), TEXT("stmesh"),
	         TEXT("strands"), TEXT("tex"), TEXT("user"), TEXT("uvar")})
	{
		Options.AddUnique(Type);
	}
	Options.Sort();
	return Options;
}

FText URE2UEBrowserSettings::GetSectionDescription() const
{
	return NSLOCTEXT("UObjectToolTips", "RE2UEBrowserSettings:DefaultVisibleAssetTypes", "File extensions shown in every RE asset library in this project. Hidden types remain available to import dependencies.");
}
