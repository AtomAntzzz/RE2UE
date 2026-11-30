#include "Formats/REGroomPhysics.h"
#include "Formats/REBinaryReader.h"

bool RE2UE::ReadGroomPhysicsPreset(TConstArrayView<uint8> Bytes, const FString& Source, FREGroomPhysics& Physics, FString& Error)
{
	FREBinaryReader R(Bytes, Source, Error);
	if (!Source.EndsWith(TEXT(".gpus.13"), ESearchCase::IgnoreCase) || !R.Range(0, 264, 1, TEXT("GPUS header")) || R.Read<uint32>(0, TEXT("magic")) != 0x52545347)
	{
		return R.Fail(TEXT("physics preset"), 0, TEXT("expected GSTR v13"));
	}
	for (uint32 Curve : {0x20u, 0x50u, 0xb8u})
	{
		const uint16 Count = R.Read<uint16>(Curve, TEXT("key count"));
		const uint64 Offset = R.Read<uint64>(Curve + 32, TEXT("key offset"));
		if (Count && (Offset < 264 || Offset % 8 || !R.Range(Offset, Count, 16, TEXT("physics curve keys"))))
		{
			return R.Fail(TEXT("physics curve keys"), Offset, TEXT("invalid key array"));
		}
	}
	const uint64 Samples = R.Read<uint64>(0xe0, TEXT("friction samples offset"));
	if (Samples < 264 || Samples % 8 || !R.Range(Samples, 32, 4, TEXT("friction samples")))
	{
		return R.Fail(TEXT("friction samples"), Samples, TEXT("invalid friction sample array"));
	}
	const auto Scalar = [&R](uint32 At)
	{
		const float V = R.Read<float>(At, TEXT("preset scalar"));
		if (!FMath::IsFinite(V) || V < 0)
		{
			R.Fail(TEXT("preset scalar"), At, TEXT("expected finite nonnegative value"));
		}
		return V;
	};
	Physics.Radius = Scalar(4);
	Physics.Density = Scalar(8);
	Physics.Stretch = Scalar(12);
	Physics.Bend = Scalar(16);
	Physics.StaticFriction = Scalar(0x48);
	Physics.KineticFriction = Scalar(0x4c);
	Physics.LinearDamping = Scalar(0xa4);
	Physics.AngularDamping = Scalar(0xa8);
	return R.Ok();
}
