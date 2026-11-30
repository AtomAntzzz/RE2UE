#include "SREImportOptionsWindow.h"
#include "Async/Async.h"
#include "Library/REAssetLibrary.h"
#include "REImportDialogModel.h"
#include "REImportOptionLabels.h"
#include "REModelImportSelectors.h"
#include "SREMotionClipPicker.h"
#include "SRESceneChainPicker.h"
#include "Framework/Application/SlateApplication.h"
#include "Import/REMeshBuilder.h"
#include "Operations/REGroomOwnerPreparation.h"
#include "Operations/RELocomotionPreparation.h"
#include "RE2UESubsystem.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "IDetailCustomization.h"
#include "IDetailPropertyRow.h"
#include "IDetailsView.h"
#include "PropertyEditorModule.h"
#include "PropertyCustomizationHelpers.h"
#include "Editor.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Widgets/Images/SImage.h"
#include "Styling/StyleColors.h"
#include "SPrimaryButton.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "RE2UE"

namespace
{
enum class EImportPage { Common, Mesh, Material, Texture, Animation, Locomotion, Chain, Scene, Groom };

FText PageTitle(EImportPage Page)
{
	switch (Page)
	{
	case EImportPage::Mesh: return LOCTEXT("PanelMesh", "Mesh");
	case EImportPage::Material: return LOCTEXT("PanelMaterial", "Material");
	case EImportPage::Texture: return LOCTEXT("PanelTexture", "Texture");
	case EImportPage::Animation: return LOCTEXT("PanelAnimation", "Animation");
	case EImportPage::Locomotion: return LOCTEXT("PanelFSM", "Motion State Machine");
	case EImportPage::Chain: return LOCTEXT("PanelPhysics", "Chain Physics");
	case EImportPage::Scene: return LOCTEXT("PanelScene", "Scene");
	case EImportPage::Groom: return LOCTEXT("PanelGroom", "Groom");
	default: return LOCTEXT("PanelGeneral", "General");
	}
}

EImportPage PageFor(const FString& Type)
{
	if (Type == TEXT("mesh") || Type == TEXT("stmesh")) return EImportPage::Mesh;
	if (Type == TEXT("mot") || Type == TEXT("motlist") || Type == TEXT("motbank")) return EImportPage::Animation;
	if (Type == TEXT("chain") || Type == TEXT("chain2")) return EImportPage::Chain;
	if (Type == TEXT("motfsm2") || Type == TEXT("fsmv2")) return EImportPage::Locomotion;
	if (Type == TEXT("scn") || Type == TEXT("pfb")) return EImportPage::Scene;
	if (Type == TEXT("strands")) return EImportPage::Groom;
	if (Type == TEXT("mdf2")) return EImportPage::Material;
	if (Type == TEXT("tex")) return EImportPage::Texture;
	return EImportPage::Common;
}

class FImportLayout : public IDetailCustomization
{
public:
	explicit FImportLayout(TFunction<void(IDetailLayoutBuilder&)> InBuild) : Build(MoveTemp(InBuild)) {}
	virtual void CustomizeDetails(IDetailLayoutBuilder& Layout) override { Build(Layout); }
private:
	TFunction<void(IDetailLayoutBuilder&)> Build;
};

struct FMeshPreview
{
	FString Path, Error;
	FREMesh Mesh;
};

class SREImportPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SREImportPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, const FREOperationRequest& Initial, TSharedRef<FREAssetLibrary> InLibrary, const FRESourceBinding& InBinding, TSharedRef<SWindow> Window);
	const FREOperationRequest& GetRequest() const { return Model->Request; }
	bool bConfirmed = false;

	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override
	{
		if (Event.GetKey() == EKeys::Escape)
		{
			Owner.Pin()->RequestDestroyWindow();
			return FReply::Handled();
		}
		if (Event.GetKey() == EKeys::Enter && !Event.IsRepeat()) return Confirm();
		return SCompoundWidget::OnKeyDown(Geometry, Event);
	}
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual void Tick(const FGeometry& Geometry, double Time, float Delta) override;

	void CancelPending()
	{
		if (StopReading) StopReading->Store(true);
		if (SceneNodes) SceneNodes->CancelPending();
		if (ChainGroups) ChainGroups->CancelPending();
	}

private:
	void BuildDetails(IDetailLayoutBuilder& Layout);
	void LoadOrSavePreferences(bool bSave);
	void StartMeshPreview();
	void UpdateSkeletonCheck();
	void UpdateGroomTargetCheck();
	void UpdateBodyLayout();
	void RefreshValidation();
	FReply Confirm();
	TMap<EImportPage, FText> PageProblems;
	FText ValidationSummary;
	TSharedPtr<SComboButton> DestinationButton;
	TSharedPtr<SBox> BodyBox;
	TSharedPtr<SWidget> MaterialSlots;
	bool bShowingClips = false;
	bool bNeedsRefresh = false;
	// IDetailsView::RequestForceRefresh schedules on GEditor->GetTimerManager(), which does not tick inside a modal Slate loop.
	void ScheduleRefresh() { bNeedsRefresh = true; }
	FText ImportTypeHeading() const;
	bool BankSetup() const { return bPlayerBank && Model->Request.AnimationOptions.MotbankImportMode == EREMotbankImportMode::LocomotionSetup; }
	bool NeedsLocomotion() const { return BankSetup() || (bCh00 && Model->Request.LocomotionOptions.bGenerateLocomotionSetup); }
	FString& Target() { return Model->Request.Mode == EREImportMode::Flat ? Model->Request.FlatTarget : Model->Request.ImportRoot; }
	TSharedRef<SWidget> FolderPicker();

	TStrongObjectPtr<UREImportDialogModel> Model;
	FREOperationRequest InitialRequest;
	TSharedPtr<FREAssetLibrary> Library;
	FRESourceBinding Binding;
	TWeakPtr<SWindow> Owner;
	TSharedPtr<IDetailsView> Details;
	TSharedPtr<SREMotionClipPicker> Clips;
	TSharedPtr<SRESceneChainPicker> SceneNodes, ChainGroups;
	TMap<EImportPage, TArray<FString>> Groups;
	EImportPage Current = EImportPage::Common;
	bool bMixed = false, bCh00 = false, bPlayerBank = false, bOtherAnimation = false, bSingleMot = false;
	int32 CachedChecked = 0, MappedEntries = 0;
	TArray<FString> MeshKeys;
	TFuture<TArray<FMeshPreview>> MeshWork;
	TSharedPtr<TAtomic<bool>> StopReading;
	TArray<FMeshPreview> Previews;
	bool bMeshReady = false, bUnreadMesh = false, bSkinned = false, bStatic = false, bShadow = false, bHasOwnedGrooms = false;
	FText SkeletonStatus;
	bool bSkeletonConflict = false;
	bool bGroomTargetInvalid = false;
};

