#pragma once
#include "CoreMinimal.h"

namespace RE2UE
{
	// RE +Y up, +Z forward; imported UE +Z up, +Y forward. Metres -> centimetres.
	template <typename T>
	inline UE::Math::TVector<T> ConvertDirectionToUE(const UE::Math::TVector<T>& V)
	{
		return {V.X, V.Z, V.Y};
	}
	template <typename T>
	inline UE::Math::TVector<T> ConvertPositionToUE(const UE::Math::TVector<T>& V)
	{
		return ConvertDirectionToUE(V) * T(100);
	}

	inline FQuat4f ConvertRotationToUE(const FQuat4f& Q)
	{
		// The quaternion vector is an axial vector, so the reflected basis adds a minus sign.
		return FQuat4f(-Q.X, -Q.Z, -Q.Y, Q.W);
	}

	inline FTransform ConvertBoneTransformToUE(const FMatrix44f& Local)
	{
		// Row-vector basis: source X -> X, Y -> Z, Z -> Y.
		const FMatrix C(FPlane(1, 0, 0, 0), FPlane(0, 0, 1, 0), FPlane(0, 1, 0, 0), FPlane(0, 0, 0, 1));
		FMatrix Converted = C.GetTransposed() * FMatrix(Local) * C;
		Converted.SetOrigin(Converted.GetOrigin() * 100.);
		return FTransform(Converted);
	}
} // namespace RE2UE
