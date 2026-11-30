#include "REContentBrowserDrop.h"
#include "ContentBrowserModule.h"
#include "Misc/PackageName.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IContentBrowserDataModule.h"
#include "ContentBrowserDataSubsystem.h"
#include "ILevelEditor.h"
#include "LevelEditor.h"
#include "LevelEditorViewport.h"
#include "LevelUtils.h"
#include "SLevelViewport.h"
#include "SceneView.h"
#include "Styling/AppStyle.h"
#include "Widgets/SViewport.h"

namespace
{
	TSharedPtr<SLevelViewport> FindLevelViewportAt(const FVector2D& ScreenPos)
	{
		FLevelEditorModule* LevelEditorModule = FModuleManager::GetModulePtr<FLevelEditorModule>(TEXT("LevelEditor"));
		if (!LevelEditorModule)
		{
			return nullptr;
		}
		const TSharedPtr<ILevelEditor> LevelEditor = LevelEditorModule->GetFirstLevelEditor();
		if (!LevelEditor)
		{
			return nullptr;
		}
		const FWidgetPath UnderMouse = FSlateApplication::Get().LocateWindowUnderMouse(
		    ScreenPos, FSlateApplication::Get().GetInteractiveTopLevelWindows(), true);
		if (!UnderMouse.IsValid())
		{
			return nullptr;
		}
		for (const TSharedPtr<SLevelViewport>& Viewport : LevelEditor->GetViewports())
		{
			if (!Viewport)
			{
				continue;
			}
			for (int32 Index = 0; Index < UnderMouse.Widgets.Num(); ++Index)
			{
				if (UnderMouse.Widgets[Index].Widget == Viewport)
				{
					UWorld* World = Viewport->GetWorld();
					if (World && World->GetCurrentLevel() && !FLevelUtils::IsLevelLocked(World->GetCurrentLevel()))
					{
						return Viewport;
					}
					return nullptr;
				}
			}
		}
		return nullptr;
	}

	FTransform ComputeViewportDropTransform(const TSharedRef<SLevelViewport>& Viewport, const FVector2D& ScreenPos)
	{
		FLevelEditorViewportClient& Client = Viewport->GetLevelViewportClient();
		FViewport* RawViewport = Client.Viewport;
		const TSharedPtr<SViewport> ViewportWidget = Viewport->GetViewportWidget().Pin();
		UWorld* World = Viewport->GetWorld();
		if (!RawViewport || !ViewportWidget || !World)
		{
			return FTransform::Identity;
		}
		const FGeometry& Geometry = ViewportWidget->GetCachedGeometry();
		const FVector2D LocalPixel = Geometry.AbsoluteToLocal(ScreenPos) * Geometry.Scale;
		FSceneViewFamilyContext ViewFamily(
		    FSceneViewFamily::ConstructionValues(RawViewport, Client.GetScene(), Client.EngineShowFlags)
		        .SetRealtimeUpdate(Client.IsRealtime()));
		if (FSceneView* View = Client.CalcSceneView(&ViewFamily))
		{
			FVector RayOrigin = FVector::ZeroVector;
			FVector RayDirection = FVector::ForwardVector;
			View->DeprojectFVector2D(LocalPixel, RayOrigin, RayDirection);
			FHitResult Hit;
			const FVector RayEnd = RayOrigin + RayDirection * 100000.0;
			if (World->LineTraceSingleByChannel(Hit, RayOrigin, RayEnd, ECC_Visibility))
			{
				return FTransform(Hit.ImpactPoint);
			}
			if (RayDirection.Z < -KINDA_SMALL_NUMBER && RayOrigin.Z > 0.0)
			{
				const double T = -RayOrigin.Z / RayDirection.Z;
				return FTransform(RayOrigin + RayDirection * T);
			}
			return FTransform(RayOrigin + RayDirection * 500.0);
		}
		return FTransform::Identity;
	}
} // namespace

static FString PackageDirectory(FName Path)
{
	FString Internal;
	IContentBrowserDataModule::Get().GetSubsystem()->TryConvertVirtualPath(Path.ToString(), Internal);
	return Internal;
}

TSharedRef<FREAssetDragDropOp> FREAssetDragDropOp::New(
    int32 Count,
    const FString& Root,
    TFunction<void(bool, const FString&)> Callback,
    bool bCanPlace,
    TFunction<void(const FTransform&)> PlaceCallback)
{
	auto Op = MakeShared<FREAssetDragDropOp>();
	Op->AssetCount = Count;
	Op->bCanPlaceInLevel = bCanPlace;
	Op->ImportRoot = Root;
	Op->Import = MoveTemp(Callback);
	Op->PlaceInLevel = MoveTemp(PlaceCallback);
	Op->DefaultHoverText = FText::Format(NSLOCTEXT("RE2UE", "DragAssetCount", "{0} RE assets"), Count);
	Op->Construct();
	return Op;
}