void SREImportPanel::LoadOrSavePreferences(bool bSave)
{
	auto& R = Model->Request;
	auto Transfer = [&](UScriptStruct* Type, void* Data)
	{
		const FString Section = TEXT("RE2UE.ImportOptions.") + Type->GetName();
		for (TFieldIterator<FProperty> It(Type); It; ++It)
		{
			if (!It->HasAnyPropertyFlags(CPF_Edit) || It->HasMetaData(TEXT("SkipImportPreference"))) continue;
			FString Value;
			if (bSave)
			{
				// Passing the same container exports zero and false values as explicit settings.
				It->ExportText_InContainer(0, Value, Data, Data, nullptr, PPF_None);
				GConfig->SetString(*Section, *It->GetName(), *Value, GEditorPerProjectIni);
			}
			else if (GConfig->GetString(*Section, *It->GetName(), Value, GEditorPerProjectIni) && !Value.IsEmpty())
			{
				It->ImportText_InContainer(*Value, Data, nullptr, PPF_None);
			}
		}
	};
	if (Groups.Contains(EImportPage::Mesh)) Transfer(FREMeshImportSettings::StaticStruct(), &R.MeshOptions);
	if (Groups.Contains(EImportPage::Material)) Transfer(FREMaterialImportSettings::StaticStruct(), &R.MaterialOptions);
	if (Groups.Contains(EImportPage::Texture)) Transfer(FRETextureImportSettings::StaticStruct(), &R.TextureOptions);
	if (Groups.Contains(EImportPage::Animation)) Transfer(FREAnimationImportSettings::StaticStruct(), &R.AnimationOptions);
	if (bCh00 || bPlayerBank) Transfer(FRELocomotionImportSettings::StaticStruct(), &R.LocomotionOptions);
	if (Groups.Contains(EImportPage::Scene)) Transfer(FRESceneImportSettings::StaticStruct(), &R.SceneOptions);
	if (Groups.Contains(EImportPage::Chain)) Transfer(FREChainImportSettings::StaticStruct(), &R.ChainOptions);
	if (Groups.Contains(EImportPage::Groom)) Transfer(FREGroomImportSettings::StaticStruct(), &R.GroomOptions);
	bool bKeep = R.DependencyOverwritePolicy == EREDependencyOverwritePolicy::KeepExisting;
	if (bSave)
	{
		GConfig->SetBool(TEXT("RE2UE.ImportOptions"), TEXT("KeepDependencies"), bKeep, GEditorPerProjectIni);
		GConfig->Flush(false, GEditorPerProjectIni);
	}
	else if (GConfig->GetBool(TEXT("RE2UE.ImportOptions"), TEXT("KeepDependencies"), bKeep, GEditorPerProjectIni))
	{
		R.DependencyOverwritePolicy = bKeep ? EREDependencyOverwritePolicy::KeepExisting : EREDependencyOverwritePolicy::FollowMain;
	}
}

void SREImportPanel::StartMeshPreview()
{
	if (MeshWork.IsValid() || bMeshReady || MeshKeys.IsEmpty()) return;
	StopReading = MakeShared<TAtomic<bool>>(false);
	MeshWork = Async(EAsyncExecution::ThreadPool, [Lib = Library, Keys = MeshKeys, Source = Binding, Stop = StopReading]
	{
		TArray<FMeshPreview> Results;
		for (const auto& Key : Keys)
		{
			if (Stop->Load()) break;
			const auto& Entry = *Lib->ByKey.FindChecked(Key);
			auto& P = Results.AddDefaulted_GetRef();
			P.Path = Entry.Path;
			FString File;
			if (Lib->SourcePath(Entry, Source.Root, Source.Platform, File, P.Error))
			{
				RE2UE::ReadMeshSkeletonPreview(File, P.Mesh, P.Error);
			}
		}
		return Results;
	});
}

void SREImportPanel::UpdateSkeletonCheck()
{
	SkeletonStatus = FText::GetEmpty();
	bSkeletonConflict = false;
	const auto& R = Model->Request;
	if (R.MeshSkeleton.IsEmpty() || R.MeshOptions.bImportAsStaticMesh) return;
	StartMeshPreview();
	if (!bMeshReady)
	{
		SkeletonStatus = LOCTEXT("ReadMeshBones", "Checking source skeletons…");
		return;
	}
	auto* Skeleton = LoadObject<USkeleton>(nullptr, *R.MeshSkeleton);
	if (!Skeleton)
	{
		bSkeletonConflict = true;
		SkeletonStatus = LOCTEXT("MeshSkeletonMissing", "Could not load the selected Skeleton.");
		return;
	}
	int32 Checked = 0;
	for (const auto& P : Previews)
	{
		FString Error = P.Error;
		if (!Error.IsEmpty() || (!P.Mesh.Bones.IsEmpty() && !RE2UE::CheckMeshSkeleton(P.Mesh, *Skeleton, Error)))
		{
			bSkeletonConflict = true;
			SkeletonStatus = FText::Format(LOCTEXT("SkeletonPreviewConflict", "{0} — {1}"), FText::FromString(P.Path), FText::FromString(Error));
			return;
		}
		Checked += !P.Mesh.Bones.IsEmpty();
	}
	SkeletonStatus = FText::Format(LOCTEXT("SkeletonPreviewMatches", "Matching bone hierarchy on {0} skeletal meshes."), Checked);
}

void SREImportPanel::UpdateGroomTargetCheck()
{
	const auto& Path = Model->Request.GroomTargetMesh;
	bGroomTargetInvalid = Groups.Contains(EImportPage::Groom) && !Path.IsEmpty() && !LoadObject<USkeletalMesh>(nullptr, *Path);
}

