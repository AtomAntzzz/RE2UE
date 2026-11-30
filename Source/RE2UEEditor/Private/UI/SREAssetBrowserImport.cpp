#include "SREAssetBrowser.h"
#include "ImportOptions/SREImportOptionsWindow.h"
#include "Framework/Application/SlateApplication.h"
#include "RE2UESubsystem.h"
#include "Editor.h"

bool SREAssetBrowser::ShowImportOptions(FREOperationRequest& Request)
{
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	FRESourceBinding Binding = Service->GetBinding(Request.BindingId);
	if (Request.ImportRoot.IsEmpty() && Library)
	{
		Request.ImportRoot = TEXT("/Game/") + Library->Game;
	}
	if (!RE2UE::ShowImportOptionsWindow(Request, Library.ToSharedRef(), Binding, FSlateApplication::Get().FindWidgetWindow(SharedThis(this))))
	{
		return false;
	}
	if (Request.Mode == EREImportMode::OriginalPath && !Request.ImportRoot.IsEmpty() && Request.ImportRoot != Binding.ImportRoot && !Binding.Root.IsEmpty())
	{
		Binding.ImportRoot = Request.ImportRoot;
		FString SaveError;
		Service->SetBinding(Binding, SaveError);
	}
	return true;
}
