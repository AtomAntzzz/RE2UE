#include "Formats/REFormats.h"
#include "Import/REMeshBuilder.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformMisc.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"
#include "UObject/StrongObjectPtr.h"

#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "HAL/FileManager.h"
#include "UObject/SavePackage.h"
#include "UObject/Package.h"
#include "AssetCompilingManager.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Algo/Accumulate.h"
#include "Rendering/SkinWeightVertexBuffer.h"

static FString LODManifestPath()
{
    return FPaths::ProjectSavedDir() / TEXT("RE2UE/LOD/manifest.txt");
}

static bool CheckLODs(FAutomationTestBase& Test, UObject* Asset, const FREMesh& Mesh)
{
    UStaticMesh* Static = Cast<UStaticMesh>(Asset);
    USkeletalMesh* Skeletal = Cast<USkeletalMesh>(Asset);
    const int32 Count = Static ? Static->GetRenderData()->LODResources.Num() : Skeletal->GetResourceForRendering()->LODRenderData.Num();
    if (!Test.TestEqual(TEXT("All source LODs built"), Count, Mesh.LODs.Num())) return false;
    for (int32 L = 0; L < Count; ++L)
    {
        const auto& SourceLOD = Mesh.LODs[L];
        TArray<uint32> Expected, Actual;
        Expected.Init(0, Mesh.Materials.Num());
        Actual.Init(0, Mesh.Materials.Num());
        for (const auto& Sub : SourceLOD.SubMeshes) Expected[Sub.Material] += Sub.Indices.Num() / 3;
        const FMeshDescription* Description = Static ? Static->GetMeshDescription(L) : Skeletal->GetMeshDescription(L);
        if (!Test.TestNotNull(TEXT("Authored source description retained"), Description)) return false;
        Test.TestEqual(TEXT("Source vertex count retained"), Description->Vertices().Num(), SourceLOD.Vertices.Num());
        Test.TestEqual(TEXT("Source triangle count retained"), Description->Triangles().Num(), int32(Algo::Accumulate(Expected, 0u)));
        const FStaticMeshConstAttributes Attributes(*Description);
        const auto UVs = Attributes.GetVertexInstanceUVs();
        if (!Test.TestEqual(TEXT("Authored UV channel count"), UVs.GetNumChannels(), SourceLOD.UVChannels)) return false;
        for (const FVertexInstanceID Instance : Description->VertexInstances().GetElementIDs())
        {
            const int32 Vertex = Description->GetVertexInstanceVertex(Instance).GetValue();
            for (int32 Channel = 0; Channel < SourceLOD.UVChannels; ++Channel)
                if (!Test.TestTrue(TEXT("Authored UV values retained"), UVs.Get(Instance, Channel).Equals(SourceLOD.Vertices[Vertex].UV[Channel], 1e-6f))) return false;
        }
        if (Static)
        {
            const auto& Render = Static->GetRenderData()->LODResources[L];
            for (const auto& Section : Render.Sections)
            {
                if (!Test.TestTrue(TEXT("Valid static material slot"), Actual.IsValidIndex(Section.MaterialIndex))) return false;
                Actual[Section.MaterialIndex] += Section.NumTriangles;
            }
            Test.TestEqual(TEXT("Static UV channels retained"), Render.VertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords(), uint32(SourceLOD.UVChannels));
            Test.TestEqual(TEXT("Static screen threshold"), Static->GetSourceModel(L).ScreenSize.Default, FMath::Pow(.5f, L));
        }
        else
        {
            const auto& Render = Skeletal->GetResourceForRendering()->LODRenderData[L];
            const auto* Weights = Render.GetSkinWeightVertexBuffer();
            for (const auto& Section : Render.RenderSections)
            {
                if (!Test.TestTrue(TEXT("Valid skeletal material slot"), Actual.IsValidIndex(Section.MaterialIndex))) return false;
                Actual[Section.MaterialIndex] += Section.NumTriangles;
                for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices; ++V)
                {
                    uint32 Total = 0;
                    for (uint32 W = 0; W < Weights->GetMaxBoneInfluences(); ++W)
                    {
                        const uint32 Weight = Weights->GetBoneWeight(V, W);
                        if (Weight)
                        {
                            const uint32 Bone = Weights->GetBoneIndex(V, W);
                            if (!Test.TestTrue(TEXT("LOD skin maps to shared skeleton"), Section.BoneMap.IsValidIndex(Bone) && Mesh.Bones.IsValidIndex(Section.BoneMap[Bone]))) return false;
                        }
                        Total += Weight;
                    }
                    if (!Test.TestTrue(TEXT("LOD vertex remains weighted"), Total > 0)) return false;
                }
            }
            Test.TestEqual(TEXT("Skeletal UV channels retained"), int32(Render.StaticVertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords()), SourceLOD.UVChannels);
            Test.TestEqual(TEXT("Skeletal screen threshold"), Skeletal->GetLODInfo(L)->ScreenSize.Default, FMath::Pow(.5f, L));
        }
        for (int32 M = 0; M < Actual.Num(); ++M)
            Test.TestEqual(FString::Printf(TEXT("LOD%d material %d triangle count"), L, M), Actual[M], Expected[M]);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMeshLODImportTest, "RE2UE.LOD.RealImport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMeshLODImportTest::RunTest(const FString&)
{
    const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
    if (!TestFalse(TEXT("Source root configured"), Root.IsEmpty())) return false;
    // Independent Python struct inspection: full source counts, including last-LOD-only materials.
    struct FSample { const TCHAR* Path; TArray<int32> Vertices, Triangles; };
    const FSample Samples[] = {
        {TEXT("character/ch/ch20_000/ch20_000"), {22459,12156,6999,4072,3751}, {37612,18805,9402,4700,4093}},
        {TEXT("character/ch/ch50_001/wp50_001_00/wp50_001_00"), {14160,7780,4667,2980,2414}, {23416,11707,5854,2927,2072}},
        {TEXT("character/ch/ch59_000/wp59_000_00/wp59_000_00"), {11173,5704,3036,1703,1900}, {20820,10410,5204,2602,2600}},
        {TEXT("environment/props/sm6x/sm62/sm62_772/sm62_772_00"), {6599,4163}, {4498,2562}},
        {TEXT("environment/props/sm5x/sm50/sm50_029/sm50_029_00"), {208}, {240}}};
    const FString Target = TEXT("/Game/RE2UEAcceptance/LOD_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    TArray<FString> Manifest;
    for (const auto& Sample : Samples)
    {
        const FString Path = Root / TEXT("natives/stm") / (FString(Sample.Path) + TEXT(".mesh.260421070"));
        TArray<uint8> Bytes;
        if (!TestTrue(TEXT("Read sample"), FFileHelper::LoadFileToArray(Bytes, *Path))) return false;
        FREMesh Mesh;
        FString Error;
        const bool bMply = Bytes[1] == 'P';
        if (!TestTrue(TEXT("Parse sample: ") + Path, bMply ? RE2UE::ReadMply(Bytes, Path, Mesh, Error) : RE2UE::ReadMesh(Bytes, Path, Mesh, Error))) { AddError(Error); return false; }
        if (!TestEqual(TEXT("All declared LODs decoded"), Mesh.LODs.Num(), Sample.Vertices.Num())) return false;
        for (int32 L = 0; L < Mesh.LODs.Num(); ++L)
        {
            TestEqual(TEXT("Independent source vertices"), Mesh.LODs[L].Vertices.Num(), Sample.Vertices[L]);
            int32 Triangles = 0;
            for (const auto& Sub : Mesh.LODs[L].SubMeshes) Triangles += Sub.Indices.Num() / 3;
            TestEqual(TEXT("Independent source triangles"), Triangles, Sample.Triangles[L]);
        }
        TArray<UMaterialInterface*> Materials;
        Materials.Init(UMaterial::GetDefaultMaterial(MD_Surface), Mesh.Materials.Num());
        const bool bStatic = Mesh.Bones.IsEmpty();
        const FString Name = (bStatic ? TEXT("SM_") : TEXT("SK_")) + FPaths::GetCleanFilename(Sample.Path);
        UPackage* Package = CreatePackage(*(Target / Name));
        TStrongObjectPtr<UObject> Asset(bStatic ? static_cast<UObject*>(NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone)) : NewObject<USkeletalMesh>(Package, *Name, RF_Public | RF_Standalone));
        TStrongObjectPtr<USkeleton> Skeleton;
        if (!bStatic) Skeleton.Reset(NewObject<USkeleton>(CreatePackage(*(Target / (TEXT("SKEL_") + Name))), *(TEXT("SKEL_") + Name), RF_Public | RF_Standalone));
        auto Build = [&](const FREMesh& Source)
        {
            return bStatic ? RE2UE::BuildStatic(CastChecked<UStaticMesh>(Asset.Get()), Source, Materials, Path, Error) : RE2UE::BuildSkeletal(CastChecked<USkeletalMesh>(Asset.Get()), Skeleton.Get(), Source, Materials, Path, Error);
        };
        if (!TestTrue(TEXT("Build all LODs"), Build(Mesh))) { AddError(Error); return false; }
        if (!CheckLODs(*this, Asset.Get(), Mesh)) return false;
        // Overwrite must remove stale LODs and then restore the authored set.
        if (Mesh.LODs.Num() > 1)
        {
            FREMesh Reduced = Mesh;
            Reduced.LODs.SetNum(1);
            Reduced.SourceLODCount = 1;
            if (!TestTrue(TEXT("Overwrite with one LOD"), Build(Reduced)) || !CheckLODs(*this, Asset.Get(), Reduced) ||
                !TestTrue(TEXT("Restore all source LODs"), Build(Mesh)) || !CheckLODs(*this, Asset.Get(), Mesh)) return false;
            // A corrupt lower LOD must fail, not silently publish LOD0 as a complete mesh.
            TArray<uint8> Invalid = Bytes;
            uint64 Header = 0;
            FMemory::Memcpy(&Header, Invalid.GetData() + (bMply ? 56 : 48), 8);
            if (bMply) { const uint32 Bad = MAX_uint32; FMemory::Memcpy(Invalid.GetData() + Header + 44, &Bad, 4); }
            else { const uint64 Bad = MAX_uint64; FMemory::Memcpy(Invalid.GetData() + Header + 72, &Bad, 8); }
            FREMesh Preserved = Mesh;
            TestFalse(TEXT("Invalid LOD1 rejected"), bMply ? RE2UE::ReadMply(Invalid, Path, Preserved, Error) : RE2UE::ReadMesh(Invalid, Path, Preserved, Error));
            TestFalse(TEXT("Invalid lower LOD has diagnostic"), Error.IsEmpty());
            TestEqual(TEXT("Failed parse preserves complete output"), Preserved.LODs.Num(), Mesh.LODs.Num());
            if (!bMply)
            {
                Invalid = Bytes;
                uint64 LOD1, Groups, Group;
                FMemory::Memcpy(&LOD1, Invalid.GetData() + Header + 72, 8);
                FMemory::Memcpy(&Groups, Invalid.GetData() + LOD1 + 8, 8);
                FMemory::Memcpy(&Group, Invalid.GetData() + Groups, 8);
                Invalid[Group + 1] = 0;
                TestFalse(TEXT("Empty lower LOD group rejected"), RE2UE::ReadMesh(Invalid, Path, Preserved, Error));
                TestTrue(TEXT("Empty group has actionable diagnostic"), Error.Contains(TEXT("empty or invalid LOD submeshes")));
            }
        }
        auto Save = [&](UObject* Object)
        {
            const FString Filename = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
            FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone;
            return UPackage::SavePackage(Object->GetOutermost(), Object, *Filename, Args);
        };
        if (Skeleton.IsValid() && !TestTrue(TEXT("Save shared skeleton"), Save(Skeleton.Get()))) return false;
        if (!TestTrue(TEXT("Save LOD mesh"), Save(Asset.Get()))) return false;
        Manifest.Add(Asset->GetPathName() + TEXT("|") + Path);
        AddInfo(TEXT("Saved multi-LOD asset: ") + Asset->GetPathName());
    }
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(LODManifestPath()), true);
    return TestTrue(TEXT("Save fresh-process reload manifest"), FFileHelper::SaveStringArrayToFile(Manifest, *LODManifestPath()));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMeshLODReloadTest, "RE2UE.LODReload.Real",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMeshLODReloadTest::RunTest(const FString&)
{
    TArray<FString> Lines;
    if (!TestTrue(TEXT("Read import manifest"), FFileHelper::LoadFileToStringArray(Lines, *LODManifestPath()))) return false;
    TestEqual(TEXT("Five saved representative meshes"), Lines.Num(), 5);
    for (const auto& Line : Lines)
    {
        FString ObjectPath, Source;
        if (!TestTrue(TEXT("Manifest pair"), Line.Split(TEXT("|"), &ObjectPath, &Source))) return false;
        TStrongObjectPtr<UObject> Asset(LoadObject<UObject>(nullptr, *ObjectPath));
        if (!TestNotNull(TEXT("Load saved asset"), Asset.Get())) return false;
        FAssetCompilingManager::Get().FinishCompilationForObjects({Asset.Get()});
        TArray<uint8> Bytes; FString Error; FREMesh Mesh;
        if (!TestTrue(TEXT("Read original source"), FFileHelper::LoadFileToArray(Bytes, *Source))) return false;
        if (!TestTrue(TEXT("Decode source"), Bytes[1] == 'P' ? RE2UE::ReadMply(Bytes, Source, Mesh, Error) : RE2UE::ReadMesh(Bytes, Source, Mesh, Error))) return false;
        if (!CheckLODs(*this, Asset.Get(), Mesh)) return false;
        if (auto* Skeletal = Cast<USkeletalMesh>(Asset.Get()))
        {
            if (!TestNotNull(TEXT("Saved Skeleton reloads"), Skeletal->GetSkeleton())) return false;
            TestEqual(TEXT("Shared Skeleton bone count"), Skeletal->GetSkeleton()->GetReferenceSkeleton().GetNum(), Mesh.Bones.Num());
        }
    }
    return true;
}