void SREImportPanel::Tick(const FGeometry& Geometry, double Time, float Delta)
{
	SCompoundWidget::Tick(Geometry, Time, Delta);
	if (MeshWork.IsValid() && MeshWork.IsReady())
	{
		Previews = MeshWork.Get();
		MeshWork = {};
		bMeshReady = true;
		for (const auto& P : Previews)
		{
			bUnreadMesh |= !P.Error.IsEmpty();
			bSkinned |= !P.Mesh.Bones.IsEmpty();
			bStatic |= P.Error.IsEmpty() && P.Mesh.Bones.IsEmpty();
			bShadow |= P.Mesh.bHasDedicatedShadow;
		}
		UpdateSkeletonCheck();
		bNeedsRefresh |= Current == EImportPage::Mesh;
	}
	if (bNeedsRefresh)
	{
		bNeedsRefresh = false;
		Details->ForceRefresh();
	}
	RefreshValidation();
}

TSharedRef<SWidget> SREImportPanel::FolderPicker()
{
	const auto Choice = MakeShared<FString>(Target().IsEmpty() ? Model->Request.ImportRoot : Target());
	FPathPickerConfig Config;
	Config.DefaultPath = *Choice;
	Config.bAllowReadOnlyFolders = false;
	Config.bAddDefaultPath = true;
	Config.OnPathSelected = FOnPathSelected::CreateLambda([Choice](const FString& Path) { *Choice = Path; });
	return SNew(SBox).WidthOverride(420).HeightOverride(340)
		[SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1)
			[FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser").Get().CreatePathPicker(Config)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(6)
			[SNew(SButton).Tag("RE2UE.UseImportFolder").Text(LOCTEXT("UseImportFolder", "Use This Folder"))
				.IsEnabled_Lambda([Choice] { return !Choice->IsEmpty(); })
				.OnClicked_Lambda([Weak = TWeakPtr<SREImportPanel>(SharedThis(this)), Choice]
				{
					if (const auto Panel = Weak.Pin())
					{
						Panel->Target() = *Choice;
						if (Panel->DestinationButton) Panel->DestinationButton->SetIsOpen(false);
					}
					return FReply::Handled();
				})]];
}

void SREImportPanel::UpdateBodyLayout()
{
	const bool bWantClips = Current == EImportPage::Animation && Clips && !bSingleMot && (!BankSetup() || bOtherAnimation);
	if (bWantClips == bShowingClips) return;
	bShowingClips = bWantClips;
	if (!bShowingClips)
	{
		BodyBox->SetContent(Details.ToSharedRef());
		return;
	}
	BodyBox->SetContent(
		SNew(SSplitter).Tag("RE2UE.MotionClipSplitter").Orientation(Orient_Vertical).PhysicalSplitterHandleSize(4.f)
		+ SSplitter::Slot().Value(0.58f).MinSize(120.f)[Details.ToSharedRef()]
		+ SSplitter::Slot().Value(0.42f).MinSize(120.f)[SNew(SBox).Padding(8, 2)[Clips.ToSharedRef()]]);
}

void SREImportPanel::RefreshValidation()
{
	const auto& R = Model->Request;
	PageProblems.Reset();
	TArray<FText> Messages;
	auto Add = [&](EImportPage Page, const FText& Message)
	{
		if (Message.IsEmpty()) return;
		FText& Problem = PageProblems.FindOrAdd(Page);
		Problem = Problem.IsEmpty() ? Message : FText::Join(FText::FromString(TEXT("\n")), Problem, Message);
		if (!Messages.ContainsByPredicate([&](const FText& Other){ return Other.EqualTo(Message); })) Messages.Add(Message);
	};
	const FString& Path = R.Mode == EREImportMode::Flat ? R.FlatTarget : R.ImportRoot;
	if (R.Mode == EREImportMode::Flat && Path.IsEmpty())
		Add(EImportPage::Common, LOCTEXT("SelectFlatFolder", "Choose the folder for this flat import."));
	else if (!(Path == TEXT("/Game") || (Path.StartsWith(TEXT("/Game/")) && FPackageName::IsValidLongPackageName(Path))))
		Add(EImportPage::Common, LOCTEXT("ChooseGameFolder", "Choose a destination under /Game."));
	if (MeshKeys.Num() == 1 && !bMeshReady)
		Add(EImportPage::Mesh, LOCTEXT("ReadingMeshOptions", "Reading mesh options…"));
	else if (!R.MeshOptions.bImportAsStaticMesh && !R.MeshSkeleton.IsEmpty() && (!bMeshReady || bSkeletonConflict)) Add(EImportPage::Mesh, SkeletonStatus);
	if (ChainGroups)
	{
		if (R.ChainTargetMesh.IsEmpty()) Add(EImportPage::Chain, LOCTEXT("ChainMeshRequired", "Choose a Skeletal Mesh on the Chain Physics page."));
		if (R.ChainOptions.bGeneratePostProcessAnimBP && R.ChainOptions.SimulationSpace == EREChainSimulationSpace::BaseBoneSpace && R.ChainOptions.BaseBone.IsNone())
			Add(EImportPage::Chain, LOCTEXT("ChainBaseBoneRequired", "Choose a base bone for base-bone simulation."));
		Add(EImportPage::Chain, ChainGroups->GetValidationError());
	}
	if (NeedsLocomotion())
	{
		auto AddMovementIssue = [&](const FText& Message)
		{
			if (BankSetup()) Add(EImportPage::Animation, Message);
			if (bCh00 && R.LocomotionOptions.bGenerateLocomotionSetup) Add(EImportPage::Locomotion, Message);
		};
		if (R.LocomotionTargetMesh.IsEmpty()) AddMovementIssue(LOCTEXT("LocomotionMeshNeeded", "Choose a locomotion Skeletal Mesh."));
		const auto& L = R.LocomotionOptions;
		if (!(0 < L.WalkSpeed && L.WalkSpeed < L.RunSpeed && L.RunSpeed < L.DashSpeed)) AddMovementIssue(LOCTEXT("MoveSpeedOrder", "Speeds must increase from walk to run to dash."));
	}
	if (SceneNodes)
	{
		if (R.SceneOptions.bImportMeshes && !R.SceneOptions.IsValidAssetsSubfolder())
			Add(EImportPage::Scene, LOCTEXT("InvalidSceneFolder", "Choose a valid relative folder for scene dependencies."));
		Add(EImportPage::Scene, SceneNodes->GetValidationError());
	}
	if (Clips)
	{
		Add(EImportPage::Animation, Clips->GetValidationError());
		if (Clips->HasSelectedPlayableClips() && R.AnimationSkeleton.IsEmpty())
			Add(EImportPage::Animation, LOCTEXT("MotionSkeletonNeeded", "Choose an Animation Skeleton for the selected playable clips."));
	}
	if (bGroomTargetInvalid)
	{
		Add(EImportPage::Groom, LOCTEXT("GroomTargetMeshMissing", "Could not load the selected Skeletal Mesh."));
	}
	ValidationSummary = FText::Join(FText::FromString(TEXT("\n")), Messages);
}

