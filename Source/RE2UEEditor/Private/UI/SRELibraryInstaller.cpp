#include "SRELibraryInstaller.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Framework/Application/SlateApplication.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Interfaces/IPluginManager.h"
#include "SPrimaryButton.h"
#include "Editor.h"
#include "RE2UESubsystem.h"

namespace
{
	class SDownloadRing : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDownloadRing)
			{
			}

			SLATE_ATTRIBUTE(float, Ratio)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			Ratio = Args._Ratio;
		}
		virtual FVector2D ComputeDesiredSize(float) const override
		{
			return FVector2D(52, 52);
		}

		virtual int32 OnPaint(const FPaintArgs&,
		    const FGeometry& Geometry,
		    const FSlateRect&,
		    FSlateWindowElementList& Elements,
		    int32 Layer,
		    const FWidgetStyle&,
		    bool) const override
		{
			const FVector2D Center = Geometry.GetLocalSize() * .5;
			const float Radius = FMath::Min(Center.X, Center.Y) - 4;
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				TArray<FVector2D> Points;
				const float Fraction = Pass == 0 ? 1.f : FMath::Clamp(Ratio.Get(), 0.f, 1.f);
				const int32 Segments = FMath::Max(1, FMath::CeilToInt(Fraction * 64));
				for (int32 I = 0; I <= Segments; ++I)
				{
					const float Angle = -PI / 2 + 2 * PI * Fraction * I / Segments;
					Points.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
				}
				FSlateDrawElement::MakeLines(Elements,
				    Layer + Pass,
				    Geometry.ToPaintGeometry(),
				    Points,
				    ESlateDrawEffect::None,
				    Pass == 0 ? FLinearColor(.1f, .1f, .1f, .9f) : FLinearColor(.2f, .6f, 1),
				    true,
				    4);
			}
			return Layer + 1;
		}

	private:
		TAttribute<float> Ratio;
	};
} // namespace

