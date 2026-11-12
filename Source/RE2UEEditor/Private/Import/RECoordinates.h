#pragma once
#include "CoreMinimal.h"

namespace RE2UE
{
	// DD2 +Y up, +Z forward; imported UE +Z up, +Y forward. Metres -> centimetres.
	inline FVector3f ConvertDirectionToUE(const FVector3f& V)
	{
		return FVector3f(-V.X, V.Z, V.Y);
	}
	inline FVector3f ConvertPositionToUE(const FVector3f& V)
	{
		return ConvertDirectionToUE(V) * 100.f;
	}

	inline FTransform ConvertBoneTransformToUE(const FMatrix44f& Local)
	{
		// Row-vector basis: source X -> -X, Y -> Z, Z -> Y. Determinant stays +1.
		const FMatrix C(FPlane(-1, 0, 0, 0), FPlane(0, 0, 1, 0), FPlane(0, 1, 0, 0), FPlane(0, 0, 0, 1));
		FMatrix Converted = C.GetTransposed() * FMatrix(Local) * C;
		Converted.SetOrigin(Converted.GetOrigin() * 100.);
		return FTransform(Converted);
	}
} // namespace RE2UE
