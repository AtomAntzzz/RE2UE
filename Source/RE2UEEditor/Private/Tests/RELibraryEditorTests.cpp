#include "UI/SRELibraryEditor.h"
#include "Library/RELibraryCreation.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryEditorSaveTest, "RE2UE.UI.LibraryEditorSave", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryEditorSaveTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/LibraryEditor") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	FRELibraryCreationRequest Request;
	Request.Game = TEXT("TEST");
	Request.Name = TEXT("Editable fixture");
	Request.Source = ERELibraryCreationSource::ListFile;
	Request.SourcePath = Root / TEXT("source.list");
	FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.1\nnatives/stm/a.tex.2\n"), *Request.SourcePath);
	FString Error;
	FRELibraryCreationPreview Preview;
	if (!TestTrue(TEXT("Preview editor fixture"), RE2UE::PreviewLibraryCreation(Request, Preview, Error))) { AddError(Error); return false; }
	const FString Package = Root / TEXT("editable.reassetlib");
	if (!TestTrue(TEXT("Package editor fixture"), RE2UE::CreateLibraryPackage(Request, Preview, Package, Error))) { AddError(Error); return false; }
	auto Library = MakeShared<FREAssetLibrary>();
	if (!TestTrue(TEXT("Load editor fixture"), Library->Load(Package, TEXT("id"), Error))) { AddError(Error); return false; }
	int32 SavedCount = 0;
	auto Editor = SNew(SRELibraryEditor).Library(Library).OnSaved_Lambda([&]
	{
		++SavedCount;
		TestTrue(TEXT("Browser reloads saved catalog after callback"), FRELibraryWorkspace::ApplySavedCatalog(*Library, Error));
	});
	TestFalse(TEXT("Catalog controls are disabled while opening"), Editor->CanEdit());
	Editor->Future.Wait();
	Editor->Tick(FGeometry(), 0, 0);
	TestTrue(TEXT("Catalog controls are enabled after opening"), Editor->CanEdit());
	TestTrue(TEXT("Ready catalog has no persistent instructions"), Editor->Status.IsEmpty());
	TestEqual(TEXT("Maintenance exposes hidden dependency records"), Editor->VisibleEntries.Num(), 2);
	Editor->Search = TEXT("a.tex");
	Editor->RefreshEntries();
	if (!TestEqual(TEXT("Search can select a hidden dependency"), Editor->VisibleEntries.Num(), 1)) { return false; }
	Editor->VisibleEntries[0]->DisplayName = TEXT("Updated texture");
	Editor->VisibleEntries[0]->Category = TEXT("Textures/Character");
	Editor->VisibleEntries[0]->Tags = TEXT("skin,edited");
	Editor->MarkEdited();
	TestEqual(TEXT("Unsaved edits stay out of browser"), Library->Entries[1]->DisplayName, FString(TEXT("a.tex")));
	Editor->Start(SRELibraryEditor::EOperation::Save);
	Editor->Future.Wait();
	Editor->Tick(FGeometry(), 0, 0);
	TestFalse(TEXT("Successful save clears dirty state"), Editor->bDirty);
	TestEqual(TEXT("Save refreshes browser once"), SavedCount, 1);
	TestEqual(TEXT("Browser receives edited name"), Library->Entries[1]->DisplayName, FString(TEXT("Updated texture")));
	TestEqual(TEXT("Browser receives edited category"), Library->Entries[1]->Category, FString(TEXT("Textures/Character")));
	TestEqual(TEXT("Browser receives edited tags"), Library->Entries[1]->Tags, FString(TEXT("skin,edited")));
	FREAssetLibrary Archive;
	TestTrue(TEXT("Original archive still loads"), Archive.Load(Package, TEXT("id"), Error));
	TestEqual(TEXT("Save action does not package automatically"), Archive.Entries[1]->DisplayName, FString(TEXT("a.tex")));
	return true;
}