// clang-format off
void SRELibraryInstaller::Construct(const FArguments& Args)
{
	Installed = Args._OnInstalled;
	const FString PluginDir = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir();
	for (const auto& Info : FRELibraryDownload::ConfiguredCards())
	{
		auto Card = MakeShared<FCard>();
		Card->Info = Info;
		Card->Job = MakeShared<FRELibraryDownload>();
		Card->Thumbnail = MakeShared<FSlateDynamicImageBrush>(FName(PluginDir / Info.Thumbnail), FVector2D(256, 256));
		Card->Screenshot = MakeShared<FSlateDynamicImageBrush>(FName(PluginDir / Info.Screenshot), FVector2D(460, 215));
		Cards.Add(Card);
		Card->Job->Start(Info, false);
	}
	VisibleCards = Cards;
	if (!Cards.IsEmpty()) Selected = Cards[0];
	ChildSlot
	[
		SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("Brushes.Panel"))).Padding(FMargin(10, 5))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1)
						[
							SNew(SSearchBox).HintText(NSLOCTEXT("RE2UE", "SearchAssetLibraries", "Search asset libraries")).OnTextChanged_Lambda([this](const FText& Text)
							{
								VisibleCards = Cards.FilterByPredicate([&](const auto& Card) { return Card->Info.Name.Contains(Text.ToString()); });
								TileView->RequestListRefresh();
							})
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)
						[
							SNew(SButton)
							.ButtonStyle(FAppStyle::Get(), TEXT("SimpleButton"))
							.ToolTipText(NSLOCTEXT("RE2UE", "CheckAllLibrariesForUpdates", "Check all libraries for updates"))
							.IsEnabled(this, &SRELibraryInstaller::CanRefreshAll)
							.OnClicked(this, &SRELibraryInstaller::RefreshAll)
							[
								SNew(SImage).Image(FAppStyle::GetBrush(TEXT("Icons.Refresh")))
							]
						]
					]
					+ SVerticalBox::Slot().FillHeight(1)
					[
						SAssignNew(TileView, STileView<TSharedPtr<FCard>>)
						.ListItemsSource(&VisibleCards)
						.ItemWidth(102)
						.ItemHeight(153)
						.ItemAlignment(EListItemAlignment::LeftAligned)
						.ClearSelectionOnClick(false)
						.SelectionMode(ESelectionMode::Single)
						.OnGenerateTile(this, &SRELibraryInstaller::MakeCard)
						.OnSelectionChanged_Lambda([this](auto Card, ESelectInfo::Type) { if (Card)Selected = Card; })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(18, 0, 0, 0)
				[
					SNew(SSeparator).Orientation(Orient_Vertical).Thickness(2)
				]
				// Reserve the native-width preview plus the scroll bar gutter.
				+ SHorizontalBox::Slot().AutoWidth().MinWidth(480).MaxWidth(480)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot().Padding(0, 0, 0, 5).HAlign(HAlign_Left)
					// Keep the preview's layout size when the detail pane becomes narrower.
					[
						SNew(SScaleBox).Stretch(EStretch::None).HAlign(HAlign_Left).VAlign(VAlign_Top).Clipping(EWidgetClipping::ClipToBounds)
						[
							SNew(SBox).WidthOverride(460).HeightOverride(215)
							[
								SNew(SImage).Image_Lambda([this] { return Selected ? Selected->Screenshot.Get() : FAppStyle::GetBrush(TEXT("NoBrush")); })
							]
						]
					]
					+ SScrollBox::Slot().Padding(10, 0, 0, 5)
					[
						SNew(STextBlock).TextStyle(FAppStyle::Get(),TEXT("DialogButtonText")).Font(FAppStyle::GetFontStyle(TEXT("HeadingExtraSmall"))).ColorAndOpacity(FStyleColors::ForegroundHover).AutoWrapText(true).Text_Lambda([this] { return FText::FromString(Selected ? Selected->Info.Name : NSLOCTEXT("RE2UE", "NoAssetLibrariesConfigured", "No asset libraries configured").ToString()); })
					]
					+ SScrollBox::Slot().Padding(10, 0, 0, 5)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SBox).WidthOverride(16).HeightOverride(16)
							[
								SNew(SImage)
								.Image_Lambda([this] { return CardStatusIcon(Selected); })
								.ColorAndOpacity_Lambda([this] { return CardStatusColor(Selected); })
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(5, 0, 0, 0)
						[
							SNew(STextBlock).AutoWrapText(true).Text_Lambda([this] { return FText::FromString(Selected ? Selected->Job->Status : FString()); })
						]
					]
					+ SScrollBox::Slot().Padding(10, 0, 0, 5)
					[
						SNew(STextBlock).AutoWrapText(true).Text_Lambda([this] { return FText::FromString(Selected ? Selected->Job->GetCard().Description + TEXT("\n\n") + Selected->Job->GetCard().Timestamp : FString()); })
					]
					+ SScrollBox::Slot().Padding(10, 0, 0, 5)
					[
						SNew(STextBlock)
						.Text_Lambda([this]
						{
							if (!Selected)return FText::GetEmpty();
							const auto& Info = Selected->Job->GetCard();
							return FText::Format(NSLOCTEXT("RE2UE", "LibraryPackageSizes", "Download size: {0}\nUnpacked library size: {1}"),
							                     Info.Size > 0 ? FText::AsMemory(Info.Size) : NSLOCTEXT("RE2UE", "SizeUnknown", "Unknown"),
							                     Info.UncompressedSize > 0 ? FText::AsMemory(Info.UncompressedSize) : NSLOCTEXT("RE2UE", "SizeUnknown", "Unknown"));
						})
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SSeparator).Thickness(2)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 16)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SPrimaryButton)
					.Text_Lambda([this] { return !Selected ? NSLOCTEXT("RE2UE", "Download", "Download") : Selected->Job->bUpdateAvailable ? NSLOCTEXT("RE2UE", "Update", "Update") : Selected->Job->bInstalled ? NSLOCTEXT("RE2UE", "CheckForUpdates", "Check for Updates") : NSLOCTEXT("RE2UE", "Download", "Download"); })
					.IsEnabled_Lambda([this] { return Selected && !Selected->Job->bBusy && !IsDownloading(); })
					.OnClicked(this, &SRELibraryInstaller::PrimaryAction)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)
				[
					SNew(SButton)
					.TextStyle(FAppStyle::Get(),TEXT("DialogButtonText"))
					.Text_Lambda([this] { return IsDownloading() ? NSLOCTEXT("RE2UE", "Cancel", "Cancel") : NSLOCTEXT("RE2UE", "Close", "Close"); })
					.IsEnabled_Lambda([this] { return !IsDownloading() || ActiveDownload->Job->CanCancel(); })
					.OnClicked_Lambda([this]
					{
						if (IsDownloading())ActiveDownload->Job->Cancel();
						else FSlateApplication::Get().FindWidgetWindow(SharedThis(this))->RequestDestroyWindow();
						return FReply::Handled();
					})
				]
			]
		]
	];
	if (Selected) TileView->SetSelection(Selected);
}
// clang-format on

