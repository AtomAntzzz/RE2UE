#include "Formats/REPakReader.h"
#include "Formats/REBinaryReader.h"
#include "Containers/StringConv.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Windows/WindowsHWrapper.h"

THIRD_PARTY_INCLUDES_START
#define UI UI_ST
#include <openssl/bn.h>
#undef UI
#include <zlib.h>
#include "zstd.h"
THIRD_PARTY_INCLUDES_END

namespace
{
	uint32 HashUTF16(const FString& Text)
	{
		FTCHARToUTF16 UTF16(*Text);
		const uint8* Bytes = reinterpret_cast<const uint8*>(UTF16.Get());
		const int32 Length = UTF16.Length() * 2;
		uint32 Hash = 0xffffffff;
		auto Mix = [](uint32 Value)
		{
			Value *= 0xcc9e2d51;
			Value = (Value << 15) | (Value >> 17);
			return Value * 0x1b873593;
		};
		int32 Offset = 0;
		for (; Offset + 4 <= Length; Offset += 4)
		{
			const uint32 Word = uint32(Bytes[Offset]) | (uint32(Bytes[Offset + 1]) << 8) | (uint32(Bytes[Offset + 2]) << 16) | (uint32(Bytes[Offset + 3]) << 24);
			Hash ^= Mix(Word);
			Hash = (Hash << 13) | (Hash >> 19);
			Hash = Hash * 5 + 0xe6546b64;
		}
		if (Offset < Length)
		{
			Hash ^= Mix(uint32(Bytes[Offset]) | (uint32(Bytes[Offset + 1]) << 8));
		}
		Hash ^= uint32(Length);
		Hash ^= Hash >> 16;
		Hash *= 0x85ebca6b;
		Hash ^= Hash >> 13;
		Hash *= 0xc2b2ae35;
		return Hash ^ (Hash >> 16);
	}

	bool DecryptDirectory(TArray<uint8>& Directory, const uint8* EncryptedKey, FString& Error)
	{
		// RE PAK's public 1024-bit RSA modulus; input/output integers are little endian.
		const char* DecimalModulus =
		    "159698812988050218931858239943049262341923379380497049607963099060350749796841519254496552755248247329341478707377115125501762531718759783782383570809803402506531457975457952012594520782163709189669755418441371452643663587642874518466328131049057000622627886084167490189664122550047644173530214666260708854653";
		BIGNUM* Modulus = nullptr;
		BIGNUM* Key = BN_lebin2bn(EncryptedKey, 128, nullptr);
		BIGNUM* Exponent = BN_new();
		BIGNUM* Result = BN_new();
		BN_CTX* Context = BN_CTX_new();
		ON_SCOPE_EXIT
		{
			BN_free(Modulus);
			BN_free(Key);
			BN_free(Exponent);
			BN_free(Result);
			BN_CTX_free(Context);
		};
		uint8 PlainKey[128] = {};
		if (!Key || !Exponent || !Result || !Context || !BN_dec2bn(&Modulus, DecimalModulus) || !BN_set_word(Exponent, 65537) || !BN_mod_exp(Result, Key, Exponent, Modulus, Context) ||
		    BN_bn2lebinpad(Result, PlainKey, sizeof(PlainKey)) != sizeof(PlainKey))
		{
			Error = TEXT("PAK directory key decryption failed");
			return false;
		}
		for (int32 I = 0; I < Directory.Num(); ++I)
		{
			Directory[I] ^= uint8(uint32(I) + uint32(PlainKey[I % 32]) * PlainKey[I % 29]);
		}
		return true;
	}

