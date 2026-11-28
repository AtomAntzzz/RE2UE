#include "REMotionMetadataReader.h"
#include "REBinaryReader.h"
#include "Dom/JsonObject.h"

// Layout reference: REE-Lib UVarFile.cs / JmapFile.cs (MIT, shadowcookie 2025).
// Independently decoded against DD2 UVAR3/JMAP29 samples. No runtime evaluation.
namespace
{
	using FValues = TArray<TSharedPtr<FJsonValue>>;
	class FMetadataReader
	{
		FREBinaryReader Reader;
		uint64 Minimum;
		uint64 Size;

	public:
		FMetadataReader(TConstArrayView<uint8> Bytes, const FString& Source, FString& Error, uint64 Min = 0) : Reader(Bytes, Source, Error), Minimum(Min), Size(Bytes.Num()) {}
		bool Ok() const
		{
			return Reader.Ok();
		}
		bool Fail(const TCHAR* Field, uint64 Offset, const TCHAR* Reason)
		{
			return Reader.Fail(Field, Offset, Reason);
		}
		bool Range(uint64 Offset, uint64 Count, uint64 Stride, const TCHAR* Field)
		{
			if (Offset < Minimum)
			{
				return Fail(Field, Offset, TEXT("pointer precedes metadata section"));
			}
			return Reader.Range(Offset, Count, Stride, Field);
		}
		template <typename T> T Read(uint64 Offset, const TCHAR* Field)
		{
			return Range(Offset, 1, sizeof(T), Field) ? Reader.Read<T>(Offset, Field) : T{};
		}
		uint64 Address(uint64 Base, uint64 Offset, const TCHAR* Field)
		{
			if (Base > Size || Offset > Size - Base)
			{
				Fail(Field, Offset, TEXT("relative offset out of bounds"));
				return 0;
			}
			return Base + Offset;
		}
		FString String(uint64 Offset, bool bWide, const TCHAR* Field)
		{
			// UVAR can pack UTF16 immediately after a one-byte boolean (DD2 Female variable).
			// Read each code unit by bytes rather than imposing address alignment.
			FString Value;
			for (uint64 P = Offset; Ok(); P += bWide ? 2 : 1)
			{
				const uint16 Character = bWide ? Read<uint16>(P, Field) : Read<uint8>(P, Field);
				if (!Ok() || !Character)
				{
					break;
				}
				Value.AppendChar(TCHAR(Character));
			}
			return Value;
		}
		FString Hex(uint64 Offset, uint64 Count, const TCHAR* Field)
		{
			if (!Range(Offset, Count, 1, Field))
			{
				return FString();
			}
			const auto Data = Reader.View(Offset, Count, Field);
			return BytesToHex(Data.GetData(), Data.Num()).ToLower();
		}
	};

	TSharedPtr<FJsonValue> Scalar(FMetadataReader& R, uint64 P, uint32 Type)
	{
		switch (Type)
		{
		case 2:
			return MakeShared<FJsonValueBoolean>(R.Read<uint8>(P, TEXT("boolean value")) != 0);
		case 7:
			return MakeShared<FJsonValueNumber>(R.Read<int32>(P, TEXT("int32 value")));
		case 8:
			return MakeShared<FJsonValueNumber>(R.Read<uint32>(P, TEXT("uint32 value")));
		case 11:
		{
			const float Value = R.Read<float>(P, TEXT("float value"));
			if (!FMath::IsFinite(Value))
			{
				R.Fail(TEXT("float value"), P, TEXT("non-finite value"));
			}
			return MakeShared<FJsonValueNumber>(Value);
		}
		default:
			R.Fail(TEXT("variable type"), P, TEXT("unvalidated UVAR value type"));
			return MakeShared<FJsonValueNull>();
		}
	}

