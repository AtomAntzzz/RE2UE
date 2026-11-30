#include "RE2UESubsystem.h"
#include "RELocomotionPreparation.h"
#include "REValidation.h"
#include "REValidationCache.h"
#include "REMaterialResolver.h"
#include "Import/REAssetBuilder.h"
#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "HAL/ThreadSafeBool.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "JsonObjectConverter.h"
#include "UObject/MetaData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Operations/REGroomOwnerPreparation.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Blueprint.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Engine/StaticMeshActor.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Editor.h"
#include "HAL/PlatformMutex.h"
#include "Misc/SecureHash.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#endif

static FString MachineConfig()
{
	return FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Bindings.ini");
}
static FString ProjectConfig()
{
	return FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
}
static FString MappingConfig()
{
	return FPaths::ProjectSavedDir() / TEXT("RE2UE/Mappings.ini");
}
static FString CacheSection(const FString& Binding, const FString& Key)
{
	return Binding + TEXT("|") + Key;
}
static bool IsTargetDirectory(const FString& Path)
{
	return (Path == TEXT("/Game") || Path.StartsWith(TEXT("/Game/"))) && FPackageName::IsValidLongPackageName(Path);
}

static FString BindingSignature(const FRESourceBinding& B, const FREAssetLibrary& L)
{
	return B.LibraryId + TEXT("|") + B.Game + TEXT("|") + B.Platform + TEXT("|") + B.Root + TEXT("|") + L.Revision + TEXT("|") +
	       FString::Printf(TEXT("%lld|%lld|%s"), IFileManager::Get().FileSize(*L.PackagePath), IFileManager::Get().GetTimeStamp(*L.PackagePath).GetTicks(),
	           L.Game == TEXT("DMC5") ? TEXT("dmc5-r35") : L.Game == TEXT("RE4") ? TEXT("re4-22377325-groom-r2") : L.Game == TEXT("PRAGMATA") ? TEXT("pragmata-groom-r2") : TEXT("parser7"));
}

// Multiple editor processes can import into different folders of the same project.
// Keep only this task's edits and merge them with the latest on-disk mappings.
struct FREMappingChanges
{
	FConfigFile Fields;
	TMap<FString, TArray<FString>> AddedTargets;

	void Set(const FString& Section, const TCHAR* Key, const FString& Value)
	{
		Fields.SetString(*Section, Key, *Value);
		GConfig->SetString(*Section, Key, *Value, MappingConfig());
	}
	void AddTargets(const FString& SourceKey, const TArray<FString>& NewTargets)
	{
		auto& Added = AddedTargets.FindOrAdd(SourceKey);
		TArray<FString> Paths;
		GConfig->GetArray(*SourceKey, TEXT("Targets"), Paths, MappingConfig());
		for (const FString& Target : NewTargets)
		{
			Added.AddUnique(Target);
			Paths.AddUnique(Target);
		}
		GConfig->SetArray(*SourceKey, TEXT("Targets"), Paths, MappingConfig());
	}
	bool Publish()
	{
		if (Fields.IsEmpty() && AddedTargets.IsEmpty())
		{
			return true;
		}
		const FString Path = MappingConfig();
		const FString Identity = FPaths::ConvertRelativePathToFull(Path).ToLower();
		const UE::FPlatformSystemWideMutex WriteLock(TEXT("RE2UEMappings-") + FMD5::HashAnsiString(*Identity), FTimespan::FromSeconds(60));
		if (!WriteLock.IsValid())
		{
			return false;
		}
		FConfigFile Disk;
		Disk.Read(Path);
		for (const auto& Section : Fields)
		{
			for (const auto& Value : Section.Value)
			{
				Disk.SetString(*Section.Key, *Value.Key.ToString(), *Value.Value.GetValue());
			}
		}
		for (const auto& Pair : AddedTargets)
		{
			TArray<FString> Paths;
			Disk.GetArray(*Pair.Key, TEXT("Targets"), Paths);
			for (const FString& Target : Pair.Value)
			{
				Paths.AddUnique(Target);
			}
			Disk.SetArray(*Pair.Key, TEXT("Targets"), Paths);
		}
		Disk.NoSave = false;
		if (!Disk.Write(Path))
		{
			return false;
		}
		Disk.NoSave = true;
		*GConfig->FindConfigFile(Path) = MoveTemp(Disk);
        return true;
	}
};

struct FREJob
{
	FREOperationRequest Request;
	FRESourceBinding Binding;
	TSharedPtr<FREAssetLibrary> Library;
	FRETaskResult Result;
	FREMappingChanges Mappings;
	TArray<FString> ChangedValidationSections;
	bool bImport = false;
	FThreadSafeBool bCancel = false;
	TFuture<TArray<FREPreparedAsset>> Preparing;
	TArray<FREPreparedAsset> Prepared;
	int32 Next = 0;
	TAtomic<int32> PreparedCount{0};
	TAtomic<int32> ReadingIndex{INDEX_NONE};
	int32 KeepOnCancel = INDEX_NONE;
	TSet<FString> CompletedDependencies;
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<ULevel> Level;

	bool IsActive() const
	{
		return Result.State == ERETaskState::Preparing || Result.State == ERETaskState::Running;
	}
};

struct FRE2UEService
{
	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle CPUThrottlingHandle;
	TMap<FString, TSharedPtr<FREAssetLibrary>> Libraries;
	TArray<TSharedPtr<FREJob>> Jobs;
};

URE2UESubsystem::URE2UESubsystem() = default;
URE2UESubsystem::URE2UESubsystem(FVTableHelper& Helper) : Super(Helper) {}
URE2UESubsystem::~URE2UESubsystem() = default;

void URE2UESubsystem::Initialize(FSubsystemCollectionBase& C)
{
	Super::Initialize(C);
	Service = MakeUnique<FRE2UEService>();
	// These are standalone plugin files, not engine config hierarchies. Register even
	// an empty file: SetString only finds existing files and otherwise does nothing.
	for (const FString& Path : {MachineConfig(), ProjectConfig(), MappingConfig()})
	{
		FConfigFile File;
		File.Read(Path);
		File.NoSave = Path == MappingConfig();
		GConfig->Add(Path, File);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	}
	Service->TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &URE2UESubsystem::Tick));
	GEditor->ShouldDisableCPUThrottlingDelegates.Add(UEditorEngine::FShouldDisableCPUThrottling::CreateUObject(this, &URE2UESubsystem::ShouldDisableCPUThrottling));
	Service->CPUThrottlingHandle = GEditor->ShouldDisableCPUThrottlingDelegates.Last().GetHandle();
	IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir() / TEXT("RE2UE/Tasks")), true);
}

void URE2UESubsystem::Deinitialize()
{
	if (GEditor)
	{
		GEditor->ShouldDisableCPUThrottlingDelegates.RemoveAll([this](const UEditorEngine::FShouldDisableCPUThrottling& Delegate)
		{
			return Delegate.GetHandle() == Service->CPUThrottlingHandle;
		});
	}
	FTSTicker::GetCoreTicker().RemoveTicker(Service->TickHandle);
	// Signal every worker before waiting. Jobs stay owned by Service until all workers have stopped.
	for (auto& Job : Service->Jobs)
	{
		Job->bCancel = true;
	}
	for (auto& Job : Service->Jobs)
	{
		if (Job->Preparing.IsValid())
		{
			Job->Preparing.Wait();
		}
	}
	Service.Reset();
	Super::Deinitialize();
}

bool URE2UESubsystem::ShouldDisableCPUThrottling() const
{
	// Hidden editor windows throttle even when the user's background-CPU option is off.
	// Keep the existing preparation/publication lifecycle moving without changing that preference.
	return Service->Jobs.ContainsByPredicate([](const auto& Job)
	{
		return Job->IsActive() || Job->Preparing.IsValid();
	});
}

