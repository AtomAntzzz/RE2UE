#include "SRELibraryInstaller.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Framework/Application/SlateApplication.h"
#include "Brushes/SlateImageBrush.h"
#include "Interfaces/IPluginManager.h"
#include "SPrimaryButton.h"
#include "Editor.h"
#include "RE2UESubsystem.h"

namespace
{
class SDownloadRing : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SDownloadRing) {} SLATE_ATTRIBUTE(float, Ratio) SLATE_END_ARGS()
    void Construct(const FArguments& Args) { Ratio=Args._Ratio; }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(52,52); }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle&,bool) const override
    {
        const FVector2D Center=Geometry.GetLocalSize()*.5; const float Radius=FMath::Min(Center.X,Center.Y)-4;
        for (int32 Pass=0;Pass<2;++Pass)
        {
            TArray<FVector2D> Points;
            const float Fraction=Pass==0?1.f:FMath::Clamp(Ratio.Get(),0.f,1.f);
            const int32 Segments=FMath::Max(1,FMath::CeilToInt(Fraction*64));
            for(int32 I=0;I<=Segments;++I){const float Angle=-PI/2+2*PI*Fraction*I/Segments;Points.Add(Center+FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*Radius);}
            FSlateDrawElement::MakeLines(Elements,Layer+Pass,Geometry.ToPaintGeometry(),Points,ESlateDrawEffect::None,Pass==0?FLinearColor(.1f,.1f,.1f,.9f):FLinearColor(.2f,.6f,1),true,4);
        }
        return Layer+1;
    }
