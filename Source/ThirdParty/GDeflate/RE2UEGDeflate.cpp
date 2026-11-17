#include "GDeflate.h"
#include <cstddef>
#include <cstdint>

// Retain the existing ABI used by RE2UE's dynamically loaded Win64 decoder.
extern "C" __declspec(dllexport) std::uint32_t pragmata_gdeflate_abi_version()
{
    return 1;
}

extern "C" __declspec(dllexport) int pragmata_gdeflate_decompress(
    std::uint8_t* output, std::size_t outputSize,
    const std::uint8_t* input, std::size_t inputSize)
{
    try
    {
        return GDeflate::Decompress(output, outputSize, input, inputSize, 1) ? 1 : 0;
    }
    catch (...)
    {
        // Exceptions cannot cross the C ABI. Zero is the caller's decode error.
        return 0;
    }
}