bool URE2UESubsystem::SetBinding(const FRESourceBinding& Binding, FString& Error)
{
	if (Binding.Id.IsEmpty() || Binding.Id.Contains(TEXT("|")) || Binding.Id.Contains(TEXT("[")) || Binding.Id.Contains(TEXT("]")) || Binding.LibraryId.IsEmpty() || Binding.Game.IsEmpty() ||
	    Binding.Platform.IsEmpty() || Binding.Root.IsEmpty() || FPaths::IsRelative(Binding.Root) || !IsTargetDirectory(Binding.ImportRoot))
	{
		Error = NSLOCTEXT("RE2UE", "ProvideABindingIDLibraryGamePlatformAbsoluteExtracted", "Provide a binding ID, library, game, platform, absolute extracted folder and import root under /Game")
		            .ToString();
		return false;
	}
	FString Json;
	FRESourceBinding Machine = Binding;
	if (!Machine.GameExecutable.IsEmpty())
	{
		if (FPaths::IsRelative(Machine.GameExecutable) || !FPaths::GetExtension(Machine.GameExecutable).Equals(TEXT("exe"), ESearchCase::IgnoreCase) ||
		    !IFileManager::Get().FileExists(*Machine.GameExecutable))
		{
			Error = NSLOCTEXT("RE2UE", "InvalidGameExecutable", "Select an existing game EXE, or leave it empty to use an already extracted folder.").ToString();
			return false;
		}
		Machine.ExecutableSize = IFileManager::Get().FileSize(*Machine.GameExecutable);
		Machine.ExecutableTimestamp = IFileManager::Get().GetTimeStamp(*Machine.GameExecutable).GetTicks();
	}
	else
	{
		Machine.ExecutableSize = 0;
		Machine.ExecutableTimestamp = 0;
	}
	Machine.ImportRoot.Reset();
	FJsonObjectConverter::UStructToJsonObjectString(Machine, Json, 0, 0, 0, nullptr, false);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(MachineConfig()), true);
	GConfig->SetString(*Binding.Id, TEXT("Binding"), *Json, MachineConfig());
	GConfig->SetString(*Binding.Id, TEXT("ImportRoot"), *Binding.ImportRoot, ProjectConfig());
	if (!GConfig->FindConfigFile(MachineConfig())->Write(MachineConfig()) || !GConfig->FindConfigFile(ProjectConfig())->Write(ProjectConfig()))
	{
		Error = NSLOCTEXT("RE2UE", "CouldNotSaveTheBindingCheckConfigurationFolderPermissions", "Could not save the binding; check configuration folder permissions").ToString();
		return false;
	}
	Error.Reset();
	OnResultsChanged.Broadcast();
	return true;
}

FRESourceBinding URE2UESubsystem::GetBinding(const FString& Id) const
{
	FRESourceBinding Binding;
	FString Json;
	if (GConfig->GetString(*Id, TEXT("Binding"), Json, MachineConfig()))
	{
		FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Binding);
	}
	Binding.Id = Id;
	GConfig->GetString(*Id, TEXT("ImportRoot"), Binding.ImportRoot, ProjectConfig());
	return Binding;
}

void URE2UESubsystem::RegisterLibrary(TSharedPtr<FREAssetLibrary> Library)
{
	// Jobs retain their captured immutable snapshot when this registration changes.
	Service->Libraries.Add(Library->Id, Library);
}

TSet<FString> URE2UESubsystem::GetKnownAvailableKeys(const FString& BindingId) const
{
	TSet<FString> Keys;
	const FString Prefix = BindingId + TEXT("|");
	for (const auto& Section : *GConfig->FindConfigFile(RE2UE::ValidationConfig(BindingId)))
	{
		if (Section.Key.StartsWith(Prefix))
		{
			const FString Key = Section.Key.RightChop(Prefix.Len());
			if (GetEntryStatus(BindingId, Key).Source == ERESourceState::Available)
			{
				Keys.Add(Key);
			}
		}
	}
	return Keys;
}

void URE2UESubsystem::InvalidateLibrary(const FString& LibraryId)
{
	Service->Libraries.Remove(LibraryId);
	TSet<FString> Bindings;
	for (const auto& Section : *GConfig->FindConfigFile(MachineConfig()))
	{
		if (GetBinding(Section.Key).LibraryId == LibraryId)
		{
			Bindings.Add(Section.Key);
		}
	}
	for (const FString& Binding : Bindings)
	{
		const FString Path = RE2UE::ValidationConfig(Binding);
		FConfigFile* Validation = GConfig->FindConfigFile(Path);
		const FString Prefix = Binding + TEXT("|");
		TArray<FString> Sections;
		Validation->GetKeys(Sections);
		for (const FString& Section : Sections)
		{
			if (Section.StartsWith(Prefix))
			{
				Validation->Remove(Section);
			}
		}
		// Save once per binding; keep the migration marker and other libraries.
		Validation->Dirty = true;
		if (!RE2UE::SaveValidation(Binding, {}, true))
		{
			UE_LOG(LogTemp, Warning, TEXT("Could not save invalidated RE2UE validation records for %s"), *Binding);
		}
	}
	OnResultsChanged.Broadcast();
}

FString URE2UESubsystem::StartValidate(const FREOperationRequest& Request)
{
	return Start(Request, false);
}
FString URE2UESubsystem::StartImport(const FREOperationRequest& Request)
{
	return Start(Request, true);
}

FString URE2UESubsystem::Start(const FREOperationRequest& Request, bool bImport)
{
	auto Job = MakeShared<FREJob>();
	Job->Request = Request;
	Job->bImport = bImport;
	Job->Result.Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Service->Jobs.Add(Job);
	auto Invalid = [&](const FString& Reason)
	{
		Job->Result.State = ERETaskState::InvalidRequest;
		Job->Result.Message = TEXT("InvalidRequest: ") + Reason;
		return Job->Result.Id;
	};
	if (Request.LibraryId.IsEmpty() || Request.BindingId.IsEmpty() || Request.AssetKeys.IsEmpty())
	{
		return Invalid(NSLOCTEXT("RE2UE", "LibraryIdBindingIdAndAssetKeysAreRequired", "LibraryId, BindingId and AssetKeys are required").ToString());
	}
	if (Request.LibraryId.Contains(TEXT("/")) || Request.LibraryId.Contains(TEXT("\\")) || Request.LibraryId.Contains(TEXT("..")))
	{
		return Invalid(NSLOCTEXT("RE2UE", "InvalidLibraryID", "Invalid library ID").ToString());
	}
	if (bImport && !IsTargetDirectory(Request.Mode == EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot))
	{
		return Invalid(NSLOCTEXT("RE2UE", "AnExplicitImportTargetUnderGameIsRequired", "An explicit import target under /Game is required").ToString());
	}
	if (bImport && Request.bPlace && Request.Placement.ContainsNaN())
	{
		return Invalid(NSLOCTEXT("RE2UE", "InvalidPlacementTransform", "Invalid placement transform").ToString());
	}
	if (auto* Existing = Service->Libraries.Find(Request.LibraryId))
	{
		Job->Library = *Existing;
	}
	else
	{
		const FString Path = FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries") / (Request.LibraryId + TEXT(".reassetlib"));
		Job->Library = MakeShared<FREAssetLibrary>();
		Job->Library->Id = Request.LibraryId;
		Job->Library->PackagePath = Path;
		FString Error;
		if (!Job->Library->ReadCache(Path + TEXT(".index")))
		{
			if (!Job->Library->Load(Path, Request.LibraryId, Error))
			{
				return Invalid(Error);
			}
			Job->Library->SaveCache(Path + TEXT(".index"));
			InvalidateLibrary(Request.LibraryId);
		}
		RegisterLibrary(Job->Library);
	}
	Job->Binding = GetBinding(Request.BindingId);
	if (Job->Binding.Root.IsEmpty())
	{
		Job->Binding.LibraryId = Request.LibraryId;
		Job->Binding.Game = Job->Library->Game;
		Job->Binding.Platform = Job->Library->NativePlatform();
	}
	TSet<FString> Unique;
	int32 ChainCount = 0;
	for (const FString& Key : Request.AssetKeys)
	{
		const TSharedPtr<FREAssetEntry>* Entry = Job->Library->ByKey.Find(Key);
		bool bAlreadyRequested = false;
		Unique.Add(Key, &bAlreadyRequested);
		if (!Entry || bAlreadyRequested)
		{
			return Invalid(NSLOCTEXT("RE2UE", "EntryKeyIsMissingOrDuplicated", "Entry key is missing or duplicated: ").ToString() + Key);
		}
		if ((*Entry)->Type == TEXT("chain") || (*Entry)->Type == TEXT("chain2")) ++ChainCount;
		Job->Result.Items.AddDefaulted_GetRef().Key = Key;
		Job->Result.RequestPaths.Add((*Entry)->Path);
	}
	if (bImport && Request.ChainOptions.bAssignToTargetMesh && ChainCount > 1)
	{
		return Invalid(NSLOCTEXT("RE2UE", "ChainMultipleMounts", "A Skeletal Mesh has one Physics Asset assignment. Choose one chain file to assign, or turn off Assign to Target Mesh.").ToString());
	}
	if (bImport && Request.bPlace)
	{
		Job->World = GEditor->GetEditorWorldContext().World();
		if (Job->World.IsValid())
		{
			Job->Level = Job->World->GetCurrentLevel();
		}
	}
	Job->Result.Message = NSLOCTEXT("RE2UE", "Queued", "Queued: ").ToString() + (bImport ? (Request.Mode == EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot) : TEXT("Validate"));
	Job->Result.Phase = NSLOCTEXT("RE2UE", "Queued2", "Queued").ToString();
	Job->Result.Total = Request.AssetKeys.Num();
	return Job->Result.Id;
}

FRETaskResult URE2UESubsystem::GetTask(const FString& Id) const
{
	if (const FRETaskResult* Result = FindTask(Id))
	{
		return *Result;
	}
	FRETaskResult Out;
	Out.Id = Id;
	Out.State = ERETaskState::InvalidRequest;
	Out.Message = TEXT("UnknownTask");
	return Out;
}

