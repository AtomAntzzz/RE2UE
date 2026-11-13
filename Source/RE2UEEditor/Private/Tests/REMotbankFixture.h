#pragma once
#include "CoreMinimal.h"

namespace REMotbankTest
{
	template <typename T> void Put(TArray<uint8>& Bytes, int32 Offset, T Value)
	{
		FMemory::Memcpy(Bytes.GetData() + Offset, &Value, sizeof(T));
	}

	inline TArray<uint8> Bank(const TArray<FString>& Paths)
	{
		TArray<uint8> Bytes;
		Bytes.AddZeroed(48 + Paths.Num() * 24);
		Put<uint32>(Bytes, 0, 4);
		Put<uint32>(Bytes, 4, 0x6b6e626d);
		Put<uint64>(Bytes, 16, 48);
		Put<uint32>(Bytes, 40, Paths.Num());
		for (int32 I = 0; I < Paths.Num(); ++I)
		{
			Put<uint64>(Bytes, 48 + I * 24, Bytes.Num());
			Put<uint64>(Bytes, 56 + I * 24, 6000 + I);
			Put<uint64>(Bytes, 64 + I * 24, I);
			for (TCHAR C : Paths[I])
			{
				const uint16 Value = uint16(C);
				Bytes.Append(reinterpret_cast<const uint8*>(&Value), 2);
			}
			Bytes.AddZeroed(2);
		}
		return Bytes;
	}
} // namespace REMotbankTest
