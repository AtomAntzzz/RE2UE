#pragma once
#include "REValidation.h"

namespace RE2UE
{
	bool IsWildsItemSurface(const FREMaterial& Material);
	// Describe supported DD2 surface inputs. Discrete scalar selections are
	// intermediate values; the import route converts them to static parameters.
	void DescribeSurface(FREPreparedMaterial& Material, int32 UVChannels);
	void FinalizeMaterialInputs(FREPreparedMaterial& Material, FREItemResult& Result);
} // namespace RE2UE
