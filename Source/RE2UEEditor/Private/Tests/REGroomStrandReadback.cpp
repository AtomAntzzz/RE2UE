#if WITH_DEV_AUTOMATION_TESTS
#include "GroomComponent.h"
#include "GroomInstance.h"
#include "GroomResources.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIGPUReadback.h"

// Read back the render-strand positions that the renderer actually used. The companion
// script subtracts each strand's root from its tip before comparing two frames.
static FAutoConsoleCommand REGroomReadGuides(
    TEXT("RE2UE.Test.ReadGroomStrands"), TEXT("ReadGroomStrands <component object path> <output prefix>"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
	    if (Args.Num() != 2) { UE_LOG(LogTemp, Error, TEXT("Strand readback expects component and output prefix")); return; }
	    auto* Hair = FindObject<UGroomComponent>(nullptr, *Args[0]);
	    if (!Hair) { UE_LOG(LogTemp, Error, TEXT("Strand readback component not found: %s"), *Args[0]); return; }
	    UE_LOG(LogTemp, Display, TEXT("Strand readback %s: %u groups -> %s"), *Hair->GetPathName(), Hair->GetGroupCount(), *Args[1]);
	    for (uint32 Group = 0; Group < Hair->GetGroupCount(); ++Group)
	    {
		    const auto& Strands = Hair->GetGroupInstance(Group)->Strands;
		    const auto* Rest = Strands.RestResource;
		    auto* Deformed = Strands.DeformedResource;
		    if (!Rest || !Deformed) { UE_LOG(LogTemp, Warning, TEXT("Strand readback group %u missing rest=%d/deformed=%d"), Group, Rest != nullptr, Deformed != nullptr); continue; }
		    const FString Prefix = Args[1] + FString::Printf(TEXT(".g%u"), Group);
		    ENQUEUE_RENDER_COMMAND(REReadGroomGuidePositions)([Rest, Deformed, Prefix](FRHICommandListImmediate& RHICmdList)
		    {
			    const auto& Positions = Deformed->GetBuffer(FHairStrandsDeformedResource::Current).Buffer;
			    if (!Positions || !Rest->CurveBuffer.Buffer) { UE_LOG(LogTemp, Warning, TEXT("Strand readback buffers not allocated: %s"), *Prefix); return; }
			    const uint32 PointBytes = FMath::Min(Rest->GetPointCount(), 65536u) * FHairStrandsPositionFormat::SizeInByte;
			    const uint32 CurveBytes = FMath::Min(Rest->GetCurveCount(), 2048u) * FHairStrandsCurveFormat::SizeInByte;
			    if (!PointBytes || !CurveBytes) return;
			    FRHIGPUBufferReadback Points(TEXT("REGroomGuidePoints")), Curves(TEXT("REGroomGuideCurves"));
			    FRDGBuilder Graph(RHICmdList);
			    AddEnqueueCopyPass(Graph, &Points, Graph.RegisterExternalBuffer(Positions), PointBytes);
			    AddEnqueueCopyPass(Graph, &Curves, Graph.RegisterExternalBuffer(Rest->CurveBuffer.Buffer), CurveBytes);
			    Graph.Execute();
			    RHICmdList.SubmitAndBlockUntilGPUIdle();
			    auto Save = [&](FRHIGPUBufferReadback& Read, uint32 Size, const TCHAR* Suffix)
			    {
				    const auto* Data = static_cast<const uint8*>(Read.Lock(Size));
				    if (!FFileHelper::SaveArrayToFile(MakeArrayView(Data, int32(Size)), *(Prefix + Suffix))) UE_LOG(LogTemp, Error, TEXT("Cannot save %s%s"), *Prefix, Suffix);
				    Read.Unlock();
			    };
			    Save(Points, PointBytes, TEXT(".points"));
			    Save(Curves, CurveBytes, TEXT(".curves"));
		    });
	    }
	    FlushRenderingCommands();
    }));
#endif

