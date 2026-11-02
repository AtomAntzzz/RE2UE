#include "REAutomation.h"
#include "RE2UELog.h"
#include "RE2UESubsystem.h"
#include "Editor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "JsonObjectConverter.h"
#include "Serialization/JsonSerializer.h"

static void PrintTask(const FRETaskResult& Task)
{
	FString Json;
	FJsonObjectConverter::UStructToJsonObjectString(Task, Json);
	UE_LOG(LogRE2UE, Display, TEXT("RE2UE.Result %s"), *Json);
}
void FREAutomation::Register()
{
	for (bool bImport : {false, true})
	{
		Commands.Add(
		    IConsoleManager::Get().RegisterConsoleCommand(bImport ? TEXT("RE2UE.Import") : TEXT("RE2UE.Validate"),
		        TEXT("<RequestJsonPath>: submit an explicit RE2UE request"),
		        FConsoleCommandWithArgsDelegate::CreateLambda([bImport](const TArray<FString>& Args)
		{
			FRETaskResult Invalid;
			Invalid.State = ERETaskState::InvalidRequest;
			Invalid.Message = NSLOCTEXT("RE2UE",
			    "InvalidRequestAValidRequestJSONFileAndExplicitLibraryId",
			    "InvalidRequest: a valid request JSON file and explicit LibraryId / BindingId / AssetKeys are required; import also requires Mode / target / bReplaceExisting")
			                      .ToString();
			if (Args.Num() != 1)
			{
				PrintTask(Invalid);
				return;
			}
			FString Text;
			TSharedPtr<FJsonObject> Json;
			FREOperationRequest Request;
			if (!FFileHelper::LoadFileToString(Text, *Args[0]) ||
			    !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json))
			{
				PrintTask(Invalid);
				return;
			}
			// Accept the public struct's normal lower-camel JSON spelling, without implicit UI state.
			auto Has = [&](const FString& Name)
			{
				for (const auto& Field : Json->Values)
				{
					if (FString(Field.Key).Equals(Name, ESearchCase::IgnoreCase))
					{
						return true;
					}
				}
				return false;
			};
			if (!Has(TEXT("LibraryId")) || !Has(TEXT("BindingId")) || !Has(TEXT("AssetKeys")) ||
			    (bImport && (!Has(TEXT("Mode")) || !Has(TEXT("bReplaceExisting")) ||
			                    (!Has(TEXT("ImportRoot")) && !Has(TEXT("FlatTarget"))))) ||
			    !FJsonObjectConverter::JsonObjectToUStruct(Json.ToSharedRef(), &Request))
			{
				PrintTask(Invalid);
				return;
			}
			auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
			PrintTask(Service->GetTask(bImport ? Service->StartImport(Request) : Service->StartValidate(Request)));
		})));
	}
	Commands.Add(IConsoleManager::Get().RegisterConsoleCommand(TEXT("RE2UE.Task"),
	    TEXT("<TaskId>: report task status"),
	    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
		PrintTask(Service->GetTask(Args.Num() == 1 ? Args[0] : FString()));
	})));
	Commands.Add(IConsoleManager::Get().RegisterConsoleCommand(TEXT("RE2UE.Cancel"),
	    TEXT("<TaskId>: cancel at the next safe boundary"),
	    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
		const FString Id = Args.Num() == 1 ? Args[0] : FString();
		Service->CancelTask(Id);
		PrintTask(Service->GetTask(Id));
	})));
}
void FREAutomation::Unregister()
{
	for (auto* Command : Commands)
	{
		IConsoleManager::Get().UnregisterConsoleObject(Command);
	}
	Commands.Reset();
}
