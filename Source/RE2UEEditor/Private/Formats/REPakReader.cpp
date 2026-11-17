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

	bool DecodeEntry(const FString& PakPath, const FREPakEntry& Entry, TFunctionRef<bool(const uint8*, int32)> Write, FString& Error, FREPakWorkState* State = nullptr)
	{
		Error.Reset();
		if (!Entry.ReadError.IsEmpty())
		{
			Error = Entry.ReadError;
			return false;
		}
		if (Entry.Encryption > 5 || Entry.Compression > 2)
		{
			Error = FString::Printf(TEXT("Unsupported PAK compression %u or resource encryption %u"), Entry.Compression, Entry.Encryption);
			return false;
		}
		TUniquePtr<IFileHandle> File(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*PakPath));
		if (!File)
		{
			Error = TEXT("Cannot open PAK: ") + PakPath;
			return false;
		}
		auto Cancelled = [&]()
		{
			if (State && State->bCancel.load())
			{
				Error = TEXT("PAK extraction cancelled");
				return true;
			}
			return false;
		};
		if (Entry.ChunkTable)
		{
			const FREPakChunkTable& Table = *Entry.ChunkTable;
			TArray<uint8> Block, CompressedBlock;
			Block.SetNumUninitialized(int32(Table.BlockSize));
			uint64 Remaining = Entry.UncompressedSize;
			uint64 Index = Entry.Offset;
			while (Remaining)
			{
				if (Cancelled())
				{
					return false;
				}
				if (Index >= uint64(Table.Chunks.Num()))
				{
					Error = TEXT("PAK resource exceeds chunk table");
					return false;
				}
				const FREPakChunk& Chunk = Table.Chunks[int32(Index++)];
				CompressedBlock.SetNumUninitialized(int32(Chunk.CompressedSize));
				if (!File->Seek(int64(Chunk.Offset)) || !File->Read(CompressedBlock.GetData(), CompressedBlock.Num()))
				{
					Error = TEXT("Cannot read PAK resource chunk: ") + PakPath;
					return false;
				}
				const uint8* BlockData = CompressedBlock.GetData();
				const int32 CopySize = int32(FMath::Min(Remaining, uint64(Table.BlockSize)));
				if (Chunk.CompressedSize != Table.BlockSize)
				{
					const size_t DecodedSize = ZSTD_decompress(Block.GetData(), Block.Num(), CompressedBlock.GetData(), CompressedBlock.Num());
					if (ZSTD_isError(DecodedSize) || DecodedSize < size_t(CopySize))
					{
						Error = TEXT("Invalid Zstd PAK chunk or chunk output size mismatch: ") + PakPath;
						return false;
					}
					BlockData = Block.GetData();
				}
				if (!Write(BlockData, CopySize))
				{
					return false;
				}
				Remaining -= CopySize;
			}
			return true;
		}
		const uint64 FileSize = uint64(File->Size());
		if (Entry.Offset > FileSize || Entry.CompressedSize > FileSize - Entry.Offset || !File->Seek(int64(Entry.Offset)))
		{
			Error = TEXT("PAK resource range is outside the current file: ") + PakPath;
			return false;
		}

		// ResourceCipher stores an 8-byte plaintext length followed by 64-byte LE key/data pairs.
		// Ekey and NSACloud use the same modulus/exponent for resource encryption types 1..5.
		BIGNUM* Modulus = nullptr;
		BIGNUM* Exponent = nullptr;
		BN_CTX* Context = nullptr;
		BIGNUM *Key = nullptr, *Data = nullptr, *Divisor = nullptr, *Plain = nullptr;
		ON_SCOPE_EXIT
		{
			BN_free(Modulus);
			BN_free(Exponent);
			BN_free(Key);
			BN_free(Data);
			BN_free(Divisor);
			BN_free(Plain);
			BN_CTX_free(Context);
		};
		uint64 Remaining = Entry.CompressedSize;
		if (Entry.Encryption)
		{
			uint64 PlainSize = 0;
			if (Remaining < 8 || (Remaining - 8) % 128 || !File->Read(reinterpret_cast<uint8*>(&PlainSize), 8) || PlainSize / 8 + (PlainSize % 8 != 0) != (Remaining - 8) / 128)
			{
				Error = TEXT("Invalid encrypted PAK resource length or block count");
				return false;
			}
			Remaining = PlainSize;
			Context = BN_CTX_new();
			Key = BN_new();
			Data = BN_new();
			Divisor = BN_new();
			Plain = BN_new();
			if (!Context || !Key || !Data || !Divisor || !Plain || !BN_dec2bn(&Modulus, "1568686865054570187863272147082498742496103300192247296268169267816005687059") ||
			    !BN_dec2bn(&Exponent, "509867534609654097950522059535285117929468839027994234503264598402576925376"))
			{
				Error = TEXT("Cannot initialize PAK resource cipher");
				return false;
			}
		}
		const uint64 SourceSize = Remaining;
		TArray<uint8> Input, Encrypted;
		Input.SetNumUninitialized(64 * 1024);
		auto ReadInput = [&](int32& Size)
		{
			if (Cancelled())
			{
				return false;
			}
			Size = int32(FMath::Min(Remaining, uint64(Input.Num())));
			if (!Entry.Encryption)
			{
				if (Size && !File->Read(Input.GetData(), Size))
				{
					Error = TEXT("Cannot read PAK resource: ") + PakPath;
					return false;
				}
			}
			else
			{
				const int32 BlockCount = (Size + 7) / 8;
				Encrypted.SetNumUninitialized(BlockCount * 128);
				if (!File->Read(Encrypted.GetData(), Encrypted.Num()))
				{
					Error = TEXT("Cannot read encrypted PAK resource");
					return false;
				}
				for (int32 I = 0; I < BlockCount; ++I)
				{
					if (Cancelled())
					{
						return false;
					}
					uint8 Bytes[8];
					const uint8* Pair = Encrypted.GetData() + I * 128;
					if (!BN_lebin2bn(Pair, 64, Key) || !BN_lebin2bn(Pair + 64, 64, Data) || !BN_mod_exp(Divisor, Key, Exponent, Modulus, Context) || BN_is_zero(Divisor) ||
					    !BN_div(Plain, nullptr, Data, Divisor, Context) || BN_bn2lebinpad(Plain, Bytes, 8) != 8)
					{
						Error = TEXT("Invalid encrypted PAK resource block");
						return false;
					}
					FMemory::Memcpy(Input.GetData() + I * 8, Bytes, FMath::Min(8, Size - I * 8));
				}
			}
			Remaining -= Size;
			return true;
		};
		if (Entry.Compression == 0)
		{
			if (SourceSize != Entry.UncompressedSize)
			{
				Error = TEXT("Uncompressed PAK resource has mismatched sizes");
				return false;
			}
			while (Remaining)
			{
				int32 Size;
				if (!ReadInput(Size) || !Write(Input.GetData(), Size))
				{
					return false;
				}
			}
			return true;
		}
		TArray<uint8> Output;
		Output.SetNumUninitialized(64 * 1024);
		uint64 Written = 0;
		auto WriteDecoded = [&](int32 Size)
		{
			if (uint64(Size) > Entry.UncompressedSize - Written)
			{
				Error = TEXT("PAK decompressed size exceeds directory size");
				return false;
			}
			Written += Size;
			return Write(Output.GetData(), Size);
		};
		bool bFinished = false;
		if (Entry.Compression == 1)
		{
			z_stream Stream{};
			if (inflateInit2(&Stream, -MAX_WBITS) != Z_OK)
			{
				Error = TEXT("Cannot initialize raw Deflate decoder");
				return false;
			}
			ON_SCOPE_EXIT
			{
				inflateEnd(&Stream);
			};
			while (Remaining && !bFinished)
			{
				int32 Size;
				if (!ReadInput(Size))
				{
					return false;
				}
				Stream.next_in = Input.GetData();
				Stream.avail_in = uint32(Size);
				do
				{
					if (Cancelled())
					{
						return false;
					}
					Stream.next_out = Output.GetData();
					Stream.avail_out = uint32(Output.Num());
					const int Status = inflate(&Stream, Z_NO_FLUSH);
					if (Status == Z_BUF_ERROR && !Stream.avail_in && Stream.avail_out == uint32(Output.Num()))
					{
						break;
					}
					if (Status != Z_OK && Status != Z_STREAM_END)
					{
						Error = TEXT("Invalid or truncated Deflate data");
						return false;
					}
					if (!WriteDecoded(Output.Num() - int32(Stream.avail_out)))
					{
						return false;
					}
					bFinished = Status == Z_STREAM_END;
				} while (!bFinished && (Stream.avail_in || !Stream.avail_out));
				if (bFinished && (Remaining || Stream.avail_in))
				{
					Error = TEXT("Unexpected bytes after Deflate stream");
					return false;
				}
			}
		}
		else
		{
			ZSTD_DStream* Stream = ZSTD_createDStream();
			ON_SCOPE_EXIT
			{
				ZSTD_freeDStream(Stream);
			};
			if (!Stream || ZSTD_isError(ZSTD_initDStream(Stream)))
			{
				Error = TEXT("Cannot initialize Zstd decoder");
				return false;
			}
			while (Remaining)
			{
				int32 Size;
				if (!ReadInput(Size))
				{
					return false;
				}
				ZSTD_inBuffer In{Input.GetData(), size_t(Size), 0};
				size_t Produced;
				do
				{
					if (Cancelled())
					{
						return false;
					}
					ZSTD_outBuffer Out{Output.GetData(), size_t(Output.Num()), 0};
					const size_t Status = ZSTD_decompressStream(Stream, &Out, &In);
					if (ZSTD_isError(Status))
					{
						Error = FString(TEXT("Invalid Zstd data: ")) + UTF8_TO_TCHAR(ZSTD_getErrorName(Status));
						return false;
					}
					Produced = Out.pos;
					if (!WriteDecoded(int32(Produced)))
					{
						return false;
					}
					bFinished = Status == 0;
				} while (In.pos < In.size || (!bFinished && Produced == size_t(Output.Num())));
			}
		}
		if (!bFinished || Written != Entry.UncompressedSize)
		{
			Error = TEXT("Truncated PAK stream or decompressed size mismatch");
			return false;
		}
		return true;
	}

	bool ReadEntry(const FString& PakPath, const FREPakEntry& Entry, TArray<uint8>& OutBytes, FString& Error)
	{
		OutBytes.Reset();
		if (Entry.UncompressedSize > MAX_int32)
		{
			Error = TEXT("Resource exceeds the in-memory TArray capacity; use PAK extraction to stream it to disk");
			return false;
		}
		TArray<uint8> Decoded;
		if (!DecodeEntry(PakPath,
		        Entry,
		        [&](const uint8* Data, int32 Size)
		{
			Decoded.Append(Data, Size);
			return true;
		},
		        Error))
		{
			return false;
		}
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
	Issues.Reset();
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
		if (!ChunkMode && !Entry.Compression && !Entry.Encryption)
		{
			// Wilds sub-package TEX records can retain an unrelated decompressed-size
			// value. Ekey/NSACloud copy compressedSize bytes for raw storage. Normalize
			// the delivered size here so preview, memory limits and progress agree.
			Entry.UncompressedSize = Entry.CompressedSize;
		}
		if (ChunkMode)
		{
			if (ChunkMode != 1 || !ChunkTable || Entry.Compression != 0 || Entry.Encryption != 0)
			{
				Entry.ReadError = TEXT("Unsupported PAK chunk attributes");
			}
			else
			{
				const uint64 Needed = Entry.UncompressedSize / ChunkTable->BlockSize + (Entry.UncompressedSize % ChunkTable->BlockSize != 0);
				if (Entry.Offset > uint64(ChunkTable->Chunks.Num()) || Needed > uint64(ChunkTable->Chunks.Num()) - Entry.Offset)
				{
					Entry.ReadError = TEXT("PAK resource exceeds chunk table");
				}
				else
				{
					uint64 CompressedTotal = 0;
					for (uint64 C = 0; C < Needed; ++C)
					{
						const FREPakChunk& Chunk = ChunkTable->Chunks[int32(Entry.Offset + C)];
						if (!Chunk.CompressedSize || Chunk.Offset < DataStart || Chunk.Offset > uint64(File->Size()) || Chunk.CompressedSize > uint64(File->Size()) - Chunk.Offset)
						{
							Entry.ReadError = TEXT("PAK resource references an out-of-bounds chunk");
							break;
						}
						CompressedTotal += Chunk.CompressedSize;
					}
					if (Entry.ReadError.IsEmpty() && CompressedTotal != Entry.CompressedSize)
					{
						Entry.ReadError = TEXT("PAK resource chunk sizes do not match directory");
					}
				}
				Entry.ChunkTable = ChunkTable;
			}
		}
		else if (Entry.Offset < DataStart || Entry.Offset > uint64(File->Size()) || Entry.CompressedSize > uint64(File->Size()) - Entry.Offset)
		{
			Entry.ReadError = TEXT("PAK resource range is outside the archive");
		}
		if (!Lower)
		{
			// Fluffy Manager invalidates individual hashes. Other entries remain usable.
			Issues.Add({FString::Printf(TEXT("entry %u"), I), Path, TEXT("Invalidated PAK path hash (possibly modified by a mod manager)")});
			continue;
		}
		if (!Entry.ReadError.IsEmpty())
		{
			Issues.Add({FString::Printf(TEXT("hash %016llx"), Entry.Hash), Path, Entry.ReadError});
		}
		// Later directory records have the same override behavior as later archives.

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
	Issues.Reset();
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
		FString ArchiveError;
		if (!Archive.Open(Path, ArchiveError))
		{
			Issues.Add({FString(), Path, MoveTemp(ArchiveError)});
			continue;
		}
		Issues.Append(Archive.GetIssues());
		const int32 Index = Archives.Num();
		for (const auto& Pair : Archive.GetEntries())
		{
			Owners.Add(Pair.Key, Index);
		}
		Archives.Add(MoveTemp(Archive));
	}
	if (Archives.IsEmpty())
	{
		Error = Issues.IsEmpty() ? TEXT("No PAK archives selected") : TEXT("No readable PAK archives. ") + Issues[0].Message;
		return false;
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
	Plan.Issues = Issues;
	TSet<FString> Seen;
	for (const FString& Path : ResourcePaths)
	{
		FString Normalized;
		if (!FREPakArchive::ValidateResourcePath(Path, Normalized, Error))
		{
			Plan.Issues.Add({Path, FString(), Error});
			continue;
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
	State.FailedFiles = 0;
	State.MissingFiles = Plan.MissingPaths.Num();
	State.CompletedBytes = 0;
	State.Issues = Plan.Issues;
	for (const FString& Missing : Plan.MissingPaths)
	{
		State.Issues.Add({Missing, FString(), TEXT("Resource is absent from selected PAKs")});
	}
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
		FString ItemError;
		auto ExtractItem = [&]()
		{
			FString Normalized;
			if (!FREPakArchive::ValidateResourcePath(Item.ResourcePath, Normalized, ItemError))
			{
				return false;
			}
			const FString Destination = Root / Normalized;
			if (!CheckOutputAncestors(Destination, ItemError))
			{
				return false;
			}
			if (!bReplaceExisting && Files.FileExists(*Destination))
			{
				State.SkippedFiles.fetch_add(1);
				return true;
			}
			if (!Files.MakeDirectory(*FPaths::GetPath(Destination), true))
			{
				ItemError = TEXT("Cannot create extraction directory: ") + FPaths::GetPath(Destination);
				return false;
			}
			const FString Temporary = Destination + TEXT(".re2ue-") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
			ON_SCOPE_EXIT
			{
				Files.Delete(*Temporary);
			};
			TUniquePtr<IFileHandle> Output(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Temporary));
			if (!Output)
			{
				ItemError = TEXT("Cannot create extraction temporary file: ") + Destination;
				return false;
			}
			if (!DecodeEntry(Item.PakPath,
			        Item.Entry,
			        [&](const uint8* Data, int32 Size)
			{
				if (Size && !Output->Write(Data, Size))
				{
					ItemError = TEXT("Cannot write extracted resource: ") + Destination;
					return false;
				}
				return true;
			},
			        ItemError,
			        &State))
			{
				return false;
			}
			if (!Output->Flush())
			{
				ItemError = TEXT("Cannot flush extracted resource: ") + Destination;
				return false;
			}
			Output.Reset();
			if (State.bCancel.load())
			{
				return false;
			}
			// Keep the existing destination intact when replacement fails.
			if (!MoveFileExW(*Temporary, *Destination, bReplaceExisting ? MOVEFILE_REPLACE_EXISTING : 0))
			{
				ItemError = FString::Printf(TEXT("Cannot install extracted resource (Windows error %lu): %s"), GetLastError(), *Destination);
				return false;
			}
			State.CompletedFiles.fetch_add(1);
			State.CompletedBytes.fetch_add(Item.Entry.UncompressedSize);
			return true;
		};
		if (!ExtractItem())
		{
			if (State.bCancel.load())
			{
				Error = TEXT("PAK extraction cancelled");
				return false;
			}
			State.Issues.Add({Item.ResourcePath, Item.PakPath, MoveTemp(ItemError)});
			State.FailedFiles.fetch_add(1);
		}
	}
	return true;
}
