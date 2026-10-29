#include "SREAssetBrowser.h"
#include "SREAssetToolTip.h"
#include "SPositiveActionButton.h"
#include "Styling/SlateStyleRegistry.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SSlider.h"
#include "Async/Async.h"
#include "DesktopPlatformModule.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Integration/REContentBrowserDrop.h"
#include "Import/REAssetBuilder.h"
#include "SRELibraryInstaller.h"
#include "RE2UESubsystem.h"
#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"

static FString LibraryDirectory() { return FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries"); }
static URE2UESubsystem* Operations() { return GEditor->GetEditorSubsystem<URE2UESubsystem>(); }

void SREAssetBrowser::Construct(const FArguments&)
{
    Thumbnails = MakeShared<FREThumbnailCache>();
    bOverride = Operations()->GetOverridePreference();
    Operations()->OnResultsChanged.AddSPLambda(this,[this]{bResultsDirty=true;});
    FSlimHorizontalToolBarBuilder Toolbar(nullptr, FMultiBoxCustomization::None);
    Toolbar.SetStyle(FSlateStyleRegistry::FindSlateStyle(TEXT("ContentBrowser")), TEXT("ContentBrowser.ToolBar"));
    Toolbar.AddWidget(SNew(SPositiveActionButton).Text(FText::FromString(TEXT("Add")))
        .Icon(FAppStyle::GetBrush(TEXT("Icons.Plus"))).OnGetMenuContent(this, &SREAssetBrowser::AddMenu)
        .IsEnabled_Lambda([this]{ return !Loading.IsValid(); }));
    auto CanRun = FCanExecuteAction::CreateSP(this, &SREAssetBrowser::CanRunSelection);
    Toolbar.AddToolBarButton(FUIAction(FExecuteAction::CreateSPLambda(this,[this]{RunSelection(true,false);}),CanRun), NAME_None,
        FText::FromString(TEXT("Validate")), TAttribute<FText>::CreateSP(this,&SREAssetBrowser::ActionHint,false), FSlateIcon(FAppStyle::GetAppStyleSetName(),TEXT("Icons.Check")));
    Toolbar.AddToolBarButton(FUIAction(FExecuteAction::CreateSPLambda(this,[this]{RunSelection(false,false);}),CanRun), NAME_None,
        FText::FromString(TEXT("Import")), TAttribute<FText>::CreateSP(this,&SREAssetBrowser::ActionHint,true), FSlateIcon(FAppStyle::GetAppStyleSetName(),TEXT("Icons.Import")));
    Toolbar.AddToolBarButton(FUIAction(FExecuteAction::CreateSPLambda(this,[this]{RunSelection(false,true);}),CanRun), NAME_None,
        FText::FromString(TEXT("Flat Import")), TAttribute<FText>::CreateSP(this,&SREAssetBrowser::ActionHint,true), FSlateIcon(FAppStyle::GetAppStyleSetName(),TEXT("Icons.FolderOpen")));
    ChildSlot
    [ SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("Brushes.Panel"))).Padding(0)
      [ SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[Toolbar.MakeWidget()]
        + SVerticalBox::Slot().AutoHeight().Padding(8,2)[SAssignNew(Breadcrumbs,SHorizontalBox)]
        + SVerticalBox::Slot().AutoHeight().Padding(8,4)
        [ SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().Padding(0,0,6,0)[SNew(SComboButton).ComboButtonStyle(FAppStyle::Get(),TEXT("SimpleComboButton"))
                .OnGetMenuContent(this,&SREAssetBrowser::FilterMenu).ButtonContent()[SNew(SImage).Image(FAppStyle::GetBrush(TEXT("Icons.Filter")))].ToolTipText(FText::FromString(TEXT("筛选")))]
            + SHorizontalBox::Slot().FillWidth(1)[SNew(SSearchBox).DelayChangeNotificationsWhileTyping(true)
                .HintText(FText::FromString(TEXT("搜索当前分类中的名称或源路径")))
                .OnTextChanged_Lambda([this](const FText& Text){Query.Search=Text.ToString();Refresh();})]
            + SHorizontalBox::Slot().AutoWidth().Padding(4,0)[SNew(SComboButton).ComboButtonStyle(FAppStyle::Get(),TEXT("SimpleComboButton"))
                .OnGetMenuContent(this,&SREAssetBrowser::SortMenu).ButtonContent()[SNew(SImage).Image_Lambda([this]{return FAppStyle::GetBrush(bDescending?TEXT("Icons.SortDown"):TEXT("Icons.SortUp"));})].ToolTipText(FText::FromString(TEXT("排序")))]
            + SHorizontalBox::Slot().AutoWidth()[SNew(SComboButton).ComboButtonStyle(FAppStyle::Get(),TEXT("SimpleComboButton"))
                .OnGetMenuContent(this,&SREAssetBrowser::SettingsMenu).ButtonContent()[SNew(SImage).Image(FAppStyle::GetBrush(TEXT("Icons.Settings")))].ToolTipText(FText::FromString(TEXT("设置")))]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(8,0)[SAssignNew(FilterChips,SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4,4))]
        + SVerticalBox::Slot().AutoHeight().Padding(8,2)
        [ SNew(SButton).ButtonStyle(FAppStyle::Get(),TEXT("SimpleButton"))
            .Visibility_Lambda([this]{return Library && Operations()->GetBinding(BindingId).Root.IsEmpty()?EVisibility::Visible:EVisibility::Collapsed;})
            .Text(FText::FromString(TEXT("尚未绑定游戏文件目录 — 点击绑定已有解压目录")))
            .OnClicked_Lambda([this]{BindSource();return FReply::Handled();}) ]
        + SVerticalBox::Slot().FillHeight(1)
        [ SNew(SSplitter)
            + SSplitter::Slot().Value(0.24f)
            [ SAssignNew(Tree,STreeView<TSharedPtr<FREDirectory>>).TreeItemsSource(&Roots).SelectionMode(ESelectionMode::Single)
                .OnGenerateRow(this,&SREAssetBrowser::MakeDirectory)
                .OnGetChildren_Lambda([](auto Item,auto& Out){Out=Item->Children;})
                .OnContextMenuOpening_Lambda([this]{FMenuBuilder Menu(true,nullptr); Menu.AddMenuEntry(FText::FromString(TEXT("绑定已有解压目录")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSP(this,&SREAssetBrowser::BindSource),FCanExecuteAction::CreateSPLambda(this,[this]{return Library.IsValid()&&!Loading.IsValid();}))); return Menu.MakeWidget();})
                .OnSelectionChanged_Lambda([this](auto Item,ESelectInfo::Type Cause)
                { if(!Item || Cause==ESelectInfo::Direct) return; if(Loading.IsValid()){SyncTreeSelection();return;} if(!Library || Item->LibraryId!=Library->Id) LoadLibrary(LibraryDirectory()/(Item->LibraryId+TEXT(".reassetlib")),false); else Navigate(Item->Path); }) ]
            + SSplitter::Slot().Value(0.76f)
            [ SAssignNew(Tiles,STileView<TSharedPtr<FREAssetEntry>>).ListItemsSource(&Visible)
                .ItemWidth_Lambda([this]{return ThumbnailSize+16;}).ItemHeight_Lambda([this]{return ThumbnailSize+68;}).SelectionMode(ESelectionMode::Multi)
                .OnGenerateTile(this,&SREAssetBrowser::MakeTile)
                .OnMouseButtonDoubleClick_Lambda([this](auto Item){if(Item->Type==TEXT("folder"))Navigate(Item->Path);})
                .OnContextMenuOpening(this,&SREAssetBrowser::SelectionMenu) ]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(8,4)
        [ SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                .Text_Lambda([this]{return FText::FromString(FString::Printf(TEXT("%d 项 · 已选 %d 项   %s"),Visible.Num(),Tiles->GetNumItemsSelected(),*Status));})]
            + SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(FText::FromString(TEXT("取消加载")))
                .Visibility_Lambda([this]{return Loading.IsValid()?EVisibility::Visible:EVisibility::Collapsed;})
                .IsEnabled_Lambda([this]{return LibraryWork && LibraryWork->CanCancel();})
                .OnClicked_Lambda([this]{LibraryWork->bCancel=true;return FReply::Handled();})]
        ]
      ]
    ];
    TArray<FString> Installed;
    IFileManager::Get().FindFiles(Installed, *(LibraryDirectory() / TEXT("*.reassetlib")), true, false);
    if (!Installed.IsEmpty()) LoadLibrary(LibraryDirectory() / Installed[0], false);
}
SREAssetBrowser::~SREAssetBrowser() { Shutdown(); }
void SREAssetBrowser::Shutdown()
{
    if(bShutdown) return;
    bShutdown=true;
    if (LibraryWork && LibraryWork->CanCancel()) LibraryWork->bCancel = true;
    if(Loading.IsValid()) Loading.Wait();
    for(auto& Weak:Windows) if(auto Window=Weak.Pin())
    {
        Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());
        Window->SetContent(SNullWidget::NullWidget);
        // Slate is already draining its global window queue during engine exit.
        // Re-entering that queue here can destroy other editors mid-destructor.
        if(!IsEngineExitRequested()) Window->RequestDestroyWindow();
    }
    Windows.Reset();
    ChildSlot[SNullWidget::NullWidget];
    Thumbnails.Reset();
}
void SREAssetBrowser::Tick(const FGeometry&, double, float)
{
    if(bShutdown) return;
    Thumbnails->Tick();
    if(bResultsDirty && !Loading.IsValid()) { bResultsDirty=false; Refresh(); }
    if (Loading.IsValid() && LibraryWork)
    {
        const TCHAR* Stages[] = {TEXT("读取库包"), TEXT("建立索引"), TEXT("复制库包"), TEXT("正在完成安装，暂不可取消")};
        Status = FString::Printf(TEXT("%s · %d / %d"), Stages[int32(LibraryWork->Phase.Load())], LibraryWork->Completed.Load(), LibraryWork->Total.Load());
    }
    if (Loading.IsValid() && Loading.IsReady())
    {
        FLoaded Result = Loading.Consume();
        LibraryWork.Reset();
        if (!Result.Error.IsEmpty()) { Status = Result.Error; SyncTreeSelection(); return; }
        if (bInstallingLocal && (!Library || Library->Id != Result.Library->Id))
        { BuildTree(); Status = TEXT("安装完成，可在左侧选择新库"); return; }
        const bool bSameLibrary = Library && Library->Id == Result.Library->Id;
        const bool bCategoryRemoved = bSameLibrary && !Query.CatalogPath.IsEmpty() && !Result.Library->Directories.Contains(Query.CatalogPath);
        if (!bSameLibrary || bCategoryRemoved) Query.CatalogPath.Reset();
        Tiles->ClearSelection();
        Library = Result.Library;
        if(Result.bRebuilt) Operations()->InvalidateLibrary(Library->Id);
        Operations()->RegisterLibrary(Library);
        BindingId=Library->Id;
        Thumbnails = MakeShared<FREThumbnailCache>();
        BuildTree(); BuildFilterOptions(); Refresh();
        Status = FString::Printf(TEXT("%s · %d 可浏览条目 · 加载 %.2f 秒%s"), *Library->Game, Library->BrowseEntries.Num(), Result.Seconds,
            bCategoryRemoved ? TEXT(" · 原分类已删除，返回库根") : TEXT(""));
        if (Result.bRebuilt) Status += TEXT(" · 已从本地包重建索引：") + Library->CacheMissReason;
    }
    if(!LastTask.IsEmpty())
    {
        const auto Task=Operations()->GetTask(LastTask);
        const bool Running=Task.State==ERETaskState::Preparing || Task.State==ERETaskState::Running;
        if(bTaskWasRunning && !Running) Refresh();
        if(Running || bTaskWasRunning) Status=Task.Message;
        bTaskWasRunning=Running;
    }
}
void SREAssetBrowser::LoadLibrary(const FString& Path, bool bInstall)
{
    if (Loading.IsValid()) return;
    bInstallingLocal = bInstall;
    LibraryWork = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
    Status = TEXT("正在读取库…");
    Loading = Async(EAsyncExecution::ThreadPool, [Path, bInstall, Work = LibraryWork]
    {
        FLoaded Result;
        const double Start = FPlatformTime::Seconds();
        auto NewLibrary = MakeShared<FREAssetLibrary>();
        const FString Id = FPaths::GetBaseFilename(Path);
        FString InstalledPath = Path;
        if (bInstall)
        {
            InstalledPath = LibraryDirectory() / (Id + TEXT(".reassetlib"));
            if (!FREAssetLibrary::Install(Path, Id, InstalledPath, Result.Error, Work.Get())) return Result;
        }
        NewLibrary->Id = Id; NewLibrary->PackagePath = InstalledPath;
        FRELibraryWork* ReadWork = bInstall ? nullptr : Work.Get();
        if (!NewLibrary->ReadCache(InstalledPath + TEXT(".index"), ReadWork))
        {
            Result.bRebuilt=true;
            if (!NewLibrary->Load(InstalledPath, Id, Result.Error, ReadWork)) return Result;
            NewLibrary->SaveCache(InstalledPath + TEXT(".index"));
        }
        Result.Library = NewLibrary; Result.Seconds = FPlatformTime::Seconds() - Start;
        return Result;
    });
}
void SREAssetBrowser::BuildTree()
{
    Roots.Reset();
    TMap<FString, TSharedPtr<FREDirectory>> Nodes;
    auto Root = MakeShared<FREDirectory>();
    if (Library) { Root->LibraryId=Library->Id; Nodes.Add(TEXT(""), Root); Roots.Add(Root); }
    TArray<FString> Installed; IFileManager::Get().FindFiles(Installed,*(LibraryDirectory()/TEXT("*.reassetlib")),true,false);
    for(const auto& Name:Installed) if(!Library || FPaths::GetBaseFilename(Name)!=Library->Id)
    { auto Other=MakeShared<FREDirectory>(); Other->LibraryId=FPaths::GetBaseFilename(Name); Roots.Add(Other); }
    TArray<FString> Paths; if (Library) Paths = Library->Directories.Array(); Paths.Sort();
    for (const FString& Path : Paths)
    {
        auto Node = MakeShared<FREDirectory>(); Node->Path = Path; Node->LibraryId=Library->Id;
        Nodes.Add(Path, Node); Nodes.FindChecked(FPaths::GetPath(Path))->Children.Add(Node);
    }
    Tree->RequestTreeRefresh(); if (Library) Tree->SetItemExpansion(Root, true);
    SyncTreeSelection();
}
void SREAssetBrowser::Navigate(const FString& CatalogPath)
{
    if (!Library || Loading.IsValid()) return;
    Query.CatalogPath = CatalogPath;
    Tiles->ClearSelection(); SyncTreeSelection(); Refresh();
}
void SREAssetBrowser::SyncTreeSelection()
{
    Tree->ClearSelection();
    if (!Library) return;
    TArray<TSharedPtr<FREDirectory>> Pending = Roots;
    while (!Pending.IsEmpty())
    {
        auto Node = Pending.Pop();
        if (Node->LibraryId != Library->Id) continue;
        if (Node->Path == Query.CatalogPath) { Tree->SetSelection(Node, ESelectInfo::Direct); Tree->RequestScrollIntoView(Node); }
        if (Node->Path.IsEmpty() || Query.CatalogPath.StartsWith(Node->Path + TEXT("/"), ESearchCase::CaseSensitive)) Tree->SetItemExpansion(Node, true);
        Pending.Append(Node->Children);
    }
}
void SREAssetBrowser::LibraryInstalled(const FString& Path)
{
    if (Library && Library->Id == FPaths::GetBaseFilename(Path)) LoadLibrary(Path, false);
    else BuildTree();
}
void SREAssetBrowser::Refresh()
{
    if (!Library) return;
    Visible = Library->Query(Query);
    // Availability is populated by explicit validation; browsing never probes every source file.
    if (bAvailableOnly)
    {
        const auto Available=Operations()->GetKnownAvailableKeys(BindingId);
        Visible.RemoveAll([&](const auto& Entry){ return !Available.Contains(Entry->Key); });
    }
    if(Query.Search.IsEmpty() && Query.Type.IsEmpty() && Query.Category.IsEmpty() && Query.Tag.IsEmpty() && !bAvailableOnly)
        for(const auto& Path:Library->Directories) if(FPaths::GetPath(Path)==Query.CatalogPath)
        { auto Folder=MakeShared<FREAssetEntry>(); Folder->Path=Path; Folder->DisplayName=FPaths::GetCleanFilename(Path); Folder->Type=TEXT("folder"); Visible.Add(Folder); }
    Visible.Sort([this](const auto& A, const auto& B) { if((A->Type==TEXT("folder"))!=(B->Type==TEXT("folder"))) return A->Type==TEXT("folder"); return bDescending ? A->Path > B->Path : A->Path < B->Path; });
    Tiles->RebuildList();
    UpdateNavigation();
    Status = Library->Game;
}
TSharedRef<ITableRow> SREAssetBrowser::MakeDirectory(TSharedPtr<FREDirectory> Item,const TSharedRef<STableViewBase>& Owner)
{
    return SNew(STableRow<TSharedPtr<FREDirectory>>,Owner).Padding(FMargin(2,3))
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2,0,6,0)
                [SNew(SBox).WidthOverride(16).HeightOverride(16)[SNew(SImage).ColorAndOpacity(FStyleColors::AccentFolder).Image_Lambda([this,Item]{return FAppStyle::GetBrush(Tree->IsItemExpanded(Item)?TEXT("ContentBrowser.AssetTreeFolderOpen"):TEXT("ContentBrowser.AssetTreeFolderClosed"));})]]
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock).Font(FAppStyle::GetFontStyle(TEXT("NormalFont")))
                .Text(FText::FromString(Item->Path.IsEmpty()?Item->LibraryId:FPaths::GetCleanFilename(Item->Path)))]];
}
TSharedRef<ITableRow> SREAssetBrowser::MakeTile(TSharedPtr<FREAssetEntry> Item,const TSharedRef<STableViewBase>& Owner)
{
    const bool bFolder=Item->Type==TEXT("folder");
    auto Thumbnail=bFolder?MakeShared<FREThumbnail>():Thumbnails->Request(Library->PackagePath,Library->ThumbnailMember(*Item));
    const FSlateBrush* Icon=FAppStyle::GetBrush(bFolder?TEXT("ContentBrowser.ListViewFolderIcon"):Item->Type==TEXT("mesh")?TEXT("ClassThumbnail.StaticMesh"):Item->Type==TEXT("tex")?TEXT("ClassThumbnail.Texture2D"):TEXT("ContentBrowser.ColumnViewAssetIcon"));
    const auto State=bFolder?FREItemResult():Operations()->GetEntryStatus(BindingId,Item->Key);
    const TCHAR* Sources[]={TEXT("来源未知"),TEXT("未配置"),TEXT("本地可用"),TEXT("来源缺失")};
    const TCHAR* Checks[]={TEXT("未检查"),TEXT("通过"),TEXT("有警告"),TEXT("阻塞"),TEXT("不支持")};
    const FString StateText=FString(Sources[int32(State.Source)])+TEXT(" / ")+Checks[int32(State.Check)];
    auto Row=SNew(STableRow<TSharedPtr<FREAssetEntry>>,Owner).Style(FSlateStyleRegistry::FindSlateStyle(TEXT("ContentBrowser")),TEXT("ContentBrowser.AssetListView.TileTableRow")).Padding(4).OnDragDetected(this,&SREAssetBrowser::BeginDrag);
    TWeakPtr<STableRow<TSharedPtr<FREAssetEntry>>> WeakRow=Row;
    Row->SetContent(SNew(SOverlay)
        +SOverlay::Slot()[SNew(SBorder).Padding(1).BorderImage(FAppStyle::GetBrush(TEXT("ContentBrowser.AssetTileItem.DropShadow")))
            [SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[SNew(SBorder).Padding(4).BorderImage(FAppStyle::GetBrush(TEXT("ContentBrowser.AssetTileItem.ThumbnailAreaBackground")))
                    [SNew(SBox).HeightOverride_Lambda([this]{return ThumbnailSize;})[SNew(SImage).ColorAndOpacity(bFolder?FStyleColors::AccentFolder:FSlateColor(FLinearColor::White)).Image_Lambda([Thumbnail,Icon]{return Thumbnail->Brush?Thumbnail->Brush.Get():Icon;})]]]
                +SVerticalBox::Slot().FillHeight(1)[SNew(SBorder).Padding(6,3).BorderImage_Lambda([this,Item,WeakRow]
                    { const bool Selected=Tiles->IsItemSelected(Item); const auto Row=WeakRow.Pin(); const bool Hover=Row && Row->IsHovered();
                      return FAppStyle::GetBrush(Selected?(Hover?TEXT("ContentBrowser.AssetTileItem.AssetContentSelectedHoverBackground"):TEXT("ContentBrowser.AssetTileItem.AssetContentSelectedBackground")):(Hover?TEXT("ContentBrowser.AssetTileItem.AssetContentHoverBackground"):TEXT("ContentBrowser.AssetTileItem.AssetContent"))); })
                    [SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Item->DisplayName)).Font(FAppStyle::GetFontStyle(TEXT("ContentBrowser.AssetTileViewNameFont"))).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]
                        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(bFolder?TEXT("分类"):Item->Type.ToUpper())).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Font(FAppStyle::GetFontStyle(TEXT("SmallFont")))]
                        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(bFolder?FString():StateText)).Font(FAppStyle::GetFontStyle(TEXT("SmallFont"))).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]]]]]
        +SOverlay::Slot()[SNew(SImage).Visibility(EVisibility::HitTestInvisible).Image_Lambda([this,Item,WeakRow]
            {const bool Selected=Tiles->IsItemSelected(Item);const auto Row=WeakRow.Pin();const bool Hover=Row && Row->IsHovered();
             return FAppStyle::GetBrush(Selected?(Hover?TEXT("ContentBrowser.AssetTileItem.AssetBorderSelectedHoverBackground"):TEXT("ContentBrowser.AssetTileItem.AssetBorderSelectedBackground")):(Hover?TEXT("ContentBrowser.AssetTileItem.AssetBorderHoverBackground"):TEXT("NoBrush")));})]);
    if(bFolder) Row->SetToolTipText(FText::FromString(Item->Path));
    else Row->SetToolTip(SNew(SREAssetToolTip).Browser(SharedThis(this)).Key(Item->Key));
    return Row;
}
TSharedRef<SWidget> SREAssetBrowser::AddMenu()
{
    FMenuBuilder Menu(true, nullptr);
    Menu.BeginSection(TEXT("GET"), FText::FromString(TEXT("GET")));
    Menu.AddMenuEntry(FText::FromString(TEXT("下载 / 更新资产库")), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this]
    {
        auto Installer = SNew(SRELibraryInstaller).OnBrowse(FOnREBrowseLibrary::CreateSPLambda(this, [this](const FString& Path) { LoadLibrary(Path, false); }))
            .OnInstalled(FOnREBrowseLibrary::CreateSP(this,&SREAssetBrowser::LibraryInstalled));
        auto Window = SNew(SWindow).Title(FText::FromString(TEXT("添加 RE 资产库"))).ClientSize(FVector2D(900, 500)).SupportsMinimize(false).SupportsMaximize(false)[Installer];
        Windows.Add(Window); FSlateApplication::Get().AddWindow(Window);
    })));
    Menu.AddMenuEntry(FText::FromString(TEXT("安装本地库包")), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SREAssetBrowser::InstallLocal)));
    TArray<FString> Installed;
    IFileManager::Get().FindFiles(Installed, *(LibraryDirectory() / TEXT("*.reassetlib")), true, false);
    for (const FString& Name : Installed)
        Menu.AddMenuEntry(FText::FromString(TEXT("浏览 ") + FPaths::GetBaseFilename(Name)), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this, Name] { LoadLibrary(LibraryDirectory() / Name, false); })));
    Menu.AddMenuEntry(FText::FromString(TEXT("创建新库（后续阶段）")), FText(), FSlateIcon(), FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([] { return false; })));
    Menu.EndSection(); Menu.BeginSection(TEXT("Unpack"), FText::FromString(TEXT("Unpack")));
    Menu.AddMenuEntry(FText::FromString(TEXT("绑定已有解压目录")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSP(this,&SREAssetBrowser::BindSource),FCanExecuteAction::CreateSPLambda(this,[this]{return Library.IsValid();})));
    Menu.AddMenuEntry(FText::FromString(TEXT("完整配置与解压（后续阶段）")), FText(), FSlateIcon(), FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([] { return false; })));
    Menu.EndSection();
    return Menu.MakeWidget();
}
void SREAssetBrowser::InstallLocal()
{
    TArray<FString> Files;
    if (FDesktopPlatformModule::Get()->OpenFileDialog(nullptr, TEXT("安装现有 RE 资产库"), TEXT(""), TEXT(""), TEXT("RE Asset Library|*.reassetlib"), 0, Files)) LoadLibrary(Files[0], true);
}
void SREAssetBrowser::BindSource()
{
    if (!Library) { Status = TEXT("请先选择库"); return; }
    auto Binding=MakeShared<FRESourceBinding>(Operations()->GetBinding(BindingId));
    Binding->LibraryId=Library->Id;
    if(Binding->Game.IsEmpty()) Binding->Game=Library->Game;
    if(Binding->Platform.IsEmpty()) Binding->Platform=TEXT("stm");
    if(Binding->ImportRoot.IsEmpty()) Binding->ImportRoot=TEXT("/Game/")+Library->Game;
    auto Window=SNew(SWindow).Title(FText::FromString(TEXT("绑定已有解压目录 — ")+Library->Id)).ClientSize(FVector2D(620,360)).SupportsMaximize(false).SupportsMinimize(false);
    auto Fields=SNew(SVerticalBox);
    auto Field=[&](const FString& Label,FString FRESourceBinding::*Member)
    {
        Fields->AddSlot().AutoHeight().Padding(8)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(110)[SNew(STextBlock).Text(FText::FromString(Label))]]
            +SHorizontalBox::Slot().FillWidth(1)[SNew(SEditableTextBox).Text_Lambda([Binding,Member]{return FText::FromString((*Binding).*Member);}).OnTextCommitted_Lambda([Binding,Member](const FText& Value,ETextCommit::Type){(*Binding).*Member=Value.ToString();})]];
    };
    Field(TEXT("游戏"),&FRESourceBinding::Game); Field(TEXT("平台"),&FRESourceBinding::Platform);
    Field(TEXT("解压根目录"),&FRESourceBinding::Root);
    Fields->AddSlot().AutoHeight().Padding(8)[SNew(SButton).Text(FText::FromString(TEXT("选择含 natives 的目录…"))).OnClicked_Lambda([Binding]{ FString Selected; if(FDesktopPlatformModule::Get()->OpenDirectoryDialog(nullptr,TEXT("已有解压根目录"),Binding->Root,Selected)) Binding->Root=Selected; return FReply::Handled(); })];
    Field(TEXT("来源备注"),&FRESourceBinding::Note); Field(TEXT("导入根目录"),&FRESourceBinding::ImportRoot);
    auto Error=MakeShared<FString>();
    Fields->AddSlot().AutoHeight().Padding(8)[SNew(STextBlock).AutoWrapText(true).Text_Lambda([Error]{return FText::FromString(*Error);})];
    Fields->AddSlot().AutoHeight().Padding(8)[SNew(SButton).Text(FText::FromString(TEXT("保存绑定"))).OnClicked_Lambda([Weak=TWeakPtr<SREAssetBrowser>(SharedThis(this)),Binding,Error,WeakWindow=TWeakPtr<SWindow>(Window)]
    {
        if(Operations()->SetBinding(*Binding,*Error))
        {
            if(auto Browser=Weak.Pin()) { Browser->Refresh(); Browser->Status=TEXT("已绑定：")+Binding->Root; }
            WeakWindow.Pin()->RequestDestroyWindow();
        }
        return FReply::Handled();
    })];
    Window->SetContent(Fields); Windows.Add(Window); FSlateApplication::Get().AddWindow(Window);
}
FReply SREAssetBrowser::BeginDrag(const FGeometry&, const FPointerEvent& Event)
{
    auto Request=SelectionRequest();
    if (!Event.IsMouseButtonDown(EKeys::LeftMouseButton) || Request.AssetKeys.IsEmpty()) return FReply::Unhandled();
    auto Op=FREAssetDragDropOp::New(Request.AssetKeys.Num(), Request.ImportRoot,
        [Weak=TWeakPtr<SREAssetBrowser>(SharedThis(this)),Request](bool Flat,const FString& Target) mutable
        { Request.Mode=Flat?EREImportMode::Flat:EREImportMode::OriginalPath; Request.FlatTarget=Target; if(auto Browser=Weak.Pin()) Browser->Submit(Request,false); });
    Op->bOverride=Request.bReplaceExisting;
    return FReply::Handled().BeginDragDrop(Op);
}
FREOperationRequest SREAssetBrowser::SelectionRequest() const
{
    FREOperationRequest Request; if(!Library) return Request;
    Request.LibraryId=Library->Id; Request.BindingId=BindingId; Request.ImportRoot=Operations()->GetBinding(BindingId).ImportRoot; Request.bReplaceExisting=bOverride;
    for(const auto& Item:Tiles->GetSelectedItems()) if(!Item->Key.IsEmpty()) Request.AssetKeys.Add(Item->Key);
    return Request;
}
void SREAssetBrowser::RunSelection(bool bValidate,bool bFlat,const FString& Target,bool bRecheck,bool bPlace)
{
    auto Request=SelectionRequest();
    if(Request.AssetKeys.IsEmpty()) { Status=TEXT("请先选择资源条目"); return; }
    Request.bRecheck=bRecheck; Request.bPlace=bPlace; Request.Mode=bFlat?EREImportMode::Flat:EREImportMode::OriginalPath; Request.FlatTarget=Target;
    if(bFlat && Target.IsEmpty())
    {
        auto Window=SNew(SWindow).Title(FText::FromString(TEXT("选择 Flat Import 目录"))).ClientSize(FVector2D(500,500));
        auto Selected=MakeShared<FString>(Request.ImportRoot);
        FPathPickerConfig Config; Config.DefaultPath=Request.ImportRoot; Config.bAllowReadOnlyFolders=false; Config.bAddDefaultPath=true;
        Config.OnPathSelected=FOnPathSelected::CreateLambda([Selected](const FString& Path){*Selected=Path;});
        auto Picker=FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser")).Get().CreatePathPicker(Config);
        Window->SetContent(SNew(SVerticalBox)+SVerticalBox::Slot().FillHeight(1)[Picker]
            +SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(STextBlock).Text(FText::FromString(bOverride?TEXT("Override 开启：将更新同名主资产及依赖"):TEXT("Override 关闭：保留同名资产")))]
            +SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(SButton).Text_Lambda([Selected]{return FText::FromString(TEXT("导入到 ")+*Selected);}).OnClicked_Lambda([Weak=TWeakPtr<SREAssetBrowser>(SharedThis(this)),Request,Selected,WeakWindow=TWeakPtr<SWindow>(Window)]() mutable
            { Request.FlatTarget=*Selected; if(auto Browser=Weak.Pin()) Browser->Submit(Request,false); WeakWindow.Pin()->RequestDestroyWindow(); return FReply::Handled(); })]);
        Windows.Add(Window); FSlateApplication::Get().AddWindow(Window); return;
    }
    Submit(Request,bValidate);
}
void SREAssetBrowser::Submit(FREOperationRequest Request,bool bValidate)
{
    if (bTaskWasRunning || Loading.IsValid()) { Status=TEXT("已有任务进行中，请等待或取消后再运行"); return; }
    LastRequest=Request; bLastValidate=bValidate;
    LastTask=bValidate?Operations()->StartValidate(Request):Operations()->StartImport(Request);
    bTaskWasRunning=true; Status=Operations()->GetTask(LastTask).Message;
    ShowTask(LastTask,Request,bValidate);
}
void SREAssetBrowser::ShowTask(const FString& Id,const FREOperationRequest& Request,bool bValidate)
{
    const FString Header=Request.LibraryId+TEXT(" · ")+(bValidate?TEXT("Validate"):((Request.Mode==EREImportMode::Flat?TEXT("Flat → ")+Request.FlatTarget:TEXT("Import → ")+Request.ImportRoot)+(Request.bReplaceExisting?TEXT(" · Override 开启"):TEXT(" · Override 关闭"))));
    auto Window=SNew(SWindow).Title(FText::FromString(TEXT("RE2UE 任务结果"))).ClientSize(FVector2D(860,600));
    Window->SetContent(SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(STextBlock).Text(FText::FromString(Header))]
        +SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(SProgressBar).Percent_Lambda([Id]{return Operations()->GetTask(Id).Progress;})]
        +SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(STextBlock).Text_Lambda([Id]{return FText::FromString(Operations()->GetTask(Id).Message);})]
        +SVerticalBox::Slot().FillHeight(1).Padding(8)[SNew(SMultiLineEditableTextBox).IsReadOnly(true).Text_Lambda([Id]
        {
            FString Text;
            for(const auto& Item:Operations()->GetTask(Id).Items)
            {
                Text+=Item.Key+TEXT("\n")+StaticEnum<EREItemOutcome>()->GetNameStringByValue(int64(Item.Outcome))+TEXT(" ")+Item.MainAsset+TEXT("\n");
                for(const auto& Issue:Item.Issues) Text+=Issue.Code+TEXT(" / ")+Issue.Stage+TEXT("\n")+Issue.Path+TEXT("\n")+Issue.Message+TEXT("；")+Issue.Action+TEXT("\n");
                for(const auto& Path:Item.Assets) Text+=TEXT("  ")+Path+TEXT("\n");
                for(const auto& Dependency:Item.Dependencies) Text+=FString(Dependency.bRequired?TEXT("必需 · "):TEXT("可选 · "))+(Dependency.bChecked?(Dependency.bAvailable?TEXT("已找到 · "):TEXT("缺失 · ")):TEXT("未检查 · "))+Dependency.Path+TEXT("\n  ")+Dependency.Reason+TEXT("\n");
                Text+=Item.PlacementResult+TEXT("\n\n");
            }
            return FText::FromString(Text);
        })]
        +SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(SButton).Text(FText::FromString(TEXT("取消剩余项"))).IsEnabled_Lambda([Id]{auto State=Operations()->GetTask(Id).State;return State==ERETaskState::Preparing||State==ERETaskState::Running;}).OnClicked_Lambda([Id]{Operations()->CancelTask(Id);return FReply::Handled();})]);
    Windows.Add(Window); FSlateApplication::Get().AddWindow(Window);
}
TSharedPtr<SWidget> SREAssetBrowser::SelectionMenu()
{
    FMenuBuilder Menu(true,nullptr);
    auto CanSelect=FCanExecuteAction::CreateSPLambda(this,[this]{return !SelectionRequest().AssetKeys.IsEmpty();});
    Menu.AddMenuEntry(FText::FromString(TEXT("重新检查（绕过缓存）")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSPLambda(this,[this]{RunSelection(true,false,FString(),true);}),CanSelect));
    Menu.AddMenuEntry(FText::FromString(TEXT("导入并放置到当前关卡原点")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSPLambda(this,[this]{RunSelection(false,false,FString(),false,true);}),FCanExecuteAction::CreateSPLambda(this,[this]{const auto Items=Tiles->GetSelectedItems();return !Items.IsEmpty() && !Items.ContainsByPredicate([](const auto& Item){return Item->Type!=TEXT("mesh");});})));
    Menu.AddMenuEntry(FText::FromString(TEXT("查看检查 / 依赖结果")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSP(this,&SREAssetBrowser::ShowEntryResults),CanSelect));
    if(!LastTask.IsEmpty()) Menu.AddMenuEntry(FText::FromString(TEXT("查看最近任务")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSPLambda(this,[this]{ShowTask(LastTask,LastRequest,bLastValidate);})));
    for(bool bLocate:{false,true}) Menu.AddSubMenu(FText::FromString(bLocate?TEXT("在 Content Browser 中定位"):TEXT("打开 UE 资产")),FText(),FNewMenuDelegate::CreateSPLambda(this,[this,bLocate](FMenuBuilder& Sub)
    {
        for(const auto& Key:SelectionRequest().AssetKeys) for(const auto& Mapping:Operations()->GetMappingDetails(Key))
        {
            const bool bExists=Mapping.State==EREMappingState::Valid || Mapping.State==EREMappingState::Unrecorded;
            Sub.AddMenuEntry(FText::FromString(Mapping.Mode+TEXT(" · ")+Mapping.Target+(bExists?TEXT(""):TEXT(" · 缺失或类型不符"))),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSPLambda(this,[Mapping,bLocate]
            {
                if(bLocate)
                {
                    const auto Asset=FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssetByObjectPath(FSoftObjectPath(Mapping.Target+TEXT(".")+FPackageName::GetShortName(Mapping.Target)));
                    FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser")).Get().SyncBrowserToAssets(TArray<FAssetData>{Asset});
                }
                else if(UObject* Asset=RE2UE::ExistingAsset(Mapping.Target)) GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Asset);
            }),FCanExecuteAction::CreateLambda([bExists]{return bExists;})));
        }
    }));
    return Menu.MakeWidget();
}
void SREAssetBrowser::ShowEntryResults()
{
    FString Text;
    for(const auto& Key:SelectionRequest().AssetKeys)
    {
        const auto Result=Operations()->GetEntryStatus(BindingId,Key);
        Text+=Key+TEXT("\n");
        for(const auto& Issue:Result.Issues) Text+=Issue.Message+TEXT("\n下一步：")+Issue.Action+TEXT("\n");
        if(Result.Dependencies.IsEmpty()) Text+=TEXT("尚未保留依赖分析，请显式运行 Validate。\n");
        for(const auto& Dependency:Result.Dependencies)
            Text+=FString(Dependency.bRequired?TEXT("必需 · "):TEXT("可选 · "))+(Dependency.bChecked?(Dependency.bAvailable?TEXT("已找到 · "):TEXT("缺失 · ")):TEXT("未检查 · "))+Dependency.Path+TEXT("\n  ")+Dependency.Reason+TEXT("\n");
        for(const auto& Mapping:Operations()->GetMappingDetails(Key))
        {
            Text+=TEXT("\n")+Mapping.Mode+TEXT(" → ")+Mapping.Target+TEXT(" · ")+StaticEnum<EREMappingState>()->GetNameStringByValue(int64(Mapping.State))+(Mapping.bNeedsRecheck?TEXT(" · 需重新导入"):TEXT(""));
            Text+=TEXT("\n导入时来源：")+(Mapping.Source.Root.IsEmpty()?TEXT("未记录"):Mapping.Source.SourcePath)+TEXT("\n游戏 / 修订：")+Mapping.Source.Game+TEXT(" / ")+Mapping.Source.LibraryRevision+TEXT("\n");
            for(const auto& Version:Mapping.Source.UsedVersions) Text+=Version.Key+TEXT(" = ")+Version.Value+TEXT("\n");
        }
        Text+=TEXT("\n\n");
    }
    auto Window=SNew(SWindow).Title(FText::FromString(TEXT("RE2UE 检查与依赖结果"))).ClientSize(FVector2D(860,600))
        [SNew(SMultiLineEditableTextBox).IsReadOnly(true).Text(FText::FromString(Text))];
    Windows.Add(Window); FSlateApplication::Get().AddWindow(Window);
}
