#include "REAssetBuilder.h"
#include "REMeshBuilder.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Materials/MaterialInstanceConstant.h"
#include "EditorFramework/AssetImportData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetCompilingManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/SavePackage.h"
#include "ObjectTools.h"

UObject* RE2UE::ExistingAsset(const FString& Package)
{
    const FString ObjectPath=Package+TEXT(".")+FPackageName::GetShortName(Package);
    if (UObject* Loaded=FindObject<UObject>(nullptr,*ObjectPath)) return Loaded;
    return FPackageName::DoesPackageExist(Package) ? LoadObject<UObject>(nullptr,*ObjectPath) : nullptr;
}
TArray<FREAssetTarget> RE2UE::Targets(const FREPreparedAsset& P,const FREOperationRequest& R)
{
    TArray<FREAssetTarget> Out;
    for (const auto& T:P.Textures) Out.Add({TargetPackage(R,T.LogicalPath,TEXT("T_")),T.Identity+(T.bSRGB?TEXT("|color"):TEXT("|data")),UTexture2D::StaticClass()});
    for (const auto& M:P.Materials)
    {
        FString Logical=FPaths::GetPath(P.LogicalPath)/(M.Data.Name+TEXT(".material"));
        Out.Add({TargetPackage(R,Logical,TEXT("MI_")),P.LogicalPath+TEXT("|")+M.Data.Name,UMaterialInstanceConstant::StaticClass()});
    }
    if (P.Type==TEXT("mesh"))
    {
        const bool bSkinned=!P.Mesh.Bones.IsEmpty();
        if(bSkinned) Out.Add({TargetPackage(R,P.LogicalPath,TEXT("SKEL_")),P.Source+TEXT("|skeleton"),USkeleton::StaticClass()});
        Out.Add({TargetPackage(R,P.LogicalPath,bSkinned?TEXT("SK_"):TEXT("SM_")),P.Source,bSkinned?USkeletalMesh::StaticClass():UStaticMesh::StaticClass()});
    }
    return Out;
}