	bool ReadEntry(const FString& PakPath, const FREPakEntry& Entry, TArray<uint8>& OutBytes, FString& Error)
	{
		OutBytes.Reset();
		Error.Reset();
		if (Entry.Encryption != 0)
		{
			Error = FString::Printf(TEXT("%s: encrypted resource data (type %u) is not supported"), *PakPath, Entry.Encryption);
			return false;
		}
		if (Entry.Compression > 2)
		{
			Error = FString::Printf(TEXT("%s: unsupported PAK compression %u"), *PakPath, Entry.Compression);
			return false;
		}
		if (Entry.CompressedSize > MAX_int32 || Entry.UncompressedSize > MAX_int32)
		{
			Error = TEXT("PAK resource exceeds the supported 2 GiB per-file buffer size");
			return false;
		}
		TUniquePtr<IFileHandle> File(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*PakPath));
		if (!File)
		{
			Error = TEXT("Cannot open PAK: ") + PakPath;
			return false;
		}
		if (Entry.ChunkTable)
		{
			const FREPakChunkTable& Table = *Entry.ChunkTable;
			TArray<uint8> Decoded;
			Decoded.Reserve(int32(Entry.UncompressedSize));
			TArray<uint8> Block;
			Block.SetNumUninitialized(int32(Table.BlockSize));
			TArray<uint8> CompressedBlock;
			uint64 Remaining = Entry.UncompressedSize;
			int32 Index = int32(Entry.Offset);
			while (Remaining)
			{
				const FREPakChunk& Chunk = Table.Chunks[Index++];
				CompressedBlock.SetNumUninitialized(int32(Chunk.CompressedSize));
				if (!File->Seek(int64(Chunk.Offset)) || !File->Read(CompressedBlock.GetData(), CompressedBlock.Num()))
				{
					Error = TEXT("Cannot read PAK resource chunk: ") + PakPath;
					return false;
				}
				const uint8* BlockData = CompressedBlock.GetData();
				if (Chunk.CompressedSize != Table.BlockSize)
				{
					const size_t DecodedSize = ZSTD_decompress(Block.GetData(), Block.Num(), CompressedBlock.GetData(), CompressedBlock.Num());
					if (ZSTD_isError(DecodedSize) || DecodedSize != Table.BlockSize)
					{
						Error = TEXT("Invalid Zstd PAK chunk or chunk output size mismatch: ") + PakPath;
						return false;
					}
					BlockData = Block.GetData();
				}
				const int32 CopySize = int32(FMath::Min(Remaining, uint64(Table.BlockSize)));
				Decoded.Append(BlockData, CopySize);
				Remaining -= CopySize;
			}
			OutBytes = MoveTemp(Decoded);
			return true;
		}
		const uint64 Size = uint64(File->Size());
		if (Entry.Offset > Size || Entry.CompressedSize > Size - Entry.Offset || !File->Seek(int64(Entry.Offset)))
		{
			Error = TEXT("PAK resource range is outside the current file: ") + PakPath;
			return false;
		}
		TArray<uint8> Compressed;
		Compressed.SetNumUninitialized(int32(Entry.CompressedSize));
		if (Compressed.Num() && !File->Read(Compressed.GetData(), Compressed.Num()))
		{
			Error = TEXT("Cannot read PAK resource: ") + PakPath;
			return false;
		}
		if (Entry.Compression == 0)
		{
			if (Entry.CompressedSize != Entry.UncompressedSize)
			{
				Error = TEXT("Uncompressed PAK resource has mismatched sizes");
				return false;
			}
			OutBytes = MoveTemp(Compressed);
			return true;
		}
		TArray<uint8> Decoded;
		// A one-byte buffer lets codecs validate a valid empty stream.
		Decoded.SetNumUninitialized(FMath::Max(1, int32(Entry.UncompressedSize)));
		if (Entry.Compression == 1)
		{
			z_stream Stream{};
			Stream.next_in = Compressed.GetData();
			Stream.avail_in = uint32(Compressed.Num());
			Stream.next_out = Decoded.GetData();
			Stream.avail_out = uint32(Decoded.Num());
			const int Init = inflateInit2(&Stream, -MAX_WBITS);
			if (Init != Z_OK)
			{
				Error = TEXT("Cannot initialize raw Deflate decoder");
				return false;
			}
			const int Status = inflate(&Stream, Z_FINISH);
			const bool bValid = Status == Z_STREAM_END && Stream.total_out == Entry.UncompressedSize && Stream.total_in == Entry.CompressedSize;
			inflateEnd(&Stream);
			if (!bValid)
			{
				Error = TEXT("Invalid Deflate data or PAK decompressed size mismatch");
				return false;
			}
		}
		else
		{
			const size_t SizeDecoded = ZSTD_decompress(Decoded.GetData(), Decoded.Num(), Compressed.GetData(), Compressed.Num());
			if (ZSTD_isError(SizeDecoded) || SizeDecoded != Entry.UncompressedSize)
			{
				Error = ZSTD_isError(SizeDecoded) ? FString(TEXT("Invalid Zstd data: ")) + UTF8_TO_TCHAR(ZSTD_getErrorName(SizeDecoded)) : TEXT("Zstd PAK decompressed size mismatch");
				return false;
			}
		}
		Decoded.SetNum(int32(Entry.UncompressedSize), EAllowShrinking::No);
		OutBytes = MoveTemp(Decoded);
		return true;
	}

	bool CheckOutputAncestors(const FString& Destination, FString& Error)
	{
		IPlatformFile& Platform = FPlatformFileManager::Get().GetPlatformFile();
		FString Ancestor = Destination;
		while (!Ancestor.IsEmpty())
		{
			if (Platform.IsSymlink(*Ancestor) == ESymlinkResult::Symlink)
			{
				Error = TEXT("Extraction destination contains a symbolic link or junction: ") + Ancestor;
				return false;
			}
			const FString Parent = FPaths::GetPath(Ancestor);
			if (Parent == Ancestor)
			{
				break;
			}
			Ancestor = Parent;
		}
		return true;
	}
} // namespace