const FRETaskResult* URE2UESubsystem::FindTask(const FString& Id) const
{
	for (const auto& Job : Service->Jobs)
	{
		if (Job->Result.Id == Id)
		{
			return &Job->Result;
		}
	}
	return nullptr;
}

bool URE2UESubsystem::CancelTask(const FString& Id)
{
	for (auto& Job : Service->Jobs)
	{
		if (Job->Result.Id == Id && Job->IsActive())
		{
			if (Job->Result.bCancelRequested)
			{
				return true;
			}
			Job->bCancel = true;
			Job->Result.bCancelRequested = true;
			Job->KeepOnCancel = Job->Preparing.IsValid() ? Job->ReadingIndex.Load() : Job->Result.ActiveItem;
			for (int32 I = Job->Next; I < Job->Result.Items.Num(); ++I)
			{
				if (I != Job->KeepOnCancel)
				{
					Job->Result.Items[I].Outcome = EREItemOutcome::Cancelled;
				}
			}
			Job->Result.Message = NSLOCTEXT("RE2UE", "CancellingMainAssetsAlreadyBeingSavedWillFinishFirst", "Cancelling; main assets already being saved will finish first").ToString();
			return true;
		}
	}
	return false;
}

int32 URE2UESubsystem::GetCachedEntryCheckCount(const FString& BindingId, const TArray<FString>& Keys) const
{
	const auto Binding = GetBinding(BindingId);
	const auto* Library = Service->Libraries.Find(Binding.LibraryId);
	if (!Library) return 0;
	const FString Current = BindingSignature(Binding, **Library);
	const FString Config = RE2UE::ValidationConfig(BindingId);
	int32 Count = 0;
	for (const auto& Key : Keys)
	{
		FString Stored;
		if (GConfig->GetString(*CacheSection(BindingId, Key), TEXT("Signature"), Stored, Config) && Stored == Current) ++Count;
	}
	return Count;
}

FREItemResult URE2UESubsystem::GetEntryStatus(const FString& BindingId, const FString& Key) const
{
	FREItemResult Result;
	Result.Key = Key;
	auto Binding = GetBinding(BindingId);
	if (Binding.Root.IsEmpty())
	{
		Result.Source = ERESourceState::Unconfigured;
		return Result;
	}
	const auto* Library = Service->Libraries.Find(Binding.LibraryId);
	if (!Library)
	{
		return Result;
	}
	const FString Section = CacheSection(BindingId, Key);
	FString Signature, Json;
	if (!GConfig->GetString(*Section, TEXT("Signature"), Signature, RE2UE::ValidationConfig(BindingId)) || Signature != BindingSignature(Binding, **Library))
	{
		return Result;
	}
	TArray<FString> Files;
	GConfig->GetArray(*Section, TEXT("Files"), Files, RE2UE::ValidationConfig(BindingId));
	for (const auto& File : Files)
	{
		FString SizeText, Rest, TicksText, Path;
		if (!File.Split(TEXT("|"), &SizeText, &Rest) || !Rest.Split(TEXT("|"), &TicksText, &Path))
		{
			return Result;
		}
		if (IFileManager::Get().FileSize(*Path) != FCString::Atoi64(*SizeText) || IFileManager::Get().GetTimeStamp(*Path).GetTicks() != FCString::Atoi64(*TicksText))
		{
			return Result;
		}
	}
	if (GConfig->GetString(*Section, TEXT("Result"), Json, RE2UE::ValidationConfig(BindingId)))
	{
		FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Result);
	}
	return Result;
}

TArray<FString> URE2UESubsystem::GetMappings(const FString& Key) const
{
	TArray<FString> Paths;
	GConfig->GetArray(*Key, TEXT("Targets"), Paths, MappingConfig());
	return Paths;
}

TArray<FREImportMapping> URE2UESubsystem::GetMappingDetails(const FString& Key) const
{
	check(IsInGameThread());
	TArray<FREImportMapping> Mappings;
	auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	for (const FString& Target : GetMappings(Key))
	{
		FREImportMapping Mapping;
		Mapping.Target = Target;
		FString Json;
		if (GConfig->GetString(*Target, TEXT("Request"), Json, MappingConfig()))
		{
			FREOperationRequest Request;
			if (FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Request))
			{
				Mapping.Mode = Request.Mode == EREImportMode::Flat ? TEXT("Flat Import") : TEXT("Import");
			}
		}
		if (GConfig->GetString(*Target, TEXT("Source"), Json, MappingConfig()))
		{
			FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Mapping.Source);
		}
		GConfig->GetString(*Target, TEXT("ExpectedClass"), Mapping.ExpectedClass, MappingConfig());
		GConfig->GetBool(*Target, TEXT("NeedsRecheck"), Mapping.bNeedsRecheck, MappingConfig());
		const FString Filename = FPaths::GetCleanFilename(Mapping.Source.SourcePath);
		if (Filename.Contains(TEXT(".mesh.")) || Filename.Contains(TEXT(".stmesh.")) || Filename.Contains(TEXT(".scn.")) ||
		    Filename.Contains(TEXT(".motlist.")) || Filename.Contains(TEXT(".motbank.")) || Filename.Contains(TEXT(".motfsm2.")) ||
		    Filename.Contains(TEXT(".chain.")) || Filename.Contains(TEXT(".chain2.")))
		{
			Mapping.bNeedsRecheck |= Mapping.Source.ImporterVersion != FREImportSource::CurrentImporterVersion;
		}
		else if (Filename.Contains(TEXT(".mdf2.")))
		{
			// Version 2 introduced the current material layout. Version 3 changes spatial assets only.
			Mapping.bNeedsRecheck |= Mapping.Source.ImporterVersion < 2;
		}
		FREItemResult Imported;
		if (GConfig->GetString(*Target, TEXT("Result"), Json, MappingConfig()) && FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Imported))
		{
			for (const auto& Dependency : Imported.Assets)
			{
				bool bSuspect = false;
				GConfig->GetBool(*Dependency, TEXT("NeedsRecheck"), bSuspect, MappingConfig());
				Mapping.bNeedsRecheck |= bSuspect;
			}
		}
		const FAssetData Asset = Registry.GetAssetByObjectPath(FSoftObjectPath(Target + TEXT(".") + FPackageName::GetShortName(Target)));
		if (!Asset.IsValid())
		{
			Mapping.State = EREMappingState::Missing;
		}
		else if (Mapping.ExpectedClass.IsEmpty())
		{
			Mapping.State = EREMappingState::Unrecorded;
		}
		else
		{
			Mapping.State = Asset.AssetClassPath.ToString() == Mapping.ExpectedClass ? EREMappingState::Valid : EREMappingState::WrongType;
		}
		Mappings.Add(MoveTemp(Mapping));
	}
	return Mappings;
}

static void AddMappingIssues(FREItemResult& Result, const TArray<FREImportMapping>& Mappings)
{
	for (const auto& Mapping : Mappings)
	{
		FString Reason;
		if (Mapping.State == EREMappingState::Missing)
		{
			Reason = NSLOCTEXT("RE2UE", "TheRecordedUEMainAssetIsMissing", "The recorded UE main asset is missing").ToString();
		}
		else if (Mapping.State == EREMappingState::WrongType)
		{
			Reason = NSLOCTEXT("RE2UE", "TheUEMainAssetTypeDoesNotMatchThe", "The UE main asset type does not match the import record").ToString();
		}
		if (Mapping.bNeedsRecheck)
		{
			Reason += NSLOCTEXT("RE2UE", "APreviousOverwriteDidNotFinishSuccessfullyReimportIs", "; a previous overwrite did not finish successfully; reimport is required").ToString();
		}
		if (Reason.IsEmpty())
		{
			continue;
		}
		const auto PreviousCheck = Result.Check;
		RE2UE::Issue(Result,
		    TEXT("MappingNeedsAttention"),
		    TEXT("Mapping"),
		    Mapping.Target,
		    Reason,
		    NSLOCTEXT("RE2UE", "ConfirmTheTargetAndReimportSourceValidationDoesNot", "Confirm the target and reimport; source validation does not clear incomplete overwrite warnings").ToString(),
		    false);
		if (PreviousCheck == ERECheckState::Unchecked || PreviousCheck == ERECheckState::Unsupported)
		{
			Result.Check = PreviousCheck;
		}
	}
}

// The saved task result identifies the catalog entry that owns this main output.
static bool CheckMappedSource(const FString& Target, FREItemResult& Result)
{
	FString Json;
	if (!GConfig->GetString(*Target, TEXT("Result"), Json, MappingConfig()) || !FPackageName::DoesPackageExist(Target))
	{
		return true;
	}
	FREItemResult Recorded;
	if (FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Recorded) && Recorded.Key == Result.Key)
	{
		return true;
	}
	RE2UE::Issue(Result, TEXT("MappedSourceConflict"), TEXT("Preflight"), Target,
	    NSLOCTEXT("RE2UE", "MappedSourceConflict", "The existing asset's recorded source does not match this catalog entry.").ToString(),
	    NSLOCTEXT("RE2UE", "MappedSourceConflictAction", "Use original-path mode or a different target folder.").ToString());
	return false;
}

