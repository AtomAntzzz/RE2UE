#include "SREAssetToolTip.h"
#include "SREAssetBrowser.h"
#include "SDocumentationToolTip.h"
#include "Settings/ContentBrowserSettings.h"
#include "RE2UESubsystem.h"
#include "Editor.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SScrollBox.h"

void SREAssetToolTip::Construct(const FArguments& Args)
{
    Browser=Args._Browser; Key=Args._Key;
    SToolTip::Construct(SToolTip::FArguments().TextMargin(FMargin(1,-3)).BorderImage(FAppStyle::GetBrush(TEXT("AssetThumbnail.Tooltip.Border"))));
}
bool SREAssetToolTip::IsEmpty() const
{
    const auto Host=Browser.Pin();
    return !Host || !Host->Library || !Host->Library->ByKey.Contains(Key);
}
void SREAssetToolTip::OnClosed() { ResetContentWidget(); Content.Reset(); }
bool SREAssetToolTip::IsInteractive() const
{
    return !IsEmpty() && Content && !GetDefault<UContentBrowserSettings>()->GetAlwaysExpandTooltips() && Content->IsInteractive();
}
void SREAssetToolTip::OnOpening()
{
    if (IsEmpty()) return;
    const auto Host=Browser.Pin();
    const auto& Library=*Host->Library;
    const auto& Entry=*Library.ByKey.FindChecked(Key);
    auto* Service=GEditor->GetEditorSubsystem<URE2UESubsystem>();
    const auto State=Service->GetEntryStatus(Host->BindingId,Key);
    const auto Binding=Service->GetBinding(Host->BindingId);
    const auto Mappings=Service->GetMappingDetails(Key);
    const TCHAR* SourceLabels[]={TEXT("来源未知"),TEXT("未配置"),TEXT("本地可用"),TEXT("来源缺失")};
    const TCHAR* CheckLabels[]={TEXT("未检查"),TEXT("通过"),TEXT("有警告"),TEXT("阻塞"),TEXT("不支持")};
    const TCHAR* MappingLabels[]={TEXT("有效"),TEXT("目标缺失"),TEXT("类型不符"),TEXT("类型未记录")};
    FString SourcePath,Error;
    if(!Library.SourcePath(Entry,Binding.Root,Binding.Platform,SourcePath,Error)) SourcePath=TEXT("未配置或不可确定");
    auto Build=[&](bool bExtended)->TSharedRef<SWidget>
    {
        auto Box=SNew(SVerticalBox);
        if(!bExtended)
        {
        Box->AddSlot().AutoHeight().Padding(0,0,0,6)[SNew(STextBlock).Text(FText::FromString(Entry.DisplayName)).ColorAndOpacity(FLinearColor::White).WrapTextAt(700)];
        Box->AddSlot().AutoHeight().Padding(0,0,0,6)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().Padding(0,0,4,0)[SNew(SBox).WidthOverride(16).HeightOverride(16)[SNew(SImage).Image(FAppStyle::GetBrush(TEXT("ContentBrowser.ColumnViewAssetIcon")))]]
            +SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::FromString(Entry.Type.ToUpper()+TEXT(" · ")+Library.Game+TEXT(" / ")+Library.Id))]];
        Box->AddSlot().AutoHeight().Padding(0,0,0,6)[SNew(STextBlock).Text(FText::FromString(FString(SourceLabels[int32(State.Source)])+TEXT(" · ")+CheckLabels[int32(State.Check)]))];
        int32 Problems=0;
        for(const auto& Mapping:Mappings) Problems+=Mapping.bNeedsRecheck || Mapping.State==EREMappingState::Missing || Mapping.State==EREMappingState::WrongType;
        Box->AddSlot().AutoHeight().Padding(0,0,0,6)[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("导入位置 %d · 异常 %d"),Mappings.Num(),Problems)))];
        Box->AddSlot().AutoHeight().Padding(0,0,0,6)[SNew(SSeparator).Thickness(1)];
        }
        if(bExtended)
        {
            auto Field=[&](const FString& Label,const FString& Value)
            {
                Box->AddSlot().AutoHeight().Padding(0,0,0,6)[SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().AutoWidth().Padding(0,0,6,0)[SNew(SBox).WidthOverride(95)[SNew(STextBlock).Text(FText::FromString(Label)).ColorAndOpacity(FSlateColor::UseSubduedForeground())]]
                    +SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(FText::FromString(Value)).WrapTextAt(560)]];
            };
            Field(TEXT("分类"),Entry.Category.IsEmpty()?TEXT("库根"):Entry.Category); Field(TEXT("标签"),Entry.Tags.IsEmpty()?TEXT("无"):Entry.Tags);
            Field(TEXT("逻辑路径"),Entry.Path); Field(TEXT("实际来源"),SourcePath);
            Field(TEXT("平台 / 语言"),Binding.Platform+TEXT(" / ")+(Entry.Platform.IsEmpty()?TEXT("默认变体"):Entry.Platform)+TEXT(" / ")+(Entry.Language.IsEmpty()?TEXT("默认语言"):Entry.Language));
            Field(TEXT("稳定键"),Entry.Key);
            if(!State.Issues.IsEmpty())
            {
                const auto& Issue=State.Issues[0];
                Field(TEXT("检查结果"),FString::Printf(TEXT("%d 项提示；完整清单见右键详情\n"),State.Issues.Num())+Issue.Message+TEXT("\n下一步：")+Issue.Action);
            }
            if(State.Check==ERECheckState::Unsupported) Field(TEXT("依赖"),TEXT("此类型暂不支持解析与导入"));
            else if(State.Dependencies.IsEmpty()) Field(TEXT("依赖"),TEXT("尚未分析；请显式运行 Validate"));
            else Field(TEXT("依赖"),FString::Printf(TEXT("已记录 %d 项；完整清单见右键“查看检查 / 依赖结果”"),State.Dependencies.Num()));
            for(const auto& Mapping:Mappings)
            {
                Field(Mapping.Mode.IsEmpty()?TEXT("模式未记录"):Mapping.Mode,Mapping.Target+TEXT("\n")+MappingLabels[int32(Mapping.State)]+(Mapping.bNeedsRecheck?TEXT(" · 需重新导入"):TEXT("")));
                Field(TEXT("导入时来源"),Mapping.Source.Root.IsEmpty()?TEXT("未记录"):Mapping.Source.Game+TEXT(" · ")+Mapping.Source.LibraryRevision+TEXT("\n")+Mapping.Source.SourcePath);
            }
            return SNew(SBox).MaxDesiredWidth(700).MaxDesiredHeight(500)[SNew(SScrollBox)+SScrollBox::Slot()[Box]];
        }
        return Box;
    };
    Content=SNew(SDocumentationToolTip).OverrideExtendedToolTipContent(Build(true))
        .OverridePromptContent(SNew(STextBlock).TextStyle(FAppStyle::Get(),TEXT("AssetThumbnail.Tooltip.MoreInfoText")).Text(FText::FromString(TEXT("按住 Ctrl+Alt 查看更多"))))
        .AlwaysExpandTooltip_Lambda([]{return GetDefault<UContentBrowserSettings>()->GetAlwaysExpandTooltips();})[Build(false)];
    SetContentWidget(Content.ToSharedRef());
}