uint64 FREPakArchive::HashPath(const FString& ResourcePath)
{
	const FString Path = ResourcePath.Replace(TEXT("\\"), TEXT("/"));
	return (uint64(HashUTF16(Path.ToLower())) << 32) | HashUTF16(Path.ToUpper());
}

bool FREPakArchive::ValidateResourcePath(const FString& ResourcePath, FString& Normalized, FString& Error)
{
	Error.Reset();
	Normalized = ResourcePath.Replace(TEXT("\\"), TEXT("/"));
	if (Normalized.IsEmpty() || Normalized.StartsWith(TEXT("/")))
	{
		Error = TEXT("PAK resource path must be relative and nonempty");
		return false;
	}
	TArray<FString> Parts;
	Normalized.ParseIntoArray(Parts, TEXT("/"), false);
	for (const FString& Part : Parts)
	{
		if (Part.IsEmpty() || Part == TEXT(".") || Part == TEXT("..") || Part.EndsWith(TEXT(".")) || Part.EndsWith(TEXT(" ")))
		{
			Error = TEXT("Unsafe PAK resource path: ") + ResourcePath;
			return false;
		}
		for (const TCHAR C : Part)
		{
			if (C < 32 || FString(TEXT(":<>\"|?*")).Contains(FString::Chr(C)))
			{
				Error = TEXT("Invalid character in PAK resource path: ") + ResourcePath;
				return false;
			}
		}
		FString Stem;
		FString Suffix;
		if (!Part.Split(TEXT("."), &Stem, &Suffix))
		{
			Stem = Part;
		}
		Stem = Stem.ToUpper();
		if (Stem == TEXT("CON") || Stem == TEXT("PRN") || Stem == TEXT("AUX") || Stem == TEXT("NUL") ||
		    (Stem.Len() == 4 && (Stem.StartsWith(TEXT("COM")) || Stem.StartsWith(TEXT("LPT"))) && Stem[3] >= '1' && Stem[3] <= '9'))
		{
			Error = TEXT("Reserved device name in PAK resource path: ") + ResourcePath;
			return false;
		}
	}
	return true;
}