bool SRELibraryInstaller::IsDownloading() const
{
	return ActiveDownload && ActiveDownload->Job->bBusy;
}

bool SRELibraryInstaller::CanRefreshAll() const
{
	if (IsDownloading())
	{
		return false;
	}
	return Cards.ContainsByPredicate([](const TSharedPtr<FCard>& Card) { return Card && !Card->Job->bBusy; });
}

FReply SRELibraryInstaller::RefreshAll()
{
	if (IsDownloading())
	{
		return FReply::Handled();
	}
	for (const TSharedPtr<FCard>& Card : Cards)
	{
		if (Card && !Card->Job->bBusy)
		{
			Card->Job->Start(Card->Info, false);
		}
	}
	return FReply::Handled();
}

FReply SRELibraryInstaller::PrimaryAction()
{
	if (Selected->Job->bInstalled && !Selected->Job->bUpdateAvailable)
	{
		Selected->Job->Start(Selected->Info, false);
	}
	else
	{
		ActiveDownload = Selected;
		Selected->bReported = false;
		Selected->Job->Start(Selected->Info, true);
	}
	return FReply::Handled();
}

// clang-format off
FLinearColor SRELibraryInstaller::CardStatusColor(const TSharedPtr<FCard>& Card)
{
	if (!Card.IsValid()) return FLinearColor(.6f, .6f, .6f);
	const FRELibraryDownload& Job = *Card->Job;
	if (Job.bBusy) return FLinearColor(.2f, .6f, 1);
	if (Job.bFailed) return FLinearColor(.9f, .25f, .2f);
	if (Job.bUpdateAvailable) return FLinearColor(.2f, .6f, 1);
	if (Job.bInstalled || Job.bSucceeded) return FLinearColor(.3f, .8f, .4f);
	return FLinearColor(.6f, .6f, .6f);
}

const FSlateBrush* SRELibraryInstaller::CardStatusIcon(const TSharedPtr<FCard>& Card)
{
	if (!Card.IsValid()) return FAppStyle::GetBrush(TEXT("Icons.Info"));
	const FRELibraryDownload& Job = *Card->Job;
	return FAppStyle::GetBrush(
	    Job.bUpdateAvailable ? TEXT("Icons.Download") : Job.bInstalled ? TEXT("Icons.Success") : TEXT("Icons.Info"));
}

