#include "RELibraryWorkspace.h"
#include "RELibraryIO.h"
#include "FileUtilities/ZipArchiveReader.h"
#include "FileUtilities/ZipArchiveWriter.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Windows/WindowsHWrapper.h"
#include "zstd.h"

namespace
{
	const TCHAR* CatalogHeader = TEXT("File Path\tDisplay Name\tCategory (Forward Slash Separated)\tTags (Comma Separated)\tPlatform Extension\tLanguage Extension\tVersion\n");

	FString SourceCatalogDirectory(const FString& PackagePath)
	{
		// Match the package identity already used by the library index cache.
		return (PackagePath + TEXT(".workspace")) / FString::Printf(TEXT("Catalog-%lld-%lld"),
			IFileManager::Get().FileSize(*PackagePath), IFileManager::Get().GetTimeStamp(*PackagePath).GetTicks());
	}

	FString CatalogRow(const FREAssetEntry& Entry)
	{
		return Entry.Path + TEXT("\t") + Entry.DisplayName + TEXT("\t") + Entry.Category + TEXT("\t") + Entry.Tags + TEXT("\t") + Entry.Platform + TEXT("\t") + Entry.Language + TEXT("\t") + Entry.Version + TEXT("\n");
	}

	bool SerializeCatalog(const FREAssetLibrary& Library, FString& Text, FString& Error)
	{
		Text = CatalogHeader;
		for (const TSharedPtr<FREAssetEntry>& Entry : Library.Entries)
		{
			for (const FString* Field : {&Entry->Path, &Entry->DisplayName, &Entry->Category, &Entry->Tags, &Entry->Platform, &Entry->Language, &Entry->Version})
			{
				if (Field->Contains(TEXT("\t")) || Field->Contains(TEXT("\r")) || Field->Contains(TEXT("\n")))
				{
					Error = FText::Format(NSLOCTEXT("RE2UE", "WorkspaceInvalidField", "Names, categories and tags cannot contain tabs or line breaks: {0}"), FText::FromString(Entry->Path)).ToString();
					return false;
				}
			}
			Text += CatalogRow(*Entry);
		}
		return true;
	}

	bool WriteText(const FString& Path, const FString& Text, FString& Error)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		const FString Pending = Path + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".pending");
		ON_SCOPE_EXIT { IFileManager::Get().Delete(*Pending); };
		if (!FFileHelper::SaveStringToFile(Text, *Pending, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
			!MoveFileExW(*Pending, *Path, MOVEFILE_REPLACE_EXISTING))
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "WorkspaceCannotSave", "Cannot save catalog: {0}"), FText::FromString(Path)).ToString();
			return false;
		}
		return true;
	}

	TArray<uint8> Utf8Bytes(const FString& Text)
	{
		FTCHARToUTF8 Utf8(*Text);
		TArray<uint8> Bytes;
		Bytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		return Bytes;
	}

	TArray<uint8> PackedCatalog(const TArray<uint8>& Catalog)
	{
		// Zstandard frame with raw blocks. ZIP provides compression; NSACloud's
		// packedAssetCat reader still receives a standard .zst baseline.
		// https://github.com/facebook/zstd/blob/dev/doc/zstd_compression_format.md
		TArray<uint8> Bytes{0x28, 0xb5, 0x2f, 0xfd, 0xa0}; // Single segment, 4-byte content size.
		const uint32 Size = Catalog.Num();
		for (int32 Shift = 0; Shift < 32; Shift += 8)
		{
			Bytes.Add(uint8(Size >> Shift));
		}
		int32 Offset = 0;
		do
		{
			const int32 Count = FMath::Min(128 * 1024, Catalog.Num() - Offset);
			const uint32 Header = (uint32(Count) << 3) | (Offset + Count == Catalog.Num() ? 1 : 0);
			Bytes.Add(uint8(Header));
			Bytes.Add(uint8(Header >> 8));
			Bytes.Add(uint8(Header >> 16));
			Bytes.Append(Catalog.GetData() + Offset, Count);
			Offset += Count;
		} while (Offset < Catalog.Num());
		return Bytes;
	}
}

