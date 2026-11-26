#pragma once

#include "Containers/StringConv.h"
#include "Containers/UnrealString.h"

namespace RE2UE
{
	// RE uses MurmurHash3 x86-32 over little-endian UTF-16, with seed 0xffffffff.
	inline uint32 HashUTF16(const FString& Text)
	{
		const FTCHARToUTF16 UTF16(*Text);
		const UTF16CHAR* Units = UTF16.Get();
		const int32 NumUnits = UTF16.Length();
		const auto Mix = [](uint32 Word)
		{
			Word *= 0xcc9e2d51;
			Word = (Word << 15) | (Word >> 17);
			return Word * 0x1b873593;
		};

		uint32 Hash = 0xffffffff;
		int32 Index = 0;
		for (; Index + 1 < NumUnits; Index += 2)
		{
			Hash ^= Mix(uint32(Units[Index]) | (uint32(Units[Index + 1]) << 16));
			Hash = (Hash << 13) | (Hash >> 19);
			Hash = Hash * 5 + 0xe6546b64;
		}
		if (Index < NumUnits)
		{
			Hash ^= Mix(uint32(Units[Index]));
		}

		Hash ^= uint32(NumUnits) * 2;
		Hash ^= Hash >> 16;
		Hash *= 0x85ebca6b;
		Hash ^= Hash >> 13;
		Hash *= 0xc2b2ae35;
		return Hash ^ (Hash >> 16);
	}
}