void FREAssetDragDropOp::OnDragged(const FDragDropEvent& DragDropEvent)
{
	FDecoratedDragDropOp::OnDragged(DragDropEvent);
	if (bCanPlaceInLevel && PlaceInLevel && FindLevelViewportAt(DragDropEvent.GetScreenSpacePosition()).IsValid())
	{
		CurrentHoverText = FText::Format(NSLOCTEXT("RE2UE", "DropViewportImportPlace", "Import & Place {0} RE assets"), AssetCount);
		CurrentIconBrush = FAppStyle::GetBrush(TEXT("Icons.Import"));
	}
	else
	{
		ResetToDefaultToolTip();
	}
}

void FREAssetDragDropOp::OnDrop(bool bDropWasHandled, const FPointerEvent& MouseEvent)
{
	FDecoratedDragDropOp::OnDrop(bDropWasHandled, MouseEvent);
	if (!bDropWasHandled && bCanPlaceInLevel && PlaceInLevel)
	{
		if (const TSharedPtr<SLevelViewport> Viewport = FindLevelViewportAt(MouseEvent.GetScreenSpacePosition()))
		{
			const FTransform DropTransform = ComputeViewportDropTransform(Viewport.ToSharedRef(), MouseEvent.GetScreenSpacePosition());
			PlaceInLevel(DropTransform);
		}
	}
}

bool FREContentBrowserDrop::CanAccept(const TSharedPtr<FDragDropOperation>& Operation, TConstArrayView<FName> Paths)
{
	if (!Operation || !Operation->IsOfType<FREAssetDragDropOp>() || Paths.Num() != 1)
	{
		return false;
	}
	const FString Path = PackageDirectory(Paths[0]);
	return (Path == TEXT("/Game") || Path.StartsWith(TEXT("/Game/"))) && FPackageName::IsValidLongPackageName(Path) &&
	       IContentBrowserDataModule::Get().GetSubsystem()->GetEditableFolderPermissionList()->PassesStartsWithFilter(
	           Path);
}

bool FREContentBrowserDrop::OnDrop(const FAssetViewDragAndDropExtender::FPayload& Payload)
{
	if (!CanAccept(Payload.DragDropOp, Payload.PackagePaths))
	{
		return false;
	}
	const auto Op = StaticCastSharedPtr<FREAssetDragDropOp>(Payload.DragDropOp);
	const FString FlatTarget = PackageDirectory(Payload.PackagePaths[0]);
	FMenuBuilder Menu(true, nullptr);
	Menu.BeginSection(NAME_None);
	Menu.AddMenuEntry(FText::Format(NSLOCTEXT("RE2UE", "OriginalPathImport", "Original-path Import → {0}"),
	                      FText::FromString(Op->ImportRoot)),
	    NSLOCTEXT("RE2UE",
	        "PreserveSourceFoldersTheDropLocationDoesNotChange",
	        "Preserve source folders; the drop location does not change the target"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateLambda([Op] { Op->Import(false, Op->ImportRoot); })));
	Menu.AddMenuEntry(
	    FText::Format(NSLOCTEXT("RE2UE", "FlatDropTarget", "Flat Import → {0}"), FText::FromString(FlatTarget)),
	    NSLOCTEXT("RE2UE",
	        "PlaceTheMainAssetAndDependenciesInThisFolder",
	        "Place the main asset and dependencies in this folder"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateLambda([Op, FlatTarget] { Op->Import(true, FlatTarget); })));
	Menu.EndSection();
	FSlateApplication::Get().PushMenu(FSlateApplication::Get().GetActiveTopLevelWindow().ToSharedRef(),
	    FWidgetPath(),
	    Menu.MakeWidget(),
	    FSlateApplication::Get().GetCursorPos(),
	    FPopupTransitionEffect::ContextMenu);
	return true;
}

void FREContentBrowserDrop::Register()
{
	auto& Module = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
	auto Drop = FAssetViewDragAndDropExtender::FOnDropDelegate::CreateRaw(this, &FREContentBrowserDrop::OnDrop);
	DropHandle = Drop.GetHandle();
	Module.GetAssetViewDragAndDropExtenders().Emplace(Drop,
	    FAssetViewDragAndDropExtender::FOnDragOverDelegate::CreateLambda(
	        [](const auto& Payload) { return CanAccept(Payload.DragDropOp, Payload.PackagePaths); }));
}

void FREContentBrowserDrop::Unregister()
{
	if (auto* Module = FModuleManager::GetModulePtr<FContentBrowserModule>(TEXT("ContentBrowser")))
	{
		Module->GetAssetViewDragAndDropExtenders().RemoveAll(
		    [this](const auto& Extender) { return Extender.OnDropDelegate.GetHandle() == DropHandle; });
	}
}
