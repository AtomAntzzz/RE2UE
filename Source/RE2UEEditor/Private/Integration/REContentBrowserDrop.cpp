#include "REContentBrowserDrop.h"
#include "ContentBrowserModule.h"
#include "Misc/PackageName.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IContentBrowserDataModule.h"
#include "ContentBrowserDataSubsystem.h"

static FString PackageDirectory(FName Path)
{
	FString Internal;
	IContentBrowserDataModule::Get().GetSubsystem()->TryConvertVirtualPath(Path.ToString(), Internal);
	return Internal;
}

TSharedRef<FREAssetDragDropOp> FREAssetDragDropOp::New(
    int32 Count, const FString& Root, TFunction<void(bool, const FString&)> Callback)
{
	auto Op = MakeShared<FREAssetDragDropOp>();
	Op->ImportRoot = Root;
	Op->Import = MoveTemp(Callback);
	Op->DefaultHoverText = FText::Format(NSLOCTEXT("RE2UE", "DragAssetCount", "{0} RE assets"), Count);
	Op->Construct();
	return Op;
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
	Menu.BeginSection(NAME_None,
	    Op->bOverride
	        ? NSLOCTEXT("RE2UE",
	              "OverrideEnabledUpdateMatchingMainAssetsAndDependencies",
	              "Override enabled: update matching main assets and dependencies")
	        : NSLOCTEXT("RE2UE", "OverrideDisabledKeepExistingAssets", "Override disabled: keep existing assets"));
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
