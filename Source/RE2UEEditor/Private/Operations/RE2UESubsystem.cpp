#include "RE2UESubsystem.h"
#include "REValidation.h"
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
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Engine/StaticMeshActor.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Editor.h"

static FString MachineConfig() { return FString(FPlatformProcess::UserSettingsDir())/TEXT("RE2UE/Bindings.ini"); }
static FString ProjectConfig() { return FPaths::ProjectSavedDir()/TEXT("RE2UE/Settings.ini"); }
static FString ValidationConfig() { return FPaths::ProjectSavedDir()/TEXT("RE2UE/Validation.ini"); }
static FString MappingConfig() { return FPaths::ProjectSavedDir()/TEXT("RE2UE/Mappings.ini"); }
static FString CacheSection(const FString& Binding,const FString& Key) { return Binding+TEXT("|")+Key; }
static bool IsTargetDirectory(const FString& Path) { return (Path==TEXT("/Game") || Path.StartsWith(TEXT("/Game/"))) && FPackageName::IsValidLongPackageName(Path); }
static FString BindingSignature(const FRESourceBinding& B,const FREAssetLibrary& L)
{
    return B.LibraryId+TEXT("|")+B.Game+TEXT("|")+B.Platform+TEXT("|")+B.Root+TEXT("|")+L.Revision+TEXT("|")+FString::Printf(TEXT("%lld|%lld|parser1"),IFileManager::Get().FileSize(*L.PackagePath),IFileManager::Get().GetTimeStamp(*L.PackagePath).GetTicks());
}
struct FREJob
{
    FREOperationRequest Request;
    FRESourceBinding Binding;
    TSharedPtr<FREAssetLibrary> Library;
    FRETaskResult Result;
    bool bImport=false, bStarted=false;
    FThreadSafeBool bCancel=false;
    TFuture<TArray<FREPreparedAsset>> Preparing;
    TArray<FREPreparedAsset> Prepared;
    int32 Next=0;
    TAtomic<int32> PreparedCount{0};
    TSet<FString> CompletedDependencies;
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<ULevel> Level;
    ~FREJob() { bCancel=true; if(Preparing.IsValid()) Preparing.Wait(); }
};
struct FRE2UEService
{
    FTSTicker::FDelegateHandle TickHandle;
    TMap<FString,TSharedPtr<FREAssetLibrary>> Libraries;
    TArray<TSharedPtr<FREJob>> Jobs;
};
URE2UESubsystem::URE2UESubsystem() = default;
URE2UESubsystem::~URE2UESubsystem() = default;
void URE2UESubsystem::Initialize(FSubsystemCollectionBase& C)
{
    Super::Initialize(C); Service=MakeUnique<FRE2UEService>();
    // These are standalone plugin files, not engine config hierarchies. Register even
    // an empty file: SetString only finds existing files and otherwise does nothing.
    for(const FString& Path:{MachineConfig(),ProjectConfig(),ValidationConfig(),MappingConfig()})
    {
        FConfigFile File; File.Read(Path); File.NoSave=false;
        GConfig->Add(Path,File);
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);
    }
    Service->TickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&URE2UESubsystem::Tick));
    IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir()/TEXT("RE2UE/Tasks")),true);
}
void URE2UESubsystem::Deinitialize()
{
    FTSTicker::GetCoreTicker().RemoveTicker(Service->TickHandle);
    for(auto& Job:Service->Jobs) Job->bCancel=true;
    for(auto& Job:Service->Jobs) if(Job->Preparing.IsValid()) Job->Preparing.Wait();
    Service.Reset(); Super::Deinitialize();
}
bool URE2UESubsystem::SetBinding(const FRESourceBinding& Binding,FString& Error)
{
    if(Binding.Id.IsEmpty() || Binding.Id.Contains(TEXT("|")) || Binding.Id.Contains(TEXT("[")) || Binding.Id.Contains(TEXT("]")) || Binding.LibraryId.IsEmpty() || Binding.Game!=TEXT("DD2") || Binding.Platform!=TEXT("stm") || Binding.Root.IsEmpty() || FPaths::IsRelative(Binding.Root) || !IsTargetDirectory(Binding.ImportRoot))
    { Error=TEXT("请填写明确的绑定 ID、库、DD2 / stm、绝对解压目录及 /Game 下导入根目录"); return false; }
    FString Json; FRESourceBinding Machine=Binding; Machine.ImportRoot.Reset();
    FJsonObjectConverter::UStructToJsonObjectString(Machine,Json,0,0,0,nullptr,false);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(MachineConfig()),true);
    GConfig->SetString(*Binding.Id,TEXT("Binding"),*Json,MachineConfig());
    GConfig->SetString(*Binding.Id,TEXT("ImportRoot"),*Binding.ImportRoot,ProjectConfig());
    if(!GConfig->FindConfigFile(MachineConfig())->Write(MachineConfig()) || !GConfig->FindConfigFile(ProjectConfig())->Write(ProjectConfig()))
    { Error=TEXT("绑定配置无法写入磁盘，请检查配置目录权限"); return false; }
    Error.Reset(); OnResultsChanged.Broadcast(); return true;
}
FRESourceBinding URE2UESubsystem::GetBinding(const FString& Id) const
{
    FRESourceBinding Binding; FString Json;
    if(GConfig->GetString(*Id,TEXT("Binding"),Json,MachineConfig())) FJsonObjectConverter::JsonObjectStringToUStruct(Json,&Binding);
    Binding.Id=Id; GConfig->GetString(*Id,TEXT("ImportRoot"),Binding.ImportRoot,ProjectConfig()); return Binding;
}
void URE2UESubsystem::RegisterLibrary(TSharedPtr<FREAssetLibrary> Library)
{
    // Jobs retain their captured immutable snapshot when this registration changes.
    Service->Libraries.Add(Library->Id,Library);
}
TSet<FString> URE2UESubsystem::GetKnownAvailableKeys(const FString& BindingId) const
{
    TSet<FString> Keys; const FString Prefix=BindingId+TEXT("|");
    for(const auto& Section:*GConfig->FindConfigFile(ValidationConfig()))
        if(Section.Key.StartsWith(Prefix))
        {
            const FString Key=Section.Key.RightChop(Prefix.Len());
            if(GetEntryStatus(BindingId,Key).Source==ERESourceState::Available) Keys.Add(Key);
        }
    return Keys;
}
void URE2UESubsystem::InvalidateLibrary(const FString& LibraryId)
{
    Service->Libraries.Remove(LibraryId);
    TSet<FString> Bindings;
    for(const auto& Section:*GConfig->FindConfigFile(MachineConfig()))
        if(GetBinding(Section.Key).LibraryId==LibraryId) Bindings.Add(Section.Key);
    TArray<FString> Remove;
    for(const auto& Section:*GConfig->FindConfigFile(ValidationConfig()))
        for(const auto& Binding:Bindings) if(Section.Key.StartsWith(Binding+TEXT("|"))) { Remove.Add(Section.Key); break; }
    for(const auto& Section:Remove) GConfig->EmptySection(*Section,ValidationConfig());
    GConfig->FindConfigFile(ValidationConfig())->Write(ValidationConfig());
    OnResultsChanged.Broadcast();
}
void URE2UESubsystem::SetOverridePreference(bool bEnabled) { GConfig->SetBool(TEXT("Import"),TEXT("Override"),bEnabled,ProjectConfig()); GConfig->FindConfigFile(ProjectConfig())->Write(ProjectConfig()); }
bool URE2UESubsystem::GetOverridePreference() const { bool Value=false; GConfig->GetBool(TEXT("Import"),TEXT("Override"),Value,ProjectConfig()); return Value; }
FString URE2UESubsystem::StartValidate(const FREOperationRequest& Request) { return Start(Request,false); }
FString URE2UESubsystem::StartImport(const FREOperationRequest& Request) { return Start(Request,true); }
FString URE2UESubsystem::Start(const FREOperationRequest& Request,bool bImport)
{
    auto Job=MakeShared<FREJob>(); Job->Request=Request; Job->bImport=bImport;
    Job->Result.Id=FGuid::NewGuid().ToString(EGuidFormats::Digits); Service->Jobs.Add(Job);
    auto Invalid=[&](const FString& Reason) { Job->Result.State=ERETaskState::InvalidRequest; Job->Result.Message=TEXT("InvalidRequest: ")+Reason; return Job->Result.Id; };
    if(Request.LibraryId.IsEmpty() || Request.BindingId.IsEmpty() || Request.AssetKeys.IsEmpty()) return Invalid(TEXT("需要 LibraryId、BindingId 与 AssetKeys"));
    if(Request.LibraryId.Contains(TEXT("/")) || Request.LibraryId.Contains(TEXT("\\")) || Request.LibraryId.Contains(TEXT(".."))) return Invalid(TEXT("非法库 ID"));
    if(bImport && !IsTargetDirectory(Request.Mode==EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot)) return Invalid(TEXT("需要 /Game 下的明确导入目标"));
    if(bImport && Request.bPlace && Request.Placement.ContainsNaN()) return Invalid(TEXT("无效放置变换"));
    if(auto* Existing=Service->Libraries.Find(Request.LibraryId)) Job->Library=*Existing;
    else
    {
        const FString Path=FString(FPlatformProcess::UserSettingsDir())/TEXT("RE2UE/Libraries")/(Request.LibraryId+TEXT(".reassetlib"));
        Job->Library=MakeShared<FREAssetLibrary>(); Job->Library->Id=Request.LibraryId; Job->Library->PackagePath=Path;
        FString Error;
        if(!Job->Library->ReadCache(Path+TEXT(".index")))
        {
            if(!Job->Library->Load(Path,Request.LibraryId,Error)) return Invalid(Error);
            Job->Library->SaveCache(Path+TEXT(".index"));
            InvalidateLibrary(Request.LibraryId);
        }
        RegisterLibrary(Job->Library);
    }
    Job->Binding=GetBinding(Request.BindingId);
    if(Job->Binding.Root.IsEmpty()) { Job->Binding.LibraryId=Request.LibraryId; Job->Binding.Game=Job->Library->Game; Job->Binding.Platform=TEXT("stm"); }
    TSet<FString> Unique;
    for(const FString& Key:Request.AssetKeys)
    {
        if(!Job->Library->ByKey.Contains(Key) || Unique.Contains(Key)) return Invalid(TEXT("条目键不存在或重复：")+Key);
        Unique.Add(Key); FREItemResult Item; Item.Key=Key; Job->Result.Items.Add(Item);
    }
    if(bImport && Request.bPlace)
    { Job->World=GEditor->GetEditorWorldContext().World(); if(Job->World.IsValid()) Job->Level=Job->World->GetCurrentLevel(); }
    Job->Result.Message=TEXT("已排队：")+(bImport ? (Request.Mode==EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot) : TEXT("Validate"));
    Job->Result.Phase=TEXT("排队"); Job->Result.Total=Request.AssetKeys.Num();
    return Job->Result.Id;
}
FRETaskResult URE2UESubsystem::GetTask(const FString& Id) const
{
    for(const auto& Job:Service->Jobs) if(Job->Result.Id==Id) return Job->Result;
    FRETaskResult Out; Out.Id=Id; Out.State=ERETaskState::InvalidRequest; Out.Message=TEXT("UnknownTask"); return Out;
}
bool URE2UESubsystem::CancelTask(const FString& Id)
{
    for(auto& Job:Service->Jobs) if(Job->Result.Id==Id && (Job->Result.State==ERETaskState::Preparing || Job->Result.State==ERETaskState::Running))
    { Job->bCancel=true; Job->Result.Message=TEXT("正在取消；已经开始保存的主资产会先完成"); return true; }
    return false;
}
FREItemResult URE2UESubsystem::GetEntryStatus(const FString& BindingId,const FString& Key) const
{
    FREItemResult Result; Result.Key=Key; auto Binding=GetBinding(BindingId);
    if(Binding.Root.IsEmpty()) { Result.Source=ERESourceState::Unconfigured; return Result; }
    const auto* Library=Service->Libraries.Find(Binding.LibraryId);
    if(!Library) return Result;
    const FString Section=CacheSection(BindingId,Key);
    FString Signature,Json;
    if(!GConfig->GetString(*Section,TEXT("Signature"),Signature,ValidationConfig()) || Signature!=BindingSignature(Binding,**Library)) return Result;
    TArray<FString> Files; GConfig->GetArray(*Section,TEXT("Files"),Files,ValidationConfig());
    for(const auto& File:Files)
    {
        FString SizeText,Rest,TicksText,Path;
        if(!File.Split(TEXT("|"),&SizeText,&Rest) || !Rest.Split(TEXT("|"),&TicksText,&Path)) return Result;
        if(IFileManager::Get().FileSize(*Path)!=FCString::Atoi64(*SizeText) || IFileManager::Get().GetTimeStamp(*Path).GetTicks()!=FCString::Atoi64(*TicksText)) return Result;
    }
    if(GConfig->GetString(*Section,TEXT("Result"),Json,ValidationConfig())) FJsonObjectConverter::JsonObjectStringToUStruct(Json,&Result);
    return Result;
}
TArray<FString> URE2UESubsystem::GetMappings(const FString& Key) const
{
    TArray<FString> Paths; GConfig->GetArray(*Key,TEXT("Targets"),Paths,MappingConfig());
    return Paths;
}
TArray<FREImportMapping> URE2UESubsystem::GetMappingDetails(const FString& Key) const
{
    check(IsInGameThread());
    TArray<FREImportMapping> Mappings;
    auto& Registry=FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    for (const FString& Target : GetMappings(Key))
    {
        FREImportMapping Mapping; Mapping.Target=Target;
        FString Json;
        if (GConfig->GetString(*Target,TEXT("Request"),Json,MappingConfig()))
        { FREOperationRequest Request; if(FJsonObjectConverter::JsonObjectStringToUStruct(Json,&Request)) Mapping.Mode=Request.Mode==EREImportMode::Flat?TEXT("Flat Import"):TEXT("Import"); }
        if (GConfig->GetString(*Target,TEXT("Source"),Json,MappingConfig())) FJsonObjectConverter::JsonObjectStringToUStruct(Json,&Mapping.Source);
        GConfig->GetString(*Target,TEXT("ExpectedClass"),Mapping.ExpectedClass,MappingConfig());
        GConfig->GetBool(*Target,TEXT("NeedsRecheck"),Mapping.bNeedsRecheck,MappingConfig());
        FREItemResult Imported;
        if (GConfig->GetString(*Target,TEXT("Result"),Json,MappingConfig()) && FJsonObjectConverter::JsonObjectStringToUStruct(Json,&Imported))
            for (const auto& Dependency : Imported.Assets)
            { bool bSuspect=false; GConfig->GetBool(*Dependency,TEXT("NeedsRecheck"),bSuspect,MappingConfig()); Mapping.bNeedsRecheck|=bSuspect; }
        const FAssetData Asset=Registry.GetAssetByObjectPath(FSoftObjectPath(Target+TEXT(".")+FPackageName::GetShortName(Target)));
        if (!Asset.IsValid()) Mapping.State=EREMappingState::Missing;
        else if (Mapping.ExpectedClass.IsEmpty()) Mapping.State=EREMappingState::Unrecorded;
        else Mapping.State=Asset.AssetClassPath.ToString()==Mapping.ExpectedClass?EREMappingState::Valid:EREMappingState::WrongType;
        Mappings.Add(MoveTemp(Mapping));
    }
    return Mappings;
}

