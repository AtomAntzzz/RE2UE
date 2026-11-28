#pragma once

#include "RE2UETypes.h"
#include "Async/Future.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STreeView.h"

class FREAssetLibrary;
struct FREAssetEntry;

class SRESceneChainPicker : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRESceneChainPicker) : _SceneSettings(nullptr), _ChainSettings(nullptr), _TargetMeshPath(nullptr) {}
		SLATE_ARGUMENT(TSharedPtr<const FREAssetLibrary>, Library)
		SLATE_ARGUMENT(FRESourceBinding, Binding)
		SLATE_ARGUMENT(TArray<FString>, AssetKeys)
		SLATE_ARGUMENT(FRESceneImportSettings*, SceneSettings)
		SLATE_ARGUMENT(FREChainImportSettings*, ChainSettings)
		SLATE_ARGUMENT(const FString*, TargetMeshPath)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	FText GetValidationError() const;
	void RefreshSelection();
	void Tick(const FGeometry& Geometry, double Time, float Delta) override;

private:
	struct FRow
	{
		FString Key;
		FString Label;
		int32 Index = INDEX_NONE;
		int32 NumSelectable = 0;
		TArray<TSharedPtr<FRow>> Children;
	};
	using FItem = TSharedPtr<FRow>;
	struct FPreview
	{
		TArray<FItem> Roots;
		TArray<FString> Errors;
	};
	TFuture<FPreview> Preview;
	TArray<FItem> Sources;
	TSharedPtr<STreeView<FItem>> Tree;
	TMap<FString, FREImportIndexSelection>* Selections;
	FText Status;
	const FREChainImportSettings* ChainSettings = nullptr;
	const FString* TargetMeshPath = nullptr;
	FString PreviewMeshPath;
	FText AssignmentStatus;
	bool bLoadingMesh = false;
	int32 NumSources = 0;
	void RefreshMeshPreview();
	static bool ReadSource(const FREAssetLibrary& Library, const FRESourceBinding& Binding, const FREAssetEntry& Entry, bool bScene, FRow& Source, FString& Error);
	bool bLoadingStarted = false;

	TSharedRef<ITableRow> BuildRow(FItem Row, const TSharedRef<STableViewBase>& Owner);
	void SelectSubtree(FItem Row, bool bSelected);
};
