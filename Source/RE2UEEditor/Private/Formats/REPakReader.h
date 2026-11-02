#pragma once

#include "CoreMinimal.h"
#include <atomic>

struct FREPakChunk
{
	uint64 Offset = 0;
	uint32 CompressedSize = 0;
};

struct FREPakChunkTable
{
	uint32 BlockSize = 0;
	TArray<FREPakChunk> Chunks;
};

struct FREPakIssue
{
	FString ResourcePath;
	FString PakPath;
	FString Message;
};

struct FREPakEntry
{
	uint64 Hash = 0;
	uint64 Offset = 0;
	uint64 CompressedSize = 0;
	uint64 UncompressedSize = 0;
	uint8 Compression = 0;
	uint8 Encryption = 0;
	FString ReadError;
	// When present, Offset is a chunk index. The immutable table is shared by the archive and extraction plans.
	TSharedPtr<const FREPakChunkTable, ESPMode::ThreadSafe> ChunkTable;
};

// One worker owns the result/error; the UI may read progress and request cancellation.
struct FREPakWorkState
{
	std::atomic<bool> bCancel{false};
	std::atomic<int32> CompletedFiles{0};
	std::atomic<int32> SkippedFiles{0};
	std::atomic<int32> FailedFiles{0};
	std::atomic<int32> MissingFiles{0};
	// Worker-owned; read only after completion. Atomic counters are safe for live progress.
	TArray<FREPakIssue> Issues;
	std::atomic<uint64> CompletedBytes{0};
};

struct FREPakExtractItem
{
	FString ResourcePath;
	FString PakPath;
	FREPakEntry Entry;
};

struct FREPakExtractPlan
{
	TArray<FREPakExtractItem> Items;
	TArray<FString> MissingPaths;
	TArray<FREPakIssue> Issues;
	uint64 TotalBytes = 0;
};

class FREPakArchive
{
public:
	bool Open(const FString& Path, FString& Error);
	const FREPakEntry* Find(const FString& ResourcePath) const;
	bool Read(const FString& ResourcePath, TArray<uint8>& OutBytes, FString& Error) const;
	const TMap<uint64, FREPakEntry>& GetEntries() const
	{
		return Entries;
	}
	const FString& GetPath() const
	{
		return PakPath;
	}
	const TArray<FREPakIssue>& GetIssues() const
	{
		return Issues;
	}
	static uint64 HashPath(const FString& ResourcePath);
	static bool ValidateResourcePath(const FString& ResourcePath, FString& Normalized, FString& Error);

private:
	FString PakPath;
	TMap<uint64, FREPakEntry> Entries;
	TArray<FREPakIssue> Issues;
};

// Paths are resolved in increasing priority: the last archive containing a hash wins.
class FREPakSet
{
public:
	static bool ScanDirectory(const FString& GameDirectory, TArray<FString>& OutPaths, FString& Error);
	bool Open(const TArray<FString>& PakPaths, FString& Error, FREPakWorkState* State = nullptr);
	const FREPakEntry* Find(const FString& ResourcePath, FString* OutPakPath = nullptr) const;
	bool Read(const FString& ResourcePath, TArray<uint8>& OutBytes, FString& Error) const;
	bool MakePlan(const TArray<FString>& ResourcePaths, FREPakExtractPlan& OutPlan, FString& Error) const;
	// True means the batch completed. Check State counters/Issues for individual failures.
	static bool Extract(const FREPakExtractPlan& Plan, const FString& OutputRoot, FREPakWorkState& State, FString& Error, bool bReplaceExisting = false);
	const TArray<FREPakIssue>& GetIssues() const
	{
		return Issues;
	}
	int32 GetArchiveCount() const
	{
		return Archives.Num();
	}

private:
	TArray<FREPakArchive> Archives;
	TArray<FREPakIssue> Issues;
	TMap<uint64, int32> Owners;
};
