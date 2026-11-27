#include "REValidationCache.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/SecureHash.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMutex.h"

static TMap<FString, FDateTime> LoadedRevisions;

FString RE2UE::ValidationConfig(const FString& BindingId, const FString& Directory)
{
	// INI section identities are case-insensitive, including existing bindings.
	const FTCHARToUTF8 Identity(*BindingId.ToLower());
	const FString Path = Directory / TEXT("Validation") / (FMD5::HashBytes(reinterpret_cast<const uint8*>(Identity.Get()), Identity.Length()) + TEXT(".ini"));
	if (!GConfig->FindConfigFile(Path))
	{
		FConfigFile File;
		if (IFileManager::Get().FileExists(*Path))
		{
			File.Read(Path);
		}
		else
		{
			// The old combined cache remains a read-only backup on disk. Transfer only
			// this binding's sections in memory; never serialize all games together.
			const FString LegacyPath = Directory / TEXT("Validation.ini");
			FConfigFile* Legacy = GConfig->FindConfigFile(LegacyPath);
			if (!Legacy)
			{
				FConfigFile Old;
				Old.Read(LegacyPath);
				Old.NoSave = true;
				GConfig->Add(LegacyPath, Old);
				Legacy = GConfig->FindConfigFile(LegacyPath);
			}
			const FString Prefix = BindingId + TEXT("|");
			TArray<FString> Sections;
			Legacy->GetKeys(Sections);
			for (const FString& Section : Sections)
			{
				if (Section.StartsWith(Prefix))
				{
					File.Add(Section, *Legacy->FindSection(Section));
					Legacy->Remove(Section);
				}
			}
			// FConfigFile::Write deletes empty files. Retain a marker after cache
			// invalidation so a restart cannot resurrect results from the backup.
			File.SetString(TEXT("__RE2UEValidation__"), TEXT("Binding"), *BindingId);
		}
		File.NoSave = false;
		GConfig->Add(Path, File);
		LoadedRevisions.Add(Path, IFileManager::Get().GetTimeStamp(*Path));
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	}
	return Path;
}

bool RE2UE::SaveValidation(const FString& BindingId, const TArray<FString>& ChangedSections, bool bInvalidate)
{
	if (!bInvalidate && ChangedSections.IsEmpty())
	{
		return true;
	}
	const FString Path = ValidationConfig(BindingId);
	const FString Identity = FPaths::ConvertRelativePathToFull(Path).ToLower();
	const UE::FPlatformSystemWideMutex WriteLock(TEXT("RE2UEValidation-") + FMD5::HashAnsiString(*Identity), FTimespan::FromSeconds(60));
	if (!WriteLock.IsValid())
	{
		return false;
	}
	FConfigFile& Current = *GConfig->FindConfigFile(Path);
	const FDateTime Revision = IFileManager::Get().GetTimeStamp(*Path);
	if (LoadedRevisions.FindRef(Path) != Revision)
	{
		FConfigFile Latest;
		Latest.Read(Path);
		if (bInvalidate)
		{
			const FString Prefix = BindingId + TEXT("|");
			TArray<FString> Existing;
			Latest.GetKeys(Existing);
			for (const FString& Section : Existing)
			{
				if (Section.StartsWith(Prefix))
				{
					Latest.Remove(Section);
				}
			}
		}
		else
		{
			for (const FString& Section : ChangedSections)
			{
				Latest.Add(Section, *Current.FindSection(Section));
			}
		}
		Latest.SetString(TEXT("__RE2UEValidation__"), TEXT("Binding"), *BindingId);
		Latest.Dirty = true;
		Latest.NoSave = false;
		Current = MoveTemp(Latest);
	}
	if (!Current.Write(Path))
	{
		return false;
	}
	LoadedRevisions.Add(Path, IFileManager::Get().GetTimeStamp(*Path));
	return true;
}
