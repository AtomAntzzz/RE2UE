#include "SREAssetBrowser.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "Operations/RELocomotionPreparation.h"
#include "PropertyCustomizationHelpers.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

// clang-format off
bool SREAssetBrowser::ShowImportOptions(FREOperationRequest& Request)
{
	bool bMesh = false, bAnimation = false, bChain = false, bMotionFsm = false, bPlayerBank = false;
	for (const FString& Key : Request.AssetKeys)
	{
		const auto Entry = Library->ByKey.FindRef(Key);
		if (!Entry)
		{
			continue;
		}
		const FString& Type = Entry->Type;
		bMesh |= Type == TEXT("mesh");
		bAnimation |= Type == TEXT("mot") || Type == TEXT("motlist") || Type == TEXT("motbank");
		bChain |= Type == TEXT("chain") || Type == TEXT("chain2");
		bMotionFsm |= Type == TEXT("motfsm2") && RE2UE::IsCh00Locomotion(Entry->Path);
		bPlayerBank |= Type == TEXT("motbank") && RE2UE::IsPlayerLocomotionBank(Entry->Path);
	}

	auto Rows = SNew(SVerticalBox);
	auto AddRow = [&Rows](FText Label, FText Help, TSharedRef<SWidget> Value)
	{
		Rows->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(8, 6).ToolTipText(Help)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[SNew(SBox).WidthOverride(170)[SNew(STextBlock).Text(Label)]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Value]
			]
		];
	};
	const auto FirstEntry = Library->ByKey.FindRef(Request.AssetKeys[0]);
	const FText Selection = Request.AssetKeys.Num() == 1 && FirstEntry
	    ? FText::FromString(FirstEntry->Path)
	    : FText::Format(NSLOCTEXT("RE2UE", "ImportSelectedCount", "{0} selected assets"), FText::AsNumber(Request.AssetKeys.Num()));
	AddRow(NSLOCTEXT("RE2UE", "ImportSourceLabel", "Source"), FText::GetEmpty(), SNew(STextBlock).AutoWrapText(true).Text(Selection));
	AddRow(NSLOCTEXT("RE2UE", "ImportDestination", "Destination"), FText::GetEmpty(),
	    SNew(STextBlock).AutoWrapText(true).Text(FText::FromString(Request.Mode == EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot)));
	AddRow(NSLOCTEXT("RE2UE", "OverrideReplaceMatchingAssets", "Replace Existing Assets"),
	    NSLOCTEXT("RE2UE", "ReplaceMainAssetsAndDependenciesKeepExistingAssetsWhen", "Update matching Unreal assets and their dependencies during import. Turn this off to keep existing assets."),
	    SNew(SCheckBox).IsChecked(Request.bReplaceExisting ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
	        .OnCheckStateChanged_Lambda([&Request](ECheckBoxState State) { Request.bReplaceExisting = State == ECheckBoxState::Checked; }));

	auto AddPicker = [&](FText Label, FText Help, UClass* Class, FString& Path)
	{
		AddRow(Label, Help, SNew(SObjectPropertyEntryBox).AllowedClass(Class)
		    .ObjectPath_Lambda([&Path] { return Path; })
		    .OnObjectChanged_Lambda([&Path](const FAssetData& Asset) { Path = Asset.IsValid() ? Asset.GetSoftObjectPath().ToString() : FString(); }));
	};
	if (bMesh)
	{
		AddPicker(NSLOCTEXT("RE2UE", "MeshSkeletonLabel", "Mesh Skeleton (optional)"),
		    NSLOCTEXT("RE2UE", "MeshSkeletonHint", "Choose a Skeleton with matching bone names and parents, or clear the selection to generate one."),
		    USkeleton::StaticClass(), Request.MeshSkeleton);
	}
	if (bAnimation)
	{
		AddPicker(NSLOCTEXT("RE2UE", "AnimationSkeletonLabel", "Animation Skeleton"),
		    NSLOCTEXT("RE2UE", "AnimPickerHelp", "Target for playable clips. Leave empty for motion reference data. A selected locomotion mesh supplies its Skeleton."),
		    USkeleton::StaticClass(), Request.AnimationSkeleton);
	}
	if (bMotionFsm || bPlayerBank)
	{
		AddRow(bMotionFsm ? NSLOCTEXT("RE2UE", "LocomotionMeshRequired", "Locomotion Mesh (required)") : NSLOCTEXT("RE2UE", "LocomotionTargetMesh", "Locomotion Skeletal Mesh"),
		    NSLOCTEXT("RE2UE", "LocomotionPickerHelp", "Target character for the playable locomotion setup."),
		    SNew(SObjectPropertyEntryBox).AllowedClass(USkeletalMesh::StaticClass())
		        .ObjectPath_Lambda([&Request] { return Request.LocomotionTargetMesh; })
		        .OnObjectChanged_Lambda([&Request](const FAssetData& Asset)
		        {
			        Request.LocomotionTargetMesh = Asset.IsValid() ? Asset.GetSoftObjectPath().ToString() : FString();
			        if (const auto* Mesh = Cast<USkeletalMesh>(Asset.GetAsset()))
			        {
				        Request.AnimationSkeleton = Mesh->GetSkeleton() ? Mesh->GetSkeleton()->GetPathName() : FString();
			        }
		        }));
	}
	if (bChain)
	{
		AddPicker(NSLOCTEXT("RE2UE", "ChainPickerLabel", "Physics Mesh (required)"),
		    NSLOCTEXT("RE2UE", "ChainPickerHelp", "Required target for the Physics Asset and Post Process Animation Blueprint."),
		    USkeletalMesh::StaticClass(), Request.ChainTargetMesh);
	}

	auto Window = SNew(SWindow).Title(NSLOCTEXT("RE2UE", "ImportOptionsHeading", "Import Options"))
	    .SizingRule(ESizingRule::Autosized).SupportsMinimize(false).SupportsMaximize(false);
	bool bConfirmed = false;
	auto Close = [WeakWindow = TWeakPtr<SWindow>(Window)]
	{
		WeakWindow.Pin()->RequestDestroyWindow();
		return FReply::Handled();
	};
	Rows->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 12, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
		[SNew(SButton).Tag("RE2UE.ConfirmImport").ButtonStyle(FAppStyle::Get(), "PrimaryButton").Text(NSLOCTEXT("RE2UE", "Import", "Import"))
		    .IsEnabled_Lambda([&Request, bChain, bMotionFsm] { return (!bChain || !Request.ChainTargetMesh.IsEmpty()) && (!bMotionFsm || !Request.LocomotionTargetMesh.IsEmpty()); })
		    .OnClicked_Lambda([&bConfirmed, Close] { bConfirmed = true; return Close(); })]
		+ SHorizontalBox::Slot().AutoWidth()
		[SNew(SButton).Text(NSLOCTEXT("RE2UE", "Cancel", "Cancel")).OnClicked_Lambda(Close)]
	];
	Window->SetContent(SNew(SBox).WidthOverride(570).Padding(12)[Rows]);
	FSlateApplication::Get().AddModalWindow(Window, SharedThis(this));
	return bConfirmed;
}
// clang-format on