	TSharedPtr<FJsonObject> ReadExpression(FMetadataReader& R, uint64 Base, uint64 P)
	{
		auto Result = MakeShared<FJsonObject>();
		if (!R.Range(P, 1, 32, TEXT("expression header")))
		{
			return Result;
		}
		const uint64 Nodes = R.Address(Base, R.Read<uint64>(P, TEXT("nodes offset")), TEXT("nodes offset"));
		const uint64 Links = R.Address(Base, R.Read<uint64>(P + 8, TEXT("connections offset")), TEXT("connections offset"));
		const int16 NodeCount = R.Read<int16>(P + 16, TEXT("node count"));
		const int16 LinkCount = R.Read<int16>(P + 18, TEXT("connection count"));
		const int16 Output = R.Read<int16>(P + 20, TEXT("output node"));
		Result->SetNumberField(TEXT("output_node_id"), Output);
		Result->SetStringField(TEXT("reserved_bytes"), R.Hex(P + 22, 10, TEXT("expression reserved")));
		if (NodeCount < 0 || LinkCount < 0)
		{
			R.Fail(TEXT("expression count"), P + 16, TEXT("negative count"));
			return Result;
		}
		if ((NodeCount && !R.Range(Nodes, NodeCount, 32, TEXT("nodes"))) || (LinkCount && !R.Range(Links, LinkCount, 8, TEXT("connections"))))
		{
			return Result;
		}
		FValues JsonNodes, JsonLinks;
		TSet<int16> Ids;
		for (int32 I = 0; I < NodeCount && R.Ok(); ++I)
		{
			const uint64 N = Nodes + I * 32;
			auto Node = MakeShared<FJsonObject>();
			Node->SetStringField(TEXT("name"), R.String(R.Address(Base, R.Read<uint64>(N, TEXT("node name")), TEXT("node name")), false, TEXT("node name")));
			uint64 Param = R.Address(Base, R.Read<uint64>(N + 8, TEXT("parameters offset")), TEXT("parameters offset"));
			const int16 Id = R.Read<int16>(N + 24, TEXT("node ID"));
			const int16 Count = R.Read<int16>(N + 26, TEXT("parameter count"));
			if (Count < 0 || Ids.Contains(Id))
			{
				R.Fail(TEXT("expression node"), N, TEXT("negative parameter count or duplicate node ID"));
				break;
			}
			Ids.Add(Id);
			Node->SetNumberField(TEXT("node_id"), Id);
			Node->SetStringField(TEXT("reserved_bytes"), R.Hex(N + 16, 8, TEXT("node reserved")) + R.Hex(N + 28, 4, TEXT("node reserved")));
			FValues Params;
			for (int32 J = 0; J < Count && R.Ok(); ++J)
			{
				if (!R.Range(Param, 1, 16, TEXT("parameter")))
				{
					break;
				}
				auto Value = MakeShared<FJsonObject>();
				Value->SetNumberField(TEXT("name_hash"), R.Read<uint32>(Param, TEXT("parameter hash")));
				const int32 Type = R.Read<int32>(Param + 4, TEXT("parameter type"));
				Value->SetNumberField(TEXT("type"), Type);
				uint64 End = Param + 12;
				if (Type == 20)
				{
					const uint64 Guid = R.Address(Base, R.Read<uint64>(Param + 8, TEXT("parameter GUID offset")), TEXT("parameter GUID offset"));
					Value->SetStringField(TEXT("value"), R.Hex(Guid, 16, TEXT("parameter GUID")));
					End = Guid + 16;
				}
				else if (Type == 6 || Type == 7 || Type == 10)
				{
					Value->SetField(TEXT("value"), Scalar(R, Param + 8, Type == 10 ? 11 : Type == 6 ? 8 : 7));
				}
				else
				{
					R.Fail(TEXT("parameter type"), Param + 4, TEXT("unvalidated UVAR parameter type"));
					break;
				}
				const uint64 Aligned = Base + Align(End - Base, uint64(16));
				Value->SetStringField(TEXT("padding_bytes"), R.Hex(End, Aligned - End, TEXT("parameter padding")));
				Param = Aligned;
				Params.Add(MakeShared<FJsonValueObject>(Value));
			}
			Node->SetArrayField(TEXT("parameters"), Params);
			JsonNodes.Add(MakeShared<FJsonValueObject>(Node));
		}
		if (NodeCount && !Ids.Contains(Output))
		{
			R.Fail(TEXT("output node"), P + 20, TEXT("unknown node ID"));
		}
		for (int32 I = 0; I < LinkCount && R.Ok(); ++I)
		{
			const uint64 L = Links + I * 8;
			const int16 Target = R.Read<int16>(L, TEXT("target ID"));
			const int16 Source = R.Read<int16>(L + 4, TEXT("source ID"));
			if (!Ids.Contains(Target) || !Ids.Contains(Source))
			{
				R.Fail(TEXT("connection"), L, TEXT("unknown node ID"));
				break;
			}
			auto Link = MakeShared<FJsonObject>();
			Link->SetNumberField(TEXT("target_id"), Target);
			Link->SetNumberField(TEXT("input_slot"), R.Read<int16>(L + 2, TEXT("input slot")));
			Link->SetNumberField(TEXT("source_id"), Source);
			Link->SetNumberField(TEXT("output_slot"), R.Read<int16>(L + 6, TEXT("output slot")));
			JsonLinks.Add(MakeShared<FJsonValueObject>(Link));
		}
		Result->SetArrayField(TEXT("nodes"), JsonNodes);
		Result->SetArrayField(TEXT("connections"), JsonLinks);
		return Result;
	}