bool FREPakArchive::Open(const FString& Path, FString& Error)
{
	Entries.Reset();
	PakPath.Reset();
	Error.Reset();
	TUniquePtr<IFileHandle> File(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path));
	uint8 Header[16];
	if (!File || File->Size() < sizeof(Header) || !File->Read(Header, sizeof(Header)))
	{
		Error = TEXT("Cannot read PAK header: ") + Path;
		return false;
	}
	FREBinaryReader Reader(MakeArrayView(Header), Path, Error);
	const uint32 Magic = Reader.Read<uint32>(0, TEXT("magic"));
	const uint8 Major = Reader.Read<uint8>(4, TEXT("major version"));
	const uint8 Minor = Reader.Read<uint8>(5, TEXT("minor version"));
	const uint16 Features = Reader.Read<uint16>(6, TEXT("features"));
	const uint32 Count = Reader.Read<uint32>(8, TEXT("entry count"));
	if (Magic != 0x414b504b || (Major != 2 && Major != 4) || Minor > 2 || (Major == 2 && Minor != 0))
	{
		Error = FString::Printf(TEXT("%s: unsupported RE PAK magic or version %u.%u"), *Path, Major, Minor);
		return false;
	}
	const bool bHasExtraChunkTable = Features == 0x68;
	if (((Features & ~uint16(0x3c)) != 0 && !bHasExtraChunkTable) || ((Features & 0x20) && (Major != 4 || Minor != 2)))
	{
		Error = FString::Printf(TEXT("%s: unsupported PAK features 0x%x (unknown header layout)"), *Path, Features);
		return false;
	}
	const uint32 Stride = Major == 2 ? 24 : 48;
	const uint64 DirectorySize = uint64(Count) * Stride;
	uint64 KeyOffset = 16 + DirectorySize + ((Features & 0x10) ? 4 : 0) + ((Features & 4) ? 9 : 0);
	if (bHasExtraChunkTable)
	{
		// DD2 4.2: the auxiliary table precedes the RSA key; resource chunk indices
		// still address the ordinary 8-byte chunk table after that key.
		uint8 ExtraHeader[8];
		if (KeyOffset > uint64(File->Size()) || !File->Seek(int64(KeyOffset)) || !File->Read(ExtraHeader, sizeof(ExtraHeader)))
		{
			Error = TEXT("Cannot read PAK auxiliary table header: ") + Path;
			return false;
		}
		FREBinaryReader ExtraReader(MakeArrayView(ExtraHeader), Path, Error);
		const uint32 ExtraCount = ExtraReader.Read<uint32>(0, TEXT("auxiliary entry count"));
		KeyOffset += sizeof(ExtraHeader) + uint64(ExtraCount) * 16;
	}
	uint64 DataStart = KeyOffset + ((Features & 8) ? 128 : 0);
	if (DirectorySize > MAX_int32 || DataStart > uint64(File->Size()))
	{
		Error = TEXT("PAK directory is truncated or exceeds supported buffer size: ") + Path;
		return false;
	}
	TArray<uint8> Directory;
	Directory.SetNumUninitialized(int32(DirectorySize));
	if (!File->Seek(sizeof(Header)) || (Directory.Num() && !File->Read(Directory.GetData(), Directory.Num())))
	{
		Error = TEXT("Cannot read PAK directory: ") + Path;
		return false;
	}
	if (Features & 8)
	{
		uint8 EncryptedKey[128];
		if (!File->Seek(int64(KeyOffset)) || !File->Read(EncryptedKey, sizeof(EncryptedKey)) || !DecryptDirectory(Directory, EncryptedKey, Error))
		{
			if (Error.IsEmpty())
			{
				Error = TEXT("Cannot read PAK directory key: ") + Path;
			}
			return false;
		}
	}
	TSharedPtr<FREPakChunkTable, ESPMode::ThreadSafe> ChunkTable;
	if (Features & 0x20)
	{
		uint8 ChunkHeader[8];
		if (!File->Seek(int64(DataStart)) || !File->Read(ChunkHeader, sizeof(ChunkHeader)))
		{
			Error = TEXT("Cannot read PAK chunk table header: ") + Path;
			return false;
		}
		FREBinaryReader ChunkReader(MakeArrayView(ChunkHeader), Path, Error);
		const uint32 BlockSize = ChunkReader.Read<uint32>(0, TEXT("chunk block size"));
		const uint32 ChunkCount = ChunkReader.Read<uint32>(4, TEXT("chunk count"));
		DataStart += 8;
		if (!BlockSize || BlockSize > MAX_int32 || uint64(ChunkCount) * 8 > MAX_int32 || DataStart > uint64(File->Size()) || uint64(ChunkCount) * 8 > uint64(File->Size()) - DataStart)
		{
			Error = TEXT("Invalid or truncated PAK chunk table: ") + Path;
			return false;
		}
		TArray<uint8> ChunkBytes;
		ChunkBytes.SetNumUninitialized(int32(ChunkCount * 8));
		if (ChunkBytes.Num() && !File->Read(ChunkBytes.GetData(), ChunkBytes.Num()))
		{
			Error = TEXT("Cannot read PAK chunk table: ") + Path;
			return false;
		}
		DataStart += ChunkBytes.Num();
		ChunkTable = MakeShared<FREPakChunkTable, ESPMode::ThreadSafe>();
		ChunkTable->BlockSize = BlockSize;
		ChunkTable->Chunks.Reserve(int32(ChunkCount));
		FREBinaryReader Chunks(ChunkBytes, Path, Error);
		for (uint32 I = 0; I < ChunkCount; ++I)
		{
			const uint32 Low = Chunks.Read<uint32>(uint64(I) * 8, TEXT("chunk offset low"));
			const uint32 Meta = Chunks.Read<uint32>(uint64(I) * 8 + 4, TEXT("chunk metadata"));
			// Packed 42-bit offset + 22-bit size; verified with Onimusha blocks above 48 GiB.
			const uint64 Offset = uint64(Low) | (uint64(Meta & 0x3ff) << 32);
			const uint32 Size = Meta >> 10;
			if (!Size || Offset < DataStart || Offset > uint64(File->Size()) || Size > uint64(File->Size()) - Offset)
			{
				Error = FString::Printf(TEXT("%s: out-of-bounds PAK chunk %u"), *Path, I);
				return false;
			}
			ChunkTable->Chunks.Add({Offset, Size});
		}
	}
	FREBinaryReader TOC(Directory, Path, Error);
	TMap<uint64, FREPakEntry> Parsed;
	Parsed.Reserve(int32(Count));
	for (uint32 I = 0; I < Count; ++I)
	{
		const uint64 Start = uint64(I) * Stride;
		const uint64 HashOffset = Start + (Major == 2 ? 16 : 0);
		const uint32 Lower = TOC.Read<uint32>(HashOffset, TEXT("lower path hash"));
		const uint32 Upper = TOC.Read<uint32>(HashOffset + 4, TEXT("upper path hash"));
		FREPakEntry Entry;
		Entry.Hash = (uint64(Lower) << 32) | Upper;
		Entry.Offset = TOC.Read<uint64>(Start + (Major == 2 ? 0 : 8), TEXT("resource offset"));
		Entry.UncompressedSize = TOC.Read<uint64>(Start + (Major == 2 ? 8 : 24), TEXT("resource size"));
		Entry.CompressedSize = Major == 2 ? Entry.UncompressedSize : TOC.Read<uint64>(Start + 16, TEXT("compressed size"));
		const uint64 Attributes = Major == 2 ? 0 : TOC.Read<uint64>(Start + 32, TEXT("attributes"));
		Entry.Compression = uint8(Attributes & 0xf);
		Entry.Encryption = uint8((Attributes >> 16) & 0xff);
		const uint8 ChunkMode = uint8((Attributes >> 24) & 0xff);
		if (ChunkMode)
		{
			if (ChunkMode != 1 || !ChunkTable || Entry.Compression != 0 || Entry.Encryption != 0)
			{
				Error = FString::Printf(TEXT("%s: unsupported chunk attributes at PAK entry %u"), *Path, I);
				return false;
			}
			const uint64 Needed = Entry.UncompressedSize / ChunkTable->BlockSize + (Entry.UncompressedSize % ChunkTable->BlockSize != 0);
			if (Entry.Offset > uint64(ChunkTable->Chunks.Num()) || Needed > uint64(ChunkTable->Chunks.Num()) - Entry.Offset)
			{
				Error = FString::Printf(TEXT("%s: PAK entry %u exceeds chunk table"), *Path, I);
				return false;
			}
			uint64 CompressedTotal = 0;
			for (uint64 C = 0; C < Needed; ++C)
			{
				CompressedTotal += ChunkTable->Chunks[int32(Entry.Offset + C)].CompressedSize;
			}
			if (CompressedTotal != Entry.CompressedSize)
			{
				Error = FString::Printf(TEXT("%s: PAK entry %u chunk sizes do not match directory"), *Path, I);
				return false;
			}
			Entry.ChunkTable = ChunkTable;
		}
		if (!Lower || Parsed.Contains(Entry.Hash) || (!ChunkMode && (Entry.Offset < DataStart || Entry.Offset > uint64(File->Size()) || Entry.CompressedSize > uint64(File->Size()) - Entry.Offset)))
		{
			Error = FString::Printf(TEXT("%s: invalid, duplicate, remapped or out-of-bounds PAK entry %u"), *Path, I);
			return false;
		}
		Parsed.Add(Entry.Hash, Entry);
	}
	Entries = MoveTemp(Parsed);
	PakPath = FPaths::ConvertRelativePathToFull(Path);
	return true;
}

