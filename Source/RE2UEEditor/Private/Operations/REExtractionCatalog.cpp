#include "REExtractionCatalog.h"
#include "Formats/REPakReader.h"
#include "Library/REAssetLibrary.h"
#include "RE2UETypes.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Windows/WindowsHWrapper.h"

namespace
{
	bool NormalizeCatalogPaths(const TArray<FString>& Paths, const FRESourceBinding& Binding, TArray<FString>& NormalizedPaths, FString& Error)
	{
		TSet<FString> Unique;
		const FString Prefix = TEXT("natives/") + Binding.Platform.ToLower() + TEXT("/");
		for (const FString& Path : Paths)
		{
			FString Normalized;
			if (!FREPakArchive::ValidateResourcePath(Path, Normalized, Error))
			{
				return false;
			}
			Normalized.ToLowerInline();
			if (!Normalized.StartsWith(Prefix) || Normalized.Len() == Prefix.Len())
			{
				Error = TEXT("Supplemental resource does not belong to the selected platform: ") + Path;
				return false;
			}
			Unique.Add(MoveTemp(Normalized));
		}
		NormalizedPaths = Unique.Array();
		NormalizedPaths.Sort();
		return true;
	}
} // namespace

FString RE2UE::ExtractionCatalogPath(const FREAssetLibrary& Library, const FRESourceBinding& Binding)
{
	FString Key = Library.Id + TEXT("\n") + Binding.Game + TEXT("\n") + Binding.Platform;
	TArray<FString> VersionKeys;
	Library.Versions.GetKeys(VersionKeys);
	VersionKeys.Sort();
	for (const FString& VersionKey : VersionKeys)
	{
		Key += TEXT("\n") + VersionKey + TEXT("=") + Library.Versions[VersionKey];
	}
	return FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/ExtractionCatalogs") / (FMD5::HashAnsiString(*Key) + TEXT(".json"));
}

bool RE2UE::LoadExtractionCatalog(const FString& Path, const FREAssetLibrary& Library, const FRESourceBinding& Binding, TArray<FString>& Paths, FString& Error)
{
	Paths.Reset();
	Error.Reset();
	if (!IFileManager::Get().FileExists(*Path))
	{
		return true;
	}
	FString Text;
	TSharedPtr<FJsonObject> Json;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json)
	{
		Error = TEXT("Cannot read supplemental extraction catalog: ") + Path;
		return false;
	}
	double Schema = 0;
	FString LibraryId, Game, LibraryGame, Platform;
	const TSharedPtr<FJsonObject>* Versions;
	const TArray<TSharedPtr<FJsonValue>>* Resources;
	if (!Json->TryGetNumberField(TEXT("Schema"), Schema) || Schema != 1 || !Json->TryGetStringField(TEXT("LibraryId"), LibraryId) || LibraryId != Library.Id ||
	    !Json->TryGetStringField(TEXT("LibraryGame"), LibraryGame) || LibraryGame != Library.Game || !Json->TryGetStringField(TEXT("Game"), Game) || Game != Binding.Game ||
	    !Json->TryGetStringField(TEXT("Platform"), Platform) || Platform != Binding.Platform || !Json->TryGetObjectField(TEXT("Versions"), Versions) ||
	    (*Versions)->Values.Num() != Library.Versions.Num() || !Json->TryGetArrayField(TEXT("Paths"), Resources))
	{
		Error = TEXT("Supplemental extraction catalog schema or library/game/platform metadata does not match: ") + Path;
		return false;
	}
	for (const auto& Pair : Library.Versions)
	{
		FString Version;
		if (!(*Versions)->TryGetStringField(Pair.Key, Version) || Version != Pair.Value)
		{
			Error = TEXT("Supplemental extraction catalog file versions do not match: ") + Path;
			return false;
		}
	}
	TArray<FString> Loaded;
	for (const auto& Value : *Resources)
	{
		FString Resource;
		if (Value->Type != EJson::String || !Value->TryGetString(Resource))
		{
			Error = TEXT("Supplemental extraction catalog contains a non-string resource path: ") + Path;
			return false;
		}
		Loaded.Add(MoveTemp(Resource));
	}
	return NormalizeCatalogPaths(Loaded, Binding, Paths, Error);
}

bool RE2UE::SaveExtractionCatalog(const FString& Path, const FREAssetLibrary& Library, const FRESourceBinding& Binding, const TArray<FString>& Paths, FString& Error)
{
	Error.Reset();
	TArray<FString> Normalized;
	if (!NormalizeCatalogPaths(Paths, Binding, Normalized, Error))
	{
		return false;
	}
	auto Json = MakeShared<FJsonObject>();
	Json->SetNumberField(TEXT("Schema"), 1);
	Json->SetStringField(TEXT("LibraryId"), Library.Id);
	Json->SetStringField(TEXT("LibraryGame"), Library.Game);
	Json->SetStringField(TEXT("Game"), Binding.Game);
	Json->SetStringField(TEXT("Platform"), Binding.Platform);
	auto Versions = MakeShared<FJsonObject>();
	for (const auto& Pair : Library.Versions)
	{
		Versions->SetStringField(Pair.Key, Pair.Value);
	}
	Json->SetObjectField(TEXT("Versions"), Versions);
	TArray<TSharedPtr<FJsonValue>> Resources;
	for (const FString& Resource : Normalized)
	{
		Resources.Add(MakeShared<FJsonValueString>(Resource));
	}
	Json->SetArrayField(TEXT("Paths"), Resources);
	FString Text;
	FJsonSerializer::Serialize(Json, TJsonWriterFactory<>::Create(&Text));
	// Write beside the destination, then rename; a failed write must preserve the previous catalog.
	const FString Pending = Path + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".pending");
	if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true) || !FFileHelper::SaveStringToFile(Text, *Pending, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
	    !MoveFileExW(*Pending, *Path, MOVEFILE_REPLACE_EXISTING))
	{
		IFileManager::Get().Delete(*Pending);
		Error = TEXT("Cannot save supplemental extraction catalog: ") + Path;
		return false;
	}
	return true;
}
