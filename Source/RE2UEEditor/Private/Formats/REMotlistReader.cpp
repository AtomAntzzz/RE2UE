#include "REMotlistReader.h"
#include "REBinaryReader.h"
#include "REMotionTreeReader.h"
#include "REPakReader.h"
#include "Dom/JsonObject.h"
#include "Misc/Crc.h"
#include "Misc/Base64.h"

namespace
{
	// Source bone names are case sensitive. Onimusha contains distinct sodeD_CH/soded_ch
	// joints; preserve both here and let the target Skeleton check report UE name collisions.
	struct FSourceBoneNameKeyFuncs : TDefaultMapHashableKeyFuncs<FString, int32, false>
	{
		static bool Matches(KeyInitType A, KeyInitType B)
		{
			return A.Equals(B, ESearchCase::CaseSensitive);
		}
		static uint32 GetKeyHash(KeyInitType Key)
		{
			return FCrc::StrCrc32(*Key);
		}
	};

	bool Finite(const FVector3f& V)
	{
		return FMath::IsFinite(V.X) && FMath::IsFinite(V.Y) && FMath::IsFinite(V.Z);
	}

	uint64 Packed(FREBinaryReader& R, uint64 At, int32 Width, bool bBigEndian)
	{
		uint64 Value = 0;
		for (int32 I = 0; I < Width; ++I)
		{
			const uint64 Byte = R.Read<uint8>(At + I, TEXT("key value"));
			Value |= Byte << (8 * (bBigEndian ? Width - 1 - I : I));
		}
		return Value;
	}

