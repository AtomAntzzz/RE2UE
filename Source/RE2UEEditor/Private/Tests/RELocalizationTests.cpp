#include "Misc/AutomationTest.h"
#include "RE2UETypes.h"
#include "Misc/ScopeExit.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Culture.h"
#include "Library/RELibraryDownload.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREEditorLocalizationTest,
    "RE2UE.Localization.EditorLanguages",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREEditorLocalizationTest::RunTest(const FString&)
{
	auto& Internationalization = FInternationalization::Get();
	const FString PreviousLanguage = Internationalization.GetCurrentLanguage()->GetName();
	ON_SCOPE_EXIT
	{
		Internationalization.SetCurrentLanguage(PreviousLanguage);
	};
	// Resources must be mounted by the plugin descriptor, without a test-only resource loader.
	const FText Add = NSLOCTEXT("RE2UE", "Add", "Add");
	for (const TCHAR* Language : {TEXT("zh-Hans"), TEXT("en"), TEXT("zh-CN")})
	{
		TestTrue(TEXT("Select editor language"), Internationalization.SetCurrentLanguage(Language));
		const bool bChinese = FString(Language).StartsWith(TEXT("zh"));
		TestEqual(TEXT("Existing FText follows editor language"),
		    Add.ToString(),
		    FString(bChinese ? TEXT("添加") : TEXT("Add")));
		TestEqual(TEXT("Favorites label"),
		    NSLOCTEXT("RE2UE", "Favorites", "Favorites").ToString(),
		    FString(bChinese ? TEXT("收藏夹") : TEXT("Favorites")));
		TestEqual(TEXT("Package action follows editor language"),
		    NSLOCTEXT("RE2UE", "LibraryEditorPackage", "Package Library…").ToString(),
		    FString(bChinese ? TEXT("打包资产库…") : TEXT("Package Library…")));
		TestEqual(TEXT("Empty collections label follows editor language"),
		    NSLOCTEXT("RE2UE", "CollectionsEmpty", "No collections").ToString(),
		    FString(bChinese ? TEXT("暂无集合") : TEXT("No collections")));
		TestEqual(TEXT("Collection write failure shows the destination in the editor language"),
		    FText::Format(NSLOCTEXT("RE2UE", "CollectionsCannotSave", "Could not save collections to {0}."), FText::FromString(TEXT("Collections.json"))).ToString(),
		    FString(bChinese ? TEXT("无法将集合保存到 Collections.json。") : TEXT("Could not save collections to Collections.json.")));
		for (const UEnum* Choices : {StaticEnum<EREImportMode>(), StaticEnum<EREDependencyOverwritePolicy>(),
		         StaticEnum<ERENormalImportMethod>(), StaticEnum<EREVertexColorOption>(), StaticEnum<ERESRGBMode>(),
		         StaticEnum<ERETextureCompressionPreset>(), StaticEnum<EREMotbankImportMode>(), StaticEnum<EREFrameRangeMode>(),
		         StaticEnum<EREChainSimulationSpace>(), StaticEnum<ERESceneMeshCollisionMode>()})
		{
			for (int32 I = 0; I < Choices->NumEnums() - 1; ++I)
			{
				if (Choices->HasMetaData(TEXT("Hidden"), I)) continue;
				const FString Native = Choices->GetMetaData(TEXT("DisplayName"), I);
				const FString Actual = Choices->GetDisplayNameTextByIndex(I).ToString();
				TestTrue(Choices->GetNameStringByIndex(I) + TEXT(" resolves through UE enum display names"),
				    !Actual.IsEmpty() && (bChinese ? Actual != Native : Actual == Native));
			}
		}
		TestEqual(TEXT("Color space label preserves sRGB spelling"),
		    StaticEnum<ERESRGBMode>()->GetDisplayNameTextByValue(int64(ERESRGBMode::ForceSRGB)).ToString(),
		    FString(bChinese ? TEXT("强制使用 sRGB") : TEXT("Force sRGB")));
		FRELibraryCard Card;
		FString Error;
		TestFalse(TEXT("Malformed catalog rejected"), FRELibraryDownload::ReadMetadata(TEXT("<html>"), Card, Error));
		TestEqual(TEXT("Service error follows language"),
		    Error,
		    FString(bChinese ? TEXT("无效的上游库目录") : TEXT("Invalid upstream library directory")));
		const FText Sizes =
		    FText::Format(NSLOCTEXT("RE2UE", "LibraryPackageSizes", "Download size: {0}\nUnpacked library size: {1}"),
		        FText::AsMemory(160884421),
		        FText::AsMemory(2807646331LL));
		TestTrue(TEXT("Size labels translated"),
		    Sizes.ToString().Contains(bChinese ? TEXT("库包解压大小：") : TEXT("Unpacked library size:")));
		TestTrue(TEXT("Large size is formatted, not truncated"),
		    Sizes.ToString().Contains(FText::AsMemory(2807646331LL).ToString()));
		const FText Count = FText::Format(
		    NSLOCTEXT("RE2UE", "AssetCountLabelPluralPlusSelection", "{0} items ({1} selected)"), 12, 3);
		TestTrue(TEXT("Localized format arguments retained"),
		    Count.ToString().Contains(bChinese ? TEXT("12 项（已选 3 项）") : TEXT("12 items (3 selected)")));
	}
	return true;
}
