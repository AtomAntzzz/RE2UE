#include "RELibraryCreation.h"
#include "RELibraryIO.h"
#include "Algo/AllOf.h"
#include "FileUtilities/ZipArchiveReader.h"
#include "FileUtilities/ZipArchiveWriter.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	bool IsIdentifier(const FString& Value)
	{
		return !Value.IsEmpty() && Algo::AllOf(Value, [](TCHAR C) { return FChar::IsAlnum(C) || C == TEXT('_') || C == TEXT('-'); });
	}

	bool IsVersion(const FString& Value)
	{
		return !Value.IsEmpty() && Algo::AllOf(Value, [](TCHAR C) { return C >= TEXT('0') && C <= TEXT('9'); });
	}

	bool ValidateRequest(const FRELibraryCreationRequest& Request, FString& Error)
	{
		if (Request.SourcePath.TrimStartAndEnd().IsEmpty())
		{
			Error = NSLOCTEXT("RE2UE", "CreationMissingSource", "Select an extracted natives directory or a list file.").ToString();
			return false;
		}
		if (Request.Name.TrimStartAndEnd().IsEmpty() || !IsIdentifier(Request.Game))
		{
			Error = NSLOCTEXT("RE2UE", "CreationInvalidName", "Enter a library name and a game ID containing only letters, numbers, underscores or hyphens.").ToString();
			return false;
		}
		for (const FString& Type : Request.FileTypeWhiteList)
		{
			if (!IsIdentifier(Type) || Type != Type.ToLower())
			{
				Error = NSLOCTEXT("RE2UE", "CreationInvalidWhitelist", "Library file types must be lowercase extension names.").ToString();
				return false;
			}
		}
		if (!Request.ThumbnailDirectory.IsEmpty() && !IFileManager::Get().DirectoryExists(*Request.ThumbnailDirectory))
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "CreationMissingThumbnailDirectory", "Thumbnail directory does not exist: {0}"), FText::FromString(Request.ThumbnailDirectory)).ToString();
			return false;
		}
		return true;
	}

	FString CatalogText(const FREAssetLibrary& Library)
	{
		FString Text = TEXT("File Path\tDisplay Name\tCategory (Forward Slash Separated)\tTags (Comma Separated)\tPlatform Extension\tLanguage Extension\n");
		for (const TSharedPtr<FREAssetEntry>& Entry : Library.Entries)
		{
			Text += Entry->Path + TEXT("\t") + Entry->DisplayName + TEXT("\t") + Entry->Category + TEXT("\t") + Entry->Tags + TEXT("\t") + Entry->Platform + TEXT("\t") + Entry->Language + TEXT("\n");
		}
		return Text;
	}
} // namespace