const FREPakEntry* FREPakArchive::Find(const FString& ResourcePath) const
{
	return Entries.Find(HashPath(ResourcePath));
}

bool FREPakArchive::Read(const FString& ResourcePath, TArray<uint8>& OutBytes, FString& Error) const
{
	const FREPakEntry* Entry = Find(ResourcePath);
	if (!Entry)
	{
		OutBytes.Reset();
		Error = TEXT("Resource is absent from PAK: ") + ResourcePath;
		return false;
	}
	return ReadEntry(PakPath, *Entry, OutBytes, Error);
}

bool FREPakSet::ScanDirectory(const FString& GameDirectory, TArray<FString>& OutPaths, FString& Error)
{
	OutPaths.Reset();
	Error.Reset();
	IFileManager& Files = IFileManager::Get();
	if (!Files.DirectoryExists(*GameDirectory))
	{
		Error = TEXT("Game directory does not exist: ") + GameDirectory;
		return false;
	}
	TArray<FString> Names;
	Files.FindFiles(Names, *(GameDirectory / TEXT("*.pak")), true, false);
	TArray<FString> Base, Patches, DLC;
	for (const FString& Name : Names)
	{
		const FString Path = GameDirectory / Name;
		if (Files.FileSize(*Path) > 0)
		{
			(Name.Contains(TEXT("patch_")) ? Patches : Base).Add(Path);
		}
	}
	Files.FindFiles(Names, *(GameDirectory / TEXT("*")), false, true);
	for (const FString& Directory : Names)
	{
		TArray<FString> Children;
		Files.FindFiles(Children, *(GameDirectory / Directory / TEXT("re_dlc*.pak")), true, false);
		for (const FString& Name : Children)
		{
			const FString Path = GameDirectory / Directory / Name;
			if (Files.FileSize(*Path) > 0)
			{
				DLC.Add(Path);
			}
		}
	}
	Base.Sort();
	Patches.Sort([](const FString& A, const FString& B)
	{
		const int32 APatch = FCString::Atoi(*A.Mid(A.Find(TEXT("patch_"), ESearchCase::IgnoreCase, ESearchDir::FromEnd) + 6));
		const int32 BPatch = FCString::Atoi(*B.Mid(B.Find(TEXT("patch_"), ESearchCase::IgnoreCase, ESearchDir::FromEnd) + 6));
		return APatch == BPatch ? A < B : APatch < BPatch;
	});
	DLC.Sort();
	OutPaths.Append(Base);
	OutPaths.Append(Patches);
	OutPaths.Append(DLC);
	if (OutPaths.IsEmpty())
	{
		Error = TEXT("No nonempty RE PAK files found in: ") + GameDirectory;
		return false;
	}
	return true;
}

