#include "SREAssetToolTip.h"
#include "Textures/SlateIcon.h"
#include "SREAssetBrowser.h"
#include "SDocumentationToolTip.h"
#include "Settings/ContentBrowserSettings.h"
#include "Styling/AppStyle.h"
#include "Styling/StyleColors.h"
#include "RE2UESubsystem.h"
#include "Editor.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSeparator.h"

void SREAssetToolTip::Construct(const FArguments& Args)
{
	Browser = Args._Browser;
	Key = Args._Key;
	SToolTip::Construct(SToolTip::FArguments()
	        .TextMargin(FMargin(1, -3))
	        .BorderImage(FAppStyle::GetBrush(TEXT("AssetThumbnail.Tooltip.Border"))));
}

bool SREAssetToolTip::IsEmpty() const
{
	const auto Host = Browser.Pin();
	return !Host || !Host->Library || !Host->Library->ByKey.Contains(Key);
}

void SREAssetToolTip::OnClosed()
{
	ResetContentWidget();
	Content.Reset();
}

bool SREAssetToolTip::IsInteractive() const
{
	return !IsEmpty() && Content && !GetDefault<UContentBrowserSettings>()->GetAlwaysExpandTooltips() && Content->IsInteractive();
}

// clang-format off
void SREAssetToolTip::OnOpening()
{
	if (IsEmpty()) return;
	const auto Host = Browser.Pin();
	const auto& Library = *Host->Library;
	const auto& Entry = *Library.ByKey.FindChecked(Key);
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	const auto State = Service->GetEntryStatus(Host->BindingId, Key);
	const auto Binding = Service->GetBinding(Host->BindingId);
	const auto Mappings = Service->GetMappingDetails(Key);
	const auto Presentation = Host->EntryPresentation(Key);
	const TArray<FString> AssetCollections = Host->GetAssetCollections(Key);
	const FString CollectionNames = FString::Join(AssetCollections, TEXT(", "));
	const FString MappingLabels[] = {NSLOCTEXT("RE2UE", "Valid", "Valid").ToString(),NSLOCTEXT("RE2UE", "TargetMissing", "Target missing").ToString(),NSLOCTEXT("RE2UE", "WrongType", "Wrong type").ToString(),NSLOCTEXT("RE2UE", "TypeNotRecorded", "Type not recorded").ToString()};
	FString SourcePath, Error;
	if (!Library.SourcePath(Entry, Binding.Root, Binding.Platform, SourcePath, Error)) SourcePath = NSLOCTEXT("RE2UE", "NotConfiguredOrUndetermined", "Not configured or undetermined").ToString();
	auto Build = [&](bool bExtended)-> TSharedRef<SWidget>
	{
		auto Box = SNew(SVerticalBox);
		if (!bExtended)
		{
			const FString& Name = Entry.GetDisplayName();
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(STextBlock).Text(FText::FromString(Name)).ColorAndOpacity(FLinearColor::White).WrapTextAt(700)];
			if (!Entry.DisplayNameZhHans.IsEmpty() && Entry.DisplayName != Entry.DisplayNameZhHans)
			{
				const FString& OtherName = Name == Entry.DisplayName ? Entry.DisplayNameZhHans : Entry.DisplayName;
				Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(STextBlock).Text(FText::FromString(OtherName)).WrapTextAt(700)];
			}
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(STextBlock).Text(FText::FromString(Entry.Path)).WrapTextAt(700)];
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 4, 0)
			[
				SNew(SBox).WidthOverride(16).HeightOverride(16)
				[
					SNew(SImage).Image(Entry.Type == TEXT("strands") ? FSlateIcon(TEXT("Groom"), TEXT("ClassIcon.GroomAsset")).GetIcon() : FAppStyle::GetBrush(TEXT("ContentBrowser.ColumnViewAssetIcon")))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Text(FText::FromString(Entry.Type.ToUpper() + TEXT(" · ") + Library.Game + TEXT(" / ") + Library.Id))
			]];
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 4, 0)
			[
				Host->StatusIcon(Presentation)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Text(FText::FromString(Presentation.Text)).WrapTextAt(700)
			]];
			int32 Problems = 0;
			for (const auto& Mapping : Mappings) Problems += Mapping.bNeedsRecheck || Mapping.State == EREMappingState::Missing || Mapping.State == EREMappingState::WrongType;
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(STextBlock).Text(FText::Format(NSLOCTEXT("RE2UE", "ImportLocationCount", "{0} import locations · {1} problems"), Mappings.Num(), Problems))];
			if (!AssetCollections.IsEmpty())
			{
				Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 4, 0)
				[
					SNew(SBox).WidthOverride(16).HeightOverride(16)
					[
						SNew(SImage).Image(FAppStyle::GetBrush(TEXT("ContentBrowser.Sources.Collections")))
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1)
				[
					SNew(STextBlock).Text(FText::Format(NSLOCTEXT("RE2UE", "CollectionsTooltipFormat", "Collections: {0}"), FText::FromString(CollectionNames))).WrapTextAt(700)
				]];
			}
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SSeparator).Thickness(1).ColorAndOpacity(FLinearColor(FColor::FromHex(TEXT("484848FF")))).SeparatorImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))];
		}
		if (bExtended)
		{
			// Mirror SAssetThumbnail::AddToExtendedToolTipInfoBox. The native
			// extra-info rows are text only; their optional icon slot is collapsed.
			auto Field = [&](const FString& Label, const FString& Value)
			{
				Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
						[
							SNew(STextBlock).Text(FText::Format(NSLOCTEXT("RE2UE", "TooltipEntryFormat", "{0}:"), FText::FromString(Label)))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(STextBlock).Text(FText::FromString(Value)).ColorAndOpacity(FStyleColors::White).WrapTextAt(700.f)
						]
					];
			};
			Field(NSLOCTEXT("RE2UE", "Category", "Category").ToString(), Entry.Category.IsEmpty() ? NSLOCTEXT("RE2UE", "LibraryRoot", "Library root").ToString() : Entry.GetDisplayCategory());
			Field(NSLOCTEXT("RE2UE", "Tags", "Tags").ToString(), Entry.Tags.IsEmpty() ? NSLOCTEXT("RE2UE", "None", "None").ToString() : Entry.Tags);
			Field(NSLOCTEXT("RE2UE", "LogicalPath", "Logical path").ToString(), Entry.Path);
			Field(NSLOCTEXT("RE2UE", "ResolvedSource", "Resolved source").ToString(), SourcePath);
			Field(NSLOCTEXT("RE2UE", "PlatformLanguage", "Platform / language").ToString(), Binding.Platform + TEXT(" / ") + (Entry.Platform.IsEmpty() ? NSLOCTEXT("RE2UE", "DefaultVariant", "Default variant").ToString() : Entry.Platform) + TEXT(" / ") + (Entry.Language.IsEmpty() ? NSLOCTEXT("RE2UE", "DefaultLanguage", "Default language").ToString() : Entry.Language));
			Field(NSLOCTEXT("RE2UE", "StableKey", "Stable key").ToString(), Entry.Key);
			if (!State.Issues.IsEmpty())
			{
				const auto& Issue = State.Issues[0];
				Field(NSLOCTEXT("RE2UE", "ValidationResults", "Validation results").ToString(), FText::Format(NSLOCTEXT("RE2UE", "IssueCount", "{0} messages; see the context menu for the full list\n"), State.Issues.Num()).ToString() + Issue.Message + NSLOCTEXT("RE2UE", "NNextStep", "\nNext step: ").ToString() + Issue.Action);
			}
			if (State.Check == ERECheckState::Unsupported) Field(NSLOCTEXT("RE2UE", "Dependencies", "Dependencies").ToString(),NSLOCTEXT("RE2UE", "ParsingAndImportAreNotSupportedForThisType", "Parsing and import are not supported for this type").ToString());
			else if (State.Dependencies.IsEmpty()) Field(NSLOCTEXT("RE2UE", "Dependencies", "Dependencies").ToString(),NSLOCTEXT("RE2UE", "NotAnalyzedRunValidateExplicitly", "Not analyzed; run Validate explicitly").ToString());
			else Field(NSLOCTEXT("RE2UE", "Dependencies", "Dependencies").ToString(), FText::Format(NSLOCTEXT("RE2UE", "DependencyCount", "{0} recorded; use “View validation / dependency results” for the full list"), State.Dependencies.Num()).ToString());
			for (const auto& Mapping : Mappings)
			{
				Field(Mapping.Mode.IsEmpty() ? NSLOCTEXT("RE2UE", "ModeNotRecorded", "Mode not recorded").ToString() : Mapping.Mode, Mapping.Target + TEXT("\n") + MappingLabels[int32(Mapping.State)] + (Mapping.bNeedsRecheck ? NSLOCTEXT("RE2UE", "ReimportRequired", " · Reimport required").ToString() : TEXT("")));
				Field(NSLOCTEXT("RE2UE", "SourceAtImport", "Source at import").ToString(), Mapping.Source.Root.IsEmpty() ? NSLOCTEXT("RE2UE", "NotRecorded", "Not recorded").ToString() : Mapping.Source.Game + TEXT(" · ") + Mapping.Source.LibraryRevision + TEXT("\n") + Mapping.Source.SourcePath);
			}
			if (!AssetCollections.IsEmpty())
			{
				Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[SNew(SSeparator).Thickness(1).ColorAndOpacity(FLinearColor(FColor::FromHex(TEXT("484848FF")))).SeparatorImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))];
				Field(NSLOCTEXT("RE2UE", "Collections", "Collections").ToString(), CollectionNames);
			}
			// Match the native extended-tooltip inset. The simple content is already
			// padded by SDocumentationToolTip, so the top inset is negative.
			return SNew(SBox).Padding(FMargin(9.f, -9.f, 10.f, 6.f))
				[
					Box
				];
		}
		return Box;
	};
	Content = SNew(SDocumentationToolTip)
		.OverrideExtendedToolTipContent(Build(true))
		.OverridePromptContent(SNew(SBox).HAlign(HAlign_Center).Padding(0, 2, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).TextStyle(FAppStyle::Get(),TEXT("AssetThumbnail.Tooltip.MoreInfoText")).Text(NSLOCTEXT("RE2UE", "Hold", "Hold"))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(5, 0)
			[
				SNew(SBorder).VAlign(VAlign_Center).BorderImage(FAppStyle::GetBrush(TEXT("AssetThumbnail.ToolTip.CommandBorder")))
				[
					SNew(STextBlock).TextStyle(FAppStyle::Get(),TEXT("AssetThumbnail.Tooltip.MoreInfoText")).Text(FText::FromString(TEXT(" Ctrl + Alt ")))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).TextStyle(FAppStyle::Get(),TEXT("AssetThumbnail.Tooltip.MoreInfoText")).Text(NSLOCTEXT("RE2UE", "ForMoreInformation", "for more information"))
			]
		])
		.AlwaysExpandTooltip_Lambda([] { return GetDefault<UContentBrowserSettings>()->GetAlwaysExpandTooltips(); })
		[
			Build(false)
		];
	SetContentWidget(Content.ToSharedRef());
}
// clang-format on
