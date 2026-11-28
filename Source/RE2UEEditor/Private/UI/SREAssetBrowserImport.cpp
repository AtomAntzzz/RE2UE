#include "SREAssetBrowser.h"
#include "ImportOptions/SREImportOptionsWindow.h"
#include "Framework/Application/SlateApplication.h"
#include "RE2UESubsystem.h"
#include "Editor.h"

bool SREAssetBrowser::ShowImportOptions(FREOperationRequest& Request)
{
	const auto Binding = GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetBinding(Request.BindingId);
	return RE2UE::ShowImportOptionsWindow(Request, Library.ToSharedRef(), Binding, FSlateApplication::Get().FindWidgetWindow(SharedThis(this)));
}