bool RE2UE::PreviewLibraryCreation(const FRELibraryCreationRequest& Request, FRELibraryCreationPreview& Preview, FString& Error, FRELibraryWork* Work)
{
	Error.Reset();
	Preview = FRELibraryCreationPreview();
	if (!ValidateRequest(Request, Error) || (Work && Work->CheckCancelled(Error)))
	{
		return false;
	}
	if (Work)
	{
		Work->Phase = ERELibraryPhase::Reading;
		Work->Completed = 0;
		Work->Total = 0;
	}
	TArray<FString> Lines;
	if (Request.Source == ERELibraryCreationSource::ListFile)
	{
		if (!FFileHelper::LoadFileToStringArray(Lines, *Request.SourcePath))
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "CreationUnreadableList", "Cannot read source list: {0}"), FText::FromString(Request.SourcePath)).ToString();
			return false;
		}
	}
	else
	{
		FString Root = FPaths::ConvertRelativePathToFull(Request.SourcePath);
		FPaths::NormalizeDirectoryName(Root);
		if (!FPaths::GetCleanFilename(Root).Equals(TEXT("natives"), ESearchCase::IgnoreCase))
		{
			Root /= TEXT("natives");
		}
		if (!IFileManager::Get().DirectoryExists(*Root))
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "CreationMissingNatives", "Select an extracted natives directory or its parent: {0}"), FText::FromString(Request.SourcePath)).ToString();
			return false;
		}
		const FString Base = FPaths::GetPath(Root) + TEXT("/");
		const bool bScanned = FPlatformFileManager::Get().GetPlatformFile().IterateDirectoryRecursively(*Root,
		    [&](const TCHAR* Filename, bool bDirectory)
		{
			if (Work && Work->CheckCancelled(Error))
			{
				return false;
			}
			if (!bDirectory)
			{
				FString Relative = Filename;
				FPaths::MakePathRelativeTo(Relative, *Base);
				Lines.Add(MoveTemp(Relative));
				if (Work)
				{
					Work->Completed = Lines.Num();
				}
			}
			return true;
		});
		if (!bScanned)
		{
			if (Error.IsEmpty())
			{
				Error = FText::Format(NSLOCTEXT("RE2UE", "CreationScanFailed", "Cannot scan natives directory: {0}"), FText::FromString(Root)).ToString();
			}
			return false;
		}
	}
	Lines.Sort();
	FRELibraryCreationPreview Candidate;
	Candidate.Library.Id = Request.Game;
	Candidate.Library.Game = Request.Game;
	Candidate.Library.FileTypeWhiteList = Request.FileTypeWhiteList;
	const TSet<FString> Languages = {TEXT("ja"),
	    TEXT("en"),
	    TEXT("fr"),
	    TEXT("it"),
	    TEXT("de"),
	    TEXT("es"),
	    TEXT("ru"),
	    TEXT("pl"),
	    TEXT("nl"),
	    TEXT("pt"),
	    TEXT("ptbr"),
	    TEXT("ko"),
	    TEXT("zhtw"),
	    TEXT("zhcn"),
	    TEXT("fi"),
	    TEXT("sv"),
	    TEXT("da"),
	    TEXT("no"),
	    TEXT("cs"),
	    TEXT("hu"),
	    TEXT("sk"),
	    TEXT("ar"),
	    TEXT("tr"),
	    TEXT("bg"),
	    TEXT("el"),
	    TEXT("ro"),
	    TEXT("th"),
	    TEXT("ua"),
	    TEXT("vi"),
	    TEXT("id"),
	    TEXT("fc"),
	    TEXT("hi"),
	    TEXT("es419")};
	const TSet<FString> Platforms = {TEXT("x64"), TEXT("stm"), TEXT("msg")};
	TSet<FString> Seen;
	if (Work)
	{
		Work->Phase = ERELibraryPhase::Indexing;
		Work->Total = Lines.Num();
		Work->Completed = 0;
	}
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		if (Work)
		{
			Work->Completed = Index;
			if (Work->CheckCancelled(Error))
			{
				return false;
			}
		}
		FString Line = Lines[Index].TrimStartAndEnd().Replace(TEXT("\\"), TEXT("/")).ToLower();
		if (Line.IsEmpty())
		{
			continue;
		}
		TArray<FString> Parts;
		Line.ParseIntoArray(Parts, TEXT("/"), false);
		if (Parts.Num() < 3 || Parts[0] != TEXT("natives") || !IsIdentifier(Parts[1]) || Parts.Contains(TEXT("..")) || Parts.Contains(TEXT(".")) || Parts.Contains(TEXT("")) ||
		    Line.Contains(TEXT(":")) || Line.Contains(TEXT("|")) || Line.Contains(TEXT("\t")))
		{
			Error = FText::Format(
			    NSLOCTEXT("RE2UE", "CreationInvalidSourcePath", "Invalid source path on line {0}: {1}. Expected natives/<platform>/<file>."), FText::AsNumber(Index + 1), FText::FromString(Line))
			            .ToString();
			return false;
		}
		if (Parts.Contains(TEXT("streaming")))
		{
			++Candidate.SkippedFiles;
			continue;
		}
		TArray<FString> Suffixes;
		Parts.Last().ParseIntoArray(Suffixes, TEXT("."), false);
		int32 VersionIndex = INDEX_NONE;
		for (int32 I = Suffixes.Num() - 1; I >= 2; --I)
		{
			if (IsVersion(Suffixes[I]))
			{
				VersionIndex = I;
				break;
			}
		}
		if (VersionIndex == INDEX_NONE)
		{
			++Candidate.SkippedFiles;
			continue;
		}
		const FString& Type = Suffixes[VersionIndex - 1];
		const FString& Version = Suffixes[VersionIndex];
		FString Platform, Language;
		const int32 ExtraCount = Suffixes.Num() - VersionIndex - 1;
		if (ExtraCount == 1 && Languages.Contains(Suffixes.Last()))
		{
			Language = Suffixes.Last();
		}
		else if (ExtraCount == 1 && Platforms.Contains(Suffixes.Last()))
		{
			Platform = Suffixes.Last();
		}
		else if (ExtraCount == 2 && Platforms.Contains(Suffixes[VersionIndex + 1]) && Languages.Contains(Suffixes.Last()))
		{
			Platform = Suffixes[VersionIndex + 1];
			Language = Suffixes.Last();
		}
		else if (ExtraCount != 0)
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "CreationUnknownVariant", "Unknown platform or language suffix: {0}"), FText::FromString(Line)).ToString();
			return false;
		}
		if (!IsIdentifier(Type) || Suffixes.Contains(TEXT("")))
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "CreationInvalidExtension", "Invalid versioned filename: {0}"), FText::FromString(Line)).ToString();
			return false;
		}
		const FString VersionKey = Type.ToUpper() + TEXT("_VERSION");
		if (const FString* Existing = Candidate.Library.Versions.Find(VersionKey); Existing && *Existing != Version)
		{
			Error = FText::Format(
			    NSLOCTEXT(
			        "RE2UE", "CreationMixedVersions", "File type {0} has conflicting versions {1} and {2}. Use a source containing one version per type; the library format cannot represent both."),
			    FText::FromString(Type),
			    FText::FromString(*Existing),
			    FText::FromString(Version))
			            .ToString();
			return false;
		}
		Candidate.Library.Versions.Add(VersionKey, Version);
		Candidate.NativePlatforms.AddUnique(Parts[1]);
		if (!Language.IsEmpty())
		{
			Candidate.Languages.AddUnique(Language);
		}
		Suffixes.SetNum(VersionIndex);
		Parts.Last() = FString::Join(Suffixes, TEXT("."));
		Parts.RemoveAt(0, 2);
		const FString Path = FString::Join(Parts, TEXT("/"));
		const FString Key = Path + TEXT("|") + Platform + TEXT("|") + Language;
		if (Seen.Contains(Key))
		{
			++Candidate.DuplicateFiles;
			continue;
		}
		Seen.Add(Key);
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Path = Path;
		Entry->DisplayName = FPaths::GetCleanFilename(Path);
		Entry->Tags = Entry->DisplayName;
		Entry->Platform = Platform;
		Entry->Language = Language;
		if (Type != TEXT("mesh") && Type != TEXT("chain") && Type != TEXT("chain2") && Type != TEXT("fbxskel"))
		{
			Entry->Category = Type.ToUpper() + TEXT(" Files");
		}
		Candidate.Library.Entries.Add(MoveTemp(Entry));
	}
	if (Candidate.Library.Entries.IsEmpty())
	{
		Error = NSLOCTEXT("RE2UE", "CreationEmptySource", "No versioned assets were found in the source.").ToString();
		return false;
	}
	const FString Catalog = CatalogText(Candidate.Library);
	if (!Candidate.Library.ParseCatalog(Catalog, Error, Work))
	{
		return false;
	}
	Candidate.NativePlatforms.Sort();
	Candidate.Languages.Sort();
	if (!Request.ThumbnailDirectory.IsEmpty())
	{
		TSet<FString> Members;
		for (const TSharedPtr<FREAssetEntry>& Entry : Candidate.Library.Entries)
		{
			if (Work && Work->CheckCancelled(Error))
			{
				return false;
			}
			const FString Member = Candidate.Library.ThumbnailMember(*Entry);
			if (!Members.Contains(Member) && IFileManager::Get().FileExists(*(Request.ThumbnailDirectory / FPaths::GetCleanFilename(Member))))
			{
				Members.Add(Member);
			}
		}
		Candidate.ThumbnailCount = Members.Num();
	}
	Preview = MoveTemp(Candidate);
	return true;
}