TSharedRef<ITableRow> SRELibraryInstaller::MakeCard(TSharedPtr<FCard> Card, const TSharedRef<STableViewBase>& Owner)
{
	auto Row = SNew(STableRow<TSharedPtr<FCard>>, Owner).Style(FAppStyle::Get(),TEXT("ProjectBrowser.TableRow")).Padding(2);
	TWeakPtr<STableRow<TSharedPtr<FCard>>> WeakRow = Row;
	Row->SetContent(SNew(SBox).VAlign(VAlign_Top)
	[
		SNew(SBorder).Padding(FMargin(0, 0, 5, 5)).BorderImage(FAppStyle::GetBrush(TEXT("ProjectBrowser.ProjectTile.DropShadow")))
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SBorder).Padding(0).BorderImage(FAppStyle::GetBrush(TEXT("ProjectBrowser.ProjectTile.ThumbnailAreaBackground")))
						[
							SNew(SBox).WidthOverride(102).HeightOverride(102)
							[
								SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
								[
									SNew(SImage).Image(Card->Thumbnail.Get())
								]
							]
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox)
						.WidthOverride(52)
						.HeightOverride(52)
						.Visibility_Lambda([Card] { return Card->Job->bBusy && Card->Job->Total > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
						[
							SNew(SDownloadRing).Ratio_Lambda([Card] { return float(Card->Job->Received) / FMath::Max<int64>(1, Card->Job->Total); })
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SCircularThrobber).Visibility_Lambda([Card] { return Card->Job->bBusy && Card->Job->Total == 0 ? EVisibility::Visible : EVisibility::Collapsed; })
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).HeightOverride(37)
					[
						SNew(SBorder).Padding(3).BorderImage(FAppStyle::GetBrush(TEXT("ProjectBrowser.ProjectTile.NameAreaBackground")))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(FText::FromString(Card->Info.Name)).Font(FAppStyle::GetFontStyle(TEXT("ProjectBrowser.ProjectTile.Font"))).ColorAndOpacity(FAppStyle::Get().GetSlateColor(TEXT("Colors.Foreground"))).OverflowPolicy(ETextOverflowPolicy::Ellipsis).ToolTipText(FText::FromString(Card->Info.Name))
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(SBox).WidthOverride(12).HeightOverride(12)
									[
										SNew(SImage)
										.Image_Lambda([Card] { return CardStatusIcon(Card); })
										.ColorAndOpacity_Lambda([Card] { return CardStatusColor(Card); })
									]
								]
								+ SHorizontalBox::Slot().FillWidth(1).Padding(3, 0)
								[
									SNew(STextBlock).Font(FAppStyle::GetFontStyle(TEXT("SmallFont"))).ColorAndOpacity_Lambda([Card] { return CardStatusColor(Card); }).OverflowPolicy(ETextOverflowPolicy::Ellipsis).ToolTipText_Lambda([Card] { return FText::FromString(Card->Job->Status); }).Text_Lambda([Card] { return FText::FromString(Card->Job->Status); })
								]
							]
						]
					]
				]
			]
			+ SOverlay::Slot()
			[
				SNew(SImage).Visibility(EVisibility::HitTestInvisible).Image_Lambda([this,Card,WeakRow]
				{
					const auto Row = WeakRow.Pin();
					const bool bHovered = Row && Row->IsHovered();
					return FAppStyle::GetBrush(TileView->IsItemSelected(Card) ? (bHovered ? TEXT("ProjectBrowser.ProjectTile.SelectedHoverBorder") : TEXT("ProjectBrowser.ProjectTile.SelectedBorder")) : (bHovered ? TEXT("ProjectBrowser.ProjectTile.HoverBorder") : TEXT("NoBrush")));
				})
			]
		]
	]);
	return Row;
}
// clang-format on

void SRELibraryInstaller::Tick(const FGeometry&, double, float)
{
	for (const auto& Card : Cards)
	{
		Card->Job->Tick();
		if (Card->Job->bSucceeded && !Card->bReported)
		{
			Card->bReported = true;
			GEditor->GetEditorSubsystem<URE2UESubsystem>()->InvalidateLibrary(Card->Info.Id);
			Installed.ExecuteIfBound(Card->Job->InstalledPath);
		}
	}
	auto Window = FSlateApplication::Get().FindWidgetWindow(SharedThis(this));
	if (!bWindowHooked && Window)
	{
		Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride::CreateSPLambda(this,
		    [this](const TSharedRef<SWindow>& Closing)
		{
			if (IsDownloading())
			{
				bCloseRequested = true;
				ActiveDownload->Job->Cancel();
			}
			else
			{
				Closing->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());
				Closing->RequestDestroyWindow();
			}
		}));
		bWindowHooked = true;
	}
	if (bCloseRequested && !IsDownloading() && Window)
	{
		Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());
		Window->RequestDestroyWindow();
	}
}

SRELibraryInstaller::~SRELibraryInstaller()
{
	for (const auto& Card : Cards)
	{
		Card->Job->Cancel();
	}
}