FReply SREImportPanel::Confirm()
{
	RefreshValidation();
	if (PageProblems.IsEmpty())
	{
		LoadOrSavePreferences(true);
		bConfirmed = true;
		Owner.Pin()->RequestDestroyWindow();
	}
	return FReply::Handled();
}

FText SREImportPanel::ImportTypeHeading() const
{
	if (bMixed) return LOCTEXT("ImportHeadingBatch", "Batch Import");
	switch (Current)
	{
	case EImportPage::Mesh:
		if (Model->Request.MeshOptions.bImportAsStaticMesh || (bMeshReady && !bUnreadMesh && !bSkinned))
			return LOCTEXT("ImportHeadingStaticMesh", "Import Static Mesh");
		if (bSkinned) return LOCTEXT("ImportHeadingSkeletalMesh", "Import Skeletal Mesh");
		return LOCTEXT("ImportHeadingMesh", "Import Mesh");
	case EImportPage::Material: return LOCTEXT("ImportHeadingMaterial", "Import Material");
	case EImportPage::Texture: return LOCTEXT("ImportHeadingTexture", "Import Texture");
	case EImportPage::Animation: return LOCTEXT("ImportHeadingAnimation", "Import Animation");
	case EImportPage::Locomotion: return LOCTEXT("ImportHeadingLocomotion", "Import Motion State Machine");
	case EImportPage::Chain: return LOCTEXT("ImportHeadingChain", "Import Chain Physics");
	case EImportPage::Scene: return LOCTEXT("ImportHeadingScene", "Import Scene");
	case EImportPage::Groom: return LOCTEXT("ImportHeadingGroom", "Import Groom");
	default: return LOCTEXT("ImportHeadingDefault", "Import");
	}
}

