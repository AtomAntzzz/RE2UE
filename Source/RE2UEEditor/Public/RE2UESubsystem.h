#pragma once
#include "EditorSubsystem.h"
#include "RE2UETypes.h"
#include "RE2UESubsystem.generated.h"
class FREAssetLibrary;
struct FRE2UEService;

// Editor task service. Preparation runs on a worker; object writes and publication run in Tick.
// Start methods return task IDs; GetTask returns a snapshot. Cancellation stops at safe boundaries.
UCLASS()
class RE2UEEDITOR_API URE2UESubsystem : public UEditorSubsystem
{
	GENERATED_BODY()

public:
	URE2UESubsystem();
	URE2UESubsystem(FVTableHelper& Helper);
	virtual ~URE2UESubsystem() override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	UFUNCTION(BlueprintCallable, Category = "RE2UE")
	bool SetBinding(const FRESourceBinding& Binding, FString& Error);
	UFUNCTION(BlueprintCallable, Category = "RE2UE")
	FRESourceBinding GetBinding(const FString& BindingId) const;
	UFUNCTION(BlueprintCallable, Category = "RE2UE")
	FString StartValidate(const FREOperationRequest& Request);
	UFUNCTION(BlueprintCallable, Category = "RE2UE")
	FString StartImport(const FREOperationRequest& Request);
	UFUNCTION(BlueprintCallable, Category = "RE2UE")
	FRETaskResult GetTask(const FString& TaskId) const;
	// Game-thread view for Slate; do not retain the pointer across service changes.
	const FRETaskResult* FindTask(const FString& TaskId) const;
	UFUNCTION(BlueprintCallable, Category = "RE2UE")
	bool CancelTask(const FString& TaskId);
	UFUNCTION(BlueprintCallable, Category = "RE2UE")
	FREItemResult GetEntryStatus(const FString& BindingId, const FString& AssetKey) const;
	int32 GetCachedEntryCheckCount(const FString& BindingId, const TArray<FString>& AssetKeys) const;
	UFUNCTION(BlueprintCallable, Category = "RE2UE")
	TArray<FString> GetMappings(const FString& AssetKey) const;
	UFUNCTION(BlueprintCallable, Category = "RE2UE")
	TArray<FREImportMapping> GetMappingDetails(const FString& AssetKey) const;
	DECLARE_MULTICAST_DELEGATE(FOnResultsChanged);
	FOnResultsChanged OnResultsChanged;
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnTaskStage, const FString&);
	FOnTaskStage OnTaskStage;
	void RegisterLibrary(TSharedPtr<FREAssetLibrary> Library);
	TSet<FString> GetKnownAvailableKeys(const FString& BindingId) const;
	void InvalidateLibrary(const FString& LibraryId);

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FRETaskCPUThrottlingTest;
	friend class FREValidationNotificationsTest;
#endif
	TUniquePtr<FRE2UEService> Service;
	FString Start(const FREOperationRequest& Request, bool bImport);
	bool Tick(float Delta);
	bool ShouldDisableCPUThrottling() const;
};
