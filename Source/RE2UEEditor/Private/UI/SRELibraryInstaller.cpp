#include "SRELibraryInstaller.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Framework/Application/SlateApplication.h"
#include "Editor.h"
#include "RE2UESubsystem.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"

void SRELibraryInstaller::Construct(const FArguments& Args)
{
    Browse = Args._OnBrowse;
    Cards = FRELibraryDownload::ConfiguredCards();
    Download = MakeShared<FRELibraryDownload>();
    PreviewCache=MakeShared<FREThumbnailCache>();
    TSharedRef<SVerticalBox> CardList = SNew(SVerticalBox);
    for (int32 I = 0; I < Cards.Num(); ++I)
        CardList->AddSlot().AutoHeight().Padding(8)[SNew(SButton).Text(FText::FromString(Cards[I].Name))
            .IsEnabled_Lambda([this] { return !Download->bBusy; })
            .OnClicked_Lambda([this, I] { Selected = I; Download->Start(Cards[I], false); return FReply::Handled(); })];
    ChildSlot [ SNew(SSplitter)
        + SSplitter::Slot().Value(0.3f)[CardList]
        + SSplitter::Slot().Value(0.7f)
        [ SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(12)[SNew(STextBlock).Font(FAppStyle::GetFontStyle(TEXT("HeadingExtraSmall"))).Text_Lambda([this] { return FText::FromString(Cards.IsValidIndex(Selected) ? Cards[Selected].Name : TEXT("未配置库卡片")); })]
            + SVerticalBox::Slot().AutoHeight().Padding(12)[SNew(SBox).HeightOverride(120)[SNew(SImage).Image_Lambda([this]()->const FSlateBrush*{return Preview && Preview->Brush?Preview->Brush.Get():FAppStyle::GetBrush(TEXT("ContentBrowser.ColumnViewAssetIcon"));})]]
            + SVerticalBox::Slot().AutoHeight().Padding(12)[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this] { return FText::FromString(Download->GetCard().Description + TEXT("\n") + Download->GetCard().Timestamp + TEXT("\n库包只含索引和缩略图；模型与贴图读取已绑定的解压目录。")); })]
            + SVerticalBox::Slot().AutoHeight().Padding(12)[SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth()[SNew(SCircularThrobber).Visibility_Lambda([this] { return Download->bBusy ? EVisibility::Visible : EVisibility::Collapsed; })]
                + SHorizontalBox::Slot().AutoWidth()[SNew(SImage).Image_Lambda([this]{return FAppStyle::GetBrush(Download->bUpdateAvailable?TEXT("Icons.Download"):(Download->bInstalled || Download->bSucceeded)?TEXT("Icons.Success"):TEXT("Icons.Info"));}).Visibility_Lambda([this]{return Download->bBusy?EVisibility::Collapsed:EVisibility::Visible;})]
                + SHorizontalBox::Slot().FillWidth(1).Padding(8,0)[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this] { return FText::FromString(Download->Status + (Download->Total > 0 && Download->bBusy ? FString::Printf(TEXT("  %.1f / %.1f MiB"), Download->Received / 1048576.0, Download->Total / 1048576.0) : FString())); })]]
            + SVerticalBox::Slot().FillHeight(1)
            + SVerticalBox::Slot().AutoHeight().Padding(12)[SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text_Lambda([this] { return FText::FromString(Download->bUpdateAvailable ? TEXT("更新") : TEXT("下载 / 重新安装")); }).IsEnabled_Lambda([this] { return !Download->bBusy && Cards.IsValidIndex(Selected); }).OnClicked_Lambda([this] { Download->Start(Cards[Selected]); return FReply::Handled(); })]
                + SHorizontalBox::Slot().AutoWidth().Padding(8,0)[SNew(SButton).Text(FText::FromString(TEXT("取消"))).IsEnabled_Lambda([this] { return Download->bBusy; }).OnClicked_Lambda([this] { Download->Cancel(); return FReply::Handled(); })]
                + SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(FText::FromString(TEXT("在浏览器中显示"))).IsEnabled_Lambda([this] { return !Download->bBusy && (Download->bInstalled || Download->bSucceeded); }).OnClicked_Lambda([this] { Browse.ExecuteIfBound(Download->InstalledPath); return FReply::Handled(); })]
                + SHorizontalBox::Slot().AutoWidth().Padding(8,0)[SNew(SButton).Text(FText::FromString(TEXT("关闭"))).IsEnabled_Lambda([this] { return !Download->bBusy; }).OnClicked_Lambda([this] { FSlateApplication::Get().FindWidgetWindow(SharedThis(this))->RequestDestroyWindow(); return FReply::Handled(); })]
            ]
        ]
    ];
    if (!Cards.IsEmpty()) Download->Start(Cards[0], false);
}
void SRELibraryInstaller::Tick(const FGeometry&, double, float)
{
    Download->Tick();
    PreviewCache->Tick();
    if(Cards.IsValidIndex(Selected) && PreviewFor!=Cards[Selected].Id)
    {
        PreviewFor=Cards[Selected].Id; Preview.Reset(); PreviewCache=MakeShared<FREThumbnailCache>();
        const FString Package=FString(FPlatformProcess::UserSettingsDir())/TEXT("RE2UE/Libraries")/(PreviewFor+TEXT(".reassetlib"));
        if(IFileManager::Get().FileExists(*Package) && !Cards[Selected].PreviewMember.IsEmpty()) Preview=PreviewCache->Request(Package,Cards[Selected].PreviewMember);
    }
    auto Window=FSlateApplication::Get().FindWidgetWindow(SharedThis(this));
    if(!bWindowHooked && Window)
    {
        Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride::CreateSPLambda(this,[this](const TSharedRef<SWindow>& Closing)
        {
            if(Download->bBusy) { bCloseRequested=true; Download->Cancel(); }
            else { Closing->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride()); Closing->RequestDestroyWindow(); }
        }));
        bWindowHooked=true;
    }
    if(!Download->bSucceeded) bInstallReported=false;
    if(Download->bSucceeded && !bInstallReported)
    { GEditor->GetEditorSubsystem<URE2UESubsystem>()->InvalidateLibrary(Download->GetCard().Id); bInstallReported=true; PreviewFor.Reset(); Browse.ExecuteIfBound(Download->InstalledPath); }
    if(bCloseRequested && !Download->bBusy && Window)
    { Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride()); Window->RequestDestroyWindow(); }
}
SRELibraryInstaller::~SRELibraryInstaller() { Download->Cancel(); }