FString FRELibraryWorkspace::Directory() const { return Library.PackagePath + TEXT(".workspace"); }
FString FRELibraryWorkspace::CatalogPath() const { return CatalogFolder / (TEXT("REAssetCatalog_") + Library.Game + TEXT(".tsv")); }
FString FRELibraryWorkspace::ThumbnailDirectory() const { return Directory() / TEXT("Thumbnails"); }

bool FRELibraryWorkspace::ApplySavedCatalog(FREAssetLibrary& Target, FString& Error, bool* bSourceChanged)
{
	Error.Reset();
	if (bSourceChanged) { *bSourceChanged = false; }
	const FString Root = Target.PackagePath + TEXT(".workspace");
	const FString Filename = TEXT("REAssetCatalog_") + Target.Game + TEXT(".tsv");
	const FString Path = SourceCatalogDirectory(Target.PackagePath) / Filename;
	if (!IFileManager::Get().FileExists(*Path))
	{
		TArray<FString> PreviousFolders;
		IFileManager::Get().FindFiles(PreviousFolders, *(Root / TEXT("Catalog-*")), false, true);
		for (const FString& Folder : PreviousFolders)
		{
			const FString Previous = Root / Folder / Filename;
			if (IFileManager::Get().FileExists(*Previous))
			{
				if (bSourceChanged) { *bSourceChanged = true; }
				Error = FText::Format(NSLOCTEXT("RE2UE", "WorkspaceSourceChanged", "The library package changed. Its current catalog is loaded without old edits. Previous edits are preserved at: {0}"), FText::FromString(Previous)).ToString();
				return false;
			}
		}
		return true;
	}
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		Error = FText::Format(NSLOCTEXT("RE2UE", "WorkspaceCannotRead", "Cannot read saved catalog: {0}"), FText::FromString(Path)).ToString();
		return false;
	}
	FREAssetLibrary Candidate = Target;
	if (!Candidate.ParseCatalog(Text, Error))
	{
		return false;
	}
	Target = MoveTemp(Candidate);
	return true;
}

bool FRELibraryWorkspace::Open(const FREAssetLibrary& Source, FString& Error)
{
	Error.Reset();
	Warnings.Reset();
	BaselineError.Reset();
	IFileHandle* SourceHandle = FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Source.PackagePath);
	if (!SourceHandle)
	{
		Error = TEXT("Cannot open library: ") + Source.PackagePath;
		return false;
	}
	FZipArchiveReader Archive(SourceHandle);
	if (!Archive.IsValid())
	{
		Error = TEXT("Cannot open library: ") + Source.PackagePath;
		return false;
	}
	CatalogMember.Reset();
	FString PackedMember;
	for (const FString& Name : Archive.GetFileNames())
	{
		const FString Normalized = Name.Replace(TEXT("\\"), TEXT("/"));
		if (FPaths::GetCleanFilename(Normalized) == TEXT("REAssetCatalog_") + Source.Game + TEXT(".tsv"))
		{
			CatalogMember = Name;
		}
		else if (FPaths::GetCleanFilename(Normalized) == TEXT("packedAssetCat_") + Source.Game + TEXT(".zst"))
		{
			PackedMember = Name;
		}
	}
	TArray<uint8> OriginalCatalog;
	if (CatalogMember.IsEmpty() || !Archive.TryReadFile(CatalogMember, OriginalCatalog))
	{
		Error = TEXT("Cannot read original library catalog");
		return false;
	}
	FFileHelper::BufferToString(Baseline, OriginalCatalog.GetData(), OriginalCatalog.Num());
	Library = Source;
	CatalogFolder = SourceCatalogDirectory(Source.PackagePath);
	if (!Library.ParseCatalog(Baseline, Error))
	{
		return false;
	}
	bool bSourceChanged = false;
	if (!ApplySavedCatalog(Library, Error, &bSourceChanged))
	{
		if (!bSourceChanged) { return false; }
		Warnings.Add(Error);
		Error.Reset();
	}
	const FString BaselinePath = CatalogFolder / TEXT("Baseline.tsv");
	if (IFileManager::Get().FileExists(*BaselinePath))
	{
		if (!FFileHelper::LoadFileToString(Baseline, *BaselinePath))
		{
			BaselineError = TEXT("Cannot read diff baseline: ") + BaselinePath;
		}
	}
	else if (!PackedMember.IsEmpty())
	{
		TArray<uint8> Packed;
		if (!Archive.TryReadFile(PackedMember, Packed))
		{
			BaselineError = TEXT("Cannot read packed diff baseline: ") + PackedMember;
		}
		else
		{
			// Upstream uses ZstdCompressor.compress(), which includes the content size.
			const uint64 Size = ZSTD_getFrameContentSize(Packed.GetData(), Packed.Num());
			if (Size == ZSTD_CONTENTSIZE_ERROR || Size == ZSTD_CONTENTSIZE_UNKNOWN || Size > MAX_int32)
			{
				BaselineError = TEXT("Invalid or unsupported packed diff baseline: ") + PackedMember;
			}
			else
			{
				TArray<uint8> Decoded;
				Decoded.SetNumUninitialized(int32(Size));
				const size_t DecodedSize = ZSTD_decompress(Decoded.GetData(), Decoded.Num(), Packed.GetData(), Packed.Num());
				if (ZSTD_isError(DecodedSize) || DecodedSize != Size)
				{
					BaselineError = TEXT("Cannot decode packed diff baseline: ") + PackedMember;
				}
				else
				{
					FFileHelper::BufferToString(Baseline, Decoded.GetData(), Decoded.Num());
				}
			}
		}
	}
	if (!BaselineError.IsEmpty())
	{
		Warnings.Add(BaselineError);
	}
	return true;
}