bool FREPakSet::Open(const TArray<FString>& PakPaths, FString& Error, FREPakWorkState* State)
{
	Archives.Reset();
	Owners.Reset();
	Error.Reset();
	for (const FString& Path : PakPaths)
	{
		if (State && State->bCancel.load())
		{
			Archives.Reset();
			Owners.Reset();
			Error = TEXT("PAK scan cancelled");
			return false;
		}
		FREPakArchive Archive;
		if (!Archive.Open(Path, Error))
		{
			Archives.Reset();
			Owners.Reset();
			return false;
		}
		const int32 Index = Archives.Num();
		for (const auto& Pair : Archive.GetEntries())
		{
			Owners.Add(Pair.Key, Index);
		}
		Archives.Add(MoveTemp(Archive));
	}
	return true;
}

const FREPakEntry* FREPakSet::Find(const FString& ResourcePath, FString* OutPakPath) const
{
	const uint64 Hash = FREPakArchive::HashPath(ResourcePath);
	const int32* Index = Owners.Find(Hash);
	if (!Index)
	{
		return nullptr;
	}
	const FREPakArchive& Archive = Archives[*Index];
	if (OutPakPath)
	{
		*OutPakPath = Archive.GetPath();
	}
	return &Archive.GetEntries().FindChecked(Hash);
}

