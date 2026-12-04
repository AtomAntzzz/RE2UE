#include "Import/REAssetBuilder.h"
#include "Operations/REScenePreparation.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Misc/AutomationTest.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneLightImportTest, "RE2UE.SceneLights.Import", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneLightImportTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Type = TEXT("scn");
	Entry.Path = TEXT("event/cutscene/cs/cs2900/flow/fl00/append.scn");
	Entry.Key = Entry.Path;
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Real point light scene prepares"), Prepared.Result.Outcome, EREItemOutcome::Validated))
	{
		return false;
	}
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/SCNLights/Point");
	Request.bReplaceExisting = true;
	TSet<FString> Completed;
	auto Result = Prepared.Result;
	if (!TestTrue(TEXT("Import point light scene"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		return false;
	}
	auto* World = CastChecked<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
	TArray<UPointLightComponent*> Lights;
	for (AActor* Actor : World->PersistentLevel->Actors)
	{
		if (Actor)
		{
			TArray<UPointLightComponent*> Found;
			Actor->GetComponents(Found);
			Lights.Append(Found);
		}
	}
	if (!TestEqual(TEXT("Real source point light becomes native UE component"), Lights.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Source intensity"), Lights[0]->Intensity, 500000.f);
	TestEqual(TEXT("Source unitless intensity"), Lights[0]->IntensityUnits, ELightUnits::Unitless);
	TestFalse(TEXT("Source disables shadows"), Lights[0]->CastShadows);
	TestEqual(TEXT("Effective range in centimeters"), Lights[0]->AttenuationRadius, 19000.f);
	TestTrue(TEXT("Source color"), Lights[0]->GetLightColor().Equals(FLinearColor(1.f, .2833333f, 0.f), .005f));
	TestTrue(TEXT("Parent-relative location including source parent scale .63"), Lights[0]->GetComponentLocation().Equals(FVector(-50547.8088, -25711.5997, 46770), .1));

	// Synthetic variations of the real light exercise native units, HDR color and hierarchy visibility.
	const FRESceneNode SourceNode = *Prepared.Scene.Nodes.FindByPredicate([](const FRESceneNode& N) { return !N.Lights.IsEmpty(); });
	Prepared.Scene.Nodes.Reset();
	for (int32 Unit = 0; Unit < 3; ++Unit)
	{
		auto Node = SourceNode;
		Node.Name = FString::Printf(TEXT("Unit%d"), Unit);
		Node.Parent = INDEX_NONE;
		Node.bVisible = Unit != 2;
		Node.LocalTransform = FTransform(FRotator(0, 25, 0), FVector(10, 20, 30), FVector(2, 3, 4));
		auto& Light = Node.Lights[0];
		Light.Unit = Unit;
		Light.bEnabled = Unit != 1;
		Light.bTemperature = true;
		Light.Temperature = 4500;
		Light.Color = FLinearColor(2.f, .5f, .25f);
		Light.bShadow = true;
		Prepared.Scene.Nodes.Add(Node);
	}
	auto Child = SourceNode;
	Child.Name = TEXT("HiddenByParent");
	Child.Parent = 2;
	Prepared.Scene.Nodes.Add(Child);
	Request.SceneOptions.LightMobility = EComponentMobility::Stationary;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/SCNLights/Parameters");
	Completed.Reset();
	Result = Prepared.Result;
	if (!TestTrue(TEXT("Import light parameter variations"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		return false;
	}
	auto* ParameterWorld = CastChecked<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
	const ELightUnits UEUnits[] = {ELightUnits::Lumens, ELightUnits::Candelas, ELightUnits::Unitless};
	int32 ParameterLights = 0;
	for (AActor* Actor : ParameterWorld->PersistentLevel->Actors)
	{
		if (!Actor)
		{
			continue;
		}
		auto* Light = Actor->FindComponentByClass<UPointLightComponent>();
		if (!Light)
		{
			continue;
		}
		++ParameterLights;
		TestEqual(TEXT("Scene light uses requested mobility"), Light->Mobility.GetValue(), EComponentMobility::Stationary);
		TestEqual(TEXT("Light stays attached to its source actor"), Light->GetAttachParent(), Actor->GetRootComponent());
		const FString Label = Actor->GetActorLabel();
		if (Label == TEXT("HiddenByParent"))
		{
			TestFalse(TEXT("Parent draw flag hides the light in editor"), Light->IsVisible());
			TestTrue(TEXT("Parent draw flag hides the actor in game"), Actor->IsHidden());
			continue;
		}
		const int32 Unit = FCString::Atoi(*Label.Right(1));
		TestEqual(TEXT("Native intensity units"), Light->IntensityUnits, UEUnits[Unit]);
		TestEqual(TEXT("Source enabled and node draw flag"), Light->IsVisible(), Unit == 0);
		TestTrue(TEXT("Black-body enabled"), Light->bUseTemperature);
		TestEqual(TEXT("Kelvin temperature"), Light->Temperature, 4500.f);
		TestEqual(TEXT("HDR color energy retained"), Light->Intensity, 1000000.f);
		TestTrue(TEXT("Normalized HDR RGB"), Light->GetLightColor().Equals(FLinearColor(1.f, .25f, .125f), .005f));
		TestTrue(TEXT("Shadows enabled"), bool(Light->CastShadows));
		TestTrue(TEXT("Node scale does not scale photometric range"), Light->GetComponentScale().Equals(FVector::OneVector));
	}
	TestEqual(TEXT("All parameter variations imported"), ParameterLights, 4);

	Request.SceneOptions.bImportLights = false;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/SCNLights/NoLights");
	Completed.Reset();
	Result = Prepared.Result;
	if (!TestTrue(TEXT("Import scene hierarchy with lights disabled"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		return false;
	}
	int32 NodesWithoutLights = 0;
	for (const AActor* Actor : CastChecked<UWorld>(RE2UE::ExistingAsset(Result.MainAsset))->PersistentLevel->Actors)
	{
		if (Actor && Actor->Tags.Contains(TEXT("RE2UE.SceneNode")))
		{
			++NodesWithoutLights;
			TestNull(TEXT("Disabled light was omitted"), Actor->FindComponentByClass<ULightComponent>());
		}
	}
	TestEqual(TEXT("Disabling lights keeps the hierarchy"), NodesWithoutLights, Prepared.Scene.Nodes.Num());
	Request.SceneOptions = {};

	const TArray<FString> Samples = {TEXT("event/cutscene/cs/cs0301/flow/fl00/light.scn"), TEXT("editdata/lightcommon.scn"), TEXT("appsystem/gui/scene/saveselect/light.scn")};
	const int32 Counts[] = {1, 751, 30}; // lightcommon also expands Ori, Back and Common scenes.
	for (int32 I = 0; I < Samples.Num(); ++I)
	{
		Entry.Path = Samples[I];
		Entry.Key = Entry.Path;
		auto Sample = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(*Entry.Path, Sample.Result.Outcome, EREItemOutcome::Validated))
		{
			return false;
		}
		Request.FlatTarget = FString::Printf(TEXT("/Game/RE2UEAcceptance/SCNLights/Sample%d"), I);
		Completed.Reset();
		Result = Sample.Result;
		if (!TestTrue(TEXT("Import real light scene"), RE2UE::ImportPrepared(Sample, Request, Completed, Result)))
		{
			return false;
		}
		auto* SampleWorld = CastChecked<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
		TArray<ULightComponent*> Imported;
		for (AActor* Actor : SampleWorld->PersistentLevel->Actors)
		{
			if (Actor)
			{
				TArray<ULightComponent*> Found;
				Actor->GetComponents(Found);
				Imported.Append(Found);
			}
		}
		if (!TestEqual(TEXT("All real source lights imported"), Imported.Num(), Counts[I]))
		{
			return false;
		}
		if (I == 0)
		{
			auto* Spot = Cast<USpotLightComponent>(Imported[0]);
			if (!TestNotNull(TEXT("Native spotlight"), Spot))
			{
				return false;
			}
			TestEqual(TEXT("Spot source intensity"), Spot->Intensity, 96166.40625f);
			TestEqual(TEXT("Spot range in centimeters"), Spot->AttenuationRadius, 3000.f);
			TestEqual(TEXT("Approximate outer cone"), Spot->OuterConeAngle, 32.5f);
			TestEqual(TEXT("Approximate inner cone"), Spot->InnerConeAngle, 16.25f);
			TestTrue(TEXT("Light axis follows transformed source +Z"), Spot->GetForwardVector().Equals(Spot->GetAttachParent()->GetComponentQuat().RotateVector(FVector::YAxisVector), .0001));
		}
		if (I == 1)
		{
			auto* Sun = Cast<UDirectionalLightComponent>(Imported[0]);
			if (!TestNotNull(TEXT("Native directional light"), Sun))
			{
				return false;
			}
			TestEqual(TEXT("Directional source intensity"), Sun->Intensity, 117.1875f);
			TestEqual(TEXT("Directional source angle"), Sun->LightSourceAngle, .5f);
			TestTrue(TEXT("Serialized sun direction, not identity owner rotation"), Sun->GetForwardVector().Equals(FVector(0, -.57357645, -.81915206), .0001));
		}
		if (I == 2)
		{
			TestTrue(TEXT("Projection limitation is visible"), Sample.Scene.Diagnostics.ContainsByPredicate([](const FString& S) { return S.Contains(TEXT("Projection spotlights")); }));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneLightReaderTest, "RE2UE.SceneLights.ReaderBoundary", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneLightReaderTest::RunTest(const FString&)
{
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT")) / TEXT("natives/stm/event/cutscene/cs/cs2900/flow/fl00/append.scn.21");
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Load real point light"), FFileHelper::LoadFileToArray(Bytes, *Source)))
	{
		return false;
	}
	FREScene Scene;
	FString Error;
	// Offsets independently decoded from this real RSZ sample, not located using the reader under test.
	for (int32 Unit : {0, 1, 2, 3})
	{
		FMemory::Memcpy(Bytes.GetData() + 2120, &Unit, 4);
		if (!TestTrue(TEXT("Unit does not prevent reading scene"), RE2UE::ReadScene(Bytes, Source, Scene, Error)))
		{
			return false;
		}
		int32 Count = 0;
		for (const auto& Node : Scene.Nodes)
		{
			for (const auto& Light : Node.Lights)
			{
				++Count;
				TestEqual(TEXT("RE unit enum"), Light.Unit, Unit);
			}
		}
		TestEqual(TEXT("Unknown unit skips only invalid light"), Count, Unit < 3 ? 1 : 0);
		TestEqual(TEXT("Scene nodes retained"), Scene.Nodes.Num(), 3);
	}
	const int32 Unit = 2;
	FMemory::Memcpy(Bytes.GetData() + 2120, &Unit, 4);
	const uint32 NaN = 0x7fc00000;
	FMemory::Memcpy(Bytes.GetData() + 2004, &NaN, 4);
	TestTrue(TEXT("Nonfinite optional light preserves scene"), RE2UE::ReadScene(Bytes, Source, Scene, Error));
	for (const auto& Node : Scene.Nodes)
	{
		TestTrue(TEXT("Invalid light not passed to UE"), Node.Lights.IsEmpty());
	}
	TestTrue(TEXT("Skipped light reported"), Scene.Diagnostics.ContainsByPredicate([](const FString& S) { return S.Contains(TEXT("invalid parameters")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneLightReloadTest, "RE2UE.SceneLightsReload.Real", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneLightReloadTest::RunTest(const FString&)
{
	const TArray<FString> Paths = {TEXT("Point/L_append"), TEXT("Sample0/L_light"), TEXT("Sample1/L_lightcommon"), TEXT("Sample2/L_light"), TEXT("Parameters/L_append")};
	const int32 Counts[] = {1, 1, 751, 30, 4};
	for (int32 I = 0; I < Paths.Num(); ++I)
	{
		auto* World = Cast<UWorld>(RE2UE::ExistingAsset(TEXT("/Game/RE2UEAcceptance/SCNLights/") + Paths[I]));
		if (!TestNotNull(TEXT("Load saved light scene"), World))
		{
			return false;
		}
		int32 Count = 0;
		for (AActor* Actor : World->PersistentLevel->Actors)
		{
			if (Actor)
			{
				TArray<ULightComponent*> Lights;
				Actor->GetComponents(Lights);
				Count += Lights.Num();
				for (auto* Light : Lights)
				{
					TestNotNull(TEXT("Saved attachment"), Light->GetAttachParent());
					TestEqual(TEXT("Saved requested light mobility"), Light->Mobility, I == 4 ? EComponentMobility::Stationary : EComponentMobility::Movable);
					if (auto* Sun = Cast<UDirectionalLightComponent>(Light))
					{
						TestTrue(TEXT("Saved independent sun direction"), Sun->GetRelativeRotation().Vector().Equals(FVector(0, -.57357645, -.81915206), .0001));
					}
					if (I == 4)
					{
						auto* Point = CastChecked<UPointLightComponent>(Light);
						const FString Label = Actor->GetActorLabel();
						TestEqual(TEXT("Saved light visibility"), Point->IsVisible(), Label == TEXT("Unit0"));
						if (Label != TEXT("HiddenByParent"))
						{
							const ELightUnits Units[] = {ELightUnits::Lumens, ELightUnits::Candelas, ELightUnits::Unitless};
							TestEqual(TEXT("Saved intensity units"), Point->IntensityUnits, Units[FCString::Atoi(*Label.Right(1))]);
							TestTrue(TEXT("Saved temperature switch"), Point->bUseTemperature);
							TestEqual(TEXT("Saved temperature"), Point->Temperature, 4500.f);
						}
					}
				}
			}
		}
		TestEqual(TEXT("Saved native light count"), Count, Counts[I]);
	}
	return true;
}