static void AddMappingIssues(FREItemResult& Result,const TArray<FREImportMapping>& Mappings)
{
    for (const auto& Mapping : Mappings)
    {
        FString Reason;
        if (Mapping.State==EREMappingState::Missing) Reason=TEXT("已记录的 UE 主资产已缺失");
        else if (Mapping.State==EREMappingState::WrongType) Reason=TEXT("UE 主资产类型与导入记录不符");
        if (Mapping.bNeedsRecheck) Reason+=TEXT("；此前覆盖未完整成功，需重新导入");
        if (Reason.IsEmpty()) continue;
        const auto PreviousCheck=Result.Check;
        RE2UE::Issue(Result,TEXT("MappingNeedsAttention"),TEXT("Mapping"),Mapping.Target,Reason,TEXT("确认目标后重新导入；来源检查不会清除覆盖疑点"),false);
        if (PreviousCheck==ERECheckState::Unchecked || PreviousCheck==ERECheckState::Unsupported) Result.Check=PreviousCheck;
    }
}

bool URE2UESubsystem::Tick(float)
{
    TSharedPtr<FREJob> Job;
    for(const auto& Candidate:Service->Jobs) if(Candidate->Result.State==ERETaskState::Preparing || Candidate->Result.State==ERETaskState::Running) { Job=Candidate; break; }
    if(!Job) return true;
    auto Finish=[&](bool bCancelled)
    {
        Job->Result.State=bCancelled?ERETaskState::Cancelled:ERETaskState::Completed; Job->Result.Progress=1;
        Job->Result.Phase=bCancelled?TEXT("已取消"):TEXT("已完成"); Job->Result.Current=Job->Next;
        int32 Imported=0,Skipped=0,Failed=0,Validated=0,Cancelled=0;
        for(auto& Item:Job->Result.Items)
        {
            if(Item.Outcome==EREItemOutcome::Pending) Item.Outcome=EREItemOutcome::Cancelled;
            Imported+=Item.Outcome==EREItemOutcome::Imported; Skipped+=Item.Outcome==EREItemOutcome::Skipped;
            Failed+=Item.Outcome==EREItemOutcome::Failed; Validated+=Item.Outcome==EREItemOutcome::Validated; Cancelled+=Item.Outcome==EREItemOutcome::Cancelled;
        }
        Job->Result.Message=FString::Printf(TEXT("导入 %d · 验证 %d · 跳过 %d · 失败 %d · 取消 %d"),Imported,Validated,Skipped,Failed,Cancelled);
        if(!GConfig->FindConfigFile(ValidationConfig())->Write(ValidationConfig()) || !GConfig->FindConfigFile(MappingConfig())->Write(MappingConfig()))
            Job->Result.Message+=TEXT("；验证或映射记录保存失败");
        FString Json; FJsonObjectConverter::UStructToJsonObjectString(Job->Result,Json);
        if(!FFileHelper::SaveStringToFile(Json,*(FPaths::ProjectSavedDir()/TEXT("RE2UE/Tasks")/(Job->Result.Id+TEXT(".json")))))
            Job->Result.Message+=TEXT("；任务报告保存失败");
        Job->Prepared.Reset();
        OnResultsChanged.Broadcast();
    };
    if(!Job->bStarted)
    {
        if(Job->bCancel) { Finish(true); return true; }
        Job->bStarted=true;
        Job->Result.Phase=TEXT("准备：读取与解析来源");
        TArray<FREPreparedAsset> Seeds; Seeds.SetNum(Job->Request.AssetKeys.Num());
        RE2UE::FREPrepareReuse Reuse; Reuse.Request=Job->Request;
        if(Job->bImport && !Job->Request.bReplaceExisting)
        {
            TArray<FAssetData> Assets;
            auto& Registry=FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
            Registry.GetAssetsByPath(FName(Job->Request.Mode==EREImportMode::Flat?Job->Request.FlatTarget:Job->Request.ImportRoot),Assets,true);
            for(const auto& Asset:Assets)
            {
                if(Asset.AssetClassPath==UTexture2D::StaticClass()->GetClassPathName()) Reuse.Textures.Add(Asset.PackageName.ToString());
                if(Asset.AssetClassPath==UMaterialInstanceConstant::StaticClass()->GetClassPathName()) Reuse.Materials.Add(Asset.PackageName.ToString());
            }
        }
        for(int32 I=0;I<Seeds.Num();++I)
        {
            const auto& Entry=*Job->Library->ByKey.FindChecked(Job->Request.AssetKeys[I]); auto& Seed=Seeds[I]; Seed.Result.Key=Entry.Key;
            if(!Job->bImport && !Job->Request.bRecheck)
            {
                auto Cached=GetEntryStatus(Job->Binding.Id,Entry.Key);
                if(Cached.Check!=ERECheckState::Unchecked && !Cached.Issues.ContainsByPredicate([](const auto& Issue){return Issue.Code==TEXT("KeptDependency");})) { Seed.Result=Cached; continue; }
            }
            if(Job->bImport && !Job->Request.bReplaceExisting && (Entry.Type==TEXT("mesh") || Entry.Type==TEXT("tex")))
            {
                TArray<TPair<FString,UClass*>> Candidates;
                if(Entry.Type==TEXT("tex")) Candidates.Emplace(RE2UE::TargetPackage(Job->Request,Entry.Path,TEXT("T_")),UTexture2D::StaticClass());
                else
                {
                    Candidates.Emplace(RE2UE::TargetPackage(Job->Request,Entry.Path,TEXT("SM_")),UStaticMesh::StaticClass());
                    Candidates.Emplace(RE2UE::TargetPackage(Job->Request,Entry.Path,TEXT("SK_")),USkeletalMesh::StaticClass());
                }
                int32 Matches=0;
                for(const auto& Candidate:Candidates) if(UObject* Existing=RE2UE::ExistingAsset(Candidate.Key))
                {
                    ++Matches;
                    if(Existing->GetClass()!=Candidate.Value) RE2UE::Issue(Seed.Result,TEXT("TypeConflict"),TEXT("Preflight"),Candidate.Key,TEXT("目标已有不同类型资产"),TEXT("选择其他目录"));
                    else { Seed.Result.MainAsset=Candidate.Key; Seed.Result.Outcome=EREItemOutcome::Skipped; }
                }
                if(Matches>1) RE2UE::Issue(Seed.Result,TEXT("AmbiguousTarget"),TEXT("Preflight"),Entry.Path,TEXT("同时存在静态和骨骼主资产目标"),TEXT("选择其他导入目录或开启 Override 后按源类型更新"));
                if(Seed.Result.Outcome==EREItemOutcome::Skipped)
                { RE2UE::Issue(Seed.Result,TEXT("KeptExisting"),TEXT("Import"),Seed.Result.MainAsset,TEXT("保留已有主资产；未读取来源或依赖"),TEXT("需要更新时开启 Override"),false); Seed.Result.Check=ERECheckState::Unchecked; }
            }
        }
        Job->Preparing=Async(EAsyncExecution::ThreadPool,[Job,Seeds=MoveTemp(Seeds),Reuse=MoveTemp(Reuse)]() mutable
        {
            for(int32 I=0;I<Seeds.Num();++I)
            {
                if(Job->bCancel) break;
                if(Seeds[I].Result.Outcome==EREItemOutcome::Pending)
                    Seeds[I]=RE2UE::Prepare(*Job->Library,*Job->Library->ByKey.FindChecked(Job->Request.AssetKeys[I]),Job->Binding,Job->bImport,Job->bImport&&!Job->Request.bReplaceExisting?&Reuse:nullptr);
                Job->PreparedCount=I+1;
            }
            return Seeds;
        });
        return true;
    }
    if(Job->Preparing.IsValid())
    {
        if(!Job->Preparing.IsReady())
        {
            Job->Result.Current=Job->PreparedCount.Load();
            Job->Result.Progress=float(Job->Result.Current)/Job->Result.Total;
            Job->Result.Message=FString::Printf(TEXT("%s · %d / %d"),*Job->Result.Phase,Job->Result.Current,Job->Result.Total);
            return true;
        }
        Job->Prepared=Job->Preparing.Consume();
        for(int32 I=0;I<Job->Prepared.Num();++I) Job->Result.Items[I]=Job->Prepared[I].Result;
        if(Job->bCancel) { for(auto& Item:Job->Result.Items) if(Item.Outcome==EREItemOutcome::Validated) Item.Outcome=EREItemOutcome::Cancelled; Finish(true); return true; }
        Job->Result.State=ERETaskState::Running;
        Job->Result.Phase=Job->bImport?TEXT("创建与保存资产"):TEXT("发布检查结果"); Job->Result.Progress=0; Job->Result.Current=0;
        Job->Result.Message=FString::Printf(TEXT("%s · 0 / %d"),*Job->Result.Phase,Job->Result.Total);
        // Preserve source checks before target preflight can add destination errors.
        for(const auto& Prepared:Job->Prepared)
        {
            if(!Prepared.Files.IsEmpty() || Prepared.Result.Check==ERECheckState::Unsupported)
            {
                const FString Section=CacheSection(Job->Binding.Id,Prepared.Result.Key); FString Json; FJsonObjectConverter::UStructToJsonObjectString(Prepared.Result,Json,0,0,0,nullptr,false);
                GConfig->SetString(*Section,TEXT("Signature"),*BindingSignature(Job->Binding,*Job->Library),ValidationConfig());
                GConfig->SetString(*Section,TEXT("Result"),*Json,ValidationConfig());
                TArray<FString> Files; for(const auto& File:Prepared.Files) Files.Add(FString::Printf(TEXT("%lld|%lld|%s"),File.Size,File.Modified.GetTicks(),*File.Path));
                GConfig->SetArray(*Section,TEXT("Files"),Files,ValidationConfig());
            }
        }
        // Preflight all target identities before writing the first object in a batch.
        TMap<FString,TPair<FString,int32>> Targets;
        for(int32 I=0;Job->bImport && I<Job->Prepared.Num();++I)
        {
            auto& P=Job->Prepared[I]; if(P.Result.Outcome!=EREItemOutcome::Validated) continue;
            for(const auto& Target:RE2UE::Targets(P,Job->Request))
            {
                if(const auto* Old=Targets.Find(Target.Package);Old && Old->Key!=Target.Identity)
                {
                    RE2UE::Issue(P.Result,TEXT("BatchTargetCollision"),TEXT("Preflight"),Target.Package,TEXT("同批不同来源映射到相同目标"),TEXT("选择原路径模式或分开目标目录"));
                    RE2UE::Issue(Job->Prepared[Old->Value].Result,TEXT("BatchTargetCollision"),TEXT("Preflight"),Target.Package,TEXT("同批不同来源映射到相同目标"),TEXT("选择原路径模式或分开目标目录"));
                }
                else Targets.Add(Target.Package,{Target.Identity,I});
            }
        }
        return true;
    }
    if(Job->bCancel) { for(int32 I=Job->Next;I<Job->Result.Items.Num();++I) if(Job->Result.Items[I].Outcome==EREItemOutcome::Validated) Job->Result.Items[I].Outcome=EREItemOutcome::Cancelled; Finish(true); return true; }
    if(Job->Next>=Job->Prepared.Num()) { Finish(false); return true; }
    auto& Prepared=Job->Prepared[Job->Next]; FREItemResult Result=Prepared.Result;
    if(Job->bImport && Result.Outcome==EREItemOutcome::Validated)
        RE2UE::ImportPrepared(Prepared,Job->Request,Job->CompletedDependencies,Result);
    if(Job->bImport && Result.Outcome==EREItemOutcome::Imported)
    {
        TArray<FString> Paths; GConfig->GetArray(*Result.Key,TEXT("Targets"),Paths,MappingConfig()); Paths.AddUnique(Result.MainAsset);
        GConfig->SetArray(*Result.Key,TEXT("Targets"),Paths,MappingConfig());
        FString Json; FJsonObjectConverter::UStructToJsonObjectString(Result,Json,0,0,0,nullptr,false);
        GConfig->SetString(*Result.MainAsset,TEXT("Result"),*Json,MappingConfig());
        FJsonObjectConverter::UStructToJsonObjectString(Job->Request,Json,0,0,0,nullptr,false);
        GConfig->SetString(*Result.MainAsset,TEXT("Request"),*Json,MappingConfig());
        FREImportSource Source;
        const auto& Entry=*Job->Library->ByKey.FindChecked(Result.Key);
        Source.Game=Job->Library->Game; Source.LibraryRevision=Job->Library->Revision; Source.LibraryVersions=Job->Library->Versions;
        Source.BindingId=Job->Binding.Id; Source.Root=Job->Binding.Root; Source.Platform=Job->Binding.Platform;
        Source.PlatformVariant=Entry.Platform; Source.Language=Entry.Language; Source.SourcePath=Prepared.Source; Source.UsedVersions=Prepared.Result.UsedVersions;
        FJsonObjectConverter::UStructToJsonObjectString(Source,Json,0,0,0,nullptr,false);
        GConfig->SetString(*Result.MainAsset,TEXT("Source"),*Json,MappingConfig());
        const auto Asset=FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssetByObjectPath(FSoftObjectPath(Result.MainAsset+TEXT(".")+FPackageName::GetShortName(Result.MainAsset)));
        GConfig->SetString(*Result.MainAsset,TEXT("ExpectedClass"),*Asset.AssetClassPath.ToString(),MappingConfig());
        GConfig->SetBool(*Result.MainAsset,TEXT("NeedsRecheck"),false,MappingConfig());
        if (Job->Request.bReplaceExisting) for (const auto& Target : Result.Assets) GConfig->SetBool(*Target,TEXT("NeedsRecheck"),false,MappingConfig());
    }
    else if(Job->bImport && Result.Outcome==EREItemOutcome::Failed && Job->Request.bReplaceExisting)
    {
        for(const auto& Target:RE2UE::Targets(Prepared,Job->Request)) GConfig->SetBool(*Target.Package,TEXT("NeedsRecheck"),true,MappingConfig());
    }
    if(Job->bImport && Job->Request.bPlace && (Result.Outcome==EREItemOutcome::Imported || Result.Outcome==EREItemOutcome::Skipped))
    {
        UWorld* Current=GEditor->GetEditorWorldContext().World();
        if(!Job->World.IsValid() || !Job->Level.IsValid() || Job->World.Get()!=Current || Current->GetCurrentLevel()!=Job->Level.Get()) Result.PlacementResult=TEXT("资产保留；目标关卡已改变，未放置");
        else
        {
            UObject* Asset=RE2UE::ExistingAsset(Result.MainAsset);
            if(auto* Mesh=Cast<UStaticMesh>(Asset))
            {
                auto* Actor=Cast<AStaticMeshActor>(GEditor->AddActor(Job->Level.Get(),AStaticMeshActor::StaticClass(),Job->Request.Placement));
                if(Actor) { Actor->GetStaticMeshComponent()->SetStaticMesh(Mesh); Actor->SetActorLabel(Mesh->GetName()); Result.PlacementResult=TEXT("已放置静态网格"); }
            }
            else if(auto* SkinnedMesh=Cast<USkeletalMesh>(Asset))
            {
                auto* Actor=Cast<ASkeletalMeshActor>(GEditor->AddActor(Job->Level.Get(),ASkeletalMeshActor::StaticClass(),Job->Request.Placement));
                if(Actor) { Actor->GetSkeletalMeshComponent()->SetSkeletalMeshAsset(SkinnedMesh); Actor->SetActorLabel(SkinnedMesh->GetName()); Result.PlacementResult=TEXT("已放置骨骼网格"); }
            }
            if(Result.PlacementResult.IsEmpty()) Result.PlacementResult=TEXT("资产保留；当前资源无法放置或 Actor 创建失败");
        }
    }
    if (!Job->bImport) AddMappingIssues(Result,GetMappingDetails(Result.Key));
    Job->Result.Items[Job->Next]=MoveTemp(Result); ++Job->Next;
    Job->Result.Current=Job->Next;
    OnResultsChanged.Broadcast();
    Job->Result.Progress=float(Job->Next)/Job->Prepared.Num(); return true;
}
