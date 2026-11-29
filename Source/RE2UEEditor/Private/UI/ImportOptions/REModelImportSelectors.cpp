#include "REModelImportSelectors.h"
#include "REImportDialogModel.h"
#include "Widgets/SCompoundWidget.h"
#include "Async/Async.h"
#include "Misc/FileHelper.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Library/REAssetLibrary.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "PropertyHandle.h"
#include "DetailLayoutBuilder.h"
#include "Styling/AppStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<SWidget> RE2UE::MakeMdfPicker(TSharedRef<const FREAssetLibrary> Library, const FREAssetEntry& Mesh, const FRESourceBinding& Binding, TSharedRef<IPropertyHandle> PathHandle)
{
	const FComboBoxStyle& ComboStyle = FAppStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
	const FText Automatic = NSLOCTEXT("RE2UE", "MdfPickerAutomatic", "Automatic");
	const FString Directory = FPaths::GetPath(Mesh.Path);
	const FString PhysicalDirectory = Binding.Root / TEXT("natives") / Binding.Platform / Directory;
	return SNew(SComboButton)
	    .ComboButtonStyle(&ComboStyle.ComboButtonStyle)
	    .ButtonStyle(&ComboStyle.ComboButtonStyle.ButtonStyle)
	    .ContentPadding(ComboStyle.ContentPadding)
	    .ForegroundColor(FSlateColor::UseStyle())
	    .OnGetMenuContent_Lambda([Library, Mesh, Binding, Directory, PhysicalDirectory, PathHandle, Automatic]()
	    {
		    FMenuBuilder Menu(true, nullptr);
		    auto Add = [&](const FString& Path, const FText& Label)
		    {
			    Menu.AddMenuEntry(Label, FText::FromString(Path), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([PathHandle, Path] { if (PathHandle->IsValidHandle()) PathHandle->SetValue(Path); })));
		    };
		    Add(FString(), Automatic);
		    TArray<FString> Names;
		    IFileManager::Get().FindFiles(Names, *(PhysicalDirectory / TEXT("*.mdf2.*")), true, false);
		    Names.Sort();
		    FREAssetEntry Candidate = Mesh;
		    Candidate.Type = TEXT("mdf2");
		    Candidate.Version.Reset();
		    int32 Count = 0;
		    for (const FString& File : Names)
		    {
			    const int32 At = File.Find(TEXT(".mdf2."), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
			    if (At == INDEX_NONE) continue;
			    Candidate.Path = Directory / File.Left(At + 5);
			    FString Source, Error;
			    if (!Library->SourcePath(Candidate, Binding.Root, Binding.Platform, Source, Error) ||
			        !FPaths::GetCleanFilename(Source).Equals(File, ESearchCase::IgnoreCase)) continue;
			    Add(Candidate.Path, FText::FromString(File));
			    ++Count;
		    }
		    if (!Count) Menu.AddWidget(SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "MdfPickerNoFiles", "No matching material definitions in this folder.")), FText::GetEmpty());
		    return Menu.MakeWidget();
	    })
	    .ButtonContent()
	    [
		    SNew(STextBlock).Font(IDetailLayoutBuilder::GetDetailFont()).Text_Lambda([PathHandle, Automatic]
		    {
			    FString Value;
			    if (PathHandle->IsValidHandle()) PathHandle->GetValue(Value);
			    return Value.IsEmpty() ? Automatic : FText::FromString(FPaths::GetCleanFilename(Value));
		    })
	    ];
}

namespace
{
	FText MaterialModeLabel(EREMeshMaterialMode Mode)
	{
		switch (Mode)
		{
		case EREMeshMaterialMode::Import: return NSLOCTEXT("RE2UE", "MeshMaterialImport", "Import materials");
		case EREMeshMaterialMode::BindExisting: return NSLOCTEXT("RE2UE", "MeshMaterialBind", "Bind existing materials");
		case EREMeshMaterialMode::None: return NSLOCTEXT("RE2UE", "MeshMaterialNone", "No materials");
		}
		checkNoEntry();
		return FText::GetEmpty();
	}

