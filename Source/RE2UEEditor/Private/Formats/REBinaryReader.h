#pragma once
#include "CoreMinimal.h"
#include "Math/Float16.h"

// Little-endian DD2 inputs. A failed read records the first boundary error;
// each parser must return that error before publishing its parsed result.
class FREBinaryReader
{
    TConstArrayView<uint8> Bytes;
    FString Source;
    FString& Error;
public:
    FREBinaryReader(TConstArrayView<uint8> InBytes, const FString& InSource, FString& InError)
        : Bytes(InBytes), Source(InSource), Error(InError) { Error.Reset(); }
    bool Ok() const { return Error.IsEmpty(); }
    bool Fail(const TCHAR* Field, uint64 Offset, const TCHAR* Reason)
    {
        if (Ok()) Error = FString::Printf(TEXT("%s: %s at offset 0x%llx: %s"), *Source, Field, Offset, Reason);
        return false;
    }
    bool Range(uint64 Offset, uint64 Count, uint64 Stride, const TCHAR* Field)
    {
        if (!Ok()) return false;
        if (Offset > uint64(Bytes.Num()) || (Stride && Count > (uint64(Bytes.Num()) - Offset) / Stride))
            return Fail(Field, Offset, TEXT("out of bounds"));
        return true;
    }
    template<typename T> T Read(uint64 Offset, const TCHAR* Field)
    {
        T Value{};
        if (Range(Offset, 1, sizeof(T), Field)) FMemory::Memcpy(&Value, Bytes.GetData() + Offset, sizeof(T));
        return Value;
    }
    float Half(uint64 Offset, const TCHAR* Field) { FFloat16 Value; Value.Encoded = Read<uint16>(Offset, Field); return Value.GetFloat(); }
    FString String(uint64 Offset, bool bUTF16, const TCHAR* Field)
    {
        FString Out;
        if (bUTF16 && Offset % 2) { Fail(Field, Offset, TEXT("unaligned UTF16")); return Out; }
        for (uint64 P = Offset; Ok(); P += bUTF16 ? 2 : 1)
        {
            uint16 C = bUTF16 ? Read<uint16>(P, Field) : Read<uint8>(P, Field);
            if (!C) return Out;
            Out.AppendChar(TCHAR(C));
        }
        return Out;
    }
    TConstArrayView<uint8> View(uint64 Offset, uint64 Size, const TCHAR* Field)
    {
        return Range(Offset, Size, 1, Field) ? Bytes.Slice(int32(Offset), int32(Size)) : TConstArrayView<uint8>();
    }
};