bool FREPakSet::Read(const FString& ResourcePath, TArray<uint8>& OutBytes, FString& Error) const
{
	FString Path;
	const FREPakEntry* Entry = Find(ResourcePath, &Path);
	if (!Entry)
	{
		OutBytes.Reset();
		Error = TEXT("Resource is absent from selected PAKs: ") + ResourcePath;
		return false;
	}
	return ReadEntry(Path, *Entry, OutBytes, Error);
}

bool FREPakSet::MakePlan(const TArray<FString>& ResourcePaths, FREPakExtractPlan& OutPlan, FString& Error) const
{
	OutPlan = {};
	FREPakExtractPlan Plan;
	TSet<FString> Seen;
	for (const FString& Path : ResourcePaths)
	{
		FString Normalized;
		if (!FREPakArchive::ValidateResourcePath(Path, Normalized, Error))
		{
			return false;
		}
		const FString Key = Normalized.ToLower();
		if (Seen.Contains(Key))
		{
			continue;
		}
		Seen.Add(Key);
		FString PakPath;
		const FREPakEntry* Entry = Find(Normalized, &PakPath);
		if (!Entry)
		{
			Plan.MissingPaths.Add(Normalized);
			continue;
		}
		Plan.Items.Add({Normalized, PakPath, *Entry});
		Plan.TotalBytes += Entry->UncompressedSize;
	}
	Error.Reset();
	OutPlan = MoveTemp(Plan);
	return true;
}

bool FREPakSet::Extract(const FREPakExtractPlan& Plan, const FString& OutputRoot, FREPakWorkState& State, FString& Error, bool bReplaceExisting)
{
	Error.Reset();
	State.CompletedFiles = 0;
	State.SkippedFiles = 0;
	State.CompletedBytes = 0;
	if (OutputRoot.IsEmpty())
	{
		Error = TEXT("Extraction output directory is empty");
		return false;
	}
	const FString Root = FPaths::ConvertRelativePathToFull(OutputRoot);
	IFileManager& Files = IFileManager::Get();
	for (const FREPakExtractItem& Item : Plan.Items)
	{
		if (State.bCancel.load())
		{
			Error = TEXT("PAK extraction cancelled");
			return false;
		}
		FString Normalized;
		if (!FREPakArchive::ValidateResourcePath(Item.ResourcePath, Normalized, Error))
		{
			return false;
		}
		const FString Destination = Root / Normalized;
		if (!CheckOutputAncestors(Destination, Error))
		{
			return false;
		}
		if (!bReplaceExisting && Files.FileExists(*Destination))
		{
			State.SkippedFiles.fetch_add(1);
			continue;
		}
		TArray<uint8> Bytes;
		if (!ReadEntry(Item.PakPath, Item.Entry, Bytes, Error))
		{
			Error = Item.ResourcePath + TEXT(": ") + Error;
			return false;
		}
		if (State.bCancel.load())
		{
			Error = TEXT("PAK extraction cancelled");
			return false;
		}
		if (!Files.MakeDirectory(*FPaths::GetPath(Destination), true))
		{
			Error = TEXT("Cannot create extraction directory: ") + FPaths::GetPath(Destination);
			return false;
		}
		const FString Temporary = Destination + TEXT(".re2ue-") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
		ON_SCOPE_EXIT
		{
			Files.Delete(*Temporary);
		};
		TUniquePtr<IFileHandle> Output(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Temporary));
		if (!Output || (Bytes.Num() && !Output->Write(Bytes.GetData(), Bytes.Num())) || !Output->Flush())
		{
			Error = TEXT("Cannot write extracted resource: ") + Destination;
			return false;
		}
		Output.Reset();
		if (State.bCancel.load())
		{
			Error = TEXT("PAK extraction cancelled");
			return false;
		}
		// IFileManager::Move deletes the old destination first. Keep it intact if replacement fails.
		if (!MoveFileExW(*Temporary, *Destination, bReplaceExisting ? MOVEFILE_REPLACE_EXISTING : 0))
		{
			Error = FString::Printf(TEXT("Cannot install extracted resource (Windows error %lu): %s"), GetLastError(), *Destination);
			return false;
		}
		State.CompletedFiles.fetch_add(1);
		State.CompletedBytes.fetch_add(uint64(Bytes.Num()));
	}
	return true;
}