bool FRELibraryWorkspace::Save(FString& Error)
{
	Error.Reset();
	FString Text;
	if (!SerializeCatalog(Library, Text, Error))
	{
		return false;
	}
	FREAssetLibrary Validated;
	Validated.Id = Library.Id;
	Validated.Game = Library.Game;
	Validated.Versions = Library.Versions;
	Validated.FileTypeWhiteList = Library.FileTypeWhiteList;
	if (!Validated.ParseCatalog(Text, Error) || !WriteText(CatalogPath(), Text, Error))
	{
		return false;
	}
	// Keep the editor model stable while Slate rows refer to its entries. Browser
	// indexes are rebuilt from the saved TSV on the game thread's reload callback.
	return true;
}

bool FRELibraryWorkspace::ExportDiff(const FString& Destination, int32& ChangedCount, FString& Error)
{
	ChangedCount = 0;
	if (!BaselineError.IsEmpty())
	{
		Error = BaselineError;
		return false;
	}
	if (!Save(Error))
	{
		return false;
	}
	FREAssetLibrary Previous;
	Previous.Id = Library.Id;
	Previous.Game = Library.Game;
	Previous.Versions = Library.Versions;
	if (!Previous.ParseCatalog(Baseline, Error))
	{
		return false;
	}
	FString Diff = CatalogHeader;
	for (const TSharedPtr<FREAssetEntry>& Entry : Library.Entries)
	{
		const TSharedPtr<FREAssetEntry>* Old = Previous.ByKey.Find(Entry->Key);
		if (!Old || (*Old)->DisplayName != Entry->DisplayName || (*Old)->Category != Entry->Category || (*Old)->Tags != Entry->Tags)
		{
			Diff += CatalogRow(*Entry);
			++ChangedCount;
		}
	}
	if (ChangedCount == 0)
	{
		Error = NSLOCTEXT("RE2UE", "WorkspaceNoDiff", "No catalog changes since the last package.").ToString();
		return false;
	}
	if (!FPaths::GetExtension(Destination).Equals(TEXT("zip"), ESearchCase::IgnoreCase) || IFileManager::Get().FileExists(*Destination))
	{
		Error = NSLOCTEXT("RE2UE", "WorkspaceNewDiffPath", "Choose a new .zip filename; existing files are never replaced.").ToString();
		return false;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
	const FString Pending = Destination + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".pending");
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*Pending); };
	IFileHandle* Handle = FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Pending);
	if (!Handle)
	{
		Error = TEXT("Cannot write diff: ") + Destination;
		return false;
	}
	const FString Member = TEXT("Diff_REAssetCatalog_") + Library.Game + TEXT("_") + FDateTime::UtcNow().ToString(TEXT("%Y%m%d_%H%M%S")) + TEXT(".tsv");
	const TArray<uint8> Bytes = Utf8Bytes(Diff);
	{
		FZipArchiveWriter Writer(Handle, EZipArchiveOptions::Deflate);
		Writer.AddFile(Member, Bytes, FDateTime::UtcNow());
	}
	TArray<uint8> Verified;
	if (!RE2UE::ReadArchiveFile(Pending, Member, Verified, Error) || Verified != Bytes)
	{
		Error = TEXT("Could not verify generated diff ZIP");
		return false;
	}
	if (!IFileManager::Get().Move(*Destination, *Pending, false, false, false, true))
	{
		Error = TEXT("Cannot publish diff ZIP: ") + Destination;
		return false;
	}
	return true;
}