	// Formats are selected from observed MOT613/932/973/983/993 descriptors, independently
	// decoded from their byte layout. Unsupported formats reject their action.
	bool ReadChannel(FREBinaryReader& R, uint64 Descriptor, bool bMot65, int32 Kind, float EndFrame, FREMotionTrack& Track)
	{
		if (!R.Range(Descriptor, bMot65 ? 40 : 20, 1, TEXT("track descriptor")))
		{
			return false;
		}
		const uint32 Flags = R.Read<uint32>(Descriptor, TEXT("track flags"));
		const uint32 Count = R.Read<uint32>(Descriptor + 4, TEXT("key count"));
		const uint64 Times = bMot65 ? R.Read<uint64>(Descriptor + 16, TEXT("Times")) : R.Read<uint32>(Descriptor + 8, TEXT("key times"));
		const uint64 Values = bMot65 ? R.Read<uint64>(Descriptor + 24, TEXT("Values")) : R.Read<uint32>(Descriptor + 12, TEXT("key values"));
		const uint64 Unpack = bMot65 ? R.Read<uint64>(Descriptor + 32, TEXT("Unpack")) : R.Read<uint32>(Descriptor + 16, TEXT("unpack coefficients"));
		uint32 Codec = Flags & 0xff000;
		if (bMot65)
		{
			// MOT65 assigns different IDs to the same bit layouts as newer MOTs.
			if (Codec >= 0x31000 && Codec <= 0x34000) Codec += 0x10000;
			else if (Kind == 1 && Codec == 0xb0000) Codec = 0xc0000;
			else if (Kind == 1 && Codec == 0x30000) Codec = 0x40000;
			else if (Kind == 1 && Codec == 0x70000) Codec = 0x80000;
			else if (!(Kind != 1 && Codec == 0) && !(Kind == 2 && Codec == 0x24000) && !(Codec >= 0x21000 && Codec <= 0x23000))
				return R.Fail(TEXT("value codec"), Descriptor, TEXT("unsupported MOT65 channel encoding"));
		}
		const uint32 TimeClass = Flags >> 20;
		const bool bRotation = Kind == 1;
		if ((Flags & 0xfff) != uint32(bRotation ? 0x112 : 0xf2) || (TimeClass != 2 && TimeClass != 4 && TimeClass != 5))
		{
			return R.Fail(TEXT("track flags"), Descriptor, *FString::Printf(TEXT("unsupported flags 0x%x"), Flags));
		}
		// Quantization can produce repeated frame indices (Onimusha: 4543 keys over 3769 frames).
		if (!Count || (!Times && Count != 1))
		{
			return R.Fail(TEXT("key count"), Descriptor, TEXT("invalid count or missing time indices"));
		}
		int32 Width = 0, Coefficients = 0;
		if (bRotation)
		{
			switch (Codec)
			{
			case 0xc0000:
				Width = 12;
				break;
			case 0x21000:
			case 0x22000:
			case 0x23000:
				Width = 2;
				Coefficients = 2;
				break;
			case 0x31000:
			case 0x32000:
			case 0x33000:
				Width = 3;
				Coefficients = 2;
				break;
			case 0x41000:
			case 0x42000:
			case 0x43000:
				Width = 4;
				break;
			case 0x20000:
				Width = 2;
				Coefficients = 7;
				break;
			case 0x30000:
				Width = 3;
				Coefficients = 7;
				break;
			case 0x40000:
				Width = 4;
				Coefficients = 7;
				break;
			case 0x50000:
				Width = 5;
				Coefficients = 7;
				break;
			case 0x60000:
				Width = 6;
				Coefficients = 7;
				break;
			case 0x70000:
				Width = 7;
				Coefficients = 7;
				break;
			case 0x80000:
				Width = 8;
				Coefficients = 7;
				break;
			}
		}
		else
		{
			switch (Codec)
			{
			case 0:
				Width = 12;
				break;
			case 0x24000:
				Width = 2;
				Coefficients = 2;
				break;
			case 0x44000:
				Width = 4;
				break;
			case 0x21000:
			case 0x22000:
			case 0x23000:
				Width = 2;
				Coefficients = 4;
				break;
			case 0x31000:
			case 0x32000:
			case 0x33000:
				Width = 3;
				Coefficients = 4;
				break;
			case 0x41000:
			case 0x42000:
			case 0x43000:
				Width = 4;
				Coefficients = 3;
				break;
			case 0x25000:
			case 0x26000:
			case 0x27000:
				Width = 2;
				Coefficients = 5;
				break;
			case 0x35000:
			case 0x36000:
			case 0x37000:
				Width = 3;
				Coefficients = 5;
				break;
			case 0x45000:
			case 0x46000:
			case 0x47000:
				Width = 4;
				Coefficients = 5;
				break;
			case 0x55000:
			case 0x56000:
			case 0x57000:
				Width = 5;
				Coefficients = 5;
				break;
			case 0x65000:
			case 0x66000:
			case 0x67000:
				Width = 6;
				Coefficients = 5;
				break;
			case 0x76000:
			case 0x77000:
				Width = 7;
				Coefficients = 5;
				break;
			case 0x85000:
			case 0x86000:
			case 0x87000:
				Width = 8;
				Coefficients = 3;
				break;
			case 0x20000:
				Width = 2;
				Coefficients = 6;
				break;
			case 0x30000:
				Width = 3;
				Coefficients = 6;
				break;
			case 0x40000:
				Width = 4;
				Coefficients = 6;
				break;
			case 0x50000:
				Width = 5;
				Coefficients = 6;
				break;
			case 0x60000:
				Width = 6;
				Coefficients = 6;
				break;
			case 0x70000:
				Width = 7;
				Coefficients = 6;
				break;
			case 0x80000:
				Width = 8;
				Coefficients = 6;
				break;
			}
		}
		if (!Width)
		{
			return R.Fail(TEXT("value codec"), Descriptor, *FString::Printf(TEXT("unsupported %s codec 0x%x"), bRotation ? TEXT("rotation") : Kind == 0 ? TEXT("translation") : TEXT("scale"), Codec));
		}
		const int32 TimeWidth = TimeClass == 2 ? 1 : TimeClass == 4 ? 2 : 4;
		if (!Values)
		{
			return R.Fail(TEXT("key values"), Descriptor + 12, TEXT("missing value payload"));
		}
		if (!R.Range(Values, Count, Width, TEXT("key values")) || (Times && !R.Range(Times, Count, TimeWidth, TEXT("key times"))))
		{
			return false;
		}
		float U[7] = {};
		if (Coefficients)
		{
			if (!Unpack || !R.Range(Unpack, Coefficients, 4, TEXT("unpack coefficients")))
			{
				return R.Fail(TEXT("unpack coefficients"), Unpack, TEXT("missing or truncated coefficients"));
			}
			for (int32 I = 0; I < Coefficients; ++I)
			{
				U[I] = R.Read<float>(Unpack + I * 4, TEXT("unpack coefficient"));
				if (!FMath::IsFinite(U[I]))
				{
					return R.Fail(TEXT("unpack coefficient"), Unpack + I * 4, TEXT("non-finite value"));
				}
			}
		}
		uint32 Previous = 0;
		for (uint32 I = 0; I < Count; ++I)
		{
			const uint32 Frame = Times ? uint32(Packed(R, uint64(Times) + uint64(I) * TimeWidth, TimeWidth, false)) : 0;
			if (Frame < Previous || Frame > FMath::CeilToDouble(EndFrame) + 1)
			{
				return R.Fail(TEXT("key time"), Times, TEXT("descending or beyond final interpolation key"));
			}
			Previous = Frame;
			const uint64 At = uint64(Values) + uint64(I) * Width;
			FVector3f V = FVector3f::ZeroVector;
			const uint32 AxisCode = (Codec >> 12) & 0xf;
			if (Codec == 0 || Codec == 0xc0000)
			{
				V = FVector3f(R.Read<float>(At, TEXT("X")), R.Read<float>(At + 4, TEXT("Y")), R.Read<float>(At + 8, TEXT("Z")));
			}
			else if (AxisCode >= 1 && AxisCode <= 3 && (Width == 2 || Width == 3 || Width == 4))
			{
				const int32 Axis = AxisCode - 1;
				if (Width == 4)
				{
					if (!bRotation)
					{
						V = FVector3f(U[0], U[1], U[2]);
					}
					V[Axis] = R.Read<float>(At, TEXT("axis value"));
				}
				else
				{
					if (!bRotation)
					{
						V = FVector3f(U[1], U[2], U[3]);
					}
					V[Axis] = U[0] * (double(Packed(R, At, Width, Width == 3)) / (Width == 2 ? 65535.0 : 16777215.0)) + U[bRotation ? 1 : Axis + 1];
				}
			}
			else if (Codec == 0x24000 || Codec == 0x44000)
			{
				const float Value = Codec == 0x44000 ? R.Read<float>(At, TEXT("uniform value")) : U[0] * (R.Read<uint16>(At, TEXT("uniform value")) / 65535.f) + U[1];
				V = FVector3f(Value, Value, Value);
			}
			else if (AxisCode >= 5 && AxisCode <= 7)
			{
				if (Width == 8)
				{
					const float A = R.Read<float>(At, TEXT("pair value")), B = R.Read<float>(At + 4, TEXT("pair value"));
					V = Codec == 0x85000 ? FVector3f(A, B, U[2]) : Codec == 0x86000 ? FVector3f(U[0], A, B) : FVector3f(B, U[1], A);
				}
				else
				{
					const int32 Bits = Width * 4;
					const uint64 Raw = Packed(R, At, Width, Width != 2 && Width != 4);
					const uint64 Mask = (uint64(1) << Bits) - 1;
					const float A = U[0] * (double(Raw & Mask) / double(Mask));
					const float B = U[1] * (double((Raw >> Bits) & Mask) / double(Mask));
					if (Codec == 0x35000 || Codec == 0x56000 || Codec == 0x66000 || Codec == 0x76000 || Codec == 0x27000 || Codec == 0x47000)
					{
						V = FVector3f(U[2], A + U[3], B + U[4]);
					}
					else if (Codec == 0x26000 || Codec == 0x36000 || Codec == 0x46000)
					{
						V = FVector3f(A + U[2], U[3], B + U[4]);
					}
					else if (Codec == 0x57000 || Codec == 0x67000 || Codec == 0x77000)
					{
						V = FVector3f(B + U[2], U[3], A + U[4]);
					}
					else
					{
						V = FVector3f(A + U[2], B + U[3], U[4]);
					}
				}
			}
			else
			{
				const int32 Bits = Width == 2 ? 5 : Width == 3 ? 8 : Width == 4 ? 10 : Width == 5 ? 13 : Width == 6 ? 16 : Width == 7 ? 18 : 21;
				const uint64 Raw = Packed(R, At, Width, Width >= 5 && Width <= 7);
				const uint64 Mask = (uint64(1) << Bits) - 1;
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					V[Axis] = U[Axis] * (double((Raw >> (Axis * Bits)) & Mask) / double(Mask)) + U[Axis + (bRotation ? 4 : 3)];
				}
			}
			if (!R.Ok() || !Finite(V))
			{
				return R.Fail(TEXT("key value"), At, TEXT("invalid or non-finite value"));
			}
			if (bRotation)
			{
				const float Squared = V.SizeSquared();
				if (!FMath::IsFinite(Squared))
				{
					return R.Fail(TEXT("rotation"), At, TEXT("non-finite quaternion norm"));
				}
				// DD2's quantized XYZ can lie outside the unit sphere (observed up
				// to 1.06106 squared at 5 bits). Reconstruct W then normalize; a
				// fixed epsilon incorrectly rejects legitimate quantized rotations.
				FQuat4f Q(V.X, V.Y, V.Z, FMath::Sqrt(FMath::Max(0.f, 1.f - Squared)));
				Q.Normalize();
				Track.Rotations.Add({float(Frame), Q});
			}
			else if (Kind == 0)
			{
				Track.Translations.Add({float(Frame), V});
			}
			else
			{
				Track.Scales.Add({float(Frame), V});
			}
		}
		return R.Ok();
	}

	bool ReadBones(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FREMotionBone>& Bones, bool& bIndexedBranches, FString& Error)
	{
		FREBinaryReader R(Bytes, Source, Error);
		const uint32 Version = R.Read<uint32>(0, TEXT("version"));
		const bool bMot65 = Version == 65;
		if (!R.Range(0, bMot65 ? 0x74 : 0x7a, 1, TEXT("MOT header")))
		{
			return false;
		}
		const uint64 Descriptor = R.Read<uint64>(0x10, TEXT("bone descriptor"));
		if (!Descriptor || Descriptor == uint64(Bytes.Num()))
		{
			return true;
		}
		if (!R.Range(Descriptor, 16, 1, TEXT("bone descriptor")))
		{
			return false;
		}
		const uint64 Table = R.Read<uint64>(Descriptor, TEXT("bone table"));
		const uint64 Count = R.Read<uint64>(Descriptor + 8, TEXT("bone count"));
		if (Count != R.Read<uint16>(bMot65 ? 0x68 : 0x70, TEXT("declared bones")) || !R.Range(Table, Count, 80, TEXT("bone table")))
		{
			return R.Fail(TEXT("bone table"), Descriptor, TEXT("invalid count"));
		}
		TMap<uint32, int32> Hashes;
		TMap<FString, int32, FDefaultSetAllocator, FSourceBoneNameKeyFuncs> Names;
		TArray<int32> SourceToCanonical;
		for (uint64 I = 0; I < Count; ++I)
		{
			const uint64 At = Table + I * 80;
			FREMotionBone B;
			B.Name = R.String(R.Read<uint64>(At, TEXT("bone name")), true, TEXT("bone name"));
			const uint64 Parent = R.Read<uint64>(At + 8, TEXT("bone parent"));
			if (Parent && (Parent < Table || (Parent - Table) % 80 || (Parent - Table) / 80 >= I))
			{
				return R.Fail(TEXT("bone parent"), At + 8, TEXT("parent is not an earlier bone"));
			}
			B.ParentIndex = Parent ? SourceToCanonical[int32((Parent - Table) / 80)] : INDEX_NONE;
			B.Translation = FVector3f(R.Read<float>(At + 32, TEXT("bind X")), R.Read<float>(At + 36, TEXT("bind Y")), R.Read<float>(At + 40, TEXT("bind Z")));
			B.Rotation = FQuat4f(R.Read<float>(At + 48, TEXT("bind quaternion")),
			    R.Read<float>(At + 52, TEXT("bind quaternion")),
			    R.Read<float>(At + 56, TEXT("bind quaternion")),
			    R.Read<float>(At + 60, TEXT("bind quaternion")));
			B.Hash = R.Read<uint32>(At + 68, TEXT("bone hash"));
			if (!R.Ok())
			{
				return false;
			}
			// Some MOT65 facial rigs have zero row indices. Their group hashes still identify unique source bones.
			const uint32 Index = R.Read<uint32>(At + 64, TEXT("bone index"));
			if ((Index != I && !(bMot65 && Index == 0)) || B.Name.IsEmpty())
			{
				return R.Fail(TEXT("bone identity"), At, TEXT("invalid index or empty name"));
			}
			if (!Finite(B.Translation) || B.Rotation.ContainsNaN() || B.Rotation.SizeSquared() <= SMALL_NUMBER)
			{
				return R.Fail(TEXT("bind transform"), At, TEXT("invalid transform"));
			}
			B.Rotation.Normalize();
			const int32* ExistingHash = Hashes.Find(B.Hash);
			const int32* ExistingName = Names.Find(B.Name);
			if (ExistingHash || ExistingName)
			{
				if (!ExistingHash || !ExistingName || *ExistingHash != *ExistingName)
				{
					return R.Fail(TEXT("bone identity"), At, TEXT("conflicting name/hash"));
				}
				const int32 SameParent = Bones.IndexOfByPredicate([&](const FREMotionBone& Other)
				{ return Other.Hash == B.Hash && Other.ParentIndex == B.ParentIndex; });
				// MOT65 and MOT983 can animate two separately indexed rows on the same parent path.
				if (SameParent != INDEX_NONE && !bMot65 && Version != 983)
				{
					const FREMotionBone& Existing = Bones[SameParent];
					if (B.Translation != Existing.Translation || B.Rotation != Existing.Rotation)
					{
						return R.Fail(TEXT("bone identity"), At, TEXT("duplicate name/hash has different bind transform on the same branch"));
					}
					SourceToCanonical.Add(SameParent);
					continue;
				}
				bIndexedBranches = true;
			}
			Hashes.Add(B.Hash, Bones.Num());
			Names.Add(B.Name, Bones.Num());
			SourceToCanonical.Add(Bones.Num());
			Bones.Add(MoveTemp(B));
		}
		if (bIndexedBranches && Bones.Num() != Count)
		{
			return R.Fail(TEXT("bone identity"), Table, TEXT("indexed branches mixed with canonical bone aliases"));
		}
		return R.Ok();
	}

	bool ReadClip(TConstArrayView<uint8> Bytes, const FString& Source, const TArray<TArray<FREMotionBone>>& Skeletons, FREMotionClip& Clip, FString& Error)
	{
		FREBinaryReader R(Bytes, Source, Error);
		const uint32 Version = R.Read<uint32>(0, TEXT("version"));
		const bool bMot65 = Version == 65;
		const bool bWeightedGroups = Version == 613 || Version == 983;
		if (!R.Range(0, bMot65 ? 0x74 : 0x7a, 1, TEXT("MOT header")))
		{
			return false;
		}
		Clip.Name = R.String(R.Read<uint64>(bMot65 ? 0x50 : 0x58, TEXT("action name")), true, TEXT("action name"));
		Clip.EndFrame = R.Read<float>(bMot65 ? 0x58 : 0x60, TEXT("end frame"));
		Clip.FrameRate = R.Read<uint16>(bMot65 ? 0x6e : 0x78, TEXT("frame rate"));
		const uint16 BoneCount = R.Read<uint16>(bMot65 ? 0x68 : 0x70, TEXT("bone count"));
		Clip.SourceBoneCount = BoneCount;
		const uint16 GroupCount = R.Read<uint16>(bMot65 ? 0x6a : 0x72, TEXT("bone clip count"));
		const uint64 Groups = R.Read<uint64>(0x18, TEXT("bone clip table"));
		if (!R.Ok())
		{
			return false;
		}
		if ((!BoneCount && GroupCount) || !FMath::IsFinite(Clip.EndFrame) || Clip.EndFrame < 0 || double(Clip.EndFrame) > double(MAX_int32) - 1 || Clip.FrameRate <= 0)
		{
			return R.Fail(TEXT("MOT header"), 0x60, TEXT("invalid bone count or timing"));
		}
		uint64 JointMap = 0;
		if (bMot65)
		{
			const uint16 Mode = R.Read<uint16>(0x72, TEXT("MOT65 payload kind"));
			const uint64 Payload = R.Read<uint64>(0x38, TEXT("MOT65 payload"));
			if (Mode == 1)
			{
				if (GroupCount || !Payload || !R.Range(Payload, 66, 1, TEXT("deformation header")))
					return R.Fail(TEXT("deformation header"), Payload, TEXT("missing header or mixed skeletal curves"));
				const uint32 Rows = R.Read<uint32>(Payload + 48, TEXT("deformation joints"));
				const uint32 Frames = R.Read<uint32>(Payload + 52, TEXT("deformation frames"));
				const uint64 Hashes = R.Read<uint64>(Payload + 40, TEXT("deformation hashes"));
				if (!R.Range(Hashes, Rows, 4, TEXT("deformation hashes"))) return false;
				auto Data = MakeShared<FJsonObject>();
				Data->SetNumberField(TEXT("jointCount"), Rows);
				Data->SetNumberField(TEXT("frameCount"), Frames);
				Data->SetNumberField(TEXT("frameRate"), R.Read<uint32>(Payload + 56, TEXT("deformation frame rate")));
				Data->SetNumberField(TEXT("jointHashOffset"), Hashes);
				TArray<TSharedPtr<FJsonValue>> Streams;
				for (uint32 I = 0; I < 2; ++I)
				{
					const uint64 Values = R.Read<uint64>(Payload + I * 8, TEXT("deformation stream"));
					const uint64 Coeffs = R.Read<uint64>(Payload + 16 + I * 8, TEXT("deformation coefficients"));
					const uint8 PackedFlag = R.Read<uint8>(Payload + 64 + I, TEXT("quantization flag"));
					const uint32 Width = PackedFlag ? 6 : (I == 0 ? 12 : 16);
					if (PackedFlag > 1 || bool(PackedFlag) != bool(Coeffs) || !Values || !R.Range(Values, uint64(Rows) * Frames, Width, TEXT("deformation samples")) ||
						(Coeffs && !R.Range(Coeffs, Rows, 24, TEXT("deformation coefficients")))) return R.Fail(TEXT("deformation stream"), Values, TEXT("invalid stream layout"));
					auto Stream = MakeShared<FJsonObject>();
					Stream->SetNumberField(TEXT("sampleOffset"), Values);
					Stream->SetNumberField(TEXT("sampleWidth"), Width);
					Stream->SetNumberField(TEXT("coefficientsOffset"), Coeffs);
					Streams.Add(MakeShared<FJsonValueObject>(Stream));
				}
				Data->SetArrayField(TEXT("streams"), Streams);
				Data->SetStringField(TEXT("sourceMotBase64"), FBase64::Encode(Bytes.GetData(), Bytes.Num()));
				Clip.Deformation = MoveTemp(Data);
			}
			else if (Mode != 0)
			{
				return R.Fail(TEXT("MOT65 payload kind"), 0x72, TEXT("unknown payload kind"));
			}
			else JointMap = Payload;
		}
		else if (Version == 613 || Version == 983)
		{
			JointMap = R.Read<uint64>(0x38, TEXT("clip JMAP path"));
		}
		if (JointMap)
		{
			const FString Path = R.String(JointMap, true, TEXT("clip JMAP path"));
			FString Normalized;
			if (!R.Ok() || !FREPakArchive::ValidateResourcePath(Path, Normalized, Error) || !Path.EndsWith(TEXT(".jmap")))
				return R.Fail(TEXT("clip JMAP path"), JointMap, TEXT("invalid JMAP resource path"));
			Clip.JointMapPath = Path;
		}
		const uint32 GroupStride = bMot65 ? 24 : 12;
		if (!R.Range(Groups, GroupCount, GroupStride, TEXT("bone clip table")))
		{
			return false;
		}
		TArray<FREMotionBone> OwnBones;
		bool bIndexedBranches = false;
		if (!ReadBones(Bytes, Source, OwnBones, bIndexedBranches, Error))
		{
			return false;
		}
		if (bIndexedBranches)
		{
			Clip.IndexedBranchSource.Append(Bytes.GetData(), Bytes.Num());
		}
		if (!GroupCount)
		{
			Clip.Bones = MoveTemp(OwnBones);
			return true;
		}
		const TArray<FREMotionBone>* Selected = OwnBones.IsEmpty() ? nullptr : &OwnBones;
		// Cutscenes can reference distinct group indices with the same hash.
		// Without an owned table these curves have no unique hash-to-bone binding.
		bool bSharedHashAmbiguous = false;
		if (!Selected && (Version == 613 || Version == 983))
		{
			TSet<uint32> GroupHashes;
			for (uint16 I = 0; I < GroupCount; ++I)
			{
				bool bDuplicate;
				GroupHashes.Add(R.Read<uint32>(Groups + I * GroupStride + 4, TEXT("bone clip hash")), &bDuplicate);
				if (bDuplicate) { bSharedHashAmbiguous = true; break; }
			}
		}
		if (!Selected && !bSharedHashAmbiguous)
		{
			for (const TArray<FREMotionBone>& Candidate : Skeletons)
			{
				TSet<uint32> Hashes;
				for (const FREMotionBone& B : Candidate)
				{
					Hashes.Add(B.Hash);
				}
				bool bMatches = true;
				for (uint16 I = 0; I < GroupCount; ++I)
				{
					bMatches &= Hashes.Contains(R.Read<uint32>(Groups + I * GroupStride + 4, TEXT("bone clip hash")));
				}
				if (!bMatches)
				{
					continue;
				}
				if (Selected)
				{
					if (Selected->Num() != Candidate.Num())
					{
						return R.Fail(TEXT("skeleton"), 0x10, TEXT("multiple matching bone tables have different skeletons"));
					}
					for (int32 I = 0; I < Candidate.Num(); ++I)
					{
						const FREMotionBone& A = (*Selected)[I];
						const FREMotionBone& B = Candidate[I];
						if (A.Name != B.Name || A.Hash != B.Hash || A.ParentIndex != B.ParentIndex || A.Translation != B.Translation || A.Rotation != B.Rotation || A.Scale != B.Scale)
						{
							return R.Fail(TEXT("skeleton"), 0x10, TEXT("multiple matching bone tables have different hierarchy or bind transforms"));
						}
					}
				}
				Selected = &Candidate;
			}
		}
		if (Selected)
		{
			Clip.Bones = *Selected;
		}
		TMap<uint32, int32> HashToBone;
		for (int32 I = 0; I < Clip.Bones.Num(); ++I)
		{
			HashToBone.Add(Clip.Bones[I].Hash, I);
		}
		TSet<uint32> AnimatedIdentities;
		for (uint16 I = 0; I < GroupCount; ++I)
		{
			const uint64 At = Groups + I * GroupStride;
			const uint16 Bone = R.Read<uint16>(At, TEXT("bone clip index"));
			const uint8 Mask = R.Read<uint8>(At + 2, TEXT("component mask"));
			const uint8 Weight = R.Read<uint8>(At + 3, TEXT("bone clip weight"));
			const uint32 Hash = R.Read<uint32>(At + 4, TEXT("bone clip hash"));
			uint64 Descriptor = bMot65 ? R.Read<uint64>(At + 16, TEXT("MOT65 track descriptor")) : R.Read<uint32>(At + 8, TEXT("track descriptor"));
			const int32* Mapped = HashToBone.Find(Hash);
			const uint32 Identity = (bIndexedBranches || bSharedHashAmbiguous) ? Bone : Hash;
			if ((bIndexedBranches && (!Clip.Bones.IsValidIndex(Bone) || Clip.Bones[Bone].Hash != Hash)) ||
			    Bone >= BoneCount || (Selected && !Mapped) || AnimatedIdentities.Contains(Identity) || (!bWeightedGroups && Weight != (bMot65 ? 0 : 255)) || (Mask & ~7) || !Mask)
			{
				return R.Fail(TEXT("bone clip"), At, TEXT("invalid identity or component mask"));
			}
			AnimatedIdentities.Add(Identity);
			FREMotionTrack Track;
			Track.BoneIndex = bIndexedBranches ? int32(Bone) : (Mapped ? *Mapped : INDEX_NONE);
			Track.SourceBoneIndex = Bone;
			Track.BoneHash = Hash;
			if (bWeightedGroups) Track.Weight = Weight;
			for (int32 Kind = 0; Kind < 3; ++Kind)
			{
				if (!(Mask & (1 << Kind)))
				{
					continue;
				}
				if (!ReadChannel(R, Descriptor, bMot65, Kind, Clip.EndFrame, Track))
				{
					return false;
				}
				Descriptor += bMot65 ? 40 : 20;
			}
			Clip.Tracks.Add(MoveTemp(Track));
		}
		if (bWeightedGroups && Clip.Tracks.ContainsByPredicate([](const FREMotionTrack& T) { return T.Weight != 255; }))
		{
			Clip.WeightedMotSource.Append(Bytes.GetData(), Bytes.Num());
		}
		// Some shape channels have identical names and parent paths but
		// separate indexed curves. No unique UE skeleton binding exists.
		if ((bMot65 || Version == 983) && bIndexedBranches)
		{
			TSet<TPair<uint32, int32>> Paths;
			for (const auto& Bone : Clip.Bones)
			{
				const TPair<uint32, int32> Key(Bone.Hash, Bone.ParentIndex);
				if (Paths.Contains(Key))
				{
					Clip.bAmbiguousSourcePaths = true;
					break;
				}
				Paths.Add(Key);
			}
		}
		return R.Ok();
	}
} // namespace