void SREImportPanel::BuildDetails(IDetailLayoutBuilder& Layout)
{
	auto& R = Model->Request;
	const auto Root = Layout.GetProperty(GET_MEMBER_NAME_CHECKED(UREImportDialogModel, Request), UREImportDialogModel::StaticClass());
	Layout.HideProperty(Root);
	auto Category = [&](FName Name) -> IDetailCategoryBuilder&
	{
		const FText Label = Name == TEXT("Placement") ? LOCTEXT("CategoryPlacement", "Placement") :
		    Name == TEXT("Mode") ? LOCTEXT("CategoryMotionBank", "Motion Bank") : RE2UE::ImportOptionLabel(Name);
		return Layout.EditCategory(Name, Label);
	};
	auto Field = [&](FName Cat, FName Name) -> IDetailPropertyRow&
	{
		auto Handle = Root->GetChildHandle(Name).ToSharedRef();
		auto& Row = Category(Cat).AddProperty(Handle).DisplayName(RE2UE::ImportOptionLabel(Name));
		const FText Tip = RE2UE::ImportOptionTooltip(Name);
		if (!Tip.IsEmpty()) Row.ToolTip(Tip);
		return Row;
	};
	auto Custom = [&](FName Cat, FText Label, TSharedRef<SWidget> Widget, FText Tooltip = FText::GetEmpty())
	{
		if (!Tooltip.IsEmpty()) Widget->SetToolTipText(Tooltip);
		Category(Cat).AddCustomRow(Label).NameContent()[SNew(STextBlock).Font(Layout.GetDetailFont()).Text(Label).ToolTipText(Tooltip)]
			.ValueContent().MinDesiredWidth(125.f).MaxDesiredWidth(400.f)[Widget];
	};
	auto Picker = [&](FName Cat, FText Label, UClass* Class, FString& Path, FText Tooltip = FText::GetEmpty(), FName WidgetTag = NAME_None)
	{
		Category(Cat).AddCustomRow(Label).NameContent()[SNew(STextBlock).Font(Layout.GetDetailFont()).Text(Label).ToolTipText(Tooltip)]
		    .ValueContent().HAlign(HAlign_Fill).MinDesiredWidth(180).MaxDesiredWidth(TOptional<float>())
		    [SNew(SObjectPropertyEntryBox).Tag(WidgetTag).ToolTipText(Tooltip).AllowedClass(Class)
		        .ThumbnailPool(Layout.GetThumbnailPool()).DisplayThumbnail(true)
		        .ObjectPath_Lambda([&Path]{ return Path; })
		        .OnObjectChanged_Lambda([this, &Path](const FAssetData& Asset)
		        {
			        Path = Asset.IsValid() ? Asset.GetSoftObjectPath().ToString() : FString();
			        if (Clips && &Path == &Model->Request.AnimationSkeleton) Clips->SetTargetSkeleton(Cast<USkeleton>(Asset.GetAsset()));
			        if (&Path == &Model->Request.MeshSkeleton)
			        {
				        UpdateSkeletonCheck();
				        ScheduleRefresh();
			        }
			        if (&Path == &Model->Request.GroomTargetMesh)
			        {
				        UpdateGroomTargetCheck();
			        }
		        })];
	};
	const bool bCanBeSkeletal = !MeshKeys.IsEmpty() && (!bMeshReady || bSkinned || bUnreadMesh);
	const bool bPageUsesLocomotion = (Current == EImportPage::Animation && BankSetup()) ||
	    (Current == EImportPage::Locomotion && bCh00 && R.LocomotionOptions.bGenerateLocomotionSetup);
	auto AddSettings = [&](FName StructField)
	{
		auto Parent = Root->GetChildHandle(StructField).ToSharedRef();
		uint32 Count = 0;
		Parent->GetNumChildren(Count);
		for (uint32 I = 0; I < Count; ++I)
		{
			const auto Handle = Parent->GetChildHandle(I).ToSharedRef();
			const FProperty* P = Handle->GetProperty();
			if (!P->HasAnyPropertyFlags(CPF_Edit)) continue;
			const FName Name = P->GetFName();
			if (Name == TEXT("MotbankImportMode") && !bPlayerBank) continue;
			if ((Name == TEXT("FrameRangeMode") || Name == TEXT("FrameImportRange")) && !bSingleMot) continue;
			if (StructField == TEXT("LocomotionOptions"))
			{
				if (Name == TEXT("bGenerateLocomotionSetup") && Current == EImportPage::Animation) continue;
				if (Name != TEXT("bGenerateLocomotionSetup") && !bPageUsesLocomotion) continue;
			}
			if (Name == TEXT("bImportAsStaticMesh")) continue;
			if ((Name == TEXT("bImportOwnedChainPhysics") || Name == TEXT("bApplyDefaultPartVisibility")) &&
			    (!bCanBeSkeletal || R.MeshOptions.bImportAsStaticMesh)) continue;
			if (Name == TEXT("bImportOwnedGrooms") && (!bHasOwnedGrooms || !bCanBeSkeletal || R.MeshOptions.bImportAsStaticMesh)) continue;
			if ((Name == TEXT("bGenerateLightmapUVs") || Name == TEXT("bAutoComputeLODScreenSize")) &&
			    bMeshReady && !bUnreadMesh && !bStatic && !R.MeshOptions.bImportAsStaticMesh) continue;
			if (Name == TEXT("bImportShadowMesh") && bMeshReady && !bUnreadMesh && !bShadow) continue;
			FName Cat(*P->GetMetaData(TEXT("Category")));
			if (StructField == TEXT("MeshOptions") && Name == TEXT("bReuseExistingMaterialsOnly")) continue;
			if (StructField == TEXT("MeshOptions") && Name == TEXT("bImportMaterials"))
			{
				Custom(Cat, LOCTEXT("MeshMaterialMode", "Material Mode"),
				    RE2UE::MakeMeshMaterialModePicker(Model.Get(), FSimpleDelegate::CreateSP(this, &SREImportPanel::ScheduleRefresh)),
				    RE2UE::ImportOptionTooltip(Name));
				continue;
			}
			if (Name == TEXT("ExcludedSlots"))
			{
				if (MaterialSlots)
				{
					Custom(Cat, LOCTEXT("PanelMaterialRecords", "Material Records"), MaterialSlots.ToSharedRef(), RE2UE::ImportOptionTooltip(Name));
				}
				continue;
			}
			if (P->HasMetaData(TEXT("ImportCustomWidget")) && Name != TEXT("ExplicitMdfPath")) continue;
			if (Name == TEXT("ExplicitMdfPath"))
			{
				if (R.AssetKeys.Num() == 1 && R.MeshOptions.bImportMaterials)
				{
					Custom(Cat, RE2UE::ImportOptionLabel(Name),
					    RE2UE::MakeMdfPicker(Library.ToSharedRef(), *Library->ByKey.FindChecked(R.AssetKeys[0]), Binding, Handle),
					    RE2UE::ImportOptionTooltip(Name));
				}
				continue;
			}
			if (StructField == TEXT("AnimationOptions") && BankSetup() && !bOtherAnimation && Name != TEXT("MotbankImportMode")) continue;
			auto& Row = Category(Cat).AddProperty(Handle, P->HasAnyPropertyFlags(CPF_AdvancedDisplay) ? EPropertyLocation::Advanced : EPropertyLocation::Default)
				.DisplayName(RE2UE::ImportOptionLabel(Name));
			const FText Tip = RE2UE::ImportOptionTooltip(Name);
			if (!Tip.IsEmpty()) Row.ToolTip(Tip);
		}
	};
	switch (Current)
	{
	case EImportPage::Mesh:
		if (MeshKeys.Num() == 1 && !bMeshReady)
		{
			Category(TEXT("Mesh")).AddCustomRow(LOCTEXT("PanelMesh", "Mesh")).WholeRowContent()
			    [SNew(STextBlock).Tag("RE2UE.ReadingMesh").Text(LOCTEXT("ReadingMeshOptions", "Reading mesh options…"))];
			break;
		}
		if (bUnreadMesh)
		{
			Category(TEXT("Mesh")).AddCustomRow(LOCTEXT("PanelMesh", "Mesh")).WholeRowContent()
			    [SNew(STextBlock).AutoWrapText(true).Text(LOCTEXT("UnreadMeshOptions", "Could not read all source meshes. All potentially applicable options are shown."))];
		}
		if (bCanBeSkeletal)
		{
			const FText SkeletalTooltip = LOCTEXT("MeshSkeletalMeshTooltip", "Whether to import the incoming mesh as a skeletal mesh. Uncheck to import as a static mesh.");
			Custom(TEXT("Mesh"), LOCTEXT("MeshSkeletalMesh", "Skeletal Mesh"),
			    SNew(SCheckBox).Tag("RE2UE.MeshSkeletalToggle").ToolTipText(SkeletalTooltip)
			        .IsChecked_Lambda([this]{ return Model->Request.MeshOptions.bImportAsStaticMesh ? ECheckBoxState::Unchecked : ECheckBoxState::Checked; })
			        .OnCheckStateChanged_Lambda([this](ECheckBoxState State)
			        {
				        Model->Request.MeshOptions.bImportAsStaticMesh = State != ECheckBoxState::Checked;
				        UpdateSkeletonCheck();
				        ScheduleRefresh();
			        }),
			    SkeletalTooltip);
		}
		if ((bCanBeSkeletal || !R.MeshSkeleton.IsEmpty()) && !R.MeshOptions.bImportAsStaticMesh)
		{
			const FText SkeletonTooltip = LOCTEXT("MeshSkeletonTooltip", "Skeleton to use for imported asset. Leaving this as None creates a new skeleton.");
			Picker(TEXT("Mesh"), RE2UE::ImportOptionLabel(TEXT("Skeleton")), USkeleton::StaticClass(), R.MeshSkeleton, SkeletonTooltip, TEXT("RE2UE.MeshSkeletonPicker"));
			if (!R.MeshSkeleton.IsEmpty())
			{
				Category(TEXT("Mesh")).AddCustomRow(LOCTEXT("PanelCompatibility", "Compatibility"))
				    .WholeRowContent()[SNew(STextBlock).AutoWrapText(true)
				        .ColorAndOpacity_Lambda([this]{ return bSkeletonConflict ? FStyleColors::Warning : FSlateColor::UseForeground(); })
				        .Text_Lambda([this]{ return SkeletonStatus; })];
			}
		}
		AddSettings(TEXT("MeshOptions"));
		break;
	case EImportPage::Material: AddSettings(TEXT("MaterialOptions")); break;
	case EImportPage::Texture: AddSettings(TEXT("TextureOptions")); break;
	case EImportPage::Animation:
		if (!BankSetup() || bOtherAnimation)
		{
			Picker(TEXT("Animation"), LOCTEXT("AnimationSkeletonLabel", "Animation Skeleton"), USkeleton::StaticClass(), R.AnimationSkeleton,
			    RE2UE::ImportOptionTooltip(TEXT("AnimationSkeleton")));
		}
		AddSettings(TEXT("AnimationOptions"));
		if (!BankSetup()) break;
		// A supported player bank can produce the same setup as a character state machine.
		[[fallthrough]];
	case EImportPage::Locomotion:
		if (Current == EImportPage::Animation || bCh00)
		{
			AddSettings(TEXT("LocomotionOptions"));
			if (bPageUsesLocomotion)
				Picker(TEXT("Locomotion"), LOCTEXT("LocomotionTargetMesh", "Locomotion Skeletal Mesh"), USkeletalMesh::StaticClass(), R.LocomotionTargetMesh,
				    RE2UE::ImportOptionTooltip(TEXT("LocomotionTargetMesh")));
		}
		else
		{
			Category(TEXT("Locomotion")).AddCustomRow(LOCTEXT("PanelFSM", "Motion State Machine")).WholeRowContent()
			    [SNew(STextBlock).AutoWrapText(true).Text(LOCTEXT("FSMReferenceOnly", "Import the source state machine and its recorded references."))];
		}
		break;
	case EImportPage::Chain:
		Picker(TEXT("Target"), LOCTEXT("ChainPickerLabel", "Physics Mesh (required)"), USkeletalMesh::StaticClass(), R.ChainTargetMesh,
		    RE2UE::ImportOptionTooltip(TEXT("ChainTargetMesh")));
		AddSettings(TEXT("ChainOptions"));
		Category(TEXT("Chain Groups")).AddCustomRow(LOCTEXT("ChainGroupSelection", "Chain Groups")).WholeRowContent()[ChainGroups.ToSharedRef()];
		break;
	case EImportPage::Scene:
		AddSettings(TEXT("SceneOptions"));
		Category(TEXT("Scene Objects")).AddCustomRow(LOCTEXT("SceneObjectSelection", "Scene Objects")).WholeRowContent()[SceneNodes.ToSharedRef()];
		break;
	case EImportPage::Groom:
		Picker(TEXT("Target"), LOCTEXT("GroomTargetMeshLabel", "Target Skeletal Mesh"), USkeletalMesh::StaticClass(), R.GroomTargetMesh,
		    RE2UE::ImportOptionTooltip(TEXT("GroomTargetMesh")), TEXT("RE2UE.GroomTargetMeshPicker"));
		AddSettings(TEXT("GroomOptions"));
		break;
	default: break;
	}
	if (!bMixed || Current == EImportPage::Common)
	{
		const FComboBoxStyle& ComboStyle = FAppStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
		Field(TEXT("Destination"), TEXT("Mode"));
		Custom(TEXT("Destination"), LOCTEXT("ImportDestination", "Destination"),
		    SAssignNew(DestinationButton, SComboButton).Tag("RE2UE.Destination")
		        .ComboButtonStyle(&ComboStyle.ComboButtonStyle)
		        .ButtonStyle(&ComboStyle.ComboButtonStyle.ButtonStyle)
		        .ContentPadding(ComboStyle.ContentPadding)
		        .ForegroundColor(FSlateColor::UseStyle())
		        .OnGetMenuContent(this, &SREImportPanel::FolderPicker)
		        .ButtonContent()[SNew(STextBlock).Font(Layout.GetDetailFont()).Text_Lambda([this]{ return Target().IsEmpty() ? LOCTEXT("ChooseDestinationFolder", "Choose Folder…") : FText::FromString(Target()); })],
		    RE2UE::ImportOptionTooltip(TEXT("Destination")));
		Field(TEXT("Overwrite"), TEXT("bReplaceExisting"));
		Field(TEXT("Overwrite"), TEXT("DependencyOverwritePolicy"));
	}
	if (Current == EImportPage::Mesh || bPageUsesLocomotion)
	{
		Field(TEXT("Placement"), TEXT("bPlace"));
		if (R.bPlace) Field(TEXT("Placement"), TEXT("Placement"));
	}
	if (!bMixed || Current == EImportPage::Common)
	{
		const FText Summary = FText::Format(LOCTEXT("ImportCachedSummary", "{0}  ·  {1} of {2} entries have a cached check; {3} have import mappings."),
		    FText::FromString(Library->Game), CachedChecked, R.AssetKeys.Num(), MappedEntries);
		Category(TEXT("Source Info")).InitiallyCollapsed(true).AddCustomRow(LOCTEXT("ImportSourceLabel", "Source"))
		    .WholeRowContent()[SNew(STextBlock).AutoWrapText(true).Text(Summary)];
	}
}