bool RE2UE::CreateLibraryPackage(const FRELibraryCreationRequest& Request, const FRELibraryCreationPreview& Preview, const FString& Destination, FString& Error, FRELibraryWork* Work)
{
	Error.Reset();
	if (!ValidateRequest(Request, Error) || (Work && Work->CheckCancelled(Error)))
	{
		return false;
	}
	if (Preview.Library.Entries.IsEmpty() || Preview.Library.Game != Request.Game)
	{
		Error = NSLOCTEXT("RE2UE", "CreationNeedsPreview", "Preview this library before creating its package.").ToString();
		return false;
	}
	if (!FPaths::GetExtension(Destination).Equals(TEXT("reassetlib"), ESearchCase::IgnoreCase) || IFileManager::Get().FileExists(*Destination))
	{
		Error = NSLOCTEXT("RE2UE", "CreationOutputExists", "Choose a new .reassetlib filename; existing packages are never overwritten.").ToString();
		return false;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
	const FString Temporary = Destination + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".pending");
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*Temporary);
	};
	IFileHandle* Handle = FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Temporary);
	if (!Handle)
	{
		Error = FText::Format(NSLOCTEXT("RE2UE", "CreationCannotWrite", "Cannot write library package: {0}"), FText::FromString(Destination)).ToString();
		return false;
	}
	TMap<FString, uint32> ThumbnailCRCs;
	{
		FZipArchiveWriter Writer(Handle, EZipArchiveOptions::Deflate);
		const FDateTime Timestamp = FDateTime::UtcNow();
		auto AddText = [&](const FString& Member, const FString& Text)
		{
			FTCHARToUTF8 Utf8(*Text);
			Writer.AddFile(Member, MakeArrayView(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length()), Timestamp);
		};
		auto VersionJson = MakeShared<FJsonObject>();
		for (const TPair<FString, FString>& Pair : Preview.Library.Versions)
		{
			VersionJson->SetStringField(Pair.Key, Pair.Value);
		}
		auto GameJson = MakeShared<FJsonObject>();
		GameJson->SetStringField(TEXT("GameName"), Request.Game);
		GameJson->SetNumberField(TEXT("GameInfoVersion"), 1);
		GameJson->SetObjectField(TEXT("fileVersionDict"), VersionJson);
		TArray<TSharedPtr<FJsonValue>> Types;
		for (const FString& Type : Request.FileTypeWhiteList)
		{
			Types.Add(MakeShared<FJsonValueString>(Type));
		}
		GameJson->SetArrayField(TEXT("fileTypeWhiteList"), Types);
		FString GameText;
		FJsonSerializer::Serialize(GameJson, TJsonWriterFactory<>::Create(&GameText));
		AddText(Request.Game / (TEXT("GameInfo_") + Request.Game + TEXT(".json")), GameText);
		AddText(Request.Game / (TEXT("REAssetCatalog_") + Request.Game + TEXT(".tsv")), CatalogText(Preview.Library));
		auto PackageJson = MakeShared<FJsonObject>();
		PackageJson->SetStringField(TEXT("timestamp"), Timestamp.ToIso8601());
		PackageJson->SetStringField(TEXT("libraryName"), Request.Name);
		FString PackageText;
		FJsonSerializer::Serialize(PackageJson, TJsonWriterFactory<>::Create(&PackageText));
		AddText(Request.Game / (TEXT("packageInfo_") + Request.Game + TEXT(".json")), PackageText);
		if (Work)
		{
			Work->Phase = ERELibraryPhase::Copying;
			Work->Completed = 0;
			Work->Total = Preview.Library.Entries.Num();
		}
		for (const TSharedPtr<FREAssetEntry>& Entry : Preview.Library.Entries)
		{
			if (Work && Work->CheckCancelled(Error))
			{
				return false;
			}
			if (!Request.ThumbnailDirectory.IsEmpty())
			{
				const FString Member = Preview.Library.ThumbnailMember(*Entry);
				const FString Filename = Request.ThumbnailDirectory / FPaths::GetCleanFilename(Member);
				if (!ThumbnailCRCs.Contains(Member) && IFileManager::Get().FileExists(*Filename))
				{
					TArray<uint8> Data;
					FImage Image;
					if (!FFileHelper::LoadFileToArray(Data, *Filename) || !DecodeThumbnail(Data, Image, Error))
					{
						Error = FText::Format(NSLOCTEXT("RE2UE", "CreationBadThumbnail", "Cannot read a valid JP2 thumbnail: {0}"), FText::FromString(Filename)).ToString();
						return false;
					}
					ThumbnailCRCs.Add(Member, FCrc::MemCrc32(Data.GetData(), Data.Num()));
					Writer.AddFile(Member, Data, Timestamp);
				}
			}
			if (Work)
			{
				++Work->Completed;
			}
		}
	}
	// FZipArchiveWriter has no error-return API. Read the completed archive before publishing it.
	FREAssetLibrary Verified;
	if (!Verified.Load(Temporary, Preview.Library.Id, Error, Work))
	{
		return false;
	}
	if (!ThumbnailCRCs.IsEmpty())
	{
		FZipArchiveReader Archive(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Temporary));
		if (!Archive.IsValid())
		{
			Error = NSLOCTEXT("RE2UE", "CreationUnreadableOutput", "Cannot read the completed library package.").ToString();
			return false;
		}
		for (const TPair<FString, uint32>& Pair : ThumbnailCRCs)
		{
			if (Work && Work->CheckCancelled(Error))
			{
				return false;
			}
			TArray<uint8> Data;
			if (!Archive.TryReadFile(Pair.Key, Data) || FCrc::MemCrc32(Data.GetData(), Data.Num()) != Pair.Value)
			{
				Error = NSLOCTEXT("RE2UE", "CreationThumbnailWriteFailed", "Thumbnail data could not be verified in the completed library package.").ToString();
				return false;
			}
		}
	}
	if (Work)
	{
		if (Work->CheckCancelled(Error))
		{
			return false;
		}
		Work->Phase = ERELibraryPhase::Committing;
	}
	if (!IFileManager::Get().Move(*Destination, *Temporary, false, false, false, true))
	{
		Error = FText::Format(NSLOCTEXT("RE2UE", "CreationCommitFailed", "Cannot publish library package: {0}"), FText::FromString(Destination)).ToString();
		return false;
	}
	return true;
}