// Override is off. When the target identifies a single compatible asset, keep it without reading the source.
static void CheckExistingMainAsset(const FREAssetEntry& Entry, const RE2UE::FREPrepareReuse& Reuse, FREItemResult& Result)
{
	if (Entry.Type == TEXT("tex"))
	{
		const FString ColorTarget = RE2UE::TextureTargetPackage(Reuse.Request, Entry.Path, true);
		const FString LinearTarget = RE2UE::TextureTargetPackage(Reuse.Request, Entry.Path, false);
		const bool bHasColor = Reuse.Request.TextureOptions.SRGBMode != ERESRGBMode::ForceLinear && RE2UE::ExistingAsset(ColorTarget) != nullptr;
		const bool bHasLinear = Reuse.Request.TextureOptions.SRGBMode != ERESRGBMode::ForceSRGB && RE2UE::ExistingAsset(LinearTarget) != nullptr;
		// If both usages exist, Prepare reads the header to select the matching usage.
		if (bHasColor == bHasLinear)
		{
			return;
		}
		const FString& Target = bHasColor ? ColorTarget : LinearTarget;
		// A previous forced color-space import may have created only the opposite
		// of the source header's native target. Resolve Auto from that header.
		auto* Existing = RE2UE::ExistingAsset(Target);
		if (Reuse.Request.TextureOptions.SRGBMode == ERESRGBMode::Auto &&
		    Existing->GetOutermost()->GetMetaData().HasValue(Existing, TEXT("RE2UE.ForcedColorSpace"))) return;
		if (!Reuse.Textures.Contains(Target))
		{
			return;
		}
		Result.MainAsset = Target;
	}
	else if (Entry.Type == TEXT("mesh") || Entry.Type == TEXT("stmesh"))
	{
		if (!Reuse.Request.MeshOptions.bImportAsStaticMesh && !Reuse.Request.MeshSkeleton.IsEmpty()) return;
		const TPair<FString, UClass*> Candidates[] = {
		    {RE2UE::TargetPackage(Reuse.Request, Entry.Path, TEXT("SM_")), UStaticMesh::StaticClass()},
		    {RE2UE::TargetPackage(Reuse.Request, Entry.Path, TEXT("SK_")), USkeletalMesh::StaticClass()}};
		int32 NumExisting = 0;
		for (const auto& Candidate : Candidates)
		{
			if (Reuse.Request.MeshOptions.bImportAsStaticMesh && Candidate.Value == USkeletalMesh::StaticClass()) continue;
			UObject* Existing = RE2UE::ExistingAsset(Candidate.Key);
			if (!Existing) continue;
			if (!Reuse.Request.MeshOptions.bImportAsStaticMesh && Existing->IsA<UStaticMesh>() &&
			    Existing->GetOutermost()->GetMetaData().HasValue(Existing, TEXT("RE2UE.ForcedStaticMesh")))
			{
				// The original selection may be skinned. Prepare will resolve its native class.
				return;
			}
			++NumExisting;
			if (Existing->GetClass() == Candidate.Value)
			{
				Result.MainAsset = Candidate.Key;
			}
			else
			{
				RE2UE::Issue(Result, TEXT("TypeConflict"), TEXT("Preflight"), Candidate.Key,
				    NSLOCTEXT("RE2UE", "ADifferentAssetTypeAlreadyExistsAtTheTarget", "A different asset type already exists at the target").ToString(),
				    NSLOCTEXT("RE2UE", "SelectAnotherFolder", "Select another folder").ToString());
			}
		}
		if (NumExisting > 1)
		{
			RE2UE::Issue(Result, TEXT("AmbiguousTarget"), TEXT("Preflight"), Entry.Path,
			    NSLOCTEXT("RE2UE", "BothStaticAndSkeletalMainAssetTargetsExist", "Both static and skeletal main asset targets exist").ToString(),
			    NSLOCTEXT("RE2UE", "SelectAnotherImportFolderOrEnableOverrideToUpdate", "Select another import folder, or enable Override to update using the source type").ToString());
			return;
		}
		if (Result.MainAsset.IsEmpty())
		{
			return;
		}
	}
	else
	{
		return;
	}

	if (!CheckMappedSource(Result.MainAsset, Result))
	{
		Result.MainAsset.Reset();
		return;
	}
	Result.Outcome = EREItemOutcome::Skipped;
	RE2UE::Issue(Result, TEXT("KeptExisting"), TEXT("Import"), Result.MainAsset,
	    NSLOCTEXT("RE2UE", "KeptTheExistingMainAssetWithoutReadingSourcesOr", "Kept the existing main asset without reading sources or dependencies").ToString(),
	    NSLOCTEXT("RE2UE", "EnableOverrideToUpdateExistingAssets", "Enable Override to update existing assets").ToString(), false);
	Result.Check = ERECheckState::Unchecked;
}

// Check the whole batch before writing its first asset. Each conflicting item gets its own diagnostic.
static void CheckBatchTargetCollisions(FREJob& Job)
{
	TMap<FString, TPair<FString, int32>> Targets;
	for (int32 Index = 0; Index < Job.Prepared.Num(); ++Index)
	{
		FREPreparedAsset& Prepared = Job.Prepared[Index];
		if ((Job.bCancel && Index != Job.KeepOnCancel) || Prepared.Result.Outcome != EREItemOutcome::Validated)
		{
			continue;
		}
		for (const auto& Target : RE2UE::Targets(Prepared, Job.Request))
		{
			const auto* Previous = Targets.Find(Target.Package);
			if (!Previous || Previous->Key == Target.Identity)
			{
				Targets.Add(Target.Package, {Target.Identity, Index});
				continue;
			}
			for (FREItemResult* Result : {&Prepared.Result, &Job.Prepared[Previous->Value].Result})
			{
				RE2UE::Issue(*Result, TEXT("BatchTargetCollision"), TEXT("Preflight"), Target.Package,
				    NSLOCTEXT("RE2UE", "DifferentSourcesInThisBatchMapToTheSame", "Different sources in this batch map to the same target").ToString(),
				    NSLOCTEXT("RE2UE", "UseOriginalPathModeOrSeparateTargetFolders", "Use original-path mode or separate target folders").ToString());
			}
		}
	}
}

static bool CanCacheSourceCheck(const FREAssetEntry& Entry, const FREOperationRequest& R, bool bImport, const FREItemResult& Source)
{
	if (RE2UE::IsPlayerLocomotionBank(Entry.Path) && (bImport || R.AnimationOptions.UsesPlayerLocomotion(R.LocomotionTargetMesh))) return false;
	if (!bImport) return true;
	if (RE2UE::IsCh00Locomotion(Entry.Path) && !R.LocomotionOptions.bGenerateLocomotionSetup) return false;

	// Reuse can skip source dependencies even when all format settings are at their defaults.
	if (Source.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("KeptDependency"); })) return false;

	auto IsDefault = [](const auto& Settings)
	{
		using T = std::decay_t<decltype(Settings)>;
		const T Defaults;
		return T::StaticStruct()->CompareScriptStruct(&Settings, &Defaults, PPF_None);
	};
	if (Entry.Type == TEXT("mesh") || Entry.Type == TEXT("stmesh")) return IsDefault(R.MeshOptions);
	if (Entry.Type == TEXT("tex")) return IsDefault(R.TextureOptions);
	if (Entry.Type == TEXT("mdf2")) return IsDefault(R.MaterialOptions);
	if (Entry.Type == TEXT("scn") || Entry.Type == TEXT("pfb")) return IsDefault(R.SceneOptions);
	if (Entry.Type == TEXT("chain") || Entry.Type == TEXT("chain2")) return IsDefault(R.ChainOptions);
	if (Entry.Type == TEXT("strands")) return IsDefault(R.GroomOptions);
	return true;
}