bool FRELibraryWorkspace::Package(const FString& Destination, FString& Error)
{
	Error.Reset();
	Warnings.Reset();
	if (SourceCatalogDirectory(Library.PackagePath) != CatalogFolder)
	{
		if (!Save(Error)) { return false; }
		Error = FText::Format(NSLOCTEXT("RE2UE", "WorkspaceCannotPackageChangedSource", "The source package changed. Your edits were saved at {0}. Reopen the current library before packaging."), FText::FromString(CatalogPath())).ToString();
		return false;
	}
	if (!FPaths::GetExtension(Destination).Equals(TEXT("reassetlib"), ESearchCase::IgnoreCase) || IFileManager::Get().FileExists(*Destination))
	{
		Error = NSLOCTEXT("RE2UE", "WorkspaceNewPackagePath", "Choose a new .reassetlib filename; existing packages are never replaced.").ToString();
		return false;
	}
	if (!Save(Error))
	{
		return false;
	}
	FString Catalog;
	if (!SerializeCatalog(Library, Catalog, Error))
	{
		return false;
	}
	IFileHandle* SourceHandle = FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Library.PackagePath);
	if (!SourceHandle)
	{
		Error = TEXT("Cannot read source package: ") + Library.PackagePath;
		return false;
	}
	FZipArchiveReader Source(SourceHandle);
	if (!Source.IsValid())
	{
		Error = TEXT("Cannot read source package: ") + Library.PackagePath;
		return false;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
	const FString Pending = Destination + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".pending");
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*Pending); };
	IFileHandle* Handle = FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Pending);
	if (!Handle)
	{
		Error = TEXT("Cannot write library package: ") + Destination;
		return false;
	}
	const FString PackedMember = Library.Game / (TEXT("packedAssetCat_") + Library.Game + TEXT(".zst"));
	TMap<FString, FString> LooseThumbnails;
	TArray<FString> LooseNames;
	IFileManager::Get().FindFiles(LooseNames, *(ThumbnailDirectory() / TEXT("*.jp2")), true, false);
	const TSet<FString> AvailableNames(LooseNames);
	for (const TSharedPtr<FREAssetEntry>& Entry : Library.Entries)
	{
		const FString Member = Library.ThumbnailMember(*Entry);
		const FString Path = ThumbnailDirectory() / FPaths::GetCleanFilename(Member);
		if (AvailableNames.Contains(FPaths::GetCleanFilename(Member)))
		{
			LooseThumbnails.Add(Member, Path);
		}
	}
	TMap<FString, uint32> Checksums;
	{
		FZipArchiveWriter Writer(Handle, EZipArchiveOptions::Deflate);
		const FDateTime Timestamp = FDateTime::UtcNow();
		auto ReadThumbnail = [&](const FString& Path, TArray<uint8>& Bytes)
		{
			FImage Image;
			FString ThumbnailError;
			if (!FFileHelper::LoadFileToArray(Bytes, *Path) || !RE2UE::DecodeThumbnail(Bytes, Image, ThumbnailError))
			{
				Warnings.Add(TEXT("Skipped unreadable JP2 thumbnail: ") + Path);
				return false;
			}
			return true;
		};
		auto Add = [&](const FString& Name, const TArray<uint8>& Bytes)
		{
			Writer.AddFile(Name, Bytes, Timestamp);
			Checksums.Add(Name, FCrc::MemCrc32(Bytes.GetData(), Bytes.Num()));
		};
		for (const FString& OriginalName : Source.GetFileNames())
		{
			const FString Name = OriginalName.Replace(TEXT("\\"), TEXT("/"));
			if (Name.EndsWith(TEXT("/")) || FPaths::GetCleanFilename(Name) == FPaths::GetCleanFilename(PackedMember))
			{
				continue;
			}
			TArray<uint8> Bytes;
			bool bHasReplacement = false;
			if (const FString* Loose = LooseThumbnails.Find(Name))
			{
				bHasReplacement = ReadThumbnail(*Loose, Bytes);
				LooseThumbnails.Remove(Name);
			}
			if (!bHasReplacement && !Source.TryReadFile(OriginalName, Bytes))
			{
				if (Name.StartsWith(Library.Game / (TEXT("REAssetLibrary_") + Library.Game + TEXT("_thumbnails/"))) && Name.EndsWith(TEXT(".jp2"), ESearchCase::IgnoreCase))
				{
					Warnings.Add(TEXT("Skipped unreadable packaged thumbnail: ") + Name);
					continue;
				}
				Error = TEXT("Cannot read package member: ") + OriginalName;
				return false;
			}
			if (OriginalName == CatalogMember)
			{
				Bytes = Utf8Bytes(Catalog);
			}
			else if (FPaths::GetCleanFilename(Name) == TEXT("packageInfo_") + Library.Game + TEXT(".json"))
			{
				FString JsonText;
				FFileHelper::BufferToString(JsonText, Bytes.GetData(), Bytes.Num());
				TSharedPtr<FJsonObject> Json;
				if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonText), Json))
				{
					Error = TEXT("Cannot read package metadata: ") + Name;
					return false;
				}
				Json->SetStringField(TEXT("timestamp"), Timestamp.ToString(TEXT("%Y-%m-%d %H:%M:%S")));
				JsonText.Reset();
				FJsonSerializer::Serialize(Json.ToSharedRef(), TJsonWriterFactory<>::Create(&JsonText));
				Bytes = Utf8Bytes(JsonText);
			}
			Add(Name, Bytes);
		}
		Add(PackedMember, PackedCatalog(Utf8Bytes(Catalog)));
		for (const TPair<FString, FString>& Thumbnail : LooseThumbnails)
		{
			TArray<uint8> Bytes;
			if (ReadThumbnail(Thumbnail.Value, Bytes))
			{
				Add(Thumbnail.Key, Bytes);
			}
		}
	}
	FREAssetLibrary Verified;
	if (!Verified.Load(Pending, Library.Id, Error))
	{
		return false;
	}
	{
		FZipArchiveReader Archive(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Pending));
		for (const TPair<FString, uint32>& Pair : Checksums)
		{
			TArray<uint8> Bytes;
			if (!Archive.TryReadFile(Pair.Key, Bytes) || FCrc::MemCrc32(Bytes.GetData(), Bytes.Num()) != Pair.Value)
			{
				Error = TEXT("Cannot verify packaged member: ") + Pair.Key;
				return false;
			}
		}
	}
	if (!IFileManager::Get().Move(*Destination, *Pending, false, false, false, true))
	{
		Error = TEXT("Cannot publish library package: ") + Destination;
		return false;
	}
	if (!WriteText(CatalogFolder / TEXT("Baseline.tsv"), Catalog, Error))
	{
		Error = FText::Format(NSLOCTEXT("RE2UE", "WorkspaceBaselineFailed", "Package created at {0}, but the diff baseline could not be saved: {1}"), FText::FromString(Destination), FText::FromString(Error)).ToString();
		return false;
	}
	Baseline = MoveTemp(Catalog);
	BaselineError.Reset();
	return true;
}
