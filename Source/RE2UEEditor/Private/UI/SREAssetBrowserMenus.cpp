#include "SREAssetBrowser.h"
#include "RE2UESubsystem.h"
#include "Editor.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

bool SREAssetBrowser::CanRunSelection() const
{
    return Library && !Loading.IsValid() && !bTaskWasRunning && !GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetBinding(BindingId).Root.IsEmpty()
        && !SelectionRequest().ImportRoot.IsEmpty() && !SelectionRequest().AssetKeys.IsEmpty();
}
FText SREAssetBrowser::ActionHint(bool bImport) const
{
    if (Loading.IsValid()) return FText::FromString(TEXT("请等待库加载完成"));
    if (bTaskWasRunning) return FText::FromString(TEXT("当前任务进行中，请等待或取消后再运行"));
    if (!Library) return FText::FromString(TEXT("请先选择资产库"));
    if (GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetBinding(BindingId).Root.IsEmpty() || SelectionRequest().ImportRoot.IsEmpty()) return FText::FromString(TEXT("请先绑定已有解压目录和导入根目录"));
    if (SelectionRequest().AssetKeys.IsEmpty()) return FText::FromString(TEXT("请先选择资产"));
    return FText::FromString(bImport ? (bOverride ? TEXT("Override 开启：更新同名主资产及依赖") : TEXT("Override 关闭：保留已有资产")) : TEXT("检查所选资产的来源、依赖和导入映射"));
}
void SREAssetBrowser::BuildFilterOptions()
{
    TypeOptions.Reset(); CategoryOptions.Reset(); TagOptions.Reset();
    for (const auto& Entry : Library->BrowseEntries)
    {
        TypeOptions.AddUnique(Entry->Type);
        if (!Entry->Category.IsEmpty()) CategoryOptions.AddUnique(Entry->Category);
        TArray<FString> Tags; Entry->Tags.ParseIntoArray(Tags,TEXT(","),true);
        for (FString& TagValue : Tags) { TagValue.TrimStartAndEndInline(); if (!TagValue.IsEmpty()) TagOptions.AddUnique(TagValue); }
    }
    TypeOptions.Sort(); CategoryOptions.Sort(); TagOptions.Sort();
}
TSharedRef<SWidget> SREAssetBrowser::FilterMenu()
{
    FMenuBuilder Menu(true,nullptr);
    const TCHAR* Labels[] = {TEXT("类型"),TEXT("分类"),TEXT("标签")};
    const TArray<FString>* Options[] = {&TypeOptions,&CategoryOptions,&TagOptions};
    FString* Values[] = {&Query.Type,&Query.Category,&Query.Tag};
    for (int32 I=0; I<3; ++I)
    {
        Menu.AddSubMenu(FText::FromString(Labels[I]),FText(),FNewMenuDelegate::CreateSPLambda(this,[this,Options=Options[I],Value=Values[I]](FMenuBuilder& Sub)
        {
            for (const FString& Option : *Options)
                Sub.AddMenuEntry(FText::FromString(Option),FText(),FSlateIcon(),FUIAction(
                    FExecuteAction::CreateSPLambda(this,[this,Value,Option]{*Value=*Value==Option?FString():Option;Refresh();}),FCanExecuteAction(),
                    FIsActionChecked::CreateLambda([Value,Option]{return *Value==Option;})),NAME_None,EUserInterfaceActionType::ToggleButton);
        }));
    }
    Menu.AddMenuEntry(FText::FromString(TEXT("已知本地可用")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSPLambda(this,[this]{bAvailableOnly=!bAvailableOnly;Refresh();}),FCanExecuteAction(),FIsActionChecked::CreateSPLambda(this,[this]{return bAvailableOnly;})),NAME_None,EUserInterfaceActionType::ToggleButton);
    Menu.AddMenuEntry(FText::FromString(TEXT("清除全部筛选")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSPLambda(this,[this]{Query.Type.Reset();Query.Category.Reset();Query.Tag.Reset();bAvailableOnly=false;Refresh();})));
    return Menu.MakeWidget();
}
TSharedRef<SWidget> SREAssetBrowser::SortMenu()
{
    FMenuBuilder Menu(true,nullptr);
    for (bool Descending : {false,true})
        Menu.AddMenuEntry(FText::FromString(Descending?TEXT("源路径降序"):TEXT("源路径升序")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSPLambda(this,[this,Descending]{bDescending=Descending;Refresh();}),FCanExecuteAction(),FIsActionChecked::CreateSPLambda(this,[this,Descending]{return bDescending==Descending;})),NAME_None,EUserInterfaceActionType::RadioButton);
    return Menu.MakeWidget();
}
TSharedRef<SWidget> SREAssetBrowser::SettingsMenu()
{
    FMenuBuilder Menu(false,nullptr);
    Menu.BeginSection(TEXT("View"),FText::FromString(TEXT("显示与搜索")));
    Menu.AddWidget(SNew(SBox).WidthOverride(200)[SNew(SSlider).Value((ThumbnailSize-64)/128).OnValueChanged_Lambda([this](float Value){ThumbnailSize=64+Value*128;Tiles->RequestListRefresh();})],FText::FromString(TEXT("缩略图大小")));
    Menu.AddMenuEntry(FText::FromString(TEXT("包含子分类")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSPLambda(this,[this]{Query.bRecursive=!Query.bRecursive;Refresh();}),FCanExecuteAction(),FIsActionChecked::CreateSPLambda(this,[this]{return Query.bRecursive;})),NAME_None,EUserInterfaceActionType::ToggleButton);
    Menu.EndSection(); Menu.BeginSection(TEXT("Import"),FText::FromString(TEXT("导入选项")));
    Menu.AddMenuEntry(FText::FromString(TEXT("Override · 覆盖同名资产")),FText::FromString(TEXT("覆盖主资产及依赖；关闭时保留已有资产")),FSlateIcon(),FUIAction(FExecuteAction::CreateSPLambda(this,[this]{bOverride=!bOverride;GEditor->GetEditorSubsystem<URE2UESubsystem>()->SetOverridePreference(bOverride);}),FCanExecuteAction(),FIsActionChecked::CreateSPLambda(this,[this]{return bOverride;})),NAME_None,EUserInterfaceActionType::ToggleButton);
    Menu.EndSection(); return Menu.MakeWidget();
}
void SREAssetBrowser::UpdateNavigation()
{
    Breadcrumbs->ClearChildren(); FilterChips->ClearChildren();
    if (!Library) return;
    auto AddCrumb=[this](const FString& Label,const FString& Path)
    { Breadcrumbs->AddSlot().AutoWidth()[SNew(SButton).ButtonStyle(FAppStyle::Get(),TEXT("SimpleButton"))
        .Text(FText::FromString(Label)).OnClicked_Lambda([this,Path]{Navigate(Path);return FReply::Handled();})]; };
    AddCrumb(Library->Id,TEXT(""));
    TArray<FString> Parts; Query.CatalogPath.ParseIntoArray(Parts,TEXT("/"),true); FString Path;
    for (const FString& Part : Parts)
    {
        Breadcrumbs->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(TEXT("›")))];
        Path=Path.IsEmpty()?Part:Path+TEXT("/")+Part; AddCrumb(Part,Path);
    }
    for (FString* Value : {&Query.Type,&Query.Category,&Query.Tag}) if (!Value->IsEmpty())
        FilterChips->AddSlot()[SNew(SButton).ButtonStyle(FAppStyle::Get(),TEXT("SimpleButton"))
            .Text(FText::FromString(*Value+TEXT("  ×"))).OnClicked_Lambda([this,Value]{Value->Reset();Refresh();return FReply::Handled();})];
    if (bAvailableOnly) FilterChips->AddSlot()[SNew(SButton).ButtonStyle(FAppStyle::Get(),TEXT("SimpleButton"))
        .Text(FText::FromString(TEXT("已知本地可用  ×"))).OnClicked_Lambda([this]{bAvailableOnly=false;Refresh();return FReply::Handled();})];
}
