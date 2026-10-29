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
    IContentBrowserDataModule::Get().GetSubsystem()->TryConvertVirtualPath(Path.ToString(),Internal);
    return Internal;
}
TSharedRef<FREAssetDragDropOp> FREAssetDragDropOp::New(int32 Count, const FString& Root, TFunction<void(bool, const FString&)> Callback)
{
    auto Op = MakeShared<FREAssetDragDropOp>();
    Op->ImportRoot = Root; Op->Import = MoveTemp(Callback);
    Op->DefaultHoverText = FText::FromString(FString::Printf(TEXT("%d RE assets"), Count));
    Op->Construct();
    return Op;
}
bool FREContentBrowserDrop::CanAccept(const TSharedPtr<FDragDropOperation>& Operation, TConstArrayView<FName> Paths)
{
    if (!Operation || !Operation->IsOfType<FREAssetDragDropOp>() || Paths.Num() != 1) return false;
    const FString Path = PackageDirectory(Paths[0]);
    return (Path == TEXT("/Game") || Path.StartsWith(TEXT("/Game/"))) && FPackageName::IsValidLongPackageName(Path)
        && IContentBrowserDataModule::Get().GetSubsystem()->GetEditableFolderPermissionList()->PassesStartsWithFilter(Path);
}
bool FREContentBrowserDrop::OnDrop(const FAssetViewDragAndDropExtender::FPayload& Payload)
{
    if (!CanAccept(Payload.DragDropOp, Payload.PackagePaths)) return false;
    const auto Op = StaticCastSharedPtr<FREAssetDragDropOp>(Payload.DragDropOp);
    const FString FlatTarget = PackageDirectory(Payload.PackagePaths[0]);
    FMenuBuilder Menu(true, nullptr);
    Menu.BeginSection(NAME_None,FText::FromString(Op->bOverride?TEXT("Override 开启：更新同名主资产及依赖"):TEXT("Override 关闭：保留已有资产")));
    Menu.AddMenuEntry(FText::FromString(TEXT("按原路径 Import → ") + Op->ImportRoot),
        FText::FromString(TEXT("保留来源目录；目标不受拖放落点影响")), FSlateIcon(),
        FUIAction(FExecuteAction::CreateLambda([Op] { Op->Import(false, Op->ImportRoot); })));
    Menu.AddMenuEntry(FText::FromString(TEXT("Flat Import → ") + FlatTarget),
        FText::FromString(TEXT("主资产及依赖放入此目录")), FSlateIcon(),
        FUIAction(FExecuteAction::CreateLambda([Op, FlatTarget] { Op->Import(true, FlatTarget); })));
    Menu.EndSection();
    FSlateApplication::Get().PushMenu(FSlateApplication::Get().GetActiveTopLevelWindow().ToSharedRef(),
        FWidgetPath(), Menu.MakeWidget(), FSlateApplication::Get().GetCursorPos(), FPopupTransitionEffect::ContextMenu);
    return true;
}
void FREContentBrowserDrop::Register()
{
    auto& Module = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
    auto Drop = FAssetViewDragAndDropExtender::FOnDropDelegate::CreateRaw(this, &FREContentBrowserDrop::OnDrop);
    DropHandle = Drop.GetHandle();
    Module.GetAssetViewDragAndDropExtenders().Emplace(Drop,
        FAssetViewDragAndDropExtender::FOnDragOverDelegate::CreateLambda([](const auto& Payload) { return CanAccept(Payload.DragDropOp, Payload.PackagePaths); }));
}
void FREContentBrowserDrop::Unregister()
{
    if (auto* Module = FModuleManager::GetModulePtr<FContentBrowserModule>(TEXT("ContentBrowser")))
        Module->GetAssetViewDragAndDropExtenders().RemoveAll([this](const auto& Extender) { return Extender.OnDropDelegate.GetHandle() == DropHandle; });
}