	struct FMdfRecordList
	{
		TArray<TPair<FString, FString>> NamesAndMasters;
		FText Error;
	};

	class SREMaterialSlotPicker : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SREMaterialSlotPicker) {}
			SLATE_ARGUMENT(FString, Source)
			SLATE_ARGUMENT(TWeakObjectPtr<UREImportDialogModel>, Model)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			Model = Args._Model;
			Pending = Async(EAsyncExecution::ThreadPool, [Source = Args._Source]
			{
				FMdfRecordList Result;
				TArray<uint8> Bytes;
				TArray<FREMaterial> Materials;
				FString Error;
				if (!FFileHelper::LoadFileToArray(Bytes, *Source))
					Result.Error = NSLOCTEXT("RE2UE", "CouldNotReadTheSourceFile", "Could not read the source file");
				else if (!RE2UE::ReadMdf(Bytes, Source, Materials, Error))
					Result.Error = FText::FromString(Error);
				else if (Materials.IsEmpty())
					Result.Error = NSLOCTEXT("RE2UE", "MdfNoRecords", "No material records.");
				for (auto& Material : Materials)
					Result.NamesAndMasters.Emplace(MoveTemp(Material.Name), MoveTemp(Material.Master));
				return Result;
			});
			const FComboBoxStyle& ComboStyle = FAppStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
			ChildSlot
			[
				SNew(SComboButton)
				.ComboButtonStyle(&ComboStyle.ComboButtonStyle)
				.ButtonStyle(&ComboStyle.ComboButtonStyle.ButtonStyle)
				.ContentPadding(ComboStyle.ContentPadding)
				.ForegroundColor(FSlateColor::UseStyle())
				.IsEnabled(this, &SREMaterialSlotPicker::CanOpen)
				.OnGetMenuContent(this, &SREMaterialSlotPicker::MakeMenu)
				.ButtonContent()
				[
					SNew(STextBlock).Font(IDetailLayoutBuilder::GetDetailFont()).Tag(TEXT("RE2UE.MaterialRecordSummary")).Text(this, &SREMaterialSlotPicker::Summary)
				]
			];
		}

		void Tick(const FGeometry& Geometry, double Time, float Delta) override
		{
			if (Pending.IsValid() && Pending.IsReady())
			{
				Records = Pending.Get();
				Pending.Reset();
				UpdateSummary();
			}
			else if (!Pending.IsValid())
			{
				const auto* Owner = Model.Get();
				if (Owner && Records.Error.IsEmpty() && LastExcluded != Owner->Request.MaterialOptions.ExcludedSlots) UpdateSummary();
			}
		}

	private:
		TFuture<FMdfRecordList> Pending;
		FMdfRecordList Records;
		TWeakObjectPtr<UREImportDialogModel> Model;

		int32 SelectedCount = 0;
		TArray<FString> LastExcluded;
		FText Status = NSLOCTEXT("RE2UE", "MdfReadingRecords", "Reading material records…");

		bool CanOpen() const { return Model.IsValid() && !Records.NamesAndMasters.IsEmpty(); }
		FText Summary() const { return Status; }

		void UpdateSummary()
		{
			if (!Records.Error.IsEmpty())
			{
				Status = Records.Error;
				return;
			}
			const auto* Owner = Model.Get();
			if (!Owner) return;
			LastExcluded = Owner->Request.MaterialOptions.ExcludedSlots;
			SelectedCount = 0;
			for (const auto& Record : Records.NamesAndMasters)
				if (!LastExcluded.Contains(Record.Key)) ++SelectedCount;
			Status = FText::Format(NSLOCTEXT("RE2UE", "MdfSelectedRecords", "{0} of {1} material records selected"),
			    FText::AsNumber(SelectedCount), FText::AsNumber(Records.NamesAndMasters.Num()));
		}

		ECheckBoxState IsSelected(FString Name) const
		{
			const auto* Owner = Model.Get();
			return Owner && !Owner->Request.MaterialOptions.ExcludedSlots.Contains(Name) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
		}

		void Select(ECheckBoxState State, FString Name)
		{
			if (auto* Owner = Model.Get())
			{
				auto& Excluded = Owner->Request.MaterialOptions.ExcludedSlots;
				if (State == ECheckBoxState::Checked) Excluded.Remove(Name);
				else Excluded.AddUnique(Name);
				UpdateSummary();
			}
		}

		TSharedRef<SWidget> MakeMenu()
		{
			auto List = SNew(SScrollBox);
			for (const auto& Record : Records.NamesAndMasters)
			{
				List->AddSlot().Padding(4, 1)
				[
					SNew(SCheckBox)
					.IsChecked(this, &SREMaterialSlotPicker::IsSelected, Record.Key)
					.IsEnabled(TAttribute<bool>::CreateSPLambda(this, [this, Name = Record.Key]
					{ return Model.IsValid() && (IsSelected(Name) == ECheckBoxState::Unchecked || SelectedCount > 1); }))
					.OnCheckStateChanged(this, &SREMaterialSlotPicker::Select, Record.Key)
					[SNew(STextBlock).Text(FText::FromString(Record.Key)).ToolTipText(FText::FromString(Record.Value))]
				];
			}
			return SNew(SBox).MaxDesiredHeight(360)[List];
		}
	};
}

