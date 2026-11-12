#pragma once
#include "REValidation.h"

namespace RE2UE
{
	// Describe supported DD2 surface inputs. Discrete scalar selections are
	// intermediate values; the import route converts them to static parameters.
	void DescribeSurface(FREPreparedMaterial& Material, int32 UVChannels);
} // namespace RE2UE