bool URE2UESubsystem::Tick(float)
{
	TSharedPtr<FREJob> Job;
	for (const auto& Candidate : Service->Jobs)
	{
		if (Candidate->IsActive())
		{
			Job = Candidate;
			break;
		}
	}
	if (!Job)
	{
		return true;
	}
	auto Finish = [&](bool bCancelled)
	{
		Job->Result.State = bCancelled ? ERETaskState::Cancelled : ERETaskState::Completed;
		Job->Result.Progress = 1;
		Job->Result.ActiveItem = INDEX_NONE;
		Job->Result.Phase = bCancelled ? NSLOCTEXT("RE2UE", "Cancelled", "Cancelled").ToString() : NSLOCTEXT("RE2UE", "Completed", "Completed").ToString();
		Job->Result.Current = Job->Next;
		int32 Imported = 0, Skipped = 0, Failed = 0, Validated = 0, Cancelled = 0;
		for (auto& Item : Job->Result.Items)
		{
			if (Item.Outcome == EREItemOutcome::Pending)
			{
				Item.Outcome = EREItemOutcome::Cancelled;
			}
			Imported += Item.Outcome == EREItemOutcome::Imported;
			Skipped += Item.Outcome == EREItemOutcome::Skipped;
			Failed += Item.Outcome == EREItemOutcome::Failed;
			Validated += Item.Outcome == EREItemOutcome::Validated;
			Cancelled += Item.Outcome == EREItemOutcome::Cancelled;
		}
		Job->Result.Message =
		    FText::Format(NSLOCTEXT("RE2UE", "TaskCountSummary", "Imported {0} · Validated {1} · Skipped {2} · Failed {3} · Cancelled {4}"), Imported, Validated, Skipped, Failed, Cancelled)
		        .ToString();
		const bool bSavedMappings = Job->Mappings.Publish();
		if (!RE2UE::SaveValidation(Job->Binding.Id, Job->ChangedValidationSections) || !bSavedMappings)
		{
			Job->Result.Message += NSLOCTEXT("RE2UE", "FailedToSaveValidationOrMappingRecords", "; failed to save validation or mapping records").ToString();
		}
		FString Json;
		FJsonObjectConverter::UStructToJsonObjectString(Job->Result, Json);
		if (!FFileHelper::SaveStringToFile(Json, *(FPaths::ProjectSavedDir() / TEXT("RE2UE/Tasks") / (Job->Result.Id + TEXT(".json")))))
		{
			Job->Result.Message += NSLOCTEXT("RE2UE", "FailedToSaveTheTaskReport", "; failed to save the task report").ToString();
		}
		Job->Prepared.Reset();
		OnResultsChanged.Broadcast();
	};
	if (Job->Result.State == ERETaskState::Preparing && !Job->Preparing.IsValid())
	{
		if (Job->bCancel)
		{
			Finish(true);
			return true;
		}
		Job->Result.Phase = NSLOCTEXT("RE2UE", "PreparingReadingAndParsingSources", "Preparing: reading and parsing sources").ToString();
		TArray<FREPreparedAsset> Seeds;
		Seeds.SetNum(Job->Request.AssetKeys.Num());
		RE2UE::FREPrepareReuse Reuse;
		Reuse.Request = Job->Request;
		const bool bKeepExisting = Job->bImport && !Job->Request.bReplaceExisting;
		const bool bGatherReuse = Job->bImport && (!Job->Request.ShouldReplaceDependencies() || !Job->Request.MeshOptions.bImportTextures ||
		    !Job->Request.MaterialOptions.bImportTextures || Job->Request.MeshOptions.bReuseExistingMaterialsOnly);
		if (bGatherReuse)
		{
			TArray<FAssetData> Assets;
			auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
			Registry.GetAssetsByPath(FName(Job->Request.Mode == EREImportMode::Flat ? Job->Request.FlatTarget : Job->Request.ImportRoot), Assets, true);
			for (const auto& Asset : Assets)
			{
				for (ERETextureShape Shape : {ERETextureShape::Texture2D, ERETextureShape::Texture2DArray, ERETextureShape::Cube, ERETextureShape::Volume})
				{
					if (Asset.AssetClassPath == RE2UE::TextureClass(Shape)->GetClassPathName())
					{
						Reuse.Textures.Add(Asset.PackageName.ToString(), Shape);
					}
				}
				if (Asset.AssetClassPath == UMaterialInstanceConstant::StaticClass()->GetClassPathName())
				{
					Reuse.Materials.Add(Asset.PackageName.ToString());
				}
			}
		}
		for (int32 I = 0; I < Seeds.Num(); ++I)
		{
			const auto& Entry = *Job->Library->ByKey.FindChecked(Job->Request.AssetKeys[I]);
			auto& Seed = Seeds[I];
			Seed.Result.Key = Entry.Key;
			const bool bGroomOwner = Entry.Type == TEXT("mesh") && Job->Request.MeshOptions.bImportOwnedGrooms && !Job->Request.MeshOptions.bImportAsStaticMesh &&
			                         RE2UE::HasOwnedGrooms(Job->Library->Game, Entry.Path);
			const bool bStrandsBinding = Entry.Type == TEXT("strands") && !Job->Request.GroomTargetMesh.IsEmpty();
			if (!Job->bImport && !Job->Request.bRecheck && (!Job->Request.AnimationOptions.UsesPlayerLocomotion(Job->Request.LocomotionTargetMesh) || !RE2UE::IsPlayerLocomotionBank(Entry.Path)))
			{
				auto Cached = GetEntryStatus(Job->Binding.Id, Entry.Key);
				if (Cached.Check != ERECheckState::Unchecked && !Cached.Issues.ContainsByPredicate([](const auto& Issue)
				{
					return Issue.Code == TEXT("KeptDependency") || Issue.Code == TEXT("MissingMaterial") || Issue.Code == TEXT("SharedMaterialFile") || Issue.Code == TEXT("RelatedMaterialFile") ||
					       Issue.Code == TEXT("InvalidMdf") || Issue.Code == TEXT("ModelPartsContextChecked");
				}))
				{
					Seed.Result = Cached;
					continue;
				}
			}
			if (bKeepExisting && !bGroomOwner && !bStrandsBinding)
			{
				CheckExistingMainAsset(Entry, Reuse, Seed.Result);
				if (Job->Request.MeshOptions.bImportShadowMesh && Seed.Result.Outcome == EREItemOutcome::Skipped && (Job->Library->Game == TEXT("DMC5") || Job->Library->Game == TEXT("RE4")) && Entry.Type == TEXT("mesh"))
				{
					// Old mappings predate shadow outputs. Inspect the bound source once when it is available.
					FString Shadow, Source, Error;
					bool bPrepare = false;
					if (GConfig->GetString(*Seed.Result.MainAsset, *(Job->Library->Game + TEXT("ShadowTarget")), Shadow, MappingConfig()))
					{
						if (Shadow != TEXT("None"))
						{
							auto* Existing = RE2UE::ExistingAsset(Shadow);
							bPrepare = !Existing || Existing->GetClass() != RE2UE::ExistingAsset(Seed.Result.MainAsset)->GetClass() || !FPackageName::DoesPackageExist(Shadow);
							if (!bPrepare) Seed.Result.Assets = {Seed.Result.MainAsset, Shadow};
						}
					}
					else if (Job->Library->SourcePath(Entry, Job->Binding.Root, Job->Binding.Platform, Source, Error))
					{
						bPrepare = IFileManager::Get().FileExists(*Source);
					}
					if (bPrepare)
					{
						Seed.Result = {};
						Seed.Result.Key = Entry.Key;
					}
				}
			}
		}
		Job->Preparing = Async(EAsyncExecution::ThreadPool,
		    [Job, bGatherReuse, Seeds = MoveTemp(Seeds), Reuse = MoveTemp(Reuse)]() mutable
		{
			FREMaterialResolver MaterialResolver(Job->Binding.Root / TEXT("natives") / Job->Binding.Platform, *Job->Library);
			for (int32 I = 0; I < Seeds.Num(); ++I)
			{
				Job->ReadingIndex = I;
				if (Job->bCancel)
				{
					break;
				}
				if (Seeds[I].Result.Outcome == EREItemOutcome::Pending)
				{
					Seeds[I] = RE2UE::Prepare(*Job->Library,
					    *Job->Library->ByKey.FindChecked(Job->Request.AssetKeys[I]),
					    Job->Binding,
					    Job->bImport,
					    bGatherReuse ? &Reuse : nullptr,
					    &MaterialResolver, Job->bImport && Job->Request.AssetKeys.Num() == 1 ? Job->Request.MeshOptions.ExplicitMdfPath : FString(),
					    false, EREMeshReadMode::Full, Job->Request.AnimationOptions.UsesPlayerLocomotion(Job->Request.LocomotionTargetMesh),
					    Job->bImport ? &Job->Request : nullptr);
					if (!Job->bImport)
					{
						// Validation needs only status and source stamps after each file.
						// Release parsed graphs, scene hierarchies and curves before preparing the next item.
						FREPreparedAsset Validated;
						Validated.Result = MoveTemp(Seeds[I].Result);
						Validated.Files = MoveTemp(Seeds[I].Files);
						Seeds[I] = MoveTemp(Validated);
					}
					else if (Seeds[I].Type == TEXT("mot") || Seeds[I].Type == TEXT("motlist") || Seeds[I].Type == TEXT("motbank"))
					{
						// Keep identities for batch collision checks, not every decoded curve.
						// Import reloads the unchanged file one container at a time.
						for (auto& Clip : Seeds[I].Motions.Clips)
						{
							Clip.Bones.Empty();
							Clip.Tracks.Empty();
							Clip.IndexedBranchSource.Empty();
						}
						for (auto& Clip : Seeds[I].Motions.UnboundActions)
						{
							Clip.Tracks.Empty();
						}
						for (auto& Empty : Seeds[I].Motions.EmptyActions)
						{
							Empty.Deformation.Reset();
						}
						Seeds[I].bAnimationMetadataOnly = true;
					}
				}
				Job->PreparedCount = I + 1;
			}
			Job->ReadingIndex = INDEX_NONE;
			return Seeds;
		});
		return true;
	}
	if (Job->Preparing.IsValid())
	{
		if (!Job->Preparing.IsReady())
		{
			Job->Result.ActiveItem = Job->ReadingIndex.Load();
			Job->Result.Current = Job->PreparedCount.Load();
			Job->Result.Progress = float(Job->Result.Current) / Job->Result.Total;
			Job->Result.Message = FString::Printf(TEXT("%s · %d / %d"), *Job->Result.Phase, Job->Result.Current, Job->Result.Total);
			return true;
		}
		Job->Prepared = Job->Preparing.Consume();
		for (int32 I = 0; I < Job->Prepared.Num(); ++I)
		{
			Job->Result.Items[I] = Job->Prepared[I].Result;
			// The request is resolved only after game-thread publication, including mapping checks.
			Job->Result.Items[I].Outcome = EREItemOutcome::Pending;
			if (I < Job->PreparedCount.Load())
			{
				Job->Result.Stages.FindOrAdd(I).Add({NSLOCTEXT("RE2UE", "TaskStagePrepare", "Check source and dependencies"), 1, 1});
			}
		}
		Job->Result.ActiveItem = INDEX_NONE;
		if (Job->bCancel)
		{
			for (int32 I = 0; I < Job->Result.Items.Num(); ++I)
			{
				if (I != Job->KeepOnCancel || I >= Job->PreparedCount.Load())
				{
					Job->Result.Items[I].Outcome = EREItemOutcome::Cancelled;
				}
			}
			if (Job->KeepOnCancel == INDEX_NONE || Job->KeepOnCancel >= Job->PreparedCount.Load())
			{
				Finish(true);
				return true;
			}
			Job->Next = Job->KeepOnCancel;
		}
		Job->Result.State = ERETaskState::Running;
		Job->Result.Phase = Job->bImport ? NSLOCTEXT("RE2UE", "CreatingAndSavingAssets", "Creating and saving assets").ToString()
		                                 : NSLOCTEXT("RE2UE", "PublishingValidationResults", "Publishing validation results").ToString();
		Job->Result.Progress = 0;
		Job->Result.Current = 0;
		Job->Result.Message = FString::Printf(TEXT("%s · 0 / %d"), *Job->Result.Phase, Job->Result.Total);
		// Preserve source checks before target preflight can add destination errors.
		for (const auto& Prepared : Job->Prepared)
		{
			if (!Prepared.Files.IsEmpty() || Prepared.Result.Check == ERECheckState::Unsupported)
			{
				// The shared source cache contains only request-independent results.
				const auto& Entry = *Job->Library->ByKey.FindChecked(Prepared.Result.Key);
				if (!CanCacheSourceCheck(Entry, Job->Request, Job->bImport, Prepared.Result)) continue;
				const FString Section = CacheSection(Job->Binding.Id, Prepared.Result.Key);
				Job->ChangedValidationSections.Add(Section);
				FString Json;
				FJsonObjectConverter::UStructToJsonObjectString(Prepared.Result, Json, 0, 0, 0, nullptr, false);
				GConfig->SetString(*Section, TEXT("Signature"), *BindingSignature(Job->Binding, *Job->Library), RE2UE::ValidationConfig(Job->Binding.Id));
				GConfig->SetString(*Section, TEXT("Result"), *Json, RE2UE::ValidationConfig(Job->Binding.Id));
				TArray<FString> Files;
				for (const auto& File : Prepared.Files)
				{
					Files.Add(FString::Printf(TEXT("%lld|%lld|%s"), File.Size, File.Modified.GetTicks(), *File.Path));
				}
				GConfig->SetArray(*Section, TEXT("Files"), Files, RE2UE::ValidationConfig(Job->Binding.Id));
			}
		}
		if (Job->bImport)
		{
			CheckBatchTargetCollisions(*Job);
		}
		return true;
	}
	if (Job->bCancel && Job->Next != Job->KeepOnCancel)
	{
		for (int32 I = Job->Next; I < Job->Result.Items.Num(); ++I)
		{
			if (Job->Result.Items[I].Outcome == EREItemOutcome::Validated || Job->Result.Items[I].Outcome == EREItemOutcome::Pending)
			{
				Job->Result.Items[I].Outcome = EREItemOutcome::Cancelled;
			}
		}
		Finish(true);
		return true;
	}
	if (Job->Next >= Job->Prepared.Num())
	{
		Finish(false);
		return true;
	}
	auto& Prepared = Job->Prepared[Job->Next];
	FREItemResult Result = Prepared.Result;
	const bool bMultipleOutputs =
	    Prepared.Type == TEXT("mdf2") || Prepared.Type == TEXT("mot") || Prepared.Type == TEXT("motlist") || Prepared.Type == TEXT("motbank") || Prepared.Type == TEXT("motfsm2") || Prepared.Type == TEXT("fsmv2") || Prepared.Type == TEXT("chain") || Prepared.Type == TEXT("chain2") || (Prepared.Type == TEXT("strands") && !Job->Request.GroomTargetMesh.IsEmpty());
	const FString ShadowTarget = Prepared.ShadowMesh ? RE2UE::TargetPackage(Job->Request, Prepared.LogicalPath, TEXT("SH_")) : FString();
	bool bSourceMatches = true;
	if (Job->bImport && Result.Outcome == EREItemOutcome::Validated)
	{
		const auto Targets = RE2UE::Targets(Prepared, Job->Request);
		for (const auto& Target : Targets)
		{
			// Shared dependencies do not belong to the requesting model's catalog entry.
			if (!Target.bDependency && !CheckMappedSource(Target.Package, Result))
			{
				bSourceMatches = false;
				break;
			}
		}
	}
	TSet<FString> KeptTargets;
	if (Job->bImport && Result.Outcome == EREItemOutcome::Validated)
	{
		if ((bMultipleOutputs || Prepared.ShadowMesh || !Prepared.OwnedGrooms.IsEmpty()) && !Job->Request.bReplaceExisting)
		{
			for (const auto& Target : RE2UE::Targets(Prepared, Job->Request))
			{
				if (RE2UE::ExistingAsset(Target.Package))
				{
					KeptTargets.Add(Target.Package);
				}
			}
		}
		Job->Result.ActiveItem = Job->Next;
		const auto RecordStage = [&](FText Label, int32 Done, int32 Total)
		{
			auto& Stages = Job->Result.Stages.FindOrAdd(Job->Next);
			if (Stages.IsEmpty() || !Stages.Last().Label.IdenticalTo(Label))
			{
				if (!Stages.IsEmpty())
				{
					Stages.Last().Done = Stages.Last().Total;
				}
				Stages.Add({Label, Done, Total});
			}
			else
			{
				Stages.Last().Done = Done;
			}
			OnTaskStage.Broadcast(Job->Result.Id);
		};
		RecordStage(NSLOCTEXT("RE2UE", "TaskStageImport", "Import prepared asset"), 0, 1);
		if (RE2UE::ImportPrepared(Prepared, Job->Request, Job->CompletedDependencies, Result, nullptr, RecordStage))
		{
			auto& Last = Job->Result.Stages.FindChecked(Job->Next).Last();
			Last.Done = Last.Total;
		}
	}
	if (Job->bImport && Job->Request.MeshOptions.bImportShadowMesh && (Job->Library->Game == TEXT("DMC5") || Job->Library->Game == TEXT("RE4")) && Prepared.Type == TEXT("mesh") &&
	    (Result.Outcome == EREItemOutcome::Imported || Result.Outcome == EREItemOutcome::Skipped))
	{
		Job->Mappings.Set(Result.MainAsset, *(Job->Library->Game + TEXT("ShadowTarget")), ShadowTarget.IsEmpty() ? TEXT("None") : *ShadowTarget);
	}
	if (Job->bImport && Result.Outcome == EREItemOutcome::Imported)
	{
		TArray<FString> MainTargets;
		if (Prepared.Type == TEXT("mdf2"))
		{
			for (const auto& Record : Prepared.Materials)
			{
				MainTargets.Add(RE2UE::MaterialTargetPackage(Job->Request, Prepared.LogicalPath, Record.Data.Name));
			}
		}
		else
		{
			MainTargets = bMultipleOutputs ? Result.Assets : TArray<FString>{Result.MainAsset};
			if (!ShadowTarget.IsEmpty()) MainTargets.Add(ShadowTarget);
		}
		FString RequestJson;
		FJsonObjectConverter::UStructToJsonObjectString(Job->Request, RequestJson, 0, 0, 0, nullptr, false);
		FREImportSource Source;
		Source.ImporterVersion = FREImportSource::CurrentImporterVersion;
		const auto& Entry = *Job->Library->ByKey.FindChecked(Result.Key);
		Source.Game = Job->Library->Game;
		Source.LibraryRevision = Job->Library->Revision;
		Source.LibraryVersions = Job->Library->Versions;
		Source.BindingId = Job->Binding.Id;
		Source.Root = Job->Binding.Root;
		Source.Platform = Job->Binding.Platform;
		Source.PlatformVariant = Entry.Platform;
		Source.Language = Entry.Language;
		Source.SourcePath = Prepared.Source;
		Source.UsedVersions = Prepared.Result.UsedVersions;
		FString SourceJson;
		FJsonObjectConverter::UStructToJsonObjectString(Source, SourceJson, 0, 0, 0, nullptr, false);
		for (const FString& Target : MainTargets)
		{
			// Keeping an old output does not verify its contents or repair an earlier
			// failed Override. Preserve its provenance and NeedsRecheck flag.
			if (KeptTargets.Contains(Target))
			{
				continue;
			}
			FREItemResult Recorded = Result;
			Recorded.MainAsset = Target;
			if (bMultipleOutputs || Target == ShadowTarget)
			{
				Recorded.Assets = {Target};
			}
			FString ResultJson;
			FJsonObjectConverter::UStructToJsonObjectString(Recorded, ResultJson, 0, 0, 0, nullptr, false);
			Job->Mappings.Set(Target, TEXT("Result"), ResultJson);
			Job->Mappings.Set(Target, TEXT("Request"), RequestJson);
			Job->Mappings.Set(Target, TEXT("Source"), SourceJson);
			const auto Asset =
			    FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssetByObjectPath(FSoftObjectPath(Target + TEXT(".") + FPackageName::GetShortName(Target)));
			Job->Mappings.Set(Target, TEXT("ExpectedClass"), Asset.AssetClassPath.ToString());
			Job->Mappings.Set(Target, TEXT("NeedsRecheck"), TEXT("False"));
		}
		Job->Mappings.AddTargets(Result.Key, MainTargets);
		if (Job->Request.ShouldReplaceDependencies())
		{
			for (const auto& Target : Result.Assets)
			{
				if (!KeptTargets.Contains(Target) && Job->CompletedDependencies.Contains(Target))
				{
					Job->Mappings.Set(Target, TEXT("NeedsRecheck"), TEXT("False"));
				}
			}
		}
	}
	else if (Job->bImport && Result.Outcome == EREItemOutcome::Failed)
	{
		if (Job->Request.bReplaceExisting && bSourceMatches)
		{
			for (const auto& Target : RE2UE::Targets(Prepared, Job->Request))
			{
				if (!Target.bDependency || Job->Request.ShouldReplaceDependencies())
				{
					Job->Mappings.Set(Target.Package, TEXT("NeedsRecheck"), TEXT("True"));
				}
			}
		}
		// Repairing a missing dependency may touch a kept graph even with Override off.
		for (const auto& Issue : Result.Issues)
		{
			if (Issue.Code == TEXT("ModifiedNotRolledBack"))
			{
				Job->Mappings.Set(FPackageName::ObjectPathToPackageName(Issue.Path), TEXT("NeedsRecheck"), TEXT("True"));
			}
		}
	}
	if (Job->bImport && Job->Request.bPlace && !Result.MainAsset.IsEmpty() && Prepared.Type != TEXT("scn") && (Result.Outcome == EREItemOutcome::Imported || Result.Outcome == EREItemOutcome::Skipped))
	{
		UWorld* Current = GEditor->GetEditorWorldContext().World();
		if (!Job->World.IsValid() || !Job->Level.IsValid() || Job->World.Get() != Current || Current->GetCurrentLevel() != Job->Level.Get())
		{
			Result.PlacementResult = NSLOCTEXT("RE2UE", "AssetRetainedTheTargetLevelChangedSoPlacementWas", "Asset retained; the target level changed, so placement was skipped").ToString();
		}
		else
		{
			UObject* Asset = RE2UE::ExistingAsset(Result.MainAsset);
			if (auto* Mesh = Cast<UStaticMesh>(Asset))
			{
				auto* Actor = Cast<AStaticMeshActor>(GEditor->AddActor(Job->Level.Get(), AStaticMeshActor::StaticClass(), Job->Request.Placement));
				if (Actor)
				{
					Actor->GetStaticMeshComponent()->SetStaticMesh(Mesh);
					Actor->SetActorLabel(Mesh->GetName());
					Result.PlacementResult = NSLOCTEXT("RE2UE", "StaticMeshPlaced", "Static mesh placed").ToString();
				}
			}
			else if (auto* SkinnedMesh = Cast<USkeletalMesh>(Asset))
			{
				auto* Actor = Cast<ASkeletalMeshActor>(GEditor->AddActor(Job->Level.Get(), ASkeletalMeshActor::StaticClass(), Job->Request.Placement));
				if (Actor)
				{
					Actor->GetSkeletalMeshComponent()->SetSkeletalMeshAsset(SkinnedMesh);
					Actor->SetActorLabel(SkinnedMesh->GetName());
					Result.PlacementResult = NSLOCTEXT("RE2UE", "SkeletalMeshPlaced", "Skeletal mesh placed").ToString();
				}
			}
			else if (auto* Blueprint = Cast<UBlueprint>(Asset); Blueprint && Blueprint->GeneratedClass && Blueprint->GeneratedClass->IsChildOf(AActor::StaticClass()))
			{
				if (AActor* Actor = GEditor->AddActor(Job->Level.Get(), Blueprint->GeneratedClass, Job->Request.Placement))
				{
					Actor->SetActorLabel(Blueprint->GetName());
					Result.PlacementResult = NSLOCTEXT("RE2UE", "LocomotionCharacterPlaced", "Locomotion character placed").ToString();
				}
			}
			if (Result.PlacementResult.IsEmpty())
			{
				Result.PlacementResult = NSLOCTEXT("RE2UE", "AssetRetainedThisResourceCannotBePlacedOrActor", "Asset retained; this resource cannot be placed or Actor creation failed").ToString();
			}
		}
	}
	if (!Job->bImport)
	{
		AddMappingIssues(Result, GetMappingDetails(Result.Key));
	}
	Job->Result.ActiveItem = INDEX_NONE;
	Job->Result.Items[Job->Next] = MoveTemp(Result);
	// Animation keys are no longer needed after this item's result is published.
	Prepared.Motions = FREMotionList();
	Prepared.Strands = {};
	Prepared.OwnedGrooms.Reset();
	++Job->Next;
	Job->Result.Current = Job->Next;
	// Validate cached the entire prepared batch above; Finish publishes that change once.
	// Import still updates badges as each newly created asset becomes available.
	if (Job->bImport)
	{
		OnResultsChanged.Broadcast();
	}
	Job->Result.Progress = float(Job->Next) / Job->Prepared.Num();
	return true;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREImportOptionsCacheTest, "RE2UE.Tasks.ImportOptions.SourceCache", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREImportOptionsCacheTest::RunTest(const FString&)
{
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("scene.scn");
	Entry.Type = TEXT("scn");
	FREOperationRequest Request;
	FREItemResult Source;
	TestTrue(TEXT("Default full source check can be shared"), CanCacheSourceCheck(Entry, Request, true, Source));
	Request.SceneOptions.NodeSelections.FindOrAdd(Entry.Key).ExcludedIndices.Add(1);
	TestFalse(TEXT("Filtered scene dependencies cannot replace full cache"), CanCacheSourceCheck(Entry, Request, true, Source));
	TestTrue(TEXT("Explicit Validate reads the entire source"), CanCacheSourceCheck(Entry, Request, false, Source));
	Entry.Type = TEXT("chain2");
	Request.ChainOptions.GroupSelections.FindOrAdd(Entry.Key).ExcludedIndices.Add(3);
	TestFalse(TEXT("Filtered chain groups cannot replace full cache"), CanCacheSourceCheck(Entry, Request, true, Source));
	Entry.Type = TEXT("mesh");
	Source.Issues.AddDefaulted_GetRef().Code = TEXT("KeptDependency");
	TestFalse(TEXT("Reused material dependencies cannot replace full cache"), CanCacheSourceCheck(Entry, Request, true, Source));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREKeepExistingTargetTest, "RE2UE.Tasks.KeepExistingTarget", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREKeepExistingTargetTest::RunTest(const FString&)
{
	RE2UE::FREPrepareReuse Reuse;
	Reuse.Request.Mode = EREImportMode::Flat;
	Reuse.Request.FlatTarget = TEXT("/Temp/RE2UE/") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	FREAssetEntry Entry;
	Entry.Path = TEXT("props/test.mesh");
	Entry.Type = TEXT("mesh");
	auto Probe = [&]()
	{
		FREItemResult Result;
		CheckExistingMainAsset(Entry, Reuse, Result);
		return Result;
	};
	TestEqual(TEXT("A missing target continues to source preparation"), Probe().Outcome, EREItemOutcome::Pending);
	const FString StaticTarget = RE2UE::TargetPackage(Reuse.Request, Entry.Path, TEXT("SM_"));
	NewObject<UStaticMesh>(CreatePackage(*StaticTarget), *FPackageName::GetShortName(StaticTarget));
	const FREItemResult Kept = Probe();
	TestEqual(TEXT("One matching mesh is kept"), Kept.Outcome, EREItemOutcome::Skipped);
	TestEqual(TEXT("The existing main package is recorded"), Kept.MainAsset, StaticTarget);
	TestEqual(TEXT("Keeping does not validate the source"), Kept.Check, ERECheckState::Unchecked);

	const FString SkeletalTarget = RE2UE::TargetPackage(Reuse.Request, Entry.Path, TEXT("SK_"));
	NewObject<UTexture2D>(CreatePackage(*SkeletalTarget), *FPackageName::GetShortName(SkeletalTarget));
	const FREItemResult Conflict = Probe();
	TestEqual(TEXT("A conflicting target blocks import"), Conflict.Outcome, EREItemOutcome::Failed);
	TestTrue(TEXT("Wrong class reported"), Conflict.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("TypeConflict"); }));
	TestTrue(TEXT("Both mesh targets reported"), Conflict.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("AmbiguousTarget"); }));

	Reuse.Request.MeshOptions.bImportAsStaticMesh = true;
	TestEqual(TEXT("Forced static ignores the skeletal target"), Probe().MainAsset, StaticTarget);
	Reuse.Request.MeshOptions.bImportAsStaticMesh = false;
	Reuse.Request.MeshSkeleton = TEXT("/Game/Shared.Shared");
	TestEqual(TEXT("Selected Skeleton requires compatibility preflight"), Probe().Outcome, EREItemOutcome::Pending);
	Reuse.Request.MeshSkeleton.Reset();
	Entry.Path = TEXT("props/test.tex");
	Entry.Type = TEXT("tex");
	const FString ColorTarget = RE2UE::TextureTargetPackage(Reuse.Request, Entry.Path, true);
	const FString LinearTarget = RE2UE::TextureTargetPackage(Reuse.Request, Entry.Path, false);
	NewObject<UTexture2D>(CreatePackage(*ColorTarget), *FPackageName::GetShortName(ColorTarget));
	Reuse.Textures.Add(ColorTarget, ERETextureShape::Texture2D);
	TestEqual(TEXT("One matching texture is kept"), Probe().Outcome, EREItemOutcome::Skipped);
	NewObject<UTexture2D>(CreatePackage(*LinearTarget), *FPackageName::GetShortName(LinearTarget));
	Reuse.Textures.Add(LinearTarget, ERETextureShape::Texture2D);
	TestEqual(TEXT("Two texture usages require reading the source"), Probe().Outcome, EREItemOutcome::Pending);
	Reuse.Request.TextureOptions.SRGBMode = ERESRGBMode::ForceSRGB;
	TestEqual(TEXT("Force sRGB keeps only the color target"), Probe().MainAsset, ColorTarget);
	Reuse.Request.TextureOptions.SRGBMode = ERESRGBMode::ForceLinear;
	TestEqual(TEXT("Force linear keeps only the linear target"), Probe().MainAsset, LinearTarget);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREValidationNotificationsTest, "RE2UE.Tasks.ValidationNotifications", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREValidationNotificationsTest::RunTest(const FString&)
{
	for (int32 Case = 0; Case < 4; ++Case)
	{
		const bool bImport = Case >= 2;
		const bool bCancelDuringItem = Case == 3;
		const bool bCancelAfterFirst = Case == 1;
		TStrongObjectPtr<URE2UESubsystem> Subsystem(NewObject<URE2UESubsystem>());
		Subsystem->Service = MakeUnique<FRE2UEService>();
		const auto Job = MakeShared<FREJob>();
		Job->bImport = bImport;
		Job->Result.Id = TEXT("ValidationNotifications_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		Job->Result.State = ERETaskState::Running;
		Job->Result.Total = 2;
		Job->Result.Items.SetNum(2);
		Job->Prepared.SetNum(2);
		for (int32 I = 0; I < 2; ++I)
		{
			Job->Prepared[I].Result.Key = Job->Result.Id + FString::FromInt(I);
			// Failed import publication tests the notification path without creating an asset.
			Job->Prepared[I].Result.Outcome = bImport ? EREItemOutcome::Failed : EREItemOutcome::Validated;
		}
		if (bCancelDuringItem)
		{
			// An empty MDF deterministically fails its own preflight after the cancel request.
			// The next item must be cancelled, while the active item must publish its real outcome.
			Job->Prepared[0].Type = TEXT("mdf2");
			Job->Prepared[0].Result.Outcome = EREItemOutcome::Validated;
			Subsystem->OnTaskStage.AddLambda([&](const FString& Id)
			{
				TestTrue(TEXT("Cancel at actual import boundary"), Subsystem->CancelTask(Id));
				TestEqual(TEXT("Waiting item immediately resolves as cancelled"), Job->Result.Items[1].Outcome, EREItemOutcome::Cancelled);
			});
		}
		Subsystem->Service->Jobs.Add(Job);
		int32 Notifications = 0;
		Subsystem->OnResultsChanged.AddLambda([&Notifications] { ++Notifications; });
		Subsystem->Tick(0);
		TestEqual(TEXT("Per-item progress still advances"), Job->Result.Current, 1);
		TestEqual(TEXT("Only imports notify after the first item"), Notifications, bImport ? 1 : 0);
		if (bCancelDuringItem)
		{
			TestEqual(TEXT("Current item retains its real result"), Job->Result.Items[0].Outcome, EREItemOutcome::Failed);
		}
		else if (bCancelAfterFirst)
		{
			Job->bCancel = true;
		}
		else
		{
			Subsystem->Tick(0);
			TestEqual(TEXT("Second item progress still advances"), Job->Result.Current, 2);
			TestEqual(TEXT("Only imports notify after the second item"), Notifications, bImport ? 2 : 0);
		}
		Subsystem->Tick(0);
		TestTrue(TEXT("Terminal state preserves cancellation/completion"), Job->Result.State == ((bCancelAfterFirst || bCancelDuringItem) ? ERETaskState::Cancelled : ERETaskState::Completed));
		TestEqual(TEXT("Finish emits one final change notification"), Notifications, bCancelDuringItem ? 2 : (bImport ? 3 : 1));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETaskCPUThrottlingTest, "RE2UE.Tasks.CPUThrottling", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETaskCPUThrottlingTest::RunTest(const FString&)
{
	TStrongObjectPtr<URE2UESubsystem> Subsystem(NewObject<URE2UESubsystem>());
	Subsystem->Service = MakeUnique<FRE2UEService>();
	TestFalse(TEXT("Idle service preserves normal editor throttling"), Subsystem->ShouldDisableCPUThrottling());
	const auto Job = MakeShared<FREJob>();
	Subsystem->Service->Jobs.Add(Job);
	Job->Result.State = ERETaskState::Preparing;
	TestTrue(TEXT("Queued and preparing tasks prevent throttling"), Subsystem->ShouldDisableCPUThrottling());
	Job->Result.State = ERETaskState::Running;
	TestTrue(TEXT("Publishing and importing tasks prevent throttling"), Subsystem->ShouldDisableCPUThrottling());
	for (ERETaskState State : {ERETaskState::Completed, ERETaskState::Cancelled, ERETaskState::InvalidRequest})
	{
		Job->Result.State = State;
		TestFalse(TEXT("Terminal task without preparation restores normal throttling"), Subsystem->ShouldDisableCPUThrottling());
	}
	Job->Result.State = ERETaskState::Cancelled;
	TPromise<TArray<FREPreparedAsset>> Preparation;
	Job->Preparing = Preparation.GetFuture();
	TestTrue(TEXT("Cancelled task still draining its worker prevents throttling"), Subsystem->ShouldDisableCPUThrottling());
	Preparation.SetValue(TArray<FREPreparedAsset>());
	TestTrue(TEXT("Ready worker awaiting consumption prevents throttling"), Subsystem->ShouldDisableCPUThrottling());
	Job->Preparing.Consume();
	TestFalse(TEXT("Consumed cancelled preparation restores normal throttling"), Subsystem->ShouldDisableCPUThrottling());
	const auto* Installed = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	int32 Registrations = 0;
	for (const auto& Delegate : GEditor->ShouldDisableCPUThrottlingDelegates)
	{
		Registrations += Delegate.IsBoundToObject(Installed);
	}
	TestEqual(TEXT("Live subsystem has one engine throttling delegate"), Registrations, 1);
	return true;
}
#endif
