#include "SREAssetBrowser.h"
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

static FString LibraryDirectory() { return FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries"); }
static URE2UESubsystem* Operations() { return GEditor->GetEditorSubsystem<URE2UESubsystem>(); }

void SREAssetBrowser::Construct(const FArguments&)
{
    Thumbnails = MakeShared<FREThumbnailCache>();
    bOverride = Operations()->GetOverridePreference();
    ChildSlot
    [ SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(4)
        [ SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[SNew(SComboButton).OnGetMenuContent(this, &SREAssetBrowser::AddMenu).ButtonContent()[SNew(STextBlock).Text(FText::FromString(TEXT("Add")))]]
            + SHorizontalBox::Slot().AutoWidth().Padding(4,0)[SNew(SButton).Text(FText::FromString(TEXT("绑定已有目录"))).OnClicked_Lambda([this] { BindSource(); return FReply::Handled(); })]
            + SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(FText::FromString(TEXT("Validate"))).IsEnabled_Lambda([this]{return !SelectionRequest().AssetKeys.IsEmpty();}).OnClicked_Lambda([this] { RunSelection(true, false); return FReply::Handled(); })]
            + SHorizontalBox::Slot().AutoWidth().Padding(4,0)[SNew(SButton).Text(FText::FromString(TEXT("Import"))).IsEnabled_Lambda([this]{return !SelectionRequest().AssetKeys.IsEmpty();}).OnClicked_Lambda([this] { RunSelection(false, false); return FReply::Handled(); })]
            + SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(FText::FromString(TEXT("Flat Import"))).IsEnabled_Lambda([this]{return !SelectionRequest().AssetKeys.IsEmpty();}).OnClicked_Lambda([this] { RunSelection(false, true); return FReply::Handled(); })]
            + SHorizontalBox::Slot().AutoWidth().Padding(8,0)[SNew(SCheckBox).IsChecked(bOverride ? ECheckBoxState::Checked : ECheckBoxState::Unchecked).OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bOverride = State == ECheckBoxState::Checked; Operations()->SetOverridePreference(bOverride); })[SNew(STextBlock).Text(FText::FromString(TEXT("Override")))]]
            + SHorizontalBox::Slot().AutoWidth()[SNew(SComboButton).OnGetMenuContent_Lambda([this]{ return SelectionMenu().ToSharedRef(); }).ButtonContent()[SNew(STextBlock).Text(FText::FromString(TEXT("更多操作")))]]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(4)
        [ SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)[SNew(SSearchBox).HintText(FText::FromString(TEXT("在当前库 / 目录搜索名称或路径"))).OnTextChanged_Lambda([this](const FText& Text) { Query.Search = Text.ToString(); Refresh(); })]
            + SHorizontalBox::Slot().AutoWidth().Padding(6,0)[SNew(SCheckBox).IsChecked(ECheckBoxState::Checked).OnCheckStateChanged_Lambda([this](ECheckBoxState State) { Query.bRecursive = State == ECheckBoxState::Checked; Refresh(); })[SNew(STextBlock).Text(FText::FromString(TEXT("递归")))]]
            + SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(FText::FromString(TEXT("排序 ↑↓"))).OnClicked_Lambda([this] { bDescending = !bDescending; Refresh(); return FReply::Handled(); })]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(4)
        [ SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)[SNew(SEditableTextBox).HintText(FText::FromString(TEXT("类型（mesh / tex…）"))).OnTextChanged_Lambda([this](const FText& Text) { Query.Type = Text.ToString().ToLower(); Refresh(); })]
            + SHorizontalBox::Slot().FillWidth(1).Padding(4,0)[SNew(SEditableTextBox).HintText(FText::FromString(TEXT("分类"))).OnTextChanged_Lambda([this](const FText& Text) { Query.Category = Text.ToString(); Refresh(); })]
            + SHorizontalBox::Slot().FillWidth(1)[SNew(SEditableTextBox).HintText(FText::FromString(TEXT("标签"))).OnTextChanged_Lambda([this](const FText& Text) { Query.Tag = Text.ToString(); Refresh(); })]
            + SHorizontalBox::Slot().AutoWidth().Padding(8,0)[SNew(SCheckBox).OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bAvailableOnly = State == ECheckBoxState::Checked; Refresh(); })[SNew(STextBlock).Text(FText::FromString(TEXT("已知本地可用")))]]
        ]
        + SVerticalBox::Slot().FillHeight(1)
        [ SNew(SSplitter)
            + SSplitter::Slot().Value(0.24f)
            [ SAssignNew(Tree, STreeView<TSharedPtr<FREDirectory>>).TreeItemsSource(&Roots)
                .OnGenerateRow(this, &SREAssetBrowser::MakeDirectory)
                .OnGetChildren_Lambda([](auto Item, auto& Out) { Out = Item->Children; })
                .OnSelectionChanged_Lambda([this](auto Item, ESelectInfo::Type) { if (Item) { if(!Library || Item->LibraryId!=Library->Id) { Query.Directory.Reset(); LoadLibrary(LibraryDirectory()/(Item->LibraryId+TEXT(".reassetlib")),false); } else { Query.Directory = Item->Path; Refresh(); } } }) ]
            + SSplitter::Slot().Value(0.76f)
            [ SAssignNew(Tiles, STileView<TSharedPtr<FREAssetEntry>>).ListItemsSource(&Visible)
                .ItemWidth(160).ItemHeight(190).SelectionMode(ESelectionMode::Multi)
                .OnGenerateTile(this, &SREAssetBrowser::MakeTile)
                .OnMouseButtonDoubleClick_Lambda([this](auto Item){ if(Item->Type==TEXT("folder")) { Query.Directory=Item->Path; Refresh(); } })
                .OnContextMenuOpening(this,&SREAssetBrowser::SelectionMenu) ]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(4)[SNew(STextBlock).Text_Lambda([this] { return FText::FromString(Status); })]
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
    if (Loading.IsValid() && Loading.IsReady())
    {
        FLoaded Result = Loading.Consume();
        if (!Result.Error.IsEmpty()) { Status = Result.Error; return; }
        Library = Result.Library;
        if(Result.bRebuilt) Operations()->InvalidateLibrary(Library->Id);
        Operations()->RegisterLibrary(Library);
        BindingId=Library->Id;
        ImportRoot=Operations()->GetBinding(BindingId).ImportRoot;
        Thumbnails = MakeShared<FREThumbnailCache>();
        BuildTree(); Refresh();
        Status = FString::Printf(TEXT("%s · %d 条目 · 加载 %.2f 秒"), *Library->Game, Library->Entries.Num(), Result.Seconds);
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
    Library.Reset(); Visible.Reset(); Tiles->ClearSelection(); Tiles->RequestListRefresh();
    Status = TEXT("正在读取库…");
    Loading = Async(EAsyncExecution::ThreadPool, [Path, bInstall]
    {
        FLoaded Result;
        const double Start = FPlatformTime::Seconds();
        auto NewLibrary = MakeShared<FREAssetLibrary>();
        const FString Id = FPaths::GetBaseFilename(Path);
        FString InstalledPath = Path;
        if (bInstall)
        {
            InstalledPath = LibraryDirectory() / (Id + TEXT(".reassetlib"));
            if (!FREAssetLibrary::Install(Path, Id, InstalledPath, Result.Error)) return Result;
        }
        NewLibrary->Id = Id; NewLibrary->PackagePath = InstalledPath;
        if (!NewLibrary->ReadCache(InstalledPath + TEXT(".index")))
        {
            Result.bRebuilt=true;
            if (!NewLibrary->Load(InstalledPath, Id, Result.Error)) return Result;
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
    auto Root = MakeShared<FREDirectory>(); Root->LibraryId=Library->Id; Nodes.Add(TEXT(""), Root); Roots.Add(Root);
    TArray<FString> Installed; IFileManager::Get().FindFiles(Installed,*(LibraryDirectory()/TEXT("*.reassetlib")),true,false);
    for(const auto& Name:Installed) if(FPaths::GetBaseFilename(Name)!=Library->Id)
    { auto Other=MakeShared<FREDirectory>(); Other->LibraryId=FPaths::GetBaseFilename(Name); Roots.Add(Other); }
    TArray<FString> Paths = Library->Directories.Array(); Paths.Sort();
    for (const FString& Path : Paths)
    {
        auto Node = MakeShared<FREDirectory>(); Node->Path = Path; Node->LibraryId=Library->Id;
        Nodes.Add(Path, Node); Nodes.FindChecked(FPaths::GetPath(Path))->Children.Add(Node);
    }
    Tree->RequestTreeRefresh(); Tree->SetItemExpansion(Root, true);
}
void SREAssetBrowser::Refresh()
{
    if (!Library) return;
    const double Start = FPlatformTime::Seconds();
    Visible = Library->Query(Query);
    // Availability is populated by explicit validation; browsing never probes every source file.
    if (bAvailableOnly)
    {
        const auto Available=Operations()->GetKnownAvailableKeys(BindingId);
        Visible.RemoveAll([&](const auto& Entry){ return !Available.Contains(Entry->Key); });
    }
    if(Query.Search.IsEmpty() && Query.Type.IsEmpty() && Query.Category.IsEmpty() && Query.Tag.IsEmpty() && !bAvailableOnly)
        for(const auto& Path:Library->Directories) if(FPaths::GetPath(Path)==Query.Directory)
        { auto Folder=MakeShared<FREAssetEntry>(); Folder->Path=Path; Folder->DisplayName=FPaths::GetCleanFilename(Path); Folder->Type=TEXT("folder"); Visible.Add(Folder); }
    Visible.Sort([this](const auto& A, const auto& B) { if((A->Type==TEXT("folder"))!=(B->Type==TEXT("folder"))) return A->Type==TEXT("folder"); return bDescending ? A->Path > B->Path : A->Path < B->Path; });
    Tiles->RebuildList();
    Status = FString::Printf(TEXT("%s / %s · %d 条目 · 查询 %.1f ms"), *Library->Game, *Query.Directory, Visible.Num(), (FPlatformTime::Seconds() - Start) * 1000);
}
TSharedRef<ITableRow> SREAssetBrowser::MakeDirectory(TSharedPtr<FREDirectory> Item, const TSharedRef<STableViewBase>& Owner)
{
    return SNew(STableRow<TSharedPtr<FREDirectory>>, Owner)[SNew(STextBlock).Text(FText::FromString(Item->Path.IsEmpty() ? Item->LibraryId : FPaths::GetCleanFilename(Item->Path)))];
}
TSharedRef<ITableRow> SREAssetBrowser::MakeTile(TSharedPtr<FREAssetEntry> Item, const TSharedRef<STableViewBase>& Owner)
{
    auto Thumbnail = Item->Type==TEXT("folder") ? MakeShared<FREThumbnail>() : Thumbnails->Request(Library->PackagePath, Library->ThumbnailMember(*Item));
    const FSlateBrush* Icon=FAppStyle::GetBrush(Item->Type==TEXT("folder") ? TEXT("ContentBrowser.AssetTreeFolderOpen") : Item->Type==TEXT("mesh") ? TEXT("ClassThumbnail.StaticMesh") : Item->Type==TEXT("tex") ? TEXT("ClassThumbnail.Texture2D") : TEXT("ContentBrowser.ColumnViewAssetIcon"));
    const auto State=Item->Key.IsEmpty()?FREItemResult():Operations()->GetEntryStatus(BindingId,Item->Key);
    const TCHAR* Sources[]={TEXT("来源未知"),TEXT("未配置"),TEXT("本地可用"),TEXT("缺少来源")};
    const TCHAR* Checks[]={TEXT("未检查"),TEXT("通过"),TEXT("有警告"),TEXT("阻塞"),TEXT("不支持")};
    const FString StateText=FString(Sources[int32(State.Source)])+TEXT(" / ")+Checks[int32(State.Check)];
    return SNew(STableRow<TSharedPtr<FREAssetEntry>>, Owner).OnDragDetected(this, &SREAssetBrowser::BeginDrag)
        .ToolTipText_Lambda([Item,Thumbnail,StateText]{ return FText::FromString(Item->Path+TEXT("\nKey: ")+Item->Key+TEXT("\n")+Item->Category+TEXT("\n")+Item->Tags+TEXT("\n")+StateText+(Thumbnail->Error.IsEmpty()?FString():TEXT("\n缩略图：")+Thumbnail->Error)); })
        [ SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(128).HeightOverride(128)[SNew(SImage).Image_Lambda([Thumbnail,Icon]()->const FSlateBrush* { return Thumbnail->Brush ? Thumbnail->Brush.Get() : Icon; })]]
            + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Item->DisplayName)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]
            + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Item->Type))]
            + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Item->Type==TEXT("folder")?FString():StateText)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]
        ];
}
TSharedRef<SWidget> SREAssetBrowser::AddMenu()
{
    FMenuBuilder Menu(true, nullptr);
    Menu.BeginSection(TEXT("GET"), FText::FromString(TEXT("GET")));
    Menu.AddMenuEntry(FText::FromString(TEXT("下载 / 更新资产库")), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this]
    {
        auto Installer = SNew(SRELibraryInstaller).OnBrowse(FOnREBrowseLibrary::CreateSPLambda(this, [this](const FString& Path) { LoadLibrary(Path, false); }));
        auto Window = SNew(SWindow).Title(FText::FromString(TEXT("添加 RE 资产库"))).ClientSize(FVector2D(850, 460))[Installer];
        Windows.Add(Window); FSlateApplication::Get().AddWindow(Window);
    })));
    Menu.AddMenuEntry(FText::FromString(TEXT("安装本地库包")), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SREAssetBrowser::InstallLocal)));
    TArray<FString> Installed;
    IFileManager::Get().FindFiles(Installed, *(LibraryDirectory() / TEXT("*.reassetlib")), true, false);
    for (const FString& Name : Installed)
        Menu.AddMenuEntry(FText::FromString(TEXT("浏览 ") + FPaths::GetBaseFilename(Name)), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this, Name] { LoadLibrary(LibraryDirectory() / Name, false); })));
    Menu.EndSection(); Menu.BeginSection(TEXT("Unpack"), FText::FromString(TEXT("Unpack")));
    Menu.AddMenuEntry(FText::FromString(TEXT("完整配置与解压（后续阶段）")), FText(), FSlateIcon(), FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([] { return false; })));
    Menu.AddMenuEntry(FText::FromString(TEXT("创建新库（后续阶段）")), FText(), FSlateIcon(), FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([] { return false; })));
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
            if(auto Browser=Weak.Pin()) { Browser->ImportRoot=Binding->ImportRoot; Browser->Refresh(); Browser->Status=TEXT("已绑定：")+Binding->Root; }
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
    Request.LibraryId=Library->Id; Request.BindingId=BindingId; Request.ImportRoot=ImportRoot; Request.bReplaceExisting=bOverride;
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
        auto Selected=MakeShared<FString>(ImportRoot);
        FPathPickerConfig Config; Config.DefaultPath=ImportRoot; Config.bAllowReadOnlyFolders=false; Config.bAddDefaultPath=true;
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
    Menu.AddMenuEntry(FText::FromString(TEXT("打开已导入资产")),FText(),FSlateIcon(),FUIAction(FExecuteAction::CreateSPLambda(this,[this]
    { int32 Opened=0; for(const auto& Key:SelectionRequest().AssetKeys) for(const auto& Path:Operations()->GetMappings(Key)) Opened+=GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(RE2UE::ExistingAsset(Path))?1:0; if(!Opened) Status=TEXT("没有可打开的导入资产，请先导入或重新导入"); }),CanSelect));
    return Menu.MakeWidget();
}
