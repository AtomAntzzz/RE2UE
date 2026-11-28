#include "REModelImportSelectors.h"
#include "RE2UETypes.h"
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
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<SWidget> RE2UE::MakeMdfPicker(const FREAssetLibrary& Library, const FREAssetEntry& Mesh, const FRESourceBinding& Binding, TSharedRef<IPropertyHandle> PathHandle)
{
	const FText Automatic = NSLOCTEXT("RE2UE", "MdfPickerAutomatic", "Automatic");
	const FString Directory = FPaths::GetPath(Mesh.Path);
	const FString PhysicalDirectory = Binding.Root / TEXT("natives") / Binding.Platform / Directory;
	return SNew(SComboButton)
	    .OnGetMenuContent_Lambda([&Library, Mesh, Binding, Directory, PhysicalDirectory, PathHandle, Automatic]()
	    {
		    FMenuBuilder Menu(true, nullptr);
		    auto Add = [&](const FString& Path, const FText& Label)
		    {
			    Menu.AddMenuEntry(Label, FText::FromString(Path), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([PathHandle, Path] { PathHandle->SetValue(Path); })));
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
			    if (!Library.SourcePath(Candidate, Binding.Root, Binding.Platform, Source, Error) ||
			        !FPaths::GetCleanFilename(Source).Equals(File, ESearchCase::IgnoreCase)) continue;
			    Add(Candidate.Path, FText::FromString(File));
			    ++Count;
		    }
		    if (!Count) Menu.AddWidget(SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "MdfPickerNoFiles", "No matching material definitions in this folder.")), FText::GetEmpty());
		    return Menu.MakeWidget();
	    })
	    .ButtonContent()
	    [
		    SNew(STextBlock).Text_Lambda([PathHandle, Automatic]
		    {
			    FString Value;
			    PathHandle->GetValue(Value);
			    return Value.IsEmpty() ? Automatic : FText::FromString(FPaths::GetCleanFilename(Value));
		    })
	    ];
}

TSharedRef<SWidget> RE2UE::MakeMaterialSlotPicker(const FString& Source, TSharedRef<IPropertyHandle> ExcludedSlots)
{
	return SNew(SComboButton)
	    .ButtonContent()[SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "MdfChooseRecords", "Choose material records…"))]
	    .OnGetMenuContent_Lambda([Source, ExcludedSlots]()
	    {
		    auto Panel = SNew(SBox).MaxDesiredHeight(360)
		        [SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "MdfReadingRecords", "Reading material records…"))];
		    TWeakPtr<SBox> WeakPanel = Panel;
		    auto Future = Async(EAsyncExecution::ThreadPool, [Source]
		    {
			    TArray<uint8> Bytes;
			    TArray<FREMaterial> Records;
			    FString Error;
			    if (!FFileHelper::LoadFileToArray(Bytes, *Source))
			    {
				    Error = NSLOCTEXT("RE2UE", "CouldNotReadTheSourceFile", "Could not read the source file").ToString();
			    }
			    else
			    {
				    ReadMdf(Bytes, Source, Records, Error);
			    }
			    return TPair<TArray<FREMaterial>, FString>(MoveTemp(Records), MoveTemp(Error));
		    });
		    auto Read = MakeShared<decltype(Future)>(MoveTemp(Future));
		    Panel->RegisterActiveTimer(0.05f, FWidgetActiveTimerDelegate::CreateLambda([WeakPanel, ExcludedSlots, Read](double, float)
		    {
				    if (!Read->IsReady()) return EActiveTimerReturnType::Continue;
				    auto Result = Read->Get();
				    const auto& Records = Result.Key;
				    const auto& Error = Result.Value;
				    auto Panel = WeakPanel.Pin();
				    if (!Panel || !ExcludedSlots->IsValidHandle()) return EActiveTimerReturnType::Stop;
				    if (!Error.IsEmpty() || Records.IsEmpty())
				    {
					    Panel->SetContent(SNew(STextBlock).Text(Error.IsEmpty() ? NSLOCTEXT("RE2UE", "MdfNoRecords", "No material records.") : FText::FromString(Error)));
					    return EActiveTimerReturnType::Stop;
				    }
				    auto List = SNew(SScrollBox);
				    TArray<void*> Data;
				    ExcludedSlots->AccessRawData(Data);
				    auto* Excluded = static_cast<TArray<FString>*>(Data[0]);
				    for (const auto& Material : Records)
				    {
					    const FString Name = Material.Name;
					    List->AddSlot().Padding(4, 1)
					    [
						    SNew(SCheckBox)
						    .IsChecked_Lambda([Name, Excluded] { return Excluded->Contains(Name) ? ECheckBoxState::Unchecked : ECheckBoxState::Checked; })
						    .IsEnabled_Lambda([Name, Excluded, Count = Records.Num()] { return Excluded->Contains(Name) || Excluded->Num() < Count - 1; })
						    .OnCheckStateChanged_Lambda([Name, Excluded, ExcludedSlots](ECheckBoxState State)
						    {
							    ExcludedSlots->NotifyPreChange();
							    if (State == ECheckBoxState::Checked) Excluded->Remove(Name);
							    else Excluded->AddUnique(Name);
							    ExcludedSlots->NotifyPostChange(EPropertyChangeType::ValueSet);
							    ExcludedSlots->NotifyFinishedChangingProperties();
						    })
						    [SNew(STextBlock).Text(FText::FromString(Name)).ToolTipText(FText::FromString(Material.Master))]
					    ];
				    }
				    Panel->SetContent(List);
				    return EActiveTimerReturnType::Stop;
		    }));
		    return Panel;
	    });
}