private:
    TAttribute<float> Ratio;
};
}
void SRELibraryInstaller::Construct(const FArguments& Args)
{
    Browse=Args._OnBrowse; Installed=Args._OnInstalled; PreviewCache=MakeShared<FREThumbnailCache>();
    const FString PluginDir=IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir();
    for (const auto& Info : FRELibraryDownload::ConfiguredCards())
    {
        auto Card=MakeShared<FCard>(); Card->Info=Info; Card->Job=MakeShared<FRELibraryDownload>();
        if (!Info.PreviewImage.IsEmpty()) Card->LocalPreview=MakeShared<FSlateVectorImageBrush>(PluginDir/Info.PreviewImage,FVector2D(512,300));
        Cards.Add(Card); Card->Job->Start(Info,false);
    }
    VisibleCards=Cards;
    if (!Cards.IsEmpty()) Selected=Cards[0];
    ChildSlot[SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("Brushes.Panel"))).Padding(FMargin(10,0))
        [SNew(SVerticalBox)
            +SVerticalBox::Slot().FillHeight(1).Padding(0,10)
            [SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,10,0)
                [SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)[SNew(SSearchBox).HintText(FText::FromString(TEXT("搜索资产库"))).OnTextChanged_Lambda([this](const FText& Text)
                        {VisibleCards=Cards.FilterByPredicate([&](const auto& Card){return Card->Info.Name.Contains(Text.ToString());});TileView->RequestListRefresh();})]
                    +SVerticalBox::Slot().FillHeight(1)[SAssignNew(TileView,STileView<TSharedPtr<FCard>>).ListItemsSource(&VisibleCards).ItemWidth(102).ItemHeight(177)
                        .SelectionMode(ESelectionMode::Single).OnGenerateTile(this,&SRELibraryInstaller::MakeCard)
                        .OnSelectionChanged_Lambda([this](auto Card,ESelectInfo::Type){if(Card)Selected=Card;})]]
                +SHorizontalBox::Slot().AutoWidth()[SNew(SSeparator).Orientation(Orient_Vertical).Thickness(2)]
                +SHorizontalBox::Slot().FillWidth(1).Padding(10,0,0,0)
                [SNew(SScrollBox)+SScrollBox::Slot()
                    [SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(210)[SNew(SImage).Image_Lambda([this]{return Selected?CardImage(Selected):FAppStyle::GetBrush(TEXT("NoBrush"));})]]
                        +SVerticalBox::Slot().AutoHeight().Padding(0,10)[SNew(STextBlock).Font(FAppStyle::GetFontStyle(TEXT("HeadingExtraSmall"))).ColorAndOpacity(FStyleColors::ForegroundHover).Text_Lambda([this]{return FText::FromString(Selected?Selected->Info.Name:TEXT("未配置资产库"));})]
                        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]{return FText::FromString(Selected?Selected->Job->GetCard().Description+TEXT("\n\n")+Selected->Job->GetCard().Timestamp+TEXT("\n\n库包包含索引和缩略图。模型与贴图来自已绑定的解压目录。"):FString());})]
                        +SVerticalBox::Slot().AutoHeight().Padding(0,10)[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]{return FText::FromString(Selected?Selected->Job->Status:FString());})]
                        +SVerticalBox::Slot().AutoHeight()[SNew(SButton).ButtonStyle(FAppStyle::Get(),TEXT("SimpleButton")).Text(FText::FromString(TEXT("重新查询更新")))
                            .IsEnabled_Lambda([this]{return Selected && !Selected->Job->bBusy;}).OnClicked_Lambda([this]{Selected->Job->Start(Selected->Info,false);return FReply::Handled();})]]]
            ]
            +SVerticalBox::Slot().AutoHeight()[SNew(SSeparator)]
            +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0,10)
            [SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,0)[SNew(SPrimaryButton).Text_Lambda([this]{return FText::FromString(!Selected?TEXT("下载"):Selected->Job->bUpdateAvailable?TEXT("更新"):Selected->Job->bInstalled?TEXT("在浏览器中显示"):TEXT("下载"));})
                    .IsEnabled_Lambda([this]{return Selected && !Selected->Job->bBusy && !IsDownloading();}).OnClicked(this,&SRELibraryInstaller::PrimaryAction)]
                +SHorizontalBox::Slot().AutoWidth()[SNew(SButton).TextStyle(FAppStyle::Get(),TEXT("DialogButtonText"))
                    .Text_Lambda([this]{return FText::FromString(IsDownloading()?TEXT("取消"):TEXT("关闭"));})
                    .IsEnabled_Lambda([this]{return !IsDownloading() || ActiveDownload->Job->CanCancel();})
                    .OnClicked_Lambda([this]{if(IsDownloading())ActiveDownload->Job->Cancel();else FSlateApplication::Get().FindWidgetWindow(SharedThis(this))->RequestDestroyWindow();return FReply::Handled();})]
            ]
        ]];
    if (Selected) TileView->SetSelection(Selected);
}
const FSlateBrush* SRELibraryInstaller::CardImage(const TSharedPtr<FCard>& Card) const
{
    if (Card->Preview && Card->Preview->Brush) return Card->Preview->Brush.Get();
    if (Card->LocalPreview) return Card->LocalPreview.Get();
    return FAppStyle::GetBrush(TEXT("ContentBrowser.ColumnViewAssetIcon"));
}
bool SRELibraryInstaller::IsDownloading() const { return ActiveDownload && ActiveDownload->Job->bBusy; }
FReply SRELibraryInstaller::PrimaryAction()
{
    if (Selected->Job->bInstalled && !Selected->Job->bUpdateAvailable) Browse.ExecuteIfBound(Selected->Job->InstalledPath);
    else {ActiveDownload=Selected;Selected->bReported=false;Selected->Job->Start(Selected->Info,true);}
    return FReply::Handled();
}
TSharedRef<ITableRow> SRELibraryInstaller::MakeCard(TSharedPtr<FCard> Card,const TSharedRef<STableViewBase>& Owner)
{
    auto Row=SNew(STableRow<TSharedPtr<FCard>>,Owner).Style(FAppStyle::Get(),TEXT("ProjectBrowser.TableRow"));
    TWeakPtr<STableRow<TSharedPtr<FCard>>> WeakRow=Row;
    Row->SetContent(SNew(SOverlay)
        +SOverlay::Slot()[SNew(SBorder).Padding(5).BorderImage(FAppStyle::GetBrush(TEXT("ProjectBrowser.ProjectTile.DropShadow")))
            [SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[SNew(SOverlay)
                    +SOverlay::Slot()[SNew(SBorder).Padding(0).BorderImage(FAppStyle::GetBrush(TEXT("ProjectBrowser.ProjectTile.ThumbnailAreaBackground")))
                        [SNew(SBox).HeightOverride(102)[SNew(SImage).Image_Lambda([this,Card]{return CardImage(Card);})]]]
                    +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(52).HeightOverride(52)
                        .Visibility_Lambda([Card]{return Card->Job->bBusy && Card->Job->Total>0?EVisibility::Visible:EVisibility::Collapsed;})
                        [SNew(SDownloadRing).Ratio_Lambda([Card]{return float(Card->Job->Received)/FMath::Max<int64>(1,Card->Job->Total);})]]
                    +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SCircularThrobber).Visibility_Lambda([Card]{return Card->Job->bBusy && Card->Job->Total==0?EVisibility::Visible:EVisibility::Collapsed;})]]
                +SVerticalBox::Slot().AutoHeight()[SNew(SBorder).Padding(4).BorderImage(FAppStyle::GetBrush(TEXT("ProjectBrowser.ProjectTile.NameAreaBackground")))
                    [SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Card->Info.Name)).Font(FAppStyle::GetFontStyle(TEXT("ProjectBrowser.ProjectTile.Font"))).ColorAndOpacity(FAppStyle::Get().GetSlateColor(TEXT("Colors.Foreground"))).AutoWrapText(true)]
                        +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(12).HeightOverride(12)[SNew(SImage).Image_Lambda([Card]{return FAppStyle::GetBrush(Card->Job->bUpdateAvailable?TEXT("Icons.Download"):Card->Job->bInstalled?TEXT("Icons.Success"):TEXT("Icons.Info"));})
                                .ColorAndOpacity_Lambda([Card]{return Card->Job->bUpdateAvailable?FLinearColor(.2f,.6f,1):Card->Job->bInstalled?FLinearColor(.3f,.8f,.4f):FLinearColor(.6f,.6f,.6f);})]]
                            +SHorizontalBox::Slot().FillWidth(1).Padding(3,0)[SNew(STextBlock).Font(FAppStyle::GetFontStyle(TEXT("SmallFont"))).ColorAndOpacity_Lambda([Card]{return Card->Job->bUpdateAvailable?FLinearColor(.2f,.6f,1):Card->Job->bInstalled?FLinearColor(.3f,.8f,.4f):FLinearColor(.6f,.6f,.6f);}).Text_Lambda([Card]{return FText::FromString(Card->Job->bUpdateAvailable?TEXT("可更新"):Card->Job->bInstalled?TEXT("已安装"):TEXT("可下载"));})]]]]]]
        +SOverlay::Slot()[SNew(SImage).Visibility(EVisibility::HitTestInvisible).Image_Lambda([this,Card,WeakRow]
            {const auto Row=WeakRow.Pin();const bool Hover=Row && Row->IsHovered();return FAppStyle::GetBrush(TileView->IsItemSelected(Card)?(Hover?TEXT("ProjectBrowser.ProjectTile.SelectedHoverBorder"):TEXT("ProjectBrowser.ProjectTile.SelectedBorder")):(Hover?TEXT("ProjectBrowser.ProjectTile.HoverBorder"):TEXT("NoBrush")));})]);
    return Row;
}
void SRELibraryInstaller::Tick(const FGeometry&,double,float)
{
    PreviewCache->Tick();
    for (const auto& Card : Cards)
    {
        Card->Job->Tick();
        if (Card->Job->bInstalled && !Card->Preview && !Card->Info.PreviewMember.IsEmpty()) Card->Preview=PreviewCache->Request(Card->Job->InstalledPath,Card->Info.PreviewMember);
        if(Card->Job->bSucceeded && !Card->bReported)
        {
            Card->bReported=true;Card->Preview.Reset();PreviewCache=MakeShared<FREThumbnailCache>();
            GEditor->GetEditorSubsystem<URE2UESubsystem>()->InvalidateLibrary(Card->Info.Id);
            Installed.ExecuteIfBound(Card->Job->InstalledPath);
        }
    }
    auto Window=FSlateApplication::Get().FindWidgetWindow(SharedThis(this));
    if (!bWindowHooked && Window)
    {
        Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride::CreateSPLambda(this,[this](const TSharedRef<SWindow>& Closing)
        {if(IsDownloading()){bCloseRequested=true;ActiveDownload->Job->Cancel();}else{Closing->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());Closing->RequestDestroyWindow();}}));bWindowHooked=true;
    }
    if(bCloseRequested && !IsDownloading() && Window){Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());Window->RequestDestroyWindow();}
}
SRELibraryInstaller::~SRELibraryInstaller(){for(const auto& Card:Cards)Card->Job->Cancel();}