	TSharedPtr<FJsonObject> ReadUvar(FMetadataReader& R, uint64 Base, uint64 Header)
	{
		auto Result = MakeShared<FJsonObject>();
		const uint32 Version = R.Read<uint32>(Header, TEXT("version"));
		const uint32 HeaderSize = Version == 2 ? 56 : 48;
		if (!R.Range(Header, 1, HeaderSize, TEXT("UVAR header")))
		{
			return Result;
		}
		if ((Version != 2 && Version != 3) || R.Read<uint32>(Header + 4, TEXT("magic")) != 0x72617675)
		{
			R.Fail(TEXT("UVAR header"), Header, TEXT("expected UVAR version 2 or 3"));
			return Result;
		}
		Result->SetStringField(TEXT("format"), TEXT("uvar"));
		Result->SetNumberField(TEXT("version"), Version);
		if (Version == 2) Result->SetStringField(TEXT("reserved"), R.Hex(Header + 40, 8, TEXT("reserved")));
		Result->SetBoolField(TEXT("runtime_evaluated"), false);
		const uint64 Name = R.Read<uint64>(Header + 8, TEXT("name offset"));
		Result->SetStringField(TEXT("name"), Name ? R.String(R.Address(Base, Name, TEXT("name offset")), true, TEXT("UVAR name")) : FString());
		Result->SetNumberField(TEXT("name_hash"), R.Read<uint32>(Header + HeaderSize - 8, TEXT("name hash")));
		const int16 Count = R.Read<int16>(Header + HeaderSize - 4, TEXT("variable count"));
		const int16 EmbedCount = R.Read<int16>(Header + HeaderSize - 2, TEXT("embedded count"));
		if (Count < 0 || EmbedCount < 0)
		{
			R.Fail(TEXT("UVAR counts"), Header + HeaderSize - 4, TEXT("negative count"));
			return Result;
		}
		FValues Variables, Embedded, Hashes;
		if (Count)
		{
			const uint64 Data = R.Address(Base, R.Read<uint64>(Header + 16, TEXT("variables offset")), TEXT("variables offset"));
			if (!R.Range(Data, Count, 48, TEXT("variables")))
			{
				return Result;
			}
			for (int32 I = 0; I < Count && R.Ok(); ++I)
			{
				const uint64 P = Data + I * 48;
				auto Variable = MakeShared<FJsonObject>();
				Variable->SetStringField(TEXT("guid_bytes"), R.Hex(P, 16, TEXT("variable GUID")));
				const uint64 VariableName = R.Read<uint64>(P + 16, TEXT("variable name"));
				Variable->SetStringField(TEXT("name"), VariableName ? R.String(R.Address(Base, VariableName, TEXT("variable name")), true, TEXT("variable name")) : FString());
				const uint64 Value = R.Read<uint64>(P + 24, TEXT("value offset"));
				const uint64 Expression = R.Read<uint64>(P + 32, TEXT("expression offset"));
				const uint32 Bits = R.Read<uint32>(P + 40, TEXT("type flags"));
				const uint32 Type = Bits & 0xffffff;
				const uint8 Flags = Bits >> 24;
				Variable->SetNumberField(TEXT("type"), Type);
				Variable->SetNumberField(TEXT("flags"), Flags);
				Variable->SetNumberField(TEXT("name_hash"), R.Read<uint32>(P + 44, TEXT("name hash")));
				Variable->SetField(TEXT("value"), MakeShared<FJsonValueNull>());
				Variable->SetField(TEXT("expression"), MakeShared<FJsonValueNull>());
				if (Value && Type != 16)
				{
					const uint64 V = R.Address(Base, Value, TEXT("value offset"));
					if (Flags & 0x40)
					{
						if (Type != 7 && Type != 8 && Type != 11)
						{
							R.Fail(TEXT("range type"), P + 40, TEXT("unvalidated UVAR range type"));
							break;
						}
						FValues Range;
						for (int32 J = 0; J < 3; ++J)
						{
							Range.Add(Scalar(R, V + J * 4, Type));
						}
						Variable->SetArrayField(TEXT("value"), Range);
					}
					else if (Type == 15)
					{
						Variable->SetStringField(TEXT("value"), R.String(V, true, TEXT("string value")));
					}
					else
					{
						Variable->SetField(TEXT("value"), Scalar(R, V, Type));
					}
				}
				if (Expression)
				{
					Variable->SetObjectField(TEXT("expression"), ReadExpression(R, Base, R.Address(Base, Expression, TEXT("expression offset"))));
				}
				Variables.Add(MakeShared<FJsonValueObject>(Variable));
			}
			const uint64 HashInfo = R.Address(Base, R.Read<uint64>(Header + 32, TEXT("hash info offset")), TEXT("hash info offset"));
			if (!R.Range(HashInfo, 1, 32, TEXT("hash info")))
			{
				return Result;
			}
			uint64 Tables[4];
			for (int32 I = 0; I < 4; ++I)
			{
				const uint64 Relative = R.Read<uint64>(HashInfo + I * 8, TEXT("hash table offset"));
				Tables[I] = Relative ? R.Address(Base, Relative, TEXT("hash table offset")) : 0;
				if (Tables[I] && !R.Range(Tables[I], Count, I == 0 ? 16 : 4, TEXT("hash table")))
				{
					return Result;
				}
			}
			if (!Tables[0] || !Tables[1] || bool(Tables[2]) != bool(Tables[3]))
			{
				R.Fail(TEXT("hash table"), HashInfo, TEXT("missing GUID table or incomplete name-hash pair"));
				return Result;
			}
			for (int32 I = 0; I < Count && R.Ok(); ++I)
			{
				auto Row = MakeShared<FJsonObject>();
				const uint32 GuidIndex = R.Read<uint32>(Tables[1] + I * 4, TEXT("GUID index"));
				const uint32 NameIndex = Tables[3] ? R.Read<uint32>(Tables[3] + I * 4, TEXT("name index")) : 0;
				if (GuidIndex >= uint32(Count) || (Tables[3] && NameIndex >= uint32(Count)))
				{
					R.Fail(TEXT("hash index"), HashInfo, TEXT("variable index out of bounds"));
					break;
				}
				Row->SetStringField(TEXT("guid_bytes"), R.Hex(Tables[0] + I * 16, 16, TEXT("hash GUID")));
				Row->SetNumberField(TEXT("guid_index"), GuidIndex);
				if (Tables[2])
				{
					Row->SetNumberField(TEXT("name_hash"), R.Read<uint32>(Tables[2] + I * 4, TEXT("name hash")));
					Row->SetNumberField(TEXT("name_index"), NameIndex);
				}
				else
				{
					Row->SetField(TEXT("name_hash"), MakeShared<FJsonValueNull>());
					Row->SetField(TEXT("name_index"), MakeShared<FJsonValueNull>());
				}
				Hashes.Add(MakeShared<FJsonValueObject>(Row));
			}
		}
		if (EmbedCount)
		{
			const uint64 Table = R.Address(Base, R.Read<uint64>(Header + 24, TEXT("embedded offset")), TEXT("embedded offset"));
			if (!R.Range(Table, EmbedCount, 8, TEXT("embedded UVAR table")))
			{
				return Result;
			}
			for (int32 I = 0; I < EmbedCount && R.Ok(); ++I)
			{
				const uint64 Child = R.Address(Base, R.Read<uint64>(Table + I * 8, TEXT("embedded UVAR")), TEXT("embedded UVAR"));
				if (Child < Header + HeaderSize)
				{
					R.Fail(TEXT("embedded UVAR"), Child, TEXT("embedded header does not follow parent"));
					break;
				}
				Embedded.Add(MakeShared<FJsonValueObject>(ReadUvar(R, Child, Child)));
			}
		}
		Result->SetArrayField(TEXT("variables"), Variables);
		Result->SetArrayField(TEXT("embedded"), Embedded);
		Result->SetArrayField(TEXT("hash_table"), Hashes);
		return Result;
	}
} // namespace

