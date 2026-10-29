#include "REValidation.h"
#include "Import/RETextureDecoder.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "ObjectTools.h"

void RE2UE::Issue(FREItemResult& Result, const FString& Code, const FString& Stage, const FString& Path, const FString& Message, const FString& Action, bool bBlocking)
{
    FREIssue I; I.Code=Code; I.Stage=Stage; I.Path=Path; I.Message=Message; I.Action=Action;
    Result.Issues.Add(MoveTemp(I));
    if (bBlocking) { Result.Check=ERECheckState::Blocked; Result.Outcome=EREItemOutcome::Failed; }
    else if (Result.Check!=ERECheckState::Blocked) Result.Check=ERECheckState::Warning;
}

FString RE2UE::TargetPackage(const FREOperationRequest& Request, const FString& LogicalPath, const FString& Prefix)
{
    FString Directory=Request.Mode==EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot/FPaths::GetPath(LogicalPath);
    TArray<FString> Parts; Directory.ParseIntoArray(Parts,TEXT("/"),true);
    Directory.Reset(); for (auto& Part:Parts) Directory+=TEXT("/")+ObjectTools::SanitizeObjectName(Part);
    return Directory/(Prefix+ObjectTools::SanitizeObjectName(FPaths::GetBaseFilename(LogicalPath)));
}