// clang-format off
void SREImportPanel::Construct(const FArguments&, const FREOperationRequest& Initial, TSharedRef<FREAssetLibrary> InLibrary,
    const FRESourceBinding& InBinding, TSharedRef<SWindow> Window)
{
	InitialRequest = Initial;
	Library = InLibrary;
	Binding = InBinding;
	Owner = Window;
	Model.Reset(NewObject<UREImportDialogModel>());
	auto& R = Model->Request;
	R = Initial;
	TArray<FString> ClipKeys;
	auto* Subsystem = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	CachedChecked = Subsystem->GetCachedEntryCheckCount(R.BindingId, R.AssetKeys);
	for (const auto& Key : R.AssetKeys)
	{
		const auto& Entry = *Library->ByKey.FindChecked(Key);
		const EImportPage Page = PageFor(Entry.Type);
		Groups.FindOrAdd(Page).Add(Key);
		if (Entry.Type == TEXT("mesh"))
		{
			MeshKeys.Add(Key);
			bHasOwnedGrooms |= RE2UE::HasOwnedGrooms(Library->Game, Entry.Path);
		}
		bStatic |= Entry.Type == TEXT("stmesh");
		bCh00 |= Entry.Type == TEXT("motfsm2") && RE2UE::IsCh00Locomotion(Entry.Path);
		const bool bPlayer = Entry.Type == TEXT("motbank") && RE2UE::IsPlayerLocomotionBank(Entry.Path);
		bPlayerBank |= bPlayer;
		bOtherAnimation |= Page == EImportPage::Animation && !bPlayer;
		bSingleMot = R.AssetKeys.Num() == 1 && Entry.Type == TEXT("mot");
		if (Page == EImportPage::Animation) ClipKeys.Add(Key);
		MappedEntries += !Subsystem->GetMappings(Key).IsEmpty();
	}
	LoadOrSavePreferences(false);
	if (!bSingleMot) R.AnimationOptions.FrameRangeMode = EREFrameRangeMode::ExportedTime;
	if (!bPlayerBank || R.AnimationOptions.MotbankImportMode == EREMotbankImportMode::FromTargetMesh) R.AnimationOptions.MotbankImportMode = EREMotbankImportMode::AnimationClips;
	if (!ClipKeys.IsEmpty())
	{
		Clips = SNew(SREMotionClipPicker).Library(Library).Binding(Binding).AssetKeys(ClipKeys).Settings(&R.AnimationOptions);
		if (!R.AnimationSkeleton.IsEmpty()) Clips->SetTargetSkeleton(LoadObject<USkeleton>(nullptr, *R.AnimationSkeleton));
	}
	if (const auto* Keys = Groups.Find(EImportPage::Scene))
		SceneNodes = SNew(SRESceneChainPicker).Library(Library).Binding(Binding).AssetKeys(*Keys).SceneSettings(&R.SceneOptions);
	if (const auto* Keys = Groups.Find(EImportPage::Chain))
		ChainGroups = SNew(SRESceneChainPicker).Library(Library).Binding(Binding).AssetKeys(*Keys).ChainSettings(&R.ChainOptions).TargetMeshPath(&R.ChainTargetMesh);
	if (R.AssetKeys.Num() == 1 && Groups.Contains(EImportPage::Material))
	{
		FString Source, Error;
		if (Library->SourcePath(*Library->ByKey.FindChecked(R.AssetKeys[0]), Binding.Root, Binding.Platform, Source, Error))
		{
			MaterialSlots = RE2UE::MakeMaterialSlotPicker(Source, Model.Get());
		}
	}
	bMixed = Groups.Num() > 1;
	Current = bMixed ? EImportPage::Common : Groups.CreateConstIterator().Key();
	if (MeshKeys.Num() == 1) StartMeshPreview();
	UpdateSkeletonCheck();
	UpdateGroomTargetCheck();

	FDetailsViewArgs Args;
	Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	Args.bHideSelectionTip = true;
	Args.bShowOptions = false;
	Args.bAllowSearch = false;
	Details = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(Args);
	Details->RegisterInstancedCustomPropertyLayout(UREImportDialogModel::StaticClass(), FOnGetDetailCustomizationInstance::CreateSPLambda(this, [this]
	{
		return MakeShared<FImportLayout>([this](IDetailLayoutBuilder& Layout) { BuildDetails(Layout); });
	}));
	Details->SetObject(Model.Get());
	Details->OnFinishedChangingProperties().AddSPLambda(this, [this](const FPropertyChangedEvent& E)
	{
		const FName Name = E.GetPropertyName();
		if (Name == TEXT("MotbankImportMode") && Model->Request.AnimationOptions.MotbankImportMode == EREMotbankImportMode::FromTargetMesh)
			Model->Request.AnimationOptions.MotbankImportMode = EREMotbankImportMode::AnimationClips;
		if (Name == TEXT("bPlace") || Name == TEXT("MotbankImportMode") ||
		    Name == TEXT("bGenerateLocomotionSetup") || Name == TEXT("bImportMaterials"))
		{
			UpdateSkeletonCheck();
			UpdateBodyLayout();
			ScheduleRefresh();
		}
	});

	RefreshValidation();
	auto Tabs = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
	if (bMixed)
	{
		for (const auto Page : {EImportPage::Common, EImportPage::Mesh, EImportPage::Material, EImportPage::Texture,
		    EImportPage::Animation, EImportPage::Locomotion, EImportPage::Chain, EImportPage::Scene, EImportPage::Groom})
		{
			if (Page != EImportPage::Common && !Groups.Contains(Page)) continue;
			const auto Label = Page == EImportPage::Common ? PageTitle(Page) :
			    FText::Format(LOCTEXT("ImportTabCount", "{0} ({1})"), PageTitle(Page), Groups.FindChecked(Page).Num());
			Tabs->AddSlot()
			[SNew(SCheckBox).Tag(FName(*FString::Printf(TEXT("RE2UE.ImportPage.%d"), int32(Page))))
			    .Style(FAppStyle::Get(), "DetailsView.SectionButton")
			    .IsChecked_Lambda([this, Page]{ return Current == Page ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			    .OnCheckStateChanged_Lambda([this, Page](ECheckBoxState)
			    {
				    if (Current == Page) return;
				    Current = Page;
				    UpdateBodyLayout();
				    Details->ForceRefresh();
			    })
			    .ToolTipText_Lambda([this, Page]{ return PageProblems.FindRef(Page); })
			    [SNew(SHorizontalBox)
				    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				    [SNew(SBox).Tag(FName(*FString::Printf(TEXT("RE2UE.ImportIssue.%d"), int32(Page)))).Padding(0, 0, 3, 0)
					    .Visibility_Lambda([this, Page]{ return PageProblems.Contains(Page) ? EVisibility::Visible : EVisibility::Collapsed; })
					    [SNew(SImage).Image(FAppStyle::GetBrush("Icons.Warning")).ColorAndOpacity(FStyleColors::Warning)
						    .DesiredSizeOverride(FVector2D(12, 12))]]
				    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				    [SNew(STextBlock).TextStyle(FAppStyle::Get(), "SmallText").Text(Label)]]];
		}
	}
	const FText Title = bMixed ? LOCTEXT("BatchOptionsTitle", "RE Batch Import Options") :
	    FText::Format(LOCTEXT("TypeOptionsTitle", "RE {0} Import Options"), PageTitle(Current));
	Window->SetTitle(Title);
	const FText Source = R.AssetKeys.Num() == 1 ? FText::FromString(Library->ByKey.FindChecked(R.AssetKeys[0])->Path) :
	    FText::Format(LOCTEXT("ImportSelectedCount", "{0} selected assets"), R.AssetKeys.Num());

	TSharedPtr<SPrimaryButton> ConfirmButton;
	ChildSlot
	[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(2, 2)
		[SNew(SBorder).Padding(FMargin(6, 3)).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		    [SNew(SHorizontalBox)
			    + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			    [SNew(STextBlock).Tag("RE2UE.ImportTypeHeading").Text_Lambda([this]{ return ImportTypeHeading(); })]
			    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			    [SNew(SButton).Tag("RE2UE.ResetImportOptions").Text(LOCTEXT("ResetImportDefaults", "Reset to Defaults")).OnClicked_Lambda([this]
			    {
				    Model->Request = InitialRequest;
				    if (SceneNodes) SceneNodes->RefreshSelection();
				    if (ChainGroups) ChainGroups->RefreshSelection();
				    Model->Request.AnimationOptions.MotbankImportMode = EREMotbankImportMode::AnimationClips;
				    if (Clips)
				    {
					    Clips->SetTargetSkeleton(Model->Request.AnimationSkeleton.IsEmpty() ? nullptr : LoadObject<USkeleton>(nullptr, *Model->Request.AnimationSkeleton));
					    Clips->RefreshSelection();
				    }
				    UpdateSkeletonCheck();
				    UpdateGroomTargetCheck();
				    UpdateBodyLayout();
				    Details->ForceRefresh();
				    return FReply::Handled();
			    })]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(2, 0, 2, 2)
		[SNew(SBorder).Padding(FMargin(6, 3)).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		    [SNew(SHorizontalBox)
			    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 5, 0)
			    [SNew(STextBlock).Text(LOCTEXT("CurrentAssetLabel", "Current Asset:"))]
			    + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			    [SNew(STextBlock).AutoWrapText(true).Text(Source).ToolTipText(Source)]]]
		+ SVerticalBox::Slot().AutoHeight().Padding(2, 0, 2, 2)
		[SNew(SBorder).BorderImage(FAppStyle::Get().GetBrush("Brushes.Panel")).Padding(FMargin(8, 5))
		    .Visibility(bMixed ? EVisibility::Visible : EVisibility::Collapsed)[Tabs]]
		+ SVerticalBox::Slot().FillHeight(1).Padding(2, 0)[SAssignNew(BodyBox, SBox)[Details.ToSharedRef()]]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 6)
		[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0,0,8,0)
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0,2,5,0)
				[SNew(SImage).Image(FAppStyle::GetBrush("Icons.Warning")).ColorAndOpacity(FStyleColors::Warning).DesiredSizeOverride(FVector2D(14,14))
					.Visibility_Lambda([this]{ return ValidationSummary.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })]
				+ SHorizontalBox::Slot().FillWidth(1)
				[SNew(SBox).MaxDesiredHeight(106)
					[SNew(SScrollBox) + SScrollBox::Slot()
						[SNew(STextBlock).Tag("RE2UE.Validation").ColorAndOpacity(FStyleColors::Warning).AutoWrapText(true).Text_Lambda([this]{ return ValidationSummary; })]]]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4,0)
			[SAssignNew(ConfirmButton, SPrimaryButton).Tag("RE2UE.ConfirmImport")
				.Text(LOCTEXT("Import", "Import")).IsEnabled_Lambda([this]{ return PageProblems.IsEmpty(); })
				.OnClicked(this, &SREImportPanel::Confirm)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("Cancel", "Cancel")).OnClicked_Lambda([this]
				{ Owner.Pin()->RequestDestroyWindow(); return FReply::Handled(); })]]];
	UpdateBodyLayout();
	Window->SetWidgetToFocusOnActivate(PageProblems.IsEmpty() ? StaticCastSharedRef<SWidget>(ConfirmButton.ToSharedRef()) : AsShared());
}
// clang-format on
} // namespace

