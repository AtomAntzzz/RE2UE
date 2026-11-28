#include "REMotionTreeReader.h"
#include "REBinaryReader.h"
#include "Dom/JsonObject.h"

// MTRE19/21/22/28 share the header, 48-byte node and 40-byte link layout.
// Target byte evidence is recorded in the three-game motion acceptance report.
// Layout reference: MIT REE-Lib, MotTreeFile.cs (shadowcookie). No runtime evaluator.
bool RE2UE::ReadMotionTree(TConstArrayView<uint8> Bytes, const FString& Source, TSharedPtr<FJsonObject>& Out, FString& Error)
{
	FREBinaryReader R(Bytes, Source, Error);
	const bool bVersion4 = R.Read<uint32>(0, TEXT("version")) == 4;
	const uint32 HeaderTail = bVersion4 ? 64 : 72;
	if (!R.Range(0, HeaderTail + 16, 1, TEXT("MTRE header")))
	{
		return false;
	}
	const uint32 Version = R.Read<uint32>(0, TEXT("version"));
	if ((Version != 4 && Version != 19 && Version != 21 && Version != 22 && Version != 28) || R.Read<uint32>(4, TEXT("magic")) != 0x6572746d)
	{
		return R.Fail(TEXT("MTRE header"), 0, TEXT("expected MTRE 4, 19, 21, 22 or 28"));
	}
	const uint64 NodesAt = R.Read<uint64>(32, TEXT("nodes"));
	const uint64 LinksAt = R.Read<uint64>(40, TEXT("links"));
	const uint64 NameAt = R.Read<uint64>(48, TEXT("name"));
	const uint64 IndicesAt = R.Read<uint64>(56, TEXT("indices"));
	const uint64 RemapsAt = bVersion4 ? 0 : R.Read<uint64>(64, TEXT("motion remaps"));
	const uint16 NodeCount = R.Read<uint16>(HeaderTail, TEXT("node count"));
	const uint16 LinkCount = R.Read<uint16>(HeaderTail + 2, TEXT("link count"));
	const uint32 NodeStride = bVersion4 ? 56 : 48;
	if (!R.Range(NodesAt, NodeCount, NodeStride, TEXT("nodes")) || !R.Range(LinksAt, LinkCount, 40, TEXT("links")))
	{
		return false;
	}
	auto Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("version"), Version);
	Root->SetStringField(TEXT("name"), R.String(NameAt, true, TEXT("tree name")));
	Root->SetBoolField(TEXT("evaluated"), false);
	Root->SetStringField(TEXT("reserved"), FString::Printf(TEXT("%016llx"), R.Read<uint64>(8, TEXT("reserved"))));
	for (const auto& Field : {TPair<const TCHAR*, uint64>(TEXT("userVariables"), 16), {TEXT("resource"), 24}})
	{
		const uint64 At = R.Read<uint64>(Field.Value, Field.Key);
		Root->SetStringField(Field.Key, At ? R.String(At, true, Field.Key) : FString());
	}
	const TCHAR* Counts[] = {TEXT("unknownCount1"), TEXT("unknownCount2"), TEXT("basicMotionCount"), TEXT("expandedMotionCount")};
	for (int32 I = 0; I < 4; ++I)
	{
		Root->SetNumberField(Counts[I], R.Read<uint16>(HeaderTail + 4 + I * 2, Counts[I]));
	}
	Root->SetNumberField(TEXT("headerTail"), R.Read<uint32>(HeaderTail + 12, TEXT("header tail")));
	TArray<TSharedPtr<FJsonValue>> Nodes;
	uint64 TypeAt = NodesAt + uint64(NodeCount) * NodeStride;
	for (uint32 I = 0; I < NodeCount && R.Ok(); ++I)
	{
		const uint64 Start = NodesAt + I * NodeStride;
		const uint64 At = Start + (bVersion4 ? 8 : 0);
		auto Node = MakeShared<FJsonObject>();
		Node->SetStringField(TEXT("name"), R.String(R.Read<uint64>(At, TEXT("node name")), true, TEXT("node name")));
		const FString Type = R.String(bVersion4 ? R.Read<uint64>(Start, TEXT("class name")) : TypeAt, false, TEXT("node type"));
		TypeAt += uint64(Type.Len()) + 1;
		Node->SetStringField(TEXT("typeName"), Type);
		Node->SetNumberField(TEXT("fullTypeHash"), R.Read<uint32>(At + 32, TEXT("full type hash")));
		Node->SetNumberField(TEXT("typeHash"), R.Read<uint32>(At + 36, TEXT("type hash")));
		Node->SetNumberField(TEXT("nameHash"), R.Read<uint32>(At + 40, TEXT("name hash")));
		Node->SetNumberField(TEXT("nodeType"), R.Read<uint8>(At + 46, TEXT("node kind")));
		Node->SetNumberField(TEXT("flags"), R.Read<uint8>(At + 47, TEXT("node flags")));
		const uint8 TagCount = R.Read<uint8>(At + 44, TEXT("tag count"));
		const uint8 ParamCount = R.Read<uint8>(At + 45, TEXT("parameter count"));
		const uint64 TagsAt = R.Read<uint64>(At + 8, TEXT("tags"));
		const uint64 TagDataAt = R.Read<uint64>(At + 16, TEXT("tag values"));
		const uint64 ParamsAt = R.Read<uint64>(At + 24, TEXT("parameters"));
		const uint32 ParamStride = bVersion4 ? 24 : 16;
		if (!R.Range(TagsAt, TagCount, 8, TEXT("tags")) || !R.Range(TagDataAt, TagCount, 4, TEXT("tag values")) || !R.Range(ParamsAt, ParamCount, ParamStride, TEXT("parameters")))
		{
			return false;
		}
		TArray<TSharedPtr<FJsonValue>> Tags, TagValues, Params;
		for (uint32 J = 0; J < TagCount; ++J)
		{
			Tags.Add(MakeShared<FJsonValueString>(R.String(R.Read<uint64>(TagsAt + J * 8, TEXT("tag")), true, TEXT("tag"))));
			TagValues.Add(MakeShared<FJsonValueNumber>(R.Read<uint32>(TagDataAt + J * 4, TEXT("tag value"))));
		}
		Node->SetArrayField(TEXT("tags"), Tags);
		Node->SetArrayField(TEXT("tagValues"), TagValues);
		for (uint32 J = 0; J < ParamCount && R.Ok(); ++J)
		{
			const uint64 P = ParamsAt + J * ParamStride + (bVersion4 ? 8 : 0);
			const uint32 Kind = R.Read<uint32>(P, TEXT("parameter type"));
			const uint32 Hash = R.Read<uint32>(P + 4, TEXT("parameter hash"));
			const uint64 Bits = R.Read<uint64>(P + 8, TEXT("parameter value"));
			auto Param = MakeShared<FJsonObject>();
			if (bVersion4) Param->SetStringField(TEXT("name"), R.String(R.Read<uint64>(P - 8, TEXT("parameter name")), false, TEXT("parameter name")));
			Param->SetNumberField(TEXT("type"), Kind);
			Param->SetNumberField(TEXT("hash"), Hash);
			Param->SetStringField(TEXT("raw"), FString::Printf(TEXT("%016llx"), Bits));
			switch (Kind)
			{
			case 0:
				Param->SetBoolField(TEXT("value"), Bits != 0);
				break;
			case 5:
				Param->SetNumberField(TEXT("value"), R.Read<int32>(P + 8, TEXT("int32 value")));
				break;
			case 6:
				Param->SetNumberField(TEXT("value"), uint32(Bits));
				break;
			case 9:
			{
				const float Value = R.Read<float>(P + 8, TEXT("float value"));
				if (!FMath::IsFinite(Value))
				{
					return R.Fail(TEXT("float value"), P + 8, TEXT("non-finite parameter"));
				}
				Param->SetNumberField(TEXT("value"), Value);
				break;
			}
			case 12:
				Param->SetStringField(TEXT("value"), R.String(Bits, true, TEXT("string value")));
				break;
			case 13:
			{
				if (!R.Range(Bits, Hash, 1, TEXT("extra data")))
				{
					return false;
				}
				Param->SetStringField(TEXT("value"), BytesToHex(Bytes.GetData() + Bits, Hash).ToLower());
				break;
			}
			default:
				return R.Fail(TEXT("parameter type"), P, TEXT("unsupported parameter type"));
			}
			Params.Add(MakeShared<FJsonValueObject>(Param));
		}
		Node->SetArrayField(TEXT("parameters"), Params);
		Nodes.Add(MakeShared<FJsonValueObject>(Node));
	}
	Root->SetArrayField(TEXT("nodes"), Nodes);
	TArray<TSharedPtr<FJsonValue>> Links;
	for (uint32 I = 0; I < LinkCount && R.Ok(); ++I)
	{
		const uint64 At = LinksAt + I * 40;
		auto Link = MakeShared<FJsonObject>();
		const int32 Input = R.Read<int32>(At, TEXT("input node"));
		const int32 Output = R.Read<int32>(At + 8, TEXT("output node"));
		if (Input < 0 || Input >= NodeCount || Output < 0 || Output >= NodeCount)
		{
			return R.Fail(TEXT("link node"), At, TEXT("node index outside tree"));
		}
		Link->SetNumberField(TEXT("inputNode"), Input);
		Link->SetNumberField(TEXT("inputPin"), R.Read<int32>(At + 4, TEXT("input pin")));
		Link->SetNumberField(TEXT("outputNode"), Output);
		Link->SetNumberField(TEXT("outputPin"), R.Read<int32>(At + 12, TEXT("output pin")));
		Link->SetNumberField(TEXT("type"), R.Read<uint32>(At + 16, TEXT("link type")));
		Link->SetNumberField(TEXT("reserved"), R.Read<uint32>(At + 20, TEXT("link reserved")));
		for (const auto& Field : {TPair<const TCHAR*, uint64>(TEXT("inputGuid"), At + 24), {TEXT("outputGuid"), At + 32}})
		{
			const uint64 GuidAt = R.Read<uint64>(Field.Value, Field.Key);
			if (GuidAt && !R.Range(GuidAt, 16, 1, Field.Key))
			{
				return false;
			}
			Link->SetStringField(Field.Key, GuidAt ? BytesToHex(Bytes.GetData() + GuidAt, 16).ToLower() : FString());
		}
		Links.Add(MakeShared<FJsonValueObject>(Link));
	}
	Root->SetArrayField(TEXT("links"), Links);
	TArray<TSharedPtr<FJsonValue>> Indices, Remaps;
	if (IndicesAt)
	{
		const uint64 End = bVersion4 ? IndicesAt + 4 * uint64(R.Read<uint16>(72, TEXT("index count"))) : RemapsAt;
		if (End < IndicesAt || (End - IndicesAt) % 4 || !R.Range(IndicesAt, End - IndicesAt, 1, TEXT("index pairs")))
		{
			return R.Fail(TEXT("index pairs"), IndicesAt, TEXT("invalid table extent"));
		}
		for (uint64 P = IndicesAt; P < End; P += 4)
		{
			TArray<TSharedPtr<FJsonValue>> Pair = {MakeShared<FJsonValueNumber>(R.Read<int16>(P, TEXT("index source"))), MakeShared<FJsonValueNumber>(R.Read<int16>(P + 2, TEXT("index target")))};
			Indices.Add(MakeShared<FJsonValueArray>(Pair));
		}
	}
	if (RemapsAt)
	{
		if (NameAt < RemapsAt || (NameAt - RemapsAt) % 8 || !R.Range(RemapsAt, NameAt - RemapsAt, 1, TEXT("motion remaps")))
		{
			return R.Fail(TEXT("motion remaps"), RemapsAt, TEXT("invalid table extent"));
		}
		for (uint64 P = RemapsAt; P < NameAt; P += 8)
		{
			TArray<TSharedPtr<FJsonValue>> Pair = {MakeShared<FJsonValueNumber>(R.Read<int32>(P, TEXT("remap target"))), MakeShared<FJsonValueNumber>(R.Read<int32>(P + 4, TEXT("remap source")))};
			Remaps.Add(MakeShared<FJsonValueArray>(Pair));
		}
	}
	Root->SetArrayField(TEXT("indices"), Indices);
	Root->SetArrayField(TEXT("motionRemaps"), Remaps);
	if (!R.Ok())
	{
		return false;
	}
	Out = MoveTemp(Root);
	return true;
}