FREPreparedAsset RE2UE::Prepare(const FREAssetLibrary& Library, const FREAssetEntry& Entry, const FRESourceBinding& Binding, bool bDecode, const FREPrepareReuse* Reuse)
{
    FREPreparedAsset Out; Out.Result.Key=Entry.Key; Out.Type=Entry.Type; Out.LogicalPath=Entry.Path;
    auto Block=[&](const FString& Code,const FString& Path,const FString& Message)
    { Issue(Out.Result,Code,TEXT("Validate"),Path,Message,TEXT("修正对应来源或绑定后重新检查")); };
    if (Entry.Type!=TEXT("mesh") && Entry.Type!=TEXT("mdf2") && Entry.Type!=TEXT("tex"))
    { Block(TEXT("UnsupportedType"),Entry.Path,TEXT("首轮未支持此资源类型")); Out.Result.Check=ERECheckState::Unsupported; return Out; }
    if (Binding.Root.IsEmpty())
    { Out.Result.Source=ERESourceState::Unconfigured; Block(TEXT("Unconfigured"),Entry.Path,TEXT("请绑定已有解压目录")); return Out; }
    if (Binding.LibraryId!=Library.Id || Binding.Game!=Library.Game || Binding.Platform!=TEXT("stm"))
    { Block(TEXT("BindingMismatch"),Binding.Root,TEXT("库、游戏或平台绑定不匹配；首轮支持 DD2 / stm")); return Out; }
    if (Library.Game!=TEXT("DD2") || Library.Versions.FindRef(TEXT("MESH_VERSION"))!=TEXT("240423143") || Library.Versions.FindRef(TEXT("MDF2_VERSION"))!=TEXT("40") || Library.Versions.FindRef(TEXT("TEX_VERSION"))!=TEXT("760230703"))
    { Block(TEXT("UnsupportedProfile"),Entry.Path,TEXT("首轮仅支持已验证的 DD2 MESH240423143 / MDF40 / TEX760230703")); Out.Result.Check=ERECheckState::Unsupported; return Out; }
    FString Error;
    if (!Library.SourcePath(Entry,Binding.Root,Binding.Platform,Out.Source,Error)) { Block(TEXT("SourcePath"),Entry.Path,Error); return Out; }
    auto Read=[&](const FString& Path,TArray<uint8>& Bytes)->bool
    {
        FREFileStamp Stamp; Stamp.Path=Path; Stamp.Size=IFileManager::Get().FileSize(*Path); Stamp.Modified=IFileManager::Get().GetTimeStamp(*Path); Out.Files.Add(Stamp);
        FREDependencyInfo Dependency; Dependency.Path=Path; Dependency.bChecked=true; Dependency.bAvailable=Stamp.Size>=0;
        Dependency.Reason=Dependency.bAvailable?TEXT("必需源文件已找到"):TEXT("缺少指定版本的必需文件");
        Out.Result.Dependencies.Add(MoveTemp(Dependency));
        if (Stamp.Size<0) { Block(TEXT("MissingSource"),Path,TEXT("缺少指定版本文件，不会自动使用其他版本")); return false; }
        if (!FFileHelper::LoadFileToArray(Bytes,*Path)) { Block(TEXT("ReadFailed"),Path,TEXT("无法读取源文件")); return false; }
        for (const auto& Version : Library.Versions)
        { const FString Extension=Version.Key.LeftChop(8).ToLower(); if(Path.Contains(TEXT(".")+Extension+TEXT(".")+Version.Value)) Out.Result.UsedVersions.Add(Version.Key,Version.Value); }
        return true;
    };
    TArray<uint8> Bytes;
    if (!Read(Out.Source,Bytes)) { Out.Result.Source=ERESourceState::Missing; return Out; }
    Out.Result.Source=ERESourceState::Available;
    Out.Result.Check=ERECheckState::Passed;
    if (Entry.Type==TEXT("mesh") && !ReadMesh(Bytes,Out.Source,Out.Mesh,Error)) { Block(TEXT("InvalidMesh"),Out.Source,Error); return Out; }
    auto Texture=[&](const FString& Logical,bool bColor,bool bRequireStreaming,const FString& Platform,const FString& Language)->bool
    {
        const FString Identity=Logical.ToLower()+TEXT("|")+Platform+TEXT("|")+Language;
        for (const auto& Existing:Out.Textures)
            if (Existing.Identity==Identity)
            { if (Existing.bSRGB!=bColor) { Block(TEXT("TextureUsageConflict"),Logical,TEXT("同一贴图被同时用于颜色和线性数据")); return false; } return true; }
        FREAssetEntry TexEntry; TexEntry.Path=Logical; TexEntry.Type=TEXT("tex"); TexEntry.Platform=Platform; TexEntry.Language=Language;
        FREPreparedTexture Prepared; Prepared.LogicalPath=Logical.ToLower(); Prepared.Identity=Identity; Prepared.bSRGB=bColor;
        if(Reuse && Reuse->Textures.Contains(TargetPackage(Reuse->Request,Logical,TEXT("T_"))))
        {
            FREDependencyInfo Dependency; Dependency.Path=Logical; Dependency.Reason=TEXT("复用已有贴图，未检查来源"); Out.Result.Dependencies.Add(MoveTemp(Dependency));
            Prepared.bReuseExisting=true; Out.Textures.Add(MoveTemp(Prepared));
            Issue(Out.Result,TEXT("KeptDependency"),TEXT("Import"),Logical,TEXT("复用已有贴图，未检查其源内容"),TEXT("需要更新时开启 Override"),false); return true;
        }
        if (!Library.SourcePath(TexEntry,Binding.Root,Binding.Platform,Prepared.BaseSource,Error)) { Block(TEXT("SourcePath"),Logical,Error); return false; }
        FRETexture Base;
        if (!Read(Prepared.BaseSource,Bytes)) return false;
        if (!ReadTex(Bytes,Prepared.BaseSource,Base,Error)) { Block(TEXT("InvalidTexture"),Prepared.BaseSource,Error); return false; }
        Prepared.UsedSource=Prepared.BaseSource;
        TexEntry.Path=TEXT("streaming")/Logical;
        FString Streaming;
        if(!Library.SourcePath(TexEntry,Binding.Root,Binding.Platform,Streaming,Error)) { Block(TEXT("SourcePath"),Logical,Error); return false; }
        FRETexture Selected=MoveTemp(Base);
        if (bRequireStreaming || IFileManager::Get().FileExists(*Streaming))
        {
            FRETexture High;
            if (!Read(Streaming,Bytes)) return false;
            if (!ReadTex(Bytes,Streaming,High,Error)) { Block(TEXT("InvalidTexture"),Streaming,Error); return false; }
            if (High.Width<Selected.Width || High.Height<Selected.Height || High.Format!=Selected.Format || High.bSRGB!=Selected.bSRGB)
            { Block(TEXT("StreamingMismatch"),Streaming,TEXT("streaming 与基础贴图的尺寸或格式不匹配")); return false; }
            Selected=MoveTemp(High); Prepared.UsedSource=Streaming;
        }
        else
        { FREFileStamp Absent; Absent.Path=Streaming; Out.Files.Add(Absent);
          FREDependencyInfo Dependency; Dependency.Path=Streaming; Dependency.bRequired=false; Dependency.bChecked=true; Dependency.Reason=TEXT("可选 streaming 不存在，使用基础贴图"); Out.Result.Dependencies.Add(MoveTemp(Dependency)); }
        if (bDecode && !DecodeBC(Selected.Blocks,Selected.Width,Selected.Height,Selected.Format,bColor,Prepared.Image,Error))
        { Block(TEXT("DecodeFailed"),Prepared.UsedSource,Error); return false; }
        Out.Textures.Add(MoveTemp(Prepared)); return true;
    };
    if (Entry.Type==TEXT("tex"))
    {
        FRETexture Header;
        if (!ReadTex(Bytes,Out.Source,Header,Error)) { Block(TEXT("InvalidTexture"),Out.Source,Error); return Out; }
        if (!Texture(Entry.Path,Header.bSRGB,false,Entry.Platform,Entry.Language)) return Out;
    }
    else
    {
        FString MdfSource=Out.Source;
        if (Entry.Type==TEXT("mesh"))
        {
            FREAssetEntry MdfEntry=Entry; MdfEntry.Path=FPaths::ChangeExtension(Entry.Path,TEXT("mdf2")); MdfEntry.Type=TEXT("mdf2");
            if (!Library.SourcePath(MdfEntry,Binding.Root,Binding.Platform,MdfSource,Error)) { Block(TEXT("SourcePath"),MdfEntry.Path,Error); return Out; }
            if (!Read(MdfSource,Bytes)) return Out;
        }
        TArray<FREMaterial> Materials;
        if (!ReadMdf(Bytes,MdfSource,Materials,Error)) { Block(TEXT("InvalidMdf"),MdfSource,Error); return Out; }
        const TSet<FString> Masters={TEXT("env_default.mmtr"),TEXT("env_layer_common_dirt.mmtr"),TEXT("env_default_interactive.mmtr"),TEXT("character_weapon.mmtr"),TEXT("character_weapon_detail.mmtr")};
        TArray<FString> Names=Out.Mesh.Materials;
        if (Entry.Type==TEXT("mdf2")) for (const auto& M:Materials) Names.Add(M.Name);
        for (const auto& Name:Names)
        {
            const FREMaterial* Found=Materials.FindByPredicate([&](const auto& M){return M.Name==Name;});
            if (!Found) { Block(TEXT("MissingMaterial"),MdfSource,TEXT("MDF 缺少网格使用的材质：")+Name); return Out; }
            FREPreparedMaterial Material; Material.Data=*Found;
            if(Reuse && Reuse->Materials.Contains(TargetPackage(Reuse->Request,FPaths::GetPath(Entry.Path)/(Name+TEXT(".material")),TEXT("MI_"))))
            {
                FREDependencyInfo Dependency; Dependency.Path=Name; Dependency.Reason=TEXT("复用已有材质及引用，未分析其依赖"); Out.Result.Dependencies.Add(MoveTemp(Dependency));
                Material.bReuseExisting=true; Out.Materials.Add(MoveTemp(Material));
                Issue(Out.Result,TEXT("KeptDependency"),TEXT("Import"),Name,TEXT("复用已有材质实例及其引用，未检查其源内容"),TEXT("需要更新时开启 Override"),false); continue;
            }
            if (!Masters.Contains(FPaths::GetCleanFilename(Found->Master).ToLower()))
            { Block(TEXT("UnsupportedMaterial"),MdfSource,TEXT("未覆盖基础着色语义：")+Found->Master); return Out; }
            const FString* Color=Found->Textures.Find(TEXT("BaseDielectricMap"));
            const FString* Normal=Found->Textures.Find(TEXT("NormalRoughnessMap"));
            if (!Normal) { Normal=Found->Textures.Find(TEXT("NormalRoughnessAlphaMap")); Material.bNRRA=true; }
            if (!Color || !Normal) { Block(TEXT("MissingCoreSlot"),MdfSource,Name+TEXT(" 缺少 BaseDielectricMap 或已支持的法线槽")); return Out; }
            Material.BaseTexture=Color->ToLower(); Material.NormalTexture=Normal->ToLower();
            Material.bMasked=(Found->Flags & (1u<<25)) ? (Found->Flags & (1u<<26))!=0 : (Found->Flags & 2)!=0;
            Material.bTwoSided=(Found->Flags & (1u<<8)) ? (Found->Flags & (1u<<9))!=0 : (Found->Flags & 1)!=0;
            if (Material.bMasked && !Material.bNRRA) { Block(TEXT("UnsupportedAlpha"),MdfSource,TEXT("裁切材质缺少已识别的 alpha 通道")); return Out; }
            if (!Texture(*Color,true,true,FString(),FString()) || !Texture(*Normal,false,true,FString(),FString())) return Out;
            for (const auto& Slot:Found->Textures)
                if (Slot.Key!=TEXT("BaseDielectricMap") && Slot.Key!=TEXT("NormalRoughnessMap") && Slot.Key!=TEXT("NormalRoughnessAlphaMap"))
                {
                    FREDependencyInfo Dependency; Dependency.Path=Slot.Value; Dependency.bRequired=false; Dependency.Reason=TEXT("首轮未还原材质效果：")+Slot.Key; Out.Result.Dependencies.Add(MoveTemp(Dependency));
                    Issue(Out.Result,TEXT("OptionalEffect"),TEXT("Material"),Slot.Value,Name+TEXT("：首轮未还原 ")+Slot.Key,TEXT("保留基础层；这些效果留待后续支持"),false);
                }
            Out.Materials.Add(MoveTemp(Material));
        }
        Issue(Out.Result,TEXT("ApproximateMaterial"),TEXT("Material"),MdfSource,TEXT("DD2BasicV1 还原基础 PBR；Dirt、Detail、动态效果及特殊着色未完整还原"),TEXT("在 UE 材质编辑器核对基础效果"),false);
    }
    Issue(Out.Result,TEXT("GeneratedMips"),TEXT("Texture"),Out.Source,TEXT("使用最高完整 mip，其他 mip 由 UE 生成"),TEXT("首轮不逐层保留游戏 mip"),false);
    Out.Result.Outcome=EREItemOutcome::Validated;
    return Out;
}