bool RE2UE::ShowImportOptionsWindow(FREOperationRequest& Request, TSharedRef<FREAssetLibrary> Library,
    const FRESourceBinding& Binding, const TSharedPtr<SWindow>& Parent)
{
	TSet<EImportPage> Pages;
	bool bWideTable = false;
	for (const FString& Key : Request.AssetKeys)
	{
		const auto& Entry = *Library->ByKey.FindChecked(Key);
		const EImportPage Page = PageFor(Entry.Type);
		Pages.Add(Page);
		bWideTable |= Page == EImportPage::Scene || Page == EImportPage::Chain ||
		    (Page == EImportPage::Animation && !(Request.AssetKeys.Num() == 1 && Entry.Type == TEXT("mot")));
	}
	// Match UE 5.4 SFbxOptionWindow default size (450x750) for single-asset panels; widen when batch tabs or multi-column tables are shown.
	const FVector2D Size = (Pages.Num() > 1 || bWideTable) ? FVector2D(680, 750) : FVector2D(450, 750);
	auto Window = SNew(SWindow).ClientSize(Size).SupportsMaximize(true).SupportsMinimize(false);
	auto Panel = SNew(SREImportPanel, Request, Library, Binding, Window);
	Window->SetContent(Panel);
	FSlateApplication::Get().AddModalWindow(Window, Parent);
	Panel->CancelPending();
	if (Panel->bConfirmed) Request = Panel->GetRequest();
	return Panel->bConfirmed;
}
#undef LOCTEXT_NAMESPACE