TSharedRef<SWidget> RE2UE::MakeMaterialSlotPicker(const FString& Source, TWeakObjectPtr<UREImportDialogModel> Model)
{
	return SNew(SREMaterialSlotPicker).Source(Source).Model(Model);
}

TSharedRef<SWidget> RE2UE::MakeMeshMaterialModePicker(TWeakObjectPtr<UREImportDialogModel> Model, FSimpleDelegate OnChanged)
{
	const FComboBoxStyle& ComboStyle = FAppStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
	return SNew(SComboButton)
	    .ComboButtonStyle(&ComboStyle.ComboButtonStyle)
	    .ButtonStyle(&ComboStyle.ComboButtonStyle.ButtonStyle)
	    .ContentPadding(ComboStyle.ContentPadding)
	    .ForegroundColor(FSlateColor::UseStyle())
	    .IsEnabled_Lambda([Model] { return Model.IsValid(); })
	    .ButtonContent()[SNew(STextBlock).Font(IDetailLayoutBuilder::GetDetailFont()).Text_Lambda([Model]
	    {
		    const auto* Owner = Model.Get();
		    return Owner ? MaterialModeLabel(Owner->Request.MeshOptions.GetMaterialMode()) : FText::GetEmpty();
	    })]
	    .OnGetMenuContent_Lambda([Model, OnChanged]
	    {
		    FMenuBuilder Menu(true, nullptr);
		    for (const auto Mode : {EREMeshMaterialMode::Import, EREMeshMaterialMode::BindExisting, EREMeshMaterialMode::None})
		    {
			    Menu.AddMenuEntry(MaterialModeLabel(Mode), FText::GetEmpty(), FSlateIcon(),
			        FUIAction(FExecuteAction::CreateLambda([Model, OnChanged, Mode]
			        {
				        if (auto* Owner = Model.Get())
				        {
					        Owner->Request.MeshOptions.SetMaterialMode(Mode);
					        OnChanged.ExecuteIfBound();
				        }
			        }), FCanExecuteAction(), FIsActionChecked::CreateLambda([Model, Mode]
			        {
				        const auto* Owner = Model.Get();
				        return Owner && Owner->Request.MeshOptions.GetMaterialMode() == Mode;
			        })), NAME_None, EUserInterfaceActionType::RadioButton);
		    }
		    return Menu.MakeWidget();
	    });
}
