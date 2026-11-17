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

		return true;
	}

	FString CatalogText(const FREAssetLibrary& Library)
	{
		FString Text = TEXT("File Path\tDisplay Name\tCategory (Forward Slash Separated)\tTags (Comma Separated)\tPlatform Extension\tLanguage Extension\tVersion\n");
		for (const TSharedPtr<FREAssetEntry>& Entry : Library.Entries)
		{
			Text += Entry->Path + TEXT("\t") + Entry->DisplayName + TEXT("\t") + Entry->Category + TEXT("\t") + Entry->Tags + TEXT("\t") + Entry->Platform + TEXT("\t") + Entry->Language + TEXT("\t") + Entry->Version + TEXT("\n");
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
	const FString SourcePath = Request.SourcePath.TrimStartAndEnd().TrimQuotes();
	TArray<FString> Lines;
	if (Request.Source == ERELibraryCreationSource::ListFile)
	{
		if (!FFileHelper::LoadFileToStringArray(Lines, *SourcePath))
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "CreationUnreadableList", "Cannot read source list: {0}"), FText::FromString(Request.SourcePath)).ToString();
			return false;
		}
	}
	else
	{
		FString Root = FPaths::ConvertRelativePathToFull(SourcePath);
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
	if (!Request.ThumbnailDirectory.IsEmpty() && !IFileManager::Get().DirectoryExists(*Request.ThumbnailDirectory))
	{
		Candidate.Warnings.Add(
		    FText::Format(NSLOCTEXT("RE2UE", "CreationMissingThumbnailDirectory", "Thumbnail directory does not exist: {0}"), FText::FromString(Request.ThumbnailDirectory)).ToString());
	}
	Candidate.Library.Id = Request.Game;
	Candidate.Library.Game = Request.Game;
	Candidate.Library.FileTypeWhiteList = Request.FileTypeWhiteList;
	const TMap<FString, FString> Languages = {{TEXT("ja"), TEXT("Japanese")},
	    {TEXT("en"), TEXT("English")},
	    {TEXT("fr"), TEXT("French")},
	    {TEXT("it"), TEXT("Italian")},
	    {TEXT("de"), TEXT("German")},
	    {TEXT("es"), TEXT("Spanish")},
	    {TEXT("ru"), TEXT("Russian")},
	    {TEXT("pl"), TEXT("Polish")},
	    {TEXT("nl"), TEXT("Dutch")},
	    {TEXT("pt"), TEXT("Portuguese")},
	    {TEXT("ptbr"), TEXT("PortugueseBr")},
	    {TEXT("ko"), TEXT("Korean")},
	    {TEXT("zhtw"), TEXT("TransitionalChinese")},
	    {TEXT("zhcn"), TEXT("SimplelifiedChinese")},
	    {TEXT("fi"), TEXT("Finnish")},
	    {TEXT("sv"), TEXT("Swedish")},
	    {TEXT("da"), TEXT("Danish")},
	    {TEXT("no"), TEXT("Norwegian")},
	    {TEXT("cs"), TEXT("Czech")},
	    {TEXT("hu"), TEXT("Hungarian")},
	    {TEXT("sk"), TEXT("Slovak")},
	    {TEXT("ar"), TEXT("Arabic")},
	    {TEXT("tr"), TEXT("Turkish")},
	    {TEXT("bg"), TEXT("Bulgarian")},
	    {TEXT("el"), TEXT("Greek")},
	    {TEXT("ro"), TEXT("Romanian")},
	    {TEXT("th"), TEXT("Thai")},
	    {TEXT("ua"), TEXT("Ukrainian")},
	    {TEXT("vi"), TEXT("Vietnamese")},
	    {TEXT("id"), TEXT("Indonesian")},
	    {TEXT("fc"), TEXT("Fiction")},
	    {TEXT("hi"), TEXT("Hindi")},
	    {TEXT("es419"), TEXT("LatinAmericanSpanish")}};
	const TMap<FString, FString> Platforms = {{TEXT("x64"), TEXT("PC")}, {TEXT("stm"), TEXT("Steam")}, {TEXT("msg"), TEXT("GamePass")}};
	const TMap<FString, FString> Categories = {{TEXT("pfb"), TEXT("Prefab Files")}, {TEXT("user"), TEXT("UserData Files")}, {TEXT("scn"), TEXT("Scene Files")}};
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
			Candidate.Warnings.Add(
			    FText::Format(NSLOCTEXT("RE2UE", "CreationSkippedSourcePath", "Skipped invalid source path: {0}. Expected natives/<platform>/<file>."), FText::FromString(Line)).ToString());
			++Candidate.SkippedFiles;
			continue;
		}
		if (Parts.Contains(TEXT("streaming")))
		{
			++Candidate.SkippedFiles;
			continue;
		}
		TArray<FString> Suffixes;
		Parts.Last().ParseIntoArray(Suffixes, TEXT("."), false);
		int32 VersionIndex = INDEX_NONE;
		for (int32 I = 2; I < Suffixes.Num(); ++I)
		{
			if (IsVersion(Suffixes[I]))
			{
				VersionIndex = I;
				break;
			}
		}
		if (VersionIndex == INDEX_NONE)
		{
			Candidate.Warnings.Add(FText::Format(NSLOCTEXT("RE2UE", "CreationSkippedUnversioned", "Skipped unversioned filename: {0}"), FText::FromString(Line)).ToString());
			++Candidate.SkippedFiles;
			continue;
		}
		const FString& Type = Suffixes[VersionIndex - 1];
		const FString Version = Suffixes[VersionIndex];
		FString Platform, Language;
		const int32 ExtraCount = Suffixes.Num() - VersionIndex - 1;
		if (ExtraCount == 1)
		{
			if (Platforms.Contains(Suffixes.Last()))
			{
				Platform = Suffixes.Last();
			}
			else
			{
				Language = Suffixes.Last();
			}
		}
		else if (ExtraCount >= 2)
		{
			Platform = Suffixes[VersionIndex + 1];
			Language = Suffixes[VersionIndex + 2];
			for (int32 I = VersionIndex + 3; I < Suffixes.Num(); ++I)
			{
				Language += TEXT(".") + Suffixes[I];
			}
		}
		if (!IsIdentifier(Type) || Suffixes.Contains(TEXT("")))
		{
			Candidate.Warnings.Add(FText::Format(NSLOCTEXT("RE2UE", "CreationInvalidExtension", "Invalid versioned filename: {0}"), FText::FromString(Line)).ToString());
			++Candidate.SkippedFiles;
			continue;
		}
		const FString VersionKey = Type.ToUpper() + TEXT("_VERSION");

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
		const FString Key = Path + TEXT("|") + Platform + TEXT("|") + Language + TEXT("|") + Version;
		if (Seen.Contains(Key))
		{
			++Candidate.DuplicateFiles;
			continue;
		}
		Seen.Add(Key);
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Path = Path;
		Entry->Version = Version;
		Entry->DisplayName = FPaths::GetCleanFilename(Path);
		Entry->Tags = Entry->DisplayName;
		if (!Platform.IsEmpty())
		{
			const FString* Name = Platforms.Find(Platform);
			Entry->DisplayName += TEXT(" (") + (Name ? *Name : Platform) + TEXT(")");
		}
		if (!Language.IsEmpty())
		{
			const FString* Name = Languages.Find(Language);
			Entry->DisplayName += TEXT(" (") + (Name ? *Name : Language) + TEXT(")");
		}
		Entry->Platform = Platform;
		Entry->Language = Language;
		if (Type != TEXT("mesh") && Type != TEXT("stmesh") && Type != TEXT("chain") && Type != TEXT("chain2") && Type != TEXT("fbxskel"))
		{
			const FString* Category = Categories.Find(Type);
			Entry->Category = Category ? *Category : Type.ToUpper() + TEXT(" Files");
		}
		Candidate.Library.Entries.Add(MoveTemp(Entry));
	}
	if (Candidate.Library.Entries.IsEmpty())
	{
		Error = NSLOCTEXT("RE2UE", "CreationEmptySource", "No versioned assets were found in the source.").ToString();
		Preview = MoveTemp(Candidate);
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

bool RE2UE::CreateLibraryPackage(
    const FRELibraryCreationRequest& Request, const FRELibraryCreationPreview& Preview, const FString& Destination, FString& Error, FRELibraryWork* Work, TArray<FString>* Warnings)
{
	Error.Reset();
	if (Warnings)
	{
		Warnings->Reset();
		if (!Request.ThumbnailDirectory.IsEmpty() && !IFileManager::Get().DirectoryExists(*Request.ThumbnailDirectory))
		{
			Warnings->Add(FText::Format(NSLOCTEXT("RE2UE", "CreationMissingThumbnailDirectory", "Thumbnail directory does not exist: {0}"), FText::FromString(Request.ThumbnailDirectory)).ToString());
		}
	}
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
	TSet<FString> ThumbnailMembers;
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
				if (!ThumbnailMembers.Contains(Member) && IFileManager::Get().FileExists(*Filename))
				{
					ThumbnailMembers.Add(Member);
					TArray<uint8> Data;
					FImage Image;
					FString ThumbnailError;
					if (!FFileHelper::LoadFileToArray(Data, *Filename) || !DecodeThumbnail(Data, Image, ThumbnailError))
					{
						if (Warnings)
						{
							Warnings->Add(FText::Format(NSLOCTEXT("RE2UE", "CreationBadThumbnail", "Cannot read a valid JP2 thumbnail: {0}"), FText::FromString(Filename)).ToString());
						}
					}
					else
					{
						ThumbnailCRCs.Add(Member, FCrc::MemCrc32(Data.GetData(), Data.Num()));
						Writer.AddFile(Member, Data, Timestamp);
					}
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