bool RE2UE::ReadMotionUserVariables(TConstArrayView<uint8> Bytes, const FString& Source, TSharedPtr<FJsonObject>& Out, FString& Error, uint64 HeaderOffset)
{
	Out.Reset();
	FMetadataReader Reader(Bytes, Source, Error, HeaderOffset);
	const auto Parsed = ReadUvar(Reader, 0, HeaderOffset);
	if (!Reader.Ok())
	{
		return false;
	}
	Out = Parsed;
	return true;
}

bool RE2UE::ReadMotionJointMap(TConstArrayView<uint8> Bytes, const FString& Source, TSharedPtr<FJsonObject>& Out, FString& Error)
{
	Out.Reset();
	FMetadataReader R(Bytes, Source, Error);
	if (!R.Range(0, 1, 8, TEXT("JMAP header")))
	{
		return false;
	}
	const uint32 Version = R.Read<uint32>(0, TEXT("version"));
	if ((Version != 10 && Version != 19 && Version != 26 && Version != 28 && Version != 29) || R.Read<uint32>(4, TEXT("magic")) != 0x70616d6a)
	{
		return R.Fail(TEXT("JMAP header"), 0, TEXT("expected JMAP version 10, 19, 26, 28 or 29"));
	}
	const bool bLegacy = Version == 10;
	const uint64 AttributesAt = bLegacy ? 56 : Version == 19 ? 64 : Version == 26 ? 88 : 112;
	const uint64 SymmetryAt = Version == 19 ? 48 : 56;
	const uint64 SkeletonAt = Version == 19 ? 56 : 104;
	const uint32 MirrorStride = Version == 19 ? 2 : 3;
	if (!R.Range(0, 1, Version == 26 ? 112 : AttributesAt + 8, TEXT("JMAP header")))
	{
		return false;
	}
	auto Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("format"), TEXT("jmap"));
	Result->SetNumberField(TEXT("version"), Version);
	Result->SetBoolField(TEXT("runtime_evaluated"), false);
	if (bLegacy)
	{
		const uint64 BonesAt = R.Read<uint64>(16, TEXT("source bones"));
		const uint16 Count = R.Read<uint16>(56, TEXT("source bone count"));
		if (!R.Range(BonesAt, Count, 48, TEXT("source bones"))) return false;
		FValues Bones;
		for (uint32 I = 0; I < Count; ++I)
		{
			const uint64 P = BonesAt + I * 48;
			const int16 Parent = R.Read<int16>(P + 32, TEXT("source bone parent"));
			if (Parent < -1 || Parent >= int32(I)) return R.Fail(TEXT("source bone parent"), P + 32, TEXT("invalid parent index"));
			auto Bone = MakeShared<FJsonObject>();
			Bone->SetNumberField(TEXT("parent"), Parent);
			Bone->SetNumberField(TEXT("hash"), R.Read<uint32>(P + 36, TEXT("source bone hash")));
			FValues Translation, Rotation;
			for (uint32 J = 0; J < 3; ++J) Translation.Add(Scalar(R, P + J * 4, 11));
			for (uint32 J = 0; J < 4; ++J) Rotation.Add(Scalar(R, P + 16 + J * 4, 11));
			Bone->SetArrayField(TEXT("translation"), Translation);
			Bone->SetArrayField(TEXT("rotation"), Rotation);
			Bone->SetStringField(TEXT("reserved_bytes"), R.Hex(P + 12, 4, TEXT("translation padding")) + R.Hex(P + 34, 2, TEXT("joint reserved")) + R.Hex(P + 40, 8, TEXT("joint tail")));
			Bones.Add(MakeShared<FJsonValueObject>(Bone));
		}
		Result->SetArrayField(TEXT("source_bones"), Bones);
		const uint64 Section = R.Read<uint64>(24, TEXT("post bone section"));
		Result->SetStringField(TEXT("post_bone_header"), R.Hex(Section, 48, TEXT("post bone header")));
		Result->SetStringField(TEXT("post_bone_data"), R.Hex(R.Read<uint64>(Section, TEXT("post bone data")), 240, TEXT("post bone data")));
		Result->SetStringField(TEXT("header_bytes"), R.Hex(0, 64, TEXT("JMAP10 header")));
	}
	else
	{
		Result->SetNumberField(TEXT("attributes"), R.Read<uint32>(AttributesAt, TEXT("attributes")));
		Result->SetStringField(TEXT("reserved_bytes"),
		    R.Hex(8, 8, TEXT("header reserved")) + (Version == 19 ? FString() : Version == 26 ? R.Hex(72, 8, TEXT("header reserved")) : R.Hex(40, 8, TEXT("header reserved")) + R.Hex(72, 32, TEXT("header reserved"))) +
		        R.Hex(AttributesAt + 7, 1, TEXT("header reserved")));
	}
	FValues Groups, Extra, Ik, Symmetry, Skeleton;
	const uint64 GroupsOffset = R.Read<uint64>(bLegacy ? 32 : 16, TEXT("mask groups offset"));
	const uint16 GroupCount = R.Read<uint16>(AttributesAt + (bLegacy ? 2 : 4), TEXT("mask group count"));
	const uint32 GroupStride = bLegacy ? 24 : 32;
	if (GroupCount && !R.Range(GroupsOffset, GroupCount, GroupStride, TEXT("mask groups")))
	{
		return false;
	}
	for (uint32 I = 0; I < GroupCount && R.Ok(); ++I)
	{
		const uint64 P = GroupsOffset + I * GroupStride;
		const uint64 Hashes = R.Read<uint64>(P, TEXT("mask hashes"));
		const uint64 Masks = R.Read<uint64>(P + 8, TEXT("masks"));
		const uint64 Weights = bLegacy ? 0 : R.Read<uint64>(P + 16, TEXT("weights"));
		const uint16 Count = R.Read<uint16>(P + GroupStride - 4, TEXT("joint count"));
		if (Count && (!Hashes || !Masks))
		{
			return R.Fail(TEXT("mask group"), P, TEXT("missing joint hashes or masks"));
		}
		if (!R.Range(Hashes, Count, 4, TEXT("joint hashes")) || !R.Range(Masks, Count, 1, TEXT("joint masks")) || (Weights && !R.Range(Weights, Count, 4, TEXT("joint weights"))))
		{
			return false;
		}
		auto Group = MakeShared<FJsonObject>();
		Group->SetNumberField(TEXT("group_id"), R.Read<uint32>(P + GroupStride - 8, TEXT("group ID")));
		Group->SetStringField(TEXT("reserved_bytes"), R.Hex(P + GroupStride - 2, 2, TEXT("group reserved")));
		FValues Joints;
		for (uint32 J = 0; J < Count; ++J)
		{
			auto Joint = MakeShared<FJsonObject>();
			Joint->SetNumberField(TEXT("joint_hash"), R.Read<uint32>(Hashes + J * 4, TEXT("joint hash")));
			Joint->SetNumberField(TEXT("mask"), R.Read<uint8>(Masks + J, TEXT("joint mask")));
			Joint->SetField(TEXT("weight"), Weights ? Scalar(R, Weights + J * 4, 11) : TSharedPtr<FJsonValue>(MakeShared<FJsonValueNull>()));
			Joints.Add(MakeShared<FJsonValueObject>(Joint));
		}
		Group->SetArrayField(TEXT("joints"), Joints);
		Groups.Add(MakeShared<FJsonValueObject>(Group));
	}
	const uint64 Expressions = R.Read<uint64>(bLegacy ? 40 : 24, TEXT("joint expressions offset"));
	if (!R.Range(Expressions, 1, 32, TEXT("joint expressions")))
	{
		return false;
	}
	if (R.Read<int32>(Expressions + 24, TEXT("joint expression count")) != 0)
	{
		return R.Fail(TEXT("joint expressions"), Expressions, TEXT("populated JMAP expressions have no validated DD2 layout"));
	}
	Result->SetArrayField(TEXT("joint_expressions"), {});
	Result->SetStringField(TEXT("expression_reserved_bytes"), R.Hex(Expressions + 28, 4, TEXT("expression reserved")));
	const uint64 ExtraOffset = R.Read<uint64>(bLegacy ? 48 : 32, TEXT("extra joints offset"));
	if (ExtraOffset)
	{
		const uint64 Items = R.Read<uint64>(ExtraOffset, TEXT("extra joints table"));
		const int32 Count = R.Read<int32>(ExtraOffset + 8, TEXT("extra joint count"));
		const uint32 Stride = bLegacy ? 32 : 40;
		if (Count < 0 || !R.Range(Items, uint32(Count), Stride, TEXT("extra joints")))
		{
			return R.Fail(TEXT("extra joint count"), ExtraOffset + 8, TEXT("invalid count"));
		}
		for (int32 I = 0; I < Count && R.Ok(); ++I)
		{
			const uint64 P = Items + I * Stride;
			auto Joint = MakeShared<FJsonObject>();
			Joint->SetStringField(TEXT("parent_name"), R.String(R.Read<uint64>(P, TEXT("parent name offset")), true, TEXT("parent name")));
			Joint->SetStringField(TEXT("joint_name"), R.String(R.Read<uint64>(P + 8, TEXT("joint name offset")), true, TEXT("joint name")));
			Joint->SetNumberField(TEXT("parent_hash"), R.Read<uint32>(P + 16, TEXT("parent hash")));
			Joint->SetNumberField(TEXT("joint_hash"), R.Read<uint32>(P + 20, TEXT("joint hash")));
			Joint->SetNumberField(TEXT("symmetry_hash"), R.Read<uint32>(P + 24, TEXT("symmetry hash")));
			Joint->SetNumberField(TEXT("flags"), R.Read<uint32>(P + 28, TEXT("extra flags")));
			if (!bLegacy) Joint->SetStringField(TEXT("unknown_bytes"), R.Hex(P + 32, 8, TEXT("extra unknown")));
			Extra.Add(MakeShared<FJsonValueObject>(Joint));
		}
	}
	const uint8 IkCount = bLegacy ? 0 : R.Read<uint8>(AttributesAt + 6, TEXT("IK count"));
	if (IkCount)
	{
		if (Version != 26)
		{
			return R.Fail(TEXT("IK count"), AttributesAt + 6, TEXT("populated IK records have no validated samples for this version"));
		}
		const uint64 IkAt = R.Read<uint64>(48, TEXT("IK offset"));
		if (!R.Range(IkAt, IkCount, 12, TEXT("IK records")))
		{
			return false;
		}
		for (uint32 I = 0; I < IkCount; ++I)
		{
			const uint64 P = IkAt + I * 12;
			auto Joint = MakeShared<FJsonObject>();
			Joint->SetNumberField(TEXT("ik_joint_hash"), R.Read<uint32>(P, TEXT("IK hash")));
			Joint->SetNumberField(TEXT("fk_joint_hash"), R.Read<uint32>(P + 4, TEXT("FK hash")));
			const TCHAR* Fields[] = {TEXT("type"), TEXT("descendant_level"), TEXT("direction"), TEXT("upvector")};
			for (uint32 J = 0; J < 4; ++J)
			{
				Joint->SetNumberField(Fields[J], R.Read<uint8>(P + 8 + J, Fields[J]));
			}
			Ik.Add(MakeShared<FJsonValueObject>(Joint));
		}
	}
	// Empty IK table offsets are preserved by the original file; no entries are invented.
	for (uint32 SymmetryIndex = 0; SymmetryIndex < (bLegacy ? 0u : Version <= 26 ? 1u : 2u); ++SymmetryIndex)
	{
		const uint64 P = R.Read<uint64>(SymmetryAt + SymmetryIndex * 8, TEXT("symmetry offset"));
		if (!P)
		{
			Symmetry.Add(MakeShared<FJsonValueNull>());
			continue;
		}
		const uint64 Hashes = R.Read<uint64>(P, TEXT("symmetry hashes"));
		const uint64 Maps = R.Read<uint64>(P + 8, TEXT("symmetry maps"));
		const int32 Count = R.Read<int32>(P + 16, TEXT("symmetry count"));
		if (Count < 0 || !R.Range(Hashes, uint32(Count), 4, TEXT("symmetry hashes")) || !R.Range(Maps, uint32(Count), MirrorStride, TEXT("symmetry maps")))
		{
			return R.Fail(TEXT("symmetry count"), P + 16, TEXT("invalid count"));
		}
		auto Group = MakeShared<FJsonObject>();
		FValues Defaults, Joints;
		for (uint32 I = 0; I < 4; ++I)
		{
			Defaults.Add(MakeShared<FJsonValueNumber>(R.Read<uint8>(P + 20 + I, TEXT("default mirror flags"))));
		}
		for (int32 I = 0; I < Count && R.Ok(); ++I)
		{
			auto Joint = MakeShared<FJsonObject>();
			Joint->SetNumberField(TEXT("joint_hash"), R.Read<uint32>(Hashes + I * 4, TEXT("symmetry joint hash")));
			Joint->SetNumberField(TEXT("position_flags"), R.Read<uint8>(Maps + I * MirrorStride, TEXT("position flags")));
			Joint->SetNumberField(TEXT("rotation_flags"), R.Read<uint8>(Maps + I * MirrorStride + 1, TEXT("rotation flags")));
			if (MirrorStride == 3) Joint->SetNumberField(TEXT("unknown_attribute"), R.Read<uint8>(Maps + I * MirrorStride + 2, TEXT("symmetry unknown")));
			Joints.Add(MakeShared<FJsonValueObject>(Joint));
		}
		Group->SetArrayField(TEXT("default_flags"), Defaults);
		Group->SetArrayField(TEXT("joints"), Joints);
		Symmetry.Add(MakeShared<FJsonValueObject>(Group));
	}
	const uint64 SkeletonOffset = (bLegacy || Version == 26) ? 0 : R.Read<uint64>(SkeletonAt, TEXT("skeleton mask offset"));
	if (SkeletonOffset)
	{
		const uint64 Hashes = R.Read<uint64>(SkeletonOffset, TEXT("skeleton hashes"));
		const int32 Count = R.Read<int32>(SkeletonOffset + 8, TEXT("skeleton mask count"));
		if (Count < 0 || !R.Range(Hashes, uint32(Count), 4, TEXT("skeleton mask")))
		{
			return R.Fail(TEXT("skeleton mask count"), SkeletonOffset + 8, TEXT("invalid count"));
		}
		for (int32 I = 0; I < Count; ++I)
		{
			Skeleton.Add(MakeShared<FJsonValueNumber>(R.Read<uint32>(Hashes + I * 4, TEXT("skeleton hash"))));
		}
	}
	// Wilds 26 has additional tables absent from the older public JMAP layout.
	// Preserve their exact bytes explicitly; do not invent joint semantics.
	if (Version == 26)
	{
		FValues UnknownSections;
		for (uint64 HeaderAt : {uint64(40), uint64(64), uint64(80)})
		{
			const uint64 Start = R.Read<uint64>(HeaderAt, TEXT("extension table offset"));
			if (!Start)
			{
				continue;
			}
			uint64 End = Bytes.Num();
			for (uint64 OtherAt : {16, 24, 32, 40, 48, 56, 64, 80})
			{
				const uint64 Other = R.Read<uint64>(OtherAt, TEXT("extension boundary"));
				if (Other > Start)
				{
					End = FMath::Min(End, Other);
				}
			}
			if (Start > End)
			{
				return R.Fail(TEXT("extension section"), Start, TEXT("outside file"));
			}
			auto Section = MakeShared<FJsonObject>();
			Section->SetNumberField(TEXT("header_offset"), HeaderAt);
			Section->SetNumberField(TEXT("offset"), Start);
			Section->SetStringField(TEXT("data"), R.Hex(Start, End - Start, TEXT("uninterpreted extension")));
			Section->SetBoolField(TEXT("decoded"), false);
			UnknownSections.Add(MakeShared<FJsonValueObject>(Section));
		}
		Result->SetArrayField(TEXT("uninterpreted_sections"), UnknownSections);
		Result->SetStringField(TEXT("header_bytes"), R.Hex(0, 112, TEXT("Wilds header")));
		Result->SetBoolField(TEXT("fully_decoded"), UnknownSections.IsEmpty());
	}
	Result->SetArrayField(TEXT("mask_groups"), Groups);
	Result->SetArrayField(TEXT("extra_joints"), Extra);
	Result->SetArrayField(TEXT("ik"), Ik);
	Result->SetArrayField(TEXT("symmetry"), Symmetry);
	Result->SetArrayField(TEXT("skeleton_mask"), Skeleton);
	if (!R.Ok())
	{
		return false;
	}
	Out = Result;
	return true;
}