bool RE2UE::ImportPrepared(FREPreparedAsset& P,const FREOperationRequest& R,TSet<FString>& Completed,FREItemResult& Result)
{
    if(P.Type==TEXT("mdf2")) { Issue(Result,TEXT("ImportFromMesh"),TEXT("Import"),P.Source,TEXT("独立 MDF 请从关联 MESH 导入"),TEXT("选择关联 MESH")); return false; }
    const auto Plan=Targets(P,R);
    for(const auto& T:P.Textures) if(T.bReuseExisting && !ExistingAsset(TargetPackage(R,T.LogicalPath,TEXT("T_"))))
    { Issue(Result,TEXT("DependencyChanged"),TEXT("Preflight"),T.LogicalPath,TEXT("准备阶段复用的贴图已被移除"),TEXT("重新发起导入")); return false; }
    for(const auto& M:P.Materials) if(M.bReuseExisting && !ExistingAsset(TargetPackage(R,FPaths::GetPath(P.LogicalPath)/(M.Data.Name+TEXT(".material")),TEXT("MI_"))))
    { Issue(Result,TEXT("DependencyChanged"),TEXT("Preflight"),M.Data.Name,TEXT("准备阶段复用的材质已被移除"),TEXT("重新发起导入")); return false; }
    TMap<FString,FString> Identities;
    for (const auto& Target:Plan)
    {
        FText Reason;
        if (!(Target.Package.StartsWith(TEXT("/Game/"))) || !FPackageName::IsValidLongPackageName(Target.Package,false,&Reason))
        { Issue(Result,TEXT("InvalidTarget"),TEXT("Preflight"),Target.Package,Reason.ToString(),TEXT("选择 /Game 下可写目录")); return false; }
        const FString* Identity=Identities.Find(Target.Package);
        if(Identity && *Identity!=Target.Identity)
        { Issue(Result,TEXT("TargetCollision"),TEXT("Preflight"),Target.Package,TEXT("不同来源映射到相同目标"),TEXT("改用原目录导入或选择不同目标")); return false; }
        Identities.Add(Target.Package,Target.Identity);
        UObject* Existing=ExistingAsset(Target.Package);
        if(Existing && Existing->GetClass()!=Target.Class)
        { Issue(Result,TEXT("TypeConflict"),TEXT("Preflight"),Target.Package,TEXT("目标已有不同类型资产"),TEXT("选择其他目录；不会自动编号或删除已有资产")); return false; }
        const FString Filename=FPackageName::LongPackageNameToFilename(Target.Package,FPackageName::GetAssetPackageExtension());
        if(IFileManager::Get().IsReadOnly(*Filename) && (!Existing || R.bReplaceExisting))
        { Issue(Result,TEXT("ReadOnlyTarget"),TEXT("Preflight"),Target.Package,TEXT("目标文件只读"),TEXT("检出文件或选择可写目录")); return false; }
    }
    const FString MainPackage=Plan.Last().Package;
    if(!R.bReplaceExisting && ExistingAsset(MainPackage))
    { Result.MainAsset=MainPackage; Result.Outcome=EREItemOutcome::Skipped; Issue(Result,TEXT("KeptExisting"),TEXT("Import"),MainPackage,TEXT("保留已有主资产，未检查内容是否与源一致"),TEXT("需要更新时开启 Override"),false); return true; }
    UMaterialInterface* Parents[2]={nullptr,nullptr};
    if(!P.Materials.IsEmpty())
    {
        Parents[0]=LoadObject<UMaterialInterface>(nullptr,TEXT("/RE2UE/Materials/M_DD2BasicV1_NRMR.M_DD2BasicV1_NRMR"));
        Parents[1]=LoadObject<UMaterialInterface>(nullptr,TEXT("/RE2UE/Materials/M_DD2BasicV1_NRRA.M_DD2BasicV1_NRRA"));
        if(!Parents[0] || !Parents[1]) { Issue(Result,TEXT("MissingMotherMaterial"),TEXT("Preflight"),TEXT("/RE2UE/Materials"),TEXT("插件母材质缺失"),TEXT("修复插件内容安装")); return false; }
    }
    TArray<UObject*> Created, Modified, ToSave;
    auto Acquire=[&](const FString& Package,UClass* Class,bool& bWrite)->UObject*
    {
        UObject* Object=ExistingAsset(Package);
        bWrite=!Object || (R.bReplaceExisting && !Completed.Contains(Package));
        if(!Object)
        {
            Object=NewObject<UObject>(CreatePackage(*Package),Class,FName(FPackageName::GetShortName(Package)),RF_Public|RF_Standalone|RF_Transactional);
            Created.Add(Object); FAssetRegistryModule::AssetCreated(Object);
        }
        else if(bWrite) { Object->Modify(); Modified.Add(Object); }
        if(bWrite) ToSave.AddUnique(Object);
        Result.Assets.AddUnique(Package);
        return Object;
    };
    auto Fail=[&](const FString& Path,const FString& Message)->bool
    {
        Issue(Result,TEXT("ImportFailed"),TEXT("BuildOrSave"),Path,Message,TEXT("修正问题后重新导入；参阅受影响对象清单"));
        // Walk only the graph touched by this import. Existing objects are never
        // rolled back; keep the new dependencies they actually reference.
        TArray<UObject*> Referencers=Modified;
        TSet<UObject*> Retained;
        for(int32 Index=0;Index<Referencers.Num();++Index)
        {
            TArray<UObject*> References;
            FReferenceFinder Finder(References,nullptr,false,true,false,true);
            Finder.FindReferences(Referencers[Index]);
            for(UObject* Reference:References) if(Created.Contains(Reference) && !Retained.Contains(Reference))
            { Retained.Add(Reference); Referencers.Add(Reference); }
        }
        TArray<UObject*> Discard;
        TArray<FString> DiscardPackages;
        for(UObject* Object:Created)
        {
            if(Retained.Contains(Object)) Issue(Result,TEXT("RetainedDependency"),TEXT("Cleanup"),Object->GetPathName(),TEXT("保留已修改对象实际引用的新依赖"),TEXT("与受影响资产一起核对"),false);
            else { Discard.Add(Object); DiscardPackages.Add(Object->GetOutermost()->GetName()); }
        }
        for(UObject* Object:Modified) Issue(Result,TEXT("ModifiedNotRolledBack"),TEXT("Cleanup"),Object->GetPathName(),TEXT("已有对象已修改，可能未保存或部分保存；未回滚"),TEXT("核对后重试导入"),false);
        if(!Discard.IsEmpty()) ObjectTools::ForceDeleteObjects(Discard,false);
        for(const auto& Package:DiscardPackages) if(FPackageName::DoesPackageExist(Package) || ExistingAsset(Package))
            Issue(Result,TEXT("CleanupResidual"),TEXT("Cleanup"),Package,TEXT("新增资产未能清理"),TEXT("检查残留资产"),false);
        return false;
    };
    TMap<FString,UTexture2D*> Textures;
    for(const auto& T:P.Textures)
    {
        const FString Package=TargetPackage(R,T.LogicalPath,TEXT("T_")); bool bWrite;
        auto* Texture=CastChecked<UTexture2D>(Acquire(Package,UTexture2D::StaticClass(),bWrite));
        Textures.Add(T.LogicalPath,Texture);
        if(!bWrite) continue;
        Texture->PreEditChange(nullptr); Texture->Source.Init(T.Image);
        Texture->SRGB=T.bSRGB; Texture->CompressionSettings=TC_BC7;
        Texture->MipGenSettings=TMGS_FromTextureGroup; Texture->CompressionNoAlpha=false;
        if(!Texture->AssetImportData) Texture->AssetImportData=NewObject<UAssetImportData>(Texture);
        Texture->AssetImportData->Update(T.UsedSource);
        if(T.BaseSource!=T.UsedSource) Texture->AssetImportData->AddFileName(T.BaseSource,1,TEXT("Base TEX"));
        Texture->PostEditChange(); Texture->MarkPackageDirty();
    }
    TArray<UMaterialInterface*> Materials;
    for(const auto& M:P.Materials)
    {
        const FString Logical=FPaths::GetPath(P.LogicalPath)/(M.Data.Name+TEXT(".material")); bool bWrite;
        auto* Material=CastChecked<UMaterialInstanceConstant>(Acquire(TargetPackage(R,Logical,TEXT("MI_")),UMaterialInstanceConstant::StaticClass(),bWrite));
        Materials.Add(Material); if(!bWrite) continue;
        Material->PreEditChange(nullptr); Material->ClearParameterValuesEditorOnly();
        Material->SetParentEditorOnly(Parents[M.bNRRA?1:0]);
        Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseMap")),Textures.FindChecked(M.BaseTexture));
        Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("PackedMap")),Textures.FindChecked(M.NormalTexture));
        auto Scalar=[&](const TCHAR* Name,float Default)->float { const auto* Value=M.Data.Parameters.Find(Name); return Value && Value->Num()==1 ? (*Value)[0] : Default; };
        if(const auto* Color=M.Data.Parameters.Find(TEXT("BaseColor"));Color && Color->Num()==4)
            Material->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColor")),FLinearColor((*Color)[0],(*Color)[1],(*Color)[2],(*Color)[3]));
        FLinearColor Tiling(1,1,0,0);
        if(const auto* UV=M.Data.Parameters.Find(TEXT("UV_Tiling_Offset"));UV && UV->Num()==4) Tiling=FLinearColor((*UV)[0],(*UV)[1],(*UV)[2],(*UV)[3]);
        Tiling.R*=Scalar(TEXT("UV_Tiling"),1); Tiling.G*=Scalar(TEXT("UV_Tiling"),1);
        Material->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UVTilingOffset")),Tiling);
        float Secondary=Scalar(TEXT("BaseLayer_UseSecondaryUV"),0);
        if(Secondary>.5f && P.Mesh.UVChannels<2)
        { Secondary=0; Issue(Result,TEXT("MissingSecondaryUV"),TEXT("Material"),Logical,TEXT("该基础层指定 UV1，但网格仅含 UV0；基础近似使用 UV0"),TEXT("Dirt 等分层效果后续还原"),false); }
        Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseUV1")),Secondary);
        Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("RoughnessScale")),Scalar(TEXT("Roughness"),1));
        auto& Overrides=Material->BasePropertyOverrides;
        Overrides.bOverride_BlendMode=true; Overrides.BlendMode=M.bMasked?BLEND_Masked:BLEND_Opaque;
        Overrides.bOverride_TwoSided=true; Overrides.TwoSided=M.bTwoSided;
        Overrides.bOverride_OpacityMaskClipValue=true; Overrides.OpacityMaskClipValue=Scalar(TEXT("AlphaTestRef"),.5f);
        Material->PostEditChange(); Material->MarkPackageDirty();
    }
    if(P.Type==TEXT("mesh"))
    {
        FString Error; bool bWrite;
        if(P.Mesh.Bones.IsEmpty())
        {
            auto* Mesh=CastChecked<UStaticMesh>(Acquire(MainPackage,UStaticMesh::StaticClass(),bWrite));
            if(!BuildStatic(Mesh,P.Mesh,Materials,P.Source,Error)) return Fail(MainPackage,Error);
        }
        else
        {
            bool bWriteSkeleton;
            auto* Skeleton=CastChecked<USkeleton>(Acquire(TargetPackage(R,P.LogicalPath,TEXT("SKEL_")),USkeleton::StaticClass(),bWriteSkeleton));
            auto* Mesh=CastChecked<USkeletalMesh>(Acquire(MainPackage,USkeletalMesh::StaticClass(),bWrite));
            if(!BuildSkeletal(Mesh,Skeleton,P.Mesh,Materials,P.Source,Error,bWriteSkeleton)) return Fail(MainPackage,Error);
        }
    }
    FAssetCompilingManager::Get().FinishCompilationForObjects(ToSave);
    for(UObject* Object:ToSave)
    {
        UPackage* Package=Object->GetOutermost();
        const FString Filename=FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension());
        FSavePackageArgs Args; Args.TopLevelFlags=RF_Public|RF_Standalone; Args.SaveFlags=SAVE_NoError;
        if(!UPackage::SavePackage(Package,Object,*Filename,Args)) return Fail(Package->GetName(),TEXT("UE 保存资产失败"));
    }
    for(const auto& Target:Plan) Completed.Add(Target.Package);
    Result.MainAsset=MainPackage; Result.Outcome=EREItemOutcome::Imported;
    return true;
}