bool RE2UE::ReadMot(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionClip& Out, FString& Error)
{
	FREBinaryReader R(Bytes, Source, Error);
	if (!R.Range(0, 8, 1, TEXT("MOT header")))
	{
		return false;
	}
	const uint32 Version = R.Read<uint32>(0, TEXT("version"));
	if ((Version != 65 && Version != 613 && Version != 932 && Version != 973 && Version != 983 && Version != 993) || R.Read<uint32>(4, TEXT("magic")) != 0x20746f6d)
	{
		return R.Fail(TEXT("MOT header"), 0, TEXT("expected MOT 65, 613, 932, 973, 983 or 993"));
	}
	FREMotionClip Clip;
	Clip.MotlistSource = Source;
	if (!ReadClip(Bytes, Source, {}, Clip, Error))
	{
		return false;
	}
	Out = MoveTemp(Clip);
	return true;
}

bool RE2UE::ReadMotlist(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionList& Out, FString& Error)
{
	FREBinaryReader R(Bytes, Source, Error);
	if (!R.Range(0, 0x34, 1, TEXT("MOTLIST header")))
	{
		return false;
	}
	const uint32 Version = R.Read<uint32>(0, TEXT("version"));
	const uint32 MotVersion = Version == 85 ? 65 : Version == 663 ? 613 : Version == 992 ? 932 : Version == 1036 ? 973 : Version == 1047 ? 983 : 993;
	if ((Version != 85 && Version != 663 && Version != 992 && Version != 1036 && Version != 1047 && Version != 1057) || R.Read<uint32>(4, TEXT("magic")) != 0x74736c6d)
	{
		return R.Fail(TEXT("MOTLIST header"), 0, TEXT("expected MOTLIST 85, 663, 992, 1036, 1047 or 1057"));
	}
	const uint64 Pointers = R.Read<uint64>(0x10, TEXT("pointer table"));
	const uint64 Ids = R.Read<uint64>(0x18, TEXT("motion id table"));
	const uint32 Count = R.Read<uint32>(Version <= 992 ? 0x30 : 0x38, TEXT("slot count"));
	const uint32 IdStride = Version == 85 ? 24 : 72;
	if (!R.Range(Pointers, Count, 8, TEXT("pointer table")) || !R.Range(Ids, Count, IdStride, TEXT("motion id table")))
	{
		return false;
	}
	FREMotionList List;
	List.SlotCount = int32(Count);
	List.Name = R.String(R.Read<uint64>(0x20, TEXT("list name")), true, TEXT("list name"));
	if (!R.Ok())
	{
		return false;
	}
	TArray<uint64> Slots, Starts;
	for (uint32 I = 0; I < Count; ++I)
	{
		const uint64 At = R.Read<uint64>(Pointers + I * 8, TEXT("action pointer"));
		Slots.Add(At);
		if (At >= Pointers + Count * 8 && At < Ids)
		{
			Starts.AddUnique(At);
		}
	}
	Starts.Sort();
	TMap<uint64, TConstArrayView<uint8>> Actions;
	TArray<TArray<FREMotionBone>> Skeletons;
	for (int32 I = 0; I < Starts.Num(); ++I)
	{
		const uint64 End = I + 1 < Starts.Num() ? Starts[I + 1] : Ids;
		const auto Action = Bytes.Slice(int32(Starts[I]), int32(End - Starts[I]));
		Actions.Add(Starts[I], Action);
		FString BoneError;
		FREBinaryReader A(Action, Source, BoneError);
		if (Action.Num() < 8 || A.Read<uint32>(0, TEXT("version")) != MotVersion || A.Read<uint32>(4, TEXT("magic")) != 0x20746f6d)
		{
			continue;
		}
		TArray<FREMotionBone> Bones;
		bool bIndexedBranches = false;
		if (ReadBones(Action, Source, Bones, bIndexedBranches, BoneError) && !Bones.IsEmpty() && !bIndexedBranches)
		{
			Skeletons.Add(MoveTemp(Bones));
		}
	}
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		const uint64 Record = Ids + uint64(I) * IdStride;
		const uint32 MotionId = Version == 85 ? R.Read<uint16>(Record + 8, TEXT("motion id")) : R.Read<uint32>(Record + 8, TEXT("motion id"));
		const uint16 SlotFlags = R.Read<uint16>(Record + (Version == 85 ? 10 : 20), TEXT("slot flags"));
		if (!Slots[I])
		{
			++List.EmptySlotCount;
			FREMotionNullSlot Null;
			Null.MotlistSource = Source;
			Null.SlotIndex = I;
			Null.MotionId = MotionId;
			Null.SlotFlags = SlotFlags;
			Null.IdRecord.Append(Bytes.GetData() + Record, IdStride);
			List.NullSlots.Add(MoveTemp(Null));
			continue;
		}
		FString ClipError;
		FREMotionClip Clip;
		Clip.MotlistSource = Source;
		Clip.SlotIndex = I;
		Clip.MotionId = MotionId;
		if (Version == 85) Clip.LegacyIdRecord.Append(Bytes.GetData() + Record, IdStride);
		const auto* Action = Actions.Find(Slots[I]);
		const FString Context = FString::Printf(TEXT("%s slot %d"), *Source, I);
		if (!Action)
		{
			ClipError = Context + TEXT(": action pointer outside payload");
		}
		else
		{
			FREBinaryReader A(*Action, Context, ClipError);
			if (!A.Range(0, 8, 1, TEXT("action header")))
			{
			}
			else if (Version != 85 && (SlotFlags & 0x800))
			{
				FREMotionExternalAction External;
				External.MotlistSource = Source;
				External.SlotIndex = I;
				External.MotionId = Clip.MotionId;
				External.SlotFlags = SlotFlags;
				External.ReferenceType = A.Read<uint32>(0, TEXT("reference type"));
				const FString Path = A.String(4, true, TEXT("external MOT path"));
				if (A.Ok() && External.ReferenceType == 1 && FREPakArchive::ValidateResourcePath(Path, External.ResourcePath, ClipError))
				{
					External.ResourcePath.ToLowerInline();
					List.ExternalActions.Add(MoveTemp(External));
				}
				else if (ClipError.IsEmpty())
				{
					ClipError = Context + TEXT(": unsupported external action reference");
				}
			}
			else if (((Version == 85 && A.Read<uint32>(0, TEXT("version")) == 4) || (Version == 663 && A.Read<uint32>(0, TEXT("version")) == 19) || A.Read<uint32>(0, TEXT("version")) == 21 || A.Read<uint32>(0, TEXT("version")) == 22 || A.Read<uint32>(0, TEXT("version")) == 28) &&
			         A.Read<uint32>(4, TEXT("magic")) == 0x6572746d)
			{
				TSharedPtr<FJsonObject> Tree;
				if (ReadMotionTree(*Action, Context, Tree, ClipError))
				{
					if (Version == 85) Tree->SetStringField(TEXT("idRecord"), BytesToHex(Bytes.GetData() + Record, IdStride));
					Tree->SetNumberField(TEXT("slotIndex"), I);
					Tree->SetNumberField(TEXT("motionId"), Clip.MotionId);
					Tree->SetStringField(TEXT("motlistSource"), Source);
					List.Trees.Add(MoveTemp(Tree));
				}
			}
			else if (A.Read<uint32>(0, TEXT("version")) != MotVersion || A.Read<uint32>(4, TEXT("magic")) != 0x20746f6d)
			{
				ClipError = FString::Printf(TEXT("%s: unsupported action version %u magic %08x (expected MOT %u or a supported MTRE)"),
				    *Context,
				    A.Read<uint32>(0, TEXT("version")),
				    A.Read<uint32>(4, TEXT("magic")),
				    MotVersion);
			}
			else if (ReadClip(*Action, Context, Skeletons, Clip, ClipError))
			{
				if (Clip.Tracks.IsEmpty())
				{
					FREMotionEmptyAction Empty;
					Empty.MotlistSource = Source;
					Empty.SlotIndex = I;
					Empty.MotionId = Clip.MotionId;
					Empty.LegacyIdRecord = MoveTemp(Clip.LegacyIdRecord);
					Empty.JointMapPath = MoveTemp(Clip.JointMapPath);
					Empty.Deformation = MoveTemp(Clip.Deformation);
					Empty.Name = MoveTemp(Clip.Name);
					Empty.BoneCount = Clip.SourceBoneCount;
					Empty.FrameRate = Clip.FrameRate;
					Empty.EndFrame = Clip.EndFrame;
					List.EmptyActions.Add(MoveTemp(Empty));
				}
				else if (!Clip.WeightedMotSource.IsEmpty())
				{
					ClipError = Context + TEXT(": source bone weights retained; weighted playback is unsupported");
					List.UnboundActions.Add(MoveTemp(Clip));
				}
				else if (Clip.Bones.IsEmpty() || Clip.bAmbiguousSourcePaths)
				{
					ClipError = Context + (Clip.bAmbiguousSourcePaths ? TEXT(": BindingRequired: multiple indexed curves share the same source bone path") : TEXT(": BindingRequired: source curves decoded; no matching bone table/default pose in container"));
					List.UnboundActions.Add(MoveTemp(Clip));
				}
				else
				{
					List.bHasIndexedBranchSources |= !Clip.IndexedBranchSource.IsEmpty();
					List.Clips.Add(MoveTemp(Clip));
				}
			}
		}
		if (!ClipError.IsEmpty())
		{
			List.Diagnostics.Add({I, MoveTemp(ClipError)});
		}
	}
	Out = MoveTemp(List);
	return R.Ok();
}

TArray<FString> RE2UE::MotionJointMapPaths(const FREMotionList& List)
{
	TArray<FString> Paths;
	auto Collect = [&](const auto& Actions)
	{
		for (const auto& Action : Actions)
		{
			if (!Action.JointMapPath.IsEmpty()) Paths.AddUnique(Action.JointMapPath.ToLower());
		}
	};
	Collect(List.Clips);
	Collect(List.UnboundActions);
	Collect(List.EmptyActions);
	return Paths;
}
