#include "REMotfsmReader.h"
#include "REMotionMetadataReader.h"
#include "REBinaryReader.h"
#include "REPakReader.h"
#include "Dom/JsonObject.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	using FValues = TArray<TSharedPtr<FJsonValue>>;
	FValues Numbers(const TArray<uint32>& Values)
	{
		FValues Result;
		for (uint32 Value : Values)
		{
			Result.Add(MakeShared<FJsonValueNumber>(double(Value)));
		}
		return Result;
	}
	FValues Identity(uint64 Value)
	{
		return {MakeShared<FJsonValueNumber>(double(uint32(Value))), MakeShared<FJsonValueNumber>(double(uint32(Value >> 32)))};
	}
	struct FFsmSchema
	{
		TMap<uint64, TSharedPtr<FJsonObject>> Types;
		FString Error;
		explicit FFsmSchema(TArray<const TCHAR*> Files)
		{
			for (const TCHAR* File : Files)
			{
				const FString Path = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Config/RSZ") / File;
				FString Text;
				if (!FFileHelper::LoadFileToString(Text, *Path))
				{
					Error = TEXT("Could not load bundled MOTFSM schema: ") + Path;
					return;
				}
				Register(Text, Path);
				if (!Error.IsEmpty())
				{
					return;
				}
			}
		}
		explicit FFsmSchema(TConstArrayView<const ANSICHAR*> Rows)
		{
			for (const ANSICHAR* Row : Rows)
			{
				Register(ANSI_TO_TCHAR(Row), TEXT("RE9MotfsmSchema"));
				if (!Error.IsEmpty())
				{
					return;
				}
			}
		}
		void Register(const FString& Text, const FString& Source)
		{
			TSharedPtr<FJsonObject> Json;
			if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json))
			{
				Error = TEXT("Invalid bundled MOTFSM schema: ") + Source;
				return;
			}
			for (const auto& Pair : Json->Values)
			{
				const auto Type = Pair.Value->AsObject();
				for (const auto& Value : Type->GetArrayField(TEXT("fields")))
				{
					const auto Field = Value->AsObject();
					if (Field->GetStringField(TEXT("type")) == TEXT("Struct") && Field->GetStringField(TEXT("original_type")) != TEXT("System.ValueTuple`2<System.UInt32,System.String>"))
					{
						Error = TEXT("Unsupported inline struct in bundled MOTFSM schema: ") + Type->GetStringField(TEXT("name"));
						return;
					}
				}
				const FString Key(*Pair.Key);
				FString TypeId, Variant;
				if (!Key.Split(TEXT(":"), &TypeId, &Variant))
				{
					TypeId = Key;
				}
				const uint32 ID = uint32(FCString::Strtoui64(*TypeId, nullptr, 16));
				const uint32 CRC = uint32(FCString::Strtoui64(*Type->GetStringField(TEXT("crc")), nullptr, 16));
				Types.Add((uint64(ID) << 32) | CRC, Type);
			}
		}
	};

	const FFsmSchema& SchemaFor(bool bDmc5, bool bRe4, const FString& Game)
	{
		if (Game == TEXT("RE9"))
		{
			static const ANSICHAR* Rows[] = {
#include "RE9MotfsmSchema.inl"
			};
			static const FFsmSchema Re9(MakeArrayView(Rows));
			return Re9;
		}
		if (bRe4)
		{
			static const FFsmSchema Re4({TEXT("RE4Motfsm.json")});
			return Re4;
		}
		if (bDmc5)
		{
			static const FFsmSchema Dmc5({TEXT("DMC5Motfsm.json")});
			return Dmc5;
		}
		static const FFsmSchema Other({TEXT("DD2Motfsm.json"), TEXT("PragmataMotfsm.json"), TEXT("MHWFsmv2.json"), TEXT("OnimushaWOTSFsmv2.json")});
		return Other;
	}

	class FFsmReader
	{
	public:
		FREBinaryReader R;
		uint64 P = 0, End;
		FREMotionFsm Parsed;
		bool bDmc5 = false;
		FFsmReader(TConstArrayView<uint8> Bytes, const FString& Source, FString& Error) : R(Bytes, Source, Error), End(Bytes.Num()) {}
		bool Range(uint64 Offset, uint64 Count, uint64 Stride, const TCHAR* Field)
		{
			if (Offset > End || (Stride && Count > (End - Offset) / Stride))
			{
				return R.Fail(Field, Offset, TEXT("outside section"));
			}
			return R.Range(Offset, Count, Stride, Field);
		}
		template <typename T> T Get(const TCHAR* Field)
		{
			if (!Range(P, 1, sizeof(T), Field))
			{
				return T{};
			}
			const T Value = R.Read<T>(P, Field);
			P += sizeof(T);
			return Value;
		}
		TArray<uint32> Words(uint32 Count)
		{
			TArray<uint32> Values;
			if (Range(P, Count, 4, TEXT("word array")))
			{
				Values.Reserve(Count);
				for (uint32 I = 0; I < Count; ++I)
				{
					Values.Add(Get<uint32>(TEXT("word")));
				}
			}
			return Values;
		}
		TArray<uint32> Counted()
		{
			return Words(Get<uint32>(TEXT("array count")));
		}
		TArray<TArray<uint32>> Columns(uint32 Width)
		{
			const uint32 Count = Get<uint32>(TEXT("column count"));
			TArray<TArray<uint32>> Rows;
			if (!Range(P, Count, Width * 4, TEXT("columns")))
			{
				return Rows;
			}
			Rows.SetNum(Count);
			for (uint32 C = 0; C < Width; ++C)
			{
				for (uint32 I = 0; I < Count; ++I)
				{
					Rows[I].Add(Get<uint32>(TEXT("column value")));
				}
			}
			return Rows;
		}
		FString Text(uint64 Offset, uint64 Limit)
		{
			FString Value;
			for (uint64 At = Offset; R.Ok(); At += 2)
			{
				if (At > Limit || Limit - At < 2 || !R.Range(At, 1, 2, TEXT("UTF16 string")))
				{
					R.Fail(TEXT("UTF16 string"), Offset, TEXT("unterminated string"));
					break;
				}
				const uint16 C = R.Read<uint16>(At, TEXT("UTF16 character"));
				if (!C)
				{
					return Value;
				}
				Value.AppendChar(TCHAR(C));
			}
			return Value;
		}
		bool Resource(const FString& Raw, FString& Value)
		{
			FString Error;
			FString Path = Raw;
			Path.RemoveFromStart(TEXT("@"));
			if (!FREPakArchive::ValidateResourcePath(Path, Value, Error))
			{
				return R.Fail(TEXT("resource path"), P, *Error);
			}
			Value.ToLowerInline();
			Parsed.ResourcePaths.AddUnique(Value);
			return true;
		}
		FValues States(bool bEntry)
		{
			const uint32 Count = Get<uint32>(TEXT("state count"));
			FValues Result;
			const uint32 Width = bEntry ? 3 : 5;
			const bool bEvents = !bEntry || !bDmc5;
			if (!Range(P, Count, (Width + int32(bEvents)) * 4, TEXT("state records")))
			{
				return Result;
			}
			TArray<TArray<uint32>> Events, Cols;
			for (uint32 I = 0; I < Count && R.Ok(); ++I)
			{
				Events.Add(bEvents ? Counted() : TArray<uint32>());
			}
			for (uint32 C = 0; C < Width && R.Ok(); ++C)
			{
				Cols.Add(Words(Count));
			}
			if (!R.Ok())
			{
				return Result;
			}
			for (uint32 I = 0; I < Count; ++I)
			{
				auto State = MakeShared<FJsonObject>();
				State->SetArrayField(bEntry ? TEXT("start") : TEXT("target"), Identity(uint64(Cols[0][I]) | (uint64(Cols[bEntry ? 2 : 3][I]) << 32)));
				State->SetNumberField(TEXT("condition"), Cols[1][I]);
				State->SetArrayField(TEXT("events"), Numbers(Events[I]));
				if (!bEntry)
				{
					State->SetNumberField(TEXT("mapId"), Cols[2][I]);
					State->SetNumberField(TEXT("attributes"), Cols[4][I]);
				}
				Result.Add(MakeShared<FJsonValueObject>(State));
			}
			return Result;
		}

		TSharedPtr<FJsonObject> Rsz(uint64 Base, uint64 Limit, const FFsmSchema& Schema)
		{
			End = Limit;
			P = Base;
			if (!Range(Base, 48, 1, TEXT("RSZ header")))
			{
				return nullptr;
			}
			const uint32 Magic = Get<uint32>(TEXT("RSZ magic")), Version = Get<uint32>(TEXT("RSZ version"));
			const uint32 ObjectCount = Get<uint32>(TEXT("object count")), InstanceCount = Get<uint32>(TEXT("instance count"));
			const uint64 UserCount = Get<uint64>(TEXT("userdata count"));
			const uint64 InfoOffset = Get<uint64>(TEXT("instance offset")), DataOffset = Get<uint64>(TEXT("data offset")), UserOffset = Get<uint64>(TEXT("userdata offset"));
			if (Magic != 0x5a5352 || Version != (bDmc5 ? 8 : 16) || InfoOffset > Limit - Base || DataOffset > Limit - Base || UserOffset > Limit - Base || !InstanceCount)
			{
				R.Fail(TEXT("RSZ header"), Base, TEXT("invalid RSZ header for this game"));
				return nullptr;
			}
			const TArray<uint32> Objects = Words(ObjectCount);
			P = Base + InfoOffset;
			if (!Range(P, InstanceCount, 8, TEXT("instance info")))
			{
				return nullptr;
			}
			TArray<TPair<uint32, uint32>> Types;
			for (uint32 I = 0; I < InstanceCount; ++I)
			{
				const uint32 Type = Get<uint32>(TEXT("instance type")), CRC = Get<uint32>(TEXT("instance CRC"));
				Types.Emplace(Type, CRC);
			}
			P = Base + UserOffset;
			if (!Range(P, UserCount, bDmc5 ? 24 : 16, TEXT("userdata table")))
			{
				return nullptr;
			}
			TMap<uint32, FString> Userdata;
			TMap<uint32, TSharedPtr<FJsonObject>> InlineUserdata;
			for (uint64 I = 0; I < UserCount && R.Ok(); ++I)
			{
				const uint32 Index = Get<uint32>(TEXT("userdata instance"));
				const uint32 TypeHash = Get<uint32>(TEXT("userdata hash"));
				if (bDmc5)
				{
					const uint32 PathHash = Get<uint32>(TEXT("userdata path hash")), Size = Get<uint32>(TEXT("embedded RSZ size"));
					const uint64 Offset = Get<uint64>(TEXT("embedded RSZ offset"));
					if (Index >= InstanceCount || InlineUserdata.Contains(Index) || Offset < UserOffset + UserCount * 24 || Offset > DataOffset || Size > DataOffset - Offset)
					{
						R.Fail(TEXT("embedded userdata"), P, TEXT("invalid index or range"));
						return nullptr;
					}
					const uint64 Resume = P;
					auto Embedded = Rsz(Base + Offset, Base + Offset + Size, Schema);
					if (!Embedded) return nullptr;
					Embedded->SetNumberField(TEXT("typeHash"), TypeHash);
					Embedded->SetNumberField(TEXT("pathHash"), PathHash);
					InlineUserdata.Add(Index, Embedded);
					P = Resume;
					End = Limit;
					continue;
				}
				const uint64 Offset = Get<uint64>(TEXT("userdata path"));
				if (Index >= InstanceCount || Offset >= Limit - Base || Userdata.Contains(Index))
				{
					R.Fail(TEXT("userdata"), P, TEXT("invalid instance or path"));
					return nullptr;
				}
				FString Path;
				if (!Resource(Text(Base + Offset, Limit), Path))
				{
					return nullptr;
				}
				Userdata.Add(Index, Path);
			}
			P = Base + DataOffset;
			FValues Instances;
			for (uint32 I = 0; I < InstanceCount && R.Ok(); ++I)
			{
				const auto* Found = Schema.Types.Find((uint64(Types[I].Key) << 32) | Types[I].Value);
				if (!Found)
				{
					R.Fail(TEXT("RSZ schema"), Base + InfoOffset + I * 8, *FString::Printf(TEXT("unknown MOTFSM type/CRC %08x/%08x; layout cannot be skipped"), Types[I].Key, Types[I].Value));
					return nullptr;
				}
				const auto& Type = *Found;
				auto Instance = MakeShared<FJsonObject>();
				auto Fields = MakeShared<FJsonObject>();
				Instance->SetNumberField(TEXT("index"), I);
				Instance->SetStringField(TEXT("typeId"), FString::Printf(TEXT("%08x"), Types[I].Key));
				Instance->SetStringField(TEXT("crc"), FString::Printf(TEXT("%08x"), Types[I].Value));
				Instance->SetStringField(TEXT("type"), Type->GetStringField(TEXT("name")));
				Instance->SetNumberField(TEXT("offset"), double(P));
				if (const auto* Embedded = InlineUserdata.Find(I))
				{
					Instance->SetObjectField(TEXT("embeddedUserdata"), *Embedded);
				}
				else if (const FString* Path = Userdata.Find(I))
				{
					Instance->SetStringField(TEXT("userdata"), *Path);
				}
				else
				{
					for (const auto& FieldValue : Type->GetArrayField(TEXT("fields")))
					{
						const auto& Field = FieldValue->AsObject();
						const FString Name = Field->GetStringField(TEXT("name")), Kind = Field->GetStringField(TEXT("type"));
						const uint32 Size = Field->GetIntegerField(TEXT("size")), Alignment = Field->GetIntegerField(TEXT("align"));
						const bool bArray = Field->GetBoolField(TEXT("array"));
						P = Align(P, uint64(bArray ? 4 : Alignment));
						const uint32 Count = bArray ? Get<uint32>(TEXT("field count")) : 1;
						if (Count)
						{
							P = Align(P, uint64(Alignment));
						}
						if (!Range(P, Count, Size, TEXT("RSZ field")))
						{
							return nullptr;
						}
						FValues Values;
						for (uint32 V = 0; V < Count && R.Ok(); ++V)
						{
							if (Kind == TEXT("Struct"))
							{
								// This is the only inline struct observed in the 280-file corpus.
								// Its schema size=1 is a placeholder, not a serialized byte size.
								// Decode the two proven fields directly; no recursive type traversal.
								P = Align(P, uint64(4));
								auto Tuple = MakeShared<FJsonObject>();
								Tuple->SetNumberField(TEXT("Item1"), Get<uint32>(TEXT("tuple Item1")));
								const uint32 Length = Get<uint32>(TEXT("tuple string length"));
								if (!Range(P, Length, 2, TEXT("tuple string data")))
								{
									return nullptr;
								}
								Tuple->SetStringField(TEXT("Item2"), Length ? Text(P, P + uint64(Length) * 2) : FString());
								P += uint64(Length) * 2;
								Values.Add(MakeShared<FJsonValueObject>(Tuple));
							}
							else if (Kind == TEXT("String") || Kind == TEXT("Resource"))
							{
								P = Align(P, uint64(4));
								const uint32 Length = Get<uint32>(TEXT("string length"));
								if (!Range(P, Length, 2, TEXT("string data")))
								{
									return nullptr;
								}
								FString Value = Length ? Text(P, P + uint64(Length) * 2) : FString();
								P += uint64(Length) * 2;
								if (Kind == TEXT("Resource") && !Value.IsEmpty() && !Resource(Value, Value))
								{
									return nullptr;
								}
								Values.Add(MakeShared<FJsonValueString>(Value));
							}
							else if (Kind == TEXT("Bool"))
							{
								Values.Add(MakeShared<FJsonValueBoolean>(Get<uint8>(TEXT("boolean")) != 0));
							}
							else if (Kind == TEXT("F32"))
							{
								const float Value = Get<float>(TEXT("float"));
								if (!FMath::IsFinite(Value))
								{
									R.Fail(TEXT("float"), P - 4, TEXT("nonfinite RSZ value"));
									return nullptr;
								}
								Values.Add(MakeShared<FJsonValueNumber>(Value));
							}
							else if (Kind == TEXT("S32"))
							{
								Values.Add(MakeShared<FJsonValueNumber>(Get<int32>(TEXT("integer"))));
							}
							else if (Kind == TEXT("U32") || Kind == TEXT("Object") || Kind == TEXT("UserData"))
							{
								const uint32 Value = Get<uint32>(TEXT("integer/reference"));
								if ((Kind == TEXT("Object") || Kind == TEXT("UserData")) && Value >= InstanceCount)
								{
									R.Fail(TEXT("object reference"), P - 4, TEXT("instance index out of range"));
									return nullptr;
								}
								Values.Add(MakeShared<FJsonValueNumber>(double(Value)));
							}
							else if (Kind == TEXT("U8"))
							{
								Values.Add(MakeShared<FJsonValueNumber>(Get<uint8>(TEXT("byte"))));
							}
							else if (Kind == TEXT("S8"))
							{
								Values.Add(MakeShared<FJsonValueNumber>(Get<int8>(TEXT("signed byte"))));
							}
							else if (Kind == TEXT("S16"))
							{
								Values.Add(MakeShared<FJsonValueNumber>(Get<int16>(TEXT("signed short"))));
							}
							else if (Kind == TEXT("U64") || Kind == TEXT("S64"))
							{
								// Preserve 64-bit integer precision in JSON.
								const uint64 Value = Get<uint64>(TEXT("64-bit integer"));
								Values.Add(MakeShared<FJsonValueString>(Kind == TEXT("U64") ? FString::Printf(TEXT("%llu"), Value) : FString::Printf(TEXT("%lld"), int64(Value))));
							}
							else
							{
								// Fixed-size typed structs retain exact bytes; no speculative semantic conversion.
								FString Hex;
								for (uint32 B = 0; B < Size; ++B)
								{
									Hex += FString::Printf(TEXT("%02x"), Get<uint8>(TEXT("struct byte")));
								}
								Values.Add(MakeShared<FJsonValueString>(Hex));
							}
						}
						if (!R.Ok())
						{
							return nullptr;
						}
						if (bArray)
						{
							Fields->SetArrayField(Name, Values);
						}
						else
						{
							Fields->SetField(Name, Values[0]);
						}
					}
				}
				Instance->SetNumberField(TEXT("end"), double(P));
				Instance->SetObjectField(TEXT("fields"), Fields);
				Instances.Add(MakeShared<FJsonValueObject>(Instance));
			}
			for (uint32 Index : Objects)
			{
				if (Index >= InstanceCount)
				{
					R.Fail(TEXT("object table"), Base + 48, TEXT("instance index out of range"));
					return nullptr;
				}
			}
			if (!R.Ok())
			{
				return nullptr;
			}
			if (Limit - P > 15)
			{
				R.Fail(TEXT("RSZ data"), P, TEXT("unconsumed data before next section"));
				return nullptr;
			}
			for (uint64 Padding = P; Padding < Limit; ++Padding)
			{
				if (R.Read<uint8>(Padding, TEXT("RSZ padding")) != 0)
				{
					R.Fail(TEXT("RSZ padding"), Padding, TEXT("nonzero trailing data"));
					return nullptr;
				}
			}
			auto Section = MakeShared<FJsonObject>();
			Section->SetNumberField(TEXT("offset"), double(Base));
			Section->SetNumberField(TEXT("dataEnd"), double(P));
			Section->SetArrayField(TEXT("objects"), Numbers(Objects));
			Section->SetArrayField(TEXT("instances"), Instances);
			return Section;
		}
	};
} // namespace

static bool ReadFsm(TConstArrayView<uint8> Bytes, const FString& Source, uint32 BehaviorVersion, const FString& Game, FREMotionFsm& Out, FString& Error)
{
	Out = {};
	FFsmReader C(Bytes, Source, Error);
	auto& R = C.R;
	const bool bMotionContainer = BehaviorVersion == 0;
	const uint32 ContainerVersion = bMotionContainer ? R.Read<uint32>(0, TEXT("motion FSM version")) : BehaviorVersion;
	const bool bDmc5 = bMotionContainer ? ContainerVersion == 31 : BehaviorVersion == 30;
	const bool bRe4Motion = bMotionContainer && ContainerVersion == 43;
	const bool bCompactHeader = bDmc5 || bRe4Motion;
	const uint32 TransitionWords = bDmc5 ? 6 : bRe4Motion ? 9 : 10;
	C.bDmc5 = bDmc5;
	if (Game == TEXT("RE9") && ContainerVersion != (bMotionContainer ? 45u : 42u))
	{
		return R.Fail(TEXT("RE9 FSM version"), 0, TEXT("expected MOTFSM2.45 or FSMV2.42"));
	}
	const FFsmSchema& Schema = SchemaFor(bDmc5, bRe4Motion || Game == TEXT("RE4"), Game);
	if (!Schema.Error.IsEmpty())
	{
		Error = Schema.Error;
		return false;
	}
	uint64 Tree = 0, TreeSize = Bytes.Num(), Map = 0, Data = 0;
	uint32 MapCount = 0, DataCount = 0;
	if (bMotionContainer)
	{
		if (!R.Range(0, bCompactHeader ? 64 : 80, 1, TEXT("MOTFSM header")) || (!bCompactHeader && ContainerVersion != 45) || R.Read<uint32>(4, TEXT("magic")) != 0x3273666d)
		{
			return R.Fail(TEXT("header"), 0, TEXT("expected MOTFSM2.31, .43 or .45"));
		}
		Tree = R.Read<uint64>(16, TEXT("BHVT offset"));
		Map = R.Read<uint64>(24, TEXT("transition map"));
		Data = R.Read<uint64>(32, TEXT("transition data"));
		const uint64 Info = R.Read<uint64>(bCompactHeader ? 40 : 48, TEXT("tree info"));
		MapCount = R.Read<uint32>(bCompactHeader ? 48 : 56, TEXT("map count"));
		DataCount = R.Read<uint32>(bCompactHeader ? 52 : 60, TEXT("transition count"));
		if (!R.Range(Info, 1, 4, TEXT("tree size")) || !R.Range(Map, MapCount, 8, TEXT("transition map")) || !R.Range(Data, DataCount, TransitionWords * sizeof(uint32), TEXT("transition data")))
		{
			return false;
		}
		TreeSize = R.Read<uint32>(Info, TEXT("tree size"));
		if (Tree < (bCompactHeader ? 64u : 80u))
		{
			return R.Fail(TEXT("BHVT"), Tree, TEXT("tree overlaps motion header"));
		}
	}
	else if (!bDmc5 && BehaviorVersion != 41 && BehaviorVersion != 42)
	{
		return R.Fail(TEXT("FSMV2 version"), 0, TEXT("expected explicit version 30, 41 or 42"));
	}
	const uint64 SectionTable = (BehaviorVersion == 41 || bCompactHeader) ? 8 : 12;
	const uint64 TreeHeaderSize = SectionTable + (bDmc5 ? 17 : 18) * 8;
	if (!R.Range(Tree, TreeHeaderSize, 1, TEXT("BHVT header")) || R.Read<uint32>(Tree, TEXT("BHVT magic")) != 0x54564842 || !R.Range(Tree, TreeSize, 1, TEXT("BHVT data")) || TreeSize < TreeHeaderSize)
	{
		return R.Fail(TEXT("BHVT"), Tree, TEXT("invalid tree header"));
	}

	const TCHAR* Names[] = {TEXT("node"),
	    TEXT("action"),
	    TEXT("selector"),
	    TEXT("selectorCaller"),
	    TEXT("conditions"),
	    TEXT("transitionEvent"),
	    TEXT("expressionTreeConditions"),
	    TEXT("staticAction"),
	    TEXT("staticSelectorCaller"),
	    TEXT("staticConditions"),
	    TEXT("staticTransitionEvent"),
	    TEXT("staticExpressionTreeConditions"),
	    TEXT("string"),
	    TEXT("resourcePaths"),
	    TEXT("userdataPaths"),
	    TEXT("variable"),
	    TEXT("baseVariable"),
	    TEXT("referencePrefabGameObjects")};
	uint64 Offsets[18];
	auto Header = MakeShared<FJsonObject>();
	for (int32 I = 0; I < 18; ++I)
	{
		if (bDmc5 && I == 14) continue;
		const int32 TableIndex = bDmc5 && I > 14 ? I - 1 : I;
		const uint64 Relative = R.Read<uint64>(Tree + SectionTable + TableIndex * 8, TEXT("BHVT section offset"));
		if (Relative < TreeHeaderSize || Relative >= TreeSize)
		{
			return R.Fail(TEXT("BHVT section"), Tree + SectionTable + I * 8, TEXT("section outside tree"));
		}
		Offsets[I] = Tree + Relative;
		Header->SetNumberField(Names[I], double(Relative));
	}
	if (bDmc5) Offsets[14] = Offsets[15];
	C.Parsed.Version = ContainerVersion;
	C.P = Offsets[0];
	C.End = Offsets[1];
	const uint32 NodeCount = C.Get<uint32>(TEXT("node count"));
	if (!C.Range(C.P, NodeCount, 56, TEXT("node minimum size")))
	{
		return false;
	}
	const uint32 NameChars = R.Read<uint32>(Offsets[12], TEXT("name pool length"));
	if (!R.Range(Offsets[12] + 4, NameChars, 2, TEXT("name pool")) || Offsets[12] + 4 + uint64(NameChars) * 2 > Offsets[13])
	{
		return R.Fail(TEXT("name pool"), Offsets[12], TEXT("invalid name pool length"));
	}
	TMap<uint64, int32> NodeIndexes;
	for (uint32 I = 0; I < NodeCount && R.Ok(); ++I)
	{
		FREMotionFsmNode Node;
		Node.Data = MakeShared<FJsonObject>();
		auto& J = Node.Data;
		J->SetNumberField(TEXT("index"), I);
		J->SetNumberField(TEXT("offset"), double(C.P));
		Node.ID = C.Get<uint64>(TEXT("node ID"));
		const uint32 NameIndex = C.Get<uint32>(TEXT("node name index"));
		Node.ParentID = C.Get<uint64>(TEXT("parent ID"));
		if (NameIndex >= NameChars || NodeIndexes.Contains(Node.ID))
		{
			return R.Fail(TEXT("node"), C.P, TEXT("invalid name or duplicate identity"));
		}
		Node.Name = C.Text(Offsets[12] + 4 + uint64(NameIndex) * 2, Offsets[12] + 4 + uint64(NameChars) * 2);
		J->SetArrayField(TEXT("id"), Identity(Node.ID));
		J->SetArrayField(TEXT("parent"), Identity(Node.ParentID));
		J->SetStringField(TEXT("name"), Node.Name);
		FValues Children;
		for (const auto& Row : C.Columns(3))
		{
			Children.Add(MakeShared<FJsonValueArray>(Numbers(Row)));
			Node.Children.Add(uint64(Row[0]) | (uint64(Row[1]) << 32));
		}
		J->SetArrayField(TEXT("children"), Children);
		J->SetNumberField(TEXT("selector"), C.Get<int32>(TEXT("selector index")));
		J->SetArrayField(TEXT("selectorCallers"), Numbers(C.Counted()));
		J->SetNumberField(TEXT("selectorCondition"), C.Get<uint32>(TEXT("selector condition")));
		FValues Actions;
		for (const auto& Row : C.Columns(2))
		{
			Actions.Add(MakeShared<FJsonValueArray>(Numbers(Row)));
		}
		J->SetArrayField(TEXT("actions"), Actions);
		J->SetNumberField(TEXT("priority"), C.Get<int32>(TEXT("priority")));
		const uint16 Attributes = C.Get<uint16>(TEXT("attributes"));
		J->SetNumberField(TEXT("attributes"), Attributes);
		J->SetNumberField(TEXT("workFlags"), C.Get<uint16>(TEXT("work flags")));
		if (Attributes & 32)
		{
			J->SetNumberField(TEXT("nameHash"), C.Get<uint32>(TEXT("name hash")));
			J->SetNumberField(TEXT("fullNameHash"), C.Get<uint32>(TEXT("full name hash")));
			J->SetArrayField(TEXT("tags"), Numbers(C.Counted()));
			J->SetBoolField(TEXT("branch"), C.Get<uint8>(TEXT("branch")) != 0);
			J->SetBoolField(TEXT("end"), C.Get<uint8>(TEXT("end")) != 0);
		}
		J->SetArrayField(TEXT("states"), C.States(false));
		J->SetArrayField(TEXT("transitions"), C.States(true));
		FValues AllStates;
		if (!(Attributes & 4))
		{
			for (const auto& Row : C.Columns(5))
			{
				AllStates.Add(MakeShared<FJsonValueArray>(Numbers(Row)));
			}
		}
		J->SetArrayField(TEXT("allStates"), AllStates);
		const int32 Reference = C.Get<int32>(TEXT("reference tree path"));
		J->SetNumberField(TEXT("referenceTreeIndex"), Reference);
		if ((Attributes & 4) && (Reference < 0 || !C.Resource(C.Text(Offsets[13] + 8 + uint64(Reference) * 2, Offsets[14]), Node.ReferenceTree)))
		{
			return R.Fail(TEXT("reference tree"), C.P - 4, TEXT("invalid reference tree path"));
		}
		J->SetStringField(TEXT("referenceTree"), Node.ReferenceTree);
		NodeIndexes.Add(Node.ID, C.Parsed.Nodes.Num());
		C.Parsed.Nodes.Add(MoveTemp(Node));
	}
	const auto ActionObjects = C.Counted(), StaticActionObjects = C.Counted();
	if (!R.Ok())
	{
		return false;
	}
	auto Metadata = MakeShared<FJsonObject>();
	Metadata->SetNumberField(TEXT("version"), C.Parsed.Version);
	Metadata->SetStringField(TEXT("format"), bMotionContainer ? TEXT("motfsm2") : TEXT("fsmv2"));
	Metadata->SetObjectField(TEXT("bhvtHeader"), Header);
	if (SectionTable == 12)
	{
		Metadata->SetNumberField(TEXT("bhvtExtra08"), R.Read<uint32>(Tree + 8, TEXT("BHVT extra word")));
	}
	if (bMotionContainer && !bCompactHeader)
	{
		Metadata->SetNumberField(TEXT("headerExtra44"), R.Read<uint32>(68, TEXT("header extra word")));
	}
	Metadata->SetArrayField(TEXT("actionObjectTable"), Numbers(ActionObjects));
	Metadata->SetArrayField(TEXT("staticActionObjectTable"), Numbers(StaticActionObjects));
	auto Sections = MakeShared<FJsonObject>();
	for (int32 I = 1; I < 12; ++I)
	{
		uint64 Limit = Tree + TreeSize;
		for (uint64 Offset : Offsets)
		{
			if (Offset > Offsets[I])
			{
				Limit = FMath::Min(Limit, Offset);
			}
		}
		const auto Section = C.Rsz(Offsets[I], Limit, Schema);
		if (!Section)
		{
			return false;
		}
		Sections->SetObjectField(Names[I], Section);
	}
	Metadata->SetObjectField(TEXT("sections"), Sections);
	// Keep exact source bytes alongside the structural decode; neither evaluates game logic.
	// All boundaries come from the already validated BHVT offset table.
	auto RawSections = MakeShared<FJsonObject>();
	auto DecodedSections = MakeShared<FJsonObject>();
	for (int32 I = bDmc5 ? 15 : 14; I < 18; ++I)
	{
		uint64 Limit = Tree + TreeSize;
		for (uint64 Offset : Offsets)
		{
			if (Offset > Offsets[I])
			{
				Limit = FMath::Min(Limit, Offset);
			}
		}
		FString Hex;
		Hex.Reserve(int32((Limit - Offsets[I]) * 2));
		for (uint64 Offset = Offsets[I]; Offset < Limit; ++Offset)
		{
			Hex += FString::Printf(TEXT("%02x"), R.Read<uint8>(Offset, TEXT("uninterpreted BHVT section")));
		}
		auto Raw = MakeShared<FJsonObject>();
		Raw->SetNumberField(TEXT("offset"), double(Offsets[I]));
		Raw->SetNumberField(TEXT("size"), double(Limit - Offsets[I]));
		Raw->SetStringField(TEXT("encoding"), TEXT("hex"));
		Raw->SetStringField(TEXT("data"), Hex);
		Raw->SetBoolField(TEXT("evaluated"), false);
		Raw->SetBoolField(TEXT("decoded"), true);
		RawSections->SetObjectField(Names[I], Raw);
		C.P = Offsets[I];
		C.End = Limit;
		if (I == 15)
		{
			TSharedPtr<FJsonObject> Variables;
			if (!RE2UE::ReadMotionUserVariables(Bytes.Slice(int32(Tree), int32(Limit - Tree)), Source, Variables, Error, Offsets[I] - Tree))
			{
				return false;
			}
			DecodedSections->SetObjectField(Names[I], Variables);
			continue;
		}
		const uint32 Count = C.Get<uint32>(TEXT("BHVT auxiliary count"));
		if (!R.Ok())
		{
			return false;
		}
		FValues Values;
		if (I == 14 && Count)
		{
			const uint32 Characters = C.Get<uint32>(TEXT("userdata pool length"));
			if (!C.Range(C.P, Characters, 2, TEXT("userdata pool")) || !C.Range(C.P, Count, 4, TEXT("userdata pairs")))
			{
				return false;
			}
			const uint64 PoolEnd = C.P + uint64(Characters) * 2;
			for (uint32 Entry = 0; Entry < Count && R.Ok(); ++Entry)
			{
				auto Userdata = MakeShared<FJsonObject>();
				const FString Type = C.Text(C.P, PoolEnd);
				C.P += uint64(Type.Len() + 1) * 2;
				const FString RawPath = C.Text(C.P, PoolEnd);
				C.P += uint64(RawPath.Len() + 1) * 2;
				FString Path;
				if (!C.Resource(RawPath, Path))
				{
					return false;
				}
				Userdata->SetStringField(TEXT("type"), Type);
				Userdata->SetStringField(TEXT("path"), Path);
				Values.Add(MakeShared<FJsonValueObject>(Userdata));
			}
			if (C.P != PoolEnd)
			{
				return R.Fail(TEXT("userdata pool"), C.P, TEXT("string count does not consume the declared pool"));
			}
		}
		else if (I == 16)
		{
			if (!C.Range(C.P, Count, 8, TEXT("base-variable offsets")))
			{
				return false;
			}
			TArray<uint64> VariableOffsets;
			const uint64 TableEnd = C.P + uint64(Count) * 8;
			for (uint32 Entry = 0; Entry < Count; ++Entry)
			{
				const uint64 Relative = C.Get<uint64>(TEXT("base-variable offset"));
				if (Relative < TableEnd - Tree || Relative >= Limit - Tree || (!VariableOffsets.IsEmpty() && Relative <= VariableOffsets.Last()))
				{
					return R.Fail(TEXT("base-variable offset"), C.P - 8, TEXT("offset outside section or not increasing"));
				}
				VariableOffsets.Add(Relative);
			}
			const uint64 FirstVariable = VariableOffsets.IsEmpty() ? Limit : Tree + VariableOffsets[0];
			if (FirstVariable - C.P > 15)
			{
				return R.Fail(TEXT("base-variable table"), C.P, TEXT("unconsumed data before variables"));
			}
			while (C.P < FirstVariable)
			{
				if (C.Get<uint8>(TEXT("base-variable table padding")) != 0)
				{
					return R.Fail(TEXT("base-variable table padding"), C.P - 1, TEXT("nonzero trailing data"));
				}
			}
			for (int32 Entry = 0; Entry < VariableOffsets.Num(); ++Entry)
			{
				const uint64 VariableEnd = Entry + 1 < VariableOffsets.Num() ? VariableOffsets[Entry + 1] : Limit - Tree;
				TSharedPtr<FJsonObject> Variables;
				if (!RE2UE::ReadMotionUserVariables(Bytes.Slice(int32(Tree), int32(VariableEnd)), Source, Variables, Error, VariableOffsets[Entry]))
				{
					return false;
				}
				Values.Add(MakeShared<FJsonValueObject>(Variables));
			}
			DecodedSections->SetArrayField(Names[I], Values);
			continue;
		}
		else if (I == 17)
		{
			if (!C.Range(C.P, Count, 20, TEXT("prefab references")))
			{
				return false;
			}
			for (uint32 Entry = 0; Entry < Count && R.Ok(); ++Entry)
			{
				auto Reference = MakeShared<FJsonObject>();
				FString GuidBytes;
				for (int32 Byte = 0; Byte < 16; ++Byte)
				{
					GuidBytes += FString::Printf(TEXT("%02x"), C.Get<uint8>(TEXT("prefab reference GUID")));
				}
				Reference->SetStringField(TEXT("guid_bytes"), GuidBytes);
				const uint32 ValueCount = C.Get<uint32>(TEXT("prefab reference value count"));
				if (!C.Range(C.P, ValueCount, 4, TEXT("prefab reference values")))
				{
					return false;
				}
				FValues ReferenceValues;
				for (uint32 Value = 0; Value < ValueCount; ++Value)
				{
					ReferenceValues.Add(MakeShared<FJsonValueNumber>(C.Get<int32>(TEXT("prefab reference value"))));
				}
				Reference->SetArrayField(TEXT("values"), ReferenceValues);
				Values.Add(MakeShared<FJsonValueObject>(Reference));
			}
		}
		if (!R.Ok())
		{
			return false;
		}
		if (Limit - C.P > 15)
		{
			return R.Fail(TEXT("BHVT auxiliary section"), C.P, TEXT("unconsumed data before next section"));
		}
		while (C.P < Limit)
		{
			if (C.Get<uint8>(TEXT("BHVT auxiliary padding")) != 0)
			{
				return R.Fail(TEXT("BHVT auxiliary padding"), C.P - 1, TEXT("nonzero trailing data"));
			}
		}
		DecodedSections->SetArrayField(Names[I], Values);
	}
	Metadata->SetObjectField(TEXT("uninterpretedSections"), RawSections);
	Metadata->SetObjectField(TEXT("decodedSections"), DecodedSections);
	// Paths are length-delimited pools; an empty pool consists only of its zero count.
	C.End = Offsets[14];
	C.P = Offsets[13];
	FValues ResourcePool;
	const uint32 ResourceCount = C.Get<uint32>(TEXT("resource count"));
	if (ResourceCount)
	{
		const uint32 Characters = C.Get<uint32>(TEXT("resource pool length"));
		if (!C.Range(C.P, Characters, 2, TEXT("resource pool")) || !C.Range(C.P, ResourceCount, 2, TEXT("resource strings")))
		{
			return false;
		}
		const uint64 Limit = C.P + uint64(Characters) * 2;
		for (uint32 I = 0; I < ResourceCount && R.Ok(); ++I)
		{
			const FString Raw = C.Text(C.P, Limit);
			FString Path;
			if (!C.Resource(Raw, Path))
			{
				return false;
			}
			ResourcePool.Add(MakeShared<FJsonValueString>(Raw));
			C.P += uint64(Raw.Len() + 1) * 2;
		}
	}
	Metadata->SetArrayField(TEXT("resourcePathPool"), ResourcePool);
	TMap<uint32, int32> MapIndexes;
	FValues Maps, TransitionData;
	for (uint32 I = 0; I < MapCount; ++I)
	{
		const uint32 ID = R.Read<uint32>(Map + I * 8, TEXT("transition ID")), Index = R.Read<uint32>(Map + I * 8 + 4, TEXT("transition index"));
		if (Index >= DataCount || MapIndexes.Contains(ID))
		{
			return R.Fail(TEXT("transition map"), Map + I * 8, TEXT("invalid index or duplicate ID"));
		}
		MapIndexes.Add(ID, Index);
		Maps.Add(MakeShared<FJsonValueArray>(Numbers({ID, Index})));
	}
	C.End = Bytes.Num();
	C.P = Data;
	for (uint32 I = 0; I < DataCount; ++I)
	{
		// Forty-byte records are verified. DD2 semantic field positions are not inferred from other games.
		TransitionData.Add(MakeShared<FJsonValueArray>(Numbers(C.Words(TransitionWords))));
	}
	Metadata->SetArrayField(TEXT("transitionMap"), Maps);
	Metadata->SetArrayField(TEXT("transitionDataWords"), TransitionData);
	if (bMotionContainer)
	{
		Metadata->SetNumberField(TEXT("startTransitionDataIndex"), R.Read<uint32>(bCompactHeader ? 56 : 64, TEXT("start transition index")));
	}
	struct FActionReference
	{
		FString Section;
		int32 ObjectIndex, InstanceIndex;
	};
	TMap<uint32, TArray<FActionReference>> ActionIndexes;
	for (const TCHAR* SectionName : {TEXT("action"), TEXT("staticAction")})
	{
		const auto ActionSection = Sections->GetObjectField(SectionName);
		const auto& Objects = ActionSection->GetArrayField(TEXT("objects"));
		const auto& Instances = ActionSection->GetArrayField(TEXT("instances"));
		for (int32 I = 0; I < Objects.Num(); ++I)
		{
			const int32 InstanceIndex = int32(Objects[I]->AsNumber());
			const auto Fields = Instances[InstanceIndex]->AsObject()->GetObjectField(TEXT("fields"));
			double ID;
			// RE4 and historical Wilds dumps name the same serialized base-action field v1_ID.
			// Keep the original schema field name in JSON; only resolve its graph identity here.
			if (!Fields->TryGetNumberField(TEXT("ID"), ID) && !((BehaviorVersion == 41 || bRe4Motion) && Fields->TryGetNumberField(TEXT("v1_ID"), ID)))
			{
				return R.Fail(TEXT("action ID"), Offsets[1], TEXT("action object has no serialized ID"));
			}
			ActionIndexes.FindOrAdd(uint32(ID)).Add({SectionName, I, InstanceIndex});
		}
	}
	TMap<uint32, int32> ActionUses;
	auto CheckReference = [&](uint32 Reference, const TCHAR* Dynamic, const TCHAR* Static) -> bool
	{
		const uint16 Index = uint16(Reference);
		if (Index == MAX_uint16)
		{
			return true;
		}
		const uint8 Kind = uint8(Reference >> 24);
		if ((Kind != 0 && Kind != 64) || Index >= Sections->GetObjectField(Kind == 64 ? Static : Dynamic)->GetArrayField(TEXT("objects")).Num())
		{
			return R.Fail(TEXT("BHVT object reference"), Offsets[0], TEXT("invalid object index or section kind"));
		}
		return true;
	};
	FValues NodeValues;
	for (auto& Node : C.Parsed.Nodes)
	{
		TArray<FString> Parts;
		TSet<uint64> Seen;
		const FREMotionFsmNode* Ancestor = &Node;
		while (Ancestor)
		{
			if (Seen.Contains(Ancestor->ID))
			{
				return R.Fail(TEXT("node hierarchy"), Offsets[0], TEXT("parent cycle"));
			}
			Seen.Add(Ancestor->ID);
			Parts.Insert(Ancestor->Name, 0);
			if (uint32(Ancestor->ParentID) == MAX_uint32)
			{
				break;
			}
			const int32* Parent = NodeIndexes.Find(Ancestor->ParentID);
			if (!Parent)
			{
				return R.Fail(TEXT("node parent"), Offsets[0], TEXT("missing parent identity"));
			}
			Ancestor = &C.Parsed.Nodes[*Parent];
		}
		Node.Path = FString::Join(Parts, TEXT("/"));
		Node.Data->SetStringField(TEXT("path"), Node.Path);
		const int32 Selector = Node.Data->GetIntegerField(TEXT("selector"));
		if (Selector < -1 || Selector >= Sections->GetObjectField(TEXT("selector"))->GetArrayField(TEXT("objects")).Num() ||
		    !CheckReference(uint32(Node.Data->GetNumberField(TEXT("selectorCondition"))), TEXT("conditions"), TEXT("staticConditions")))
		{
			return R.Fail(TEXT("selector"), Offsets[0], TEXT("invalid selector or selector condition"));
		}
		for (const auto& Caller : Node.Data->GetArrayField(TEXT("selectorCallers")))
		{
			if (!CheckReference(uint32(Caller->AsNumber()), TEXT("selectorCaller"), TEXT("staticSelectorCaller")))
			{
				return false;
			}
		}
		for (const auto& Child : Node.Data->GetArrayField(TEXT("children")))
		{
			if (!CheckReference(uint32(Child->AsArray()[2]->AsNumber()), TEXT("conditions"), TEXT("staticConditions")))
			{
				return false;
			}
		}
		for (const bool bEntry : {false, true})
		{
			for (const auto& StateValue : Node.Data->GetArrayField(bEntry ? TEXT("transitions") : TEXT("states")))
			{
				const auto State = StateValue->AsObject();
				const auto& Target = State->GetArrayField(bEntry ? TEXT("start") : TEXT("target"));
				const uint64 TargetID = uint64(uint32(Target[0]->AsNumber())) | (uint64(uint32(Target[1]->AsNumber())) << 32);
				if (!(bEntry && uint32(TargetID) == MAX_uint32) && (!NodeIndexes.Contains(TargetID) || (bEntry && !Node.Children.Contains(TargetID))))
				{
					return R.Fail(TEXT("state target"), Offsets[0], TEXT("target node missing or entry is not a child"));
				}
				if (!CheckReference(uint32(State->GetNumberField(TEXT("condition"))), TEXT("conditions"), TEXT("staticConditions")))
				{
					return false;
				}
				for (const auto& Event : State->GetArrayField(TEXT("events")))
				{
					if (!CheckReference(uint32(Event->AsNumber()), TEXT("transitionEvent"), TEXT("staticTransitionEvent")))
					{
						return false;
					}
				}
				if (!bEntry)
				{
					const uint32 MapID = uint32(State->GetNumberField(TEXT("mapId")));
					if (bMotionContainer && MapID != 0 && !MapIndexes.Contains(MapID))
					{
						return R.Fail(TEXT("state transition map"), Offsets[0], TEXT("unknown transition map ID"));
					}
				}
			}
		}
		for (const auto& StateValue : Node.Data->GetArrayField(TEXT("allStates")))
		{
			const auto& State = StateValue->AsArray();
			const uint64 Target = uint64(uint32(State[0]->AsNumber())) | (uint64(uint32(State[3]->AsNumber())) << 32);
			const uint32 MapID = uint32(State[2]->AsNumber());
			const bool bMissingMap = bMotionContainer && MapID != 0 && !MapIndexes.Contains(MapID);
			if (bDmc5 && bMissingMap) C.Parsed.UnresolvedTransitionMaps.AddUnique(MapID);
			if (!NodeIndexes.Contains(Target) || (!bDmc5 && bMissingMap) ||
			    !CheckReference(uint32(State[1]->AsNumber()), TEXT("conditions"), TEXT("staticConditions")))
			{
				return R.Fail(TEXT("all-state transition"), Offsets[0], TEXT("invalid node, map or condition reference"));
			}
		}
		for (uint64 ChildID : Node.Children)
		{
			const int32* Child = NodeIndexes.Find(ChildID);
			if (!Child || C.Parsed.Nodes[*Child].ParentID != Node.ID)
			{
				return R.Fail(TEXT("child reference"), Offsets[0], TEXT("missing child or inconsistent parent"));
			}
		}
		FValues BoundActions, BoundReferences;
		for (const auto& Action : Node.Data->GetArrayField(TEXT("actions")))
		{
			const uint32 ID = uint32(Action->AsArray()[0]->AsNumber());
			const auto* Candidates = ActionIndexes.Find(ID);
			const int32 Occurrence = ActionUses.FindOrAdd(ID)++;
			if (!Candidates || !Candidates->IsValidIndex(Occurrence))
			{
				return R.Fail(TEXT("action reference"), Offsets[0], TEXT("no matching serialized action object"));
			}
			const FActionReference& Bound = (*Candidates)[Occurrence];
			BoundActions.Add(MakeShared<FJsonValueNumber>(Bound.Section == TEXT("action") ? Bound.ObjectIndex : INDEX_NONE));
			auto Reference = MakeShared<FJsonObject>();
			Reference->SetStringField(TEXT("section"), Bound.Section);
			Reference->SetNumberField(TEXT("objectIndex"), Bound.ObjectIndex);
			Reference->SetNumberField(TEXT("instanceIndex"), Bound.InstanceIndex);
			BoundReferences.Add(MakeShared<FJsonValueObject>(Reference));
		}
		Node.Data->SetArrayField(TEXT("actionObjectIndexes"), BoundActions);
		Node.Data->SetArrayField(TEXT("actionReferences"), BoundReferences);
		NodeValues.Add(MakeShared<FJsonValueObject>(Node.Data));
	}
	Metadata->SetArrayField(TEXT("nodes"), NodeValues);
	if (bDmc5) Metadata->SetArrayField(TEXT("unresolvedTransitionMaps"), Numbers(C.Parsed.UnresolvedTransitionMaps));
	C.Parsed.Metadata = Metadata;
	if (!R.Ok())
	{
		return false;
	}
	Out = MoveTemp(C.Parsed);
	return true;
}

bool RE2UE::ReadMotfsm(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionFsm& Out, FString& Error, const FString& Game)
{
	return ReadFsm(Bytes, Source, 0, Game, Out, Error);
}

bool RE2UE::ReadFsmv2(TConstArrayView<uint8> Bytes, const FString& Source, uint32 Version, const FString& Game, FREMotionFsm& Out, FString& Error)
{
	return ReadFsm(Bytes, Source, Version, Game, Out, Error);
}

bool RE2UE::ReadRe9FsmUser(TConstArrayView<uint8> Bytes, const FString& Source, TSharedPtr<FJsonObject>& Object, TArray<FString>& Resources, FString& Error)
{
	FFsmReader C(Bytes, Source, Error);
	auto& R = C.R;
	const uint32 Count = R.Read<uint32>(4, TEXT("resource count"));
	const uint64 Table = R.Read<uint64>(16, TEXT("resource table")), Base = R.Read<uint64>(32, TEXT("RSZ offset"));
	if (R.Read<uint32>(0, TEXT("USER magic")) != 0x525355 || R.Read<uint32>(8, TEXT("USER reference count")) != 0 || Base > uint64(Bytes.Num()) || Table < 48 || Table > Base ||
	    Count > (Base - Table) / 8)
	{
		return R.Fail(TEXT("FSM userdata"), 0, TEXT("invalid USER3 header or unsupported nested USER table"));
	}
	FValues Paths;
	for (uint32 I = 0; I < Count; ++I)
	{
		const uint64 At = R.Read<uint64>(Table + 8 * I, TEXT("resource path offset"));
		if (At < Table + uint64(Count) * 8 || At >= Base)
		{
			return R.Fail(TEXT("resource path offset"), At, TEXT("outside USER3 resource pool"));
		}
		FString Raw = C.Text(At, Base), Path;
		if (!R.Ok() || !C.Resource(Raw, Path))
		{
			return false;
		}
		Paths.Add(MakeShared<FJsonValueString>(Raw));
	}
	const auto& Schema = SchemaFor(false, false, TEXT("RE9"));
	if (!Schema.Error.IsEmpty())
	{
		Error = Schema.Error;
		return false;
	}
	Object = C.Rsz(Base, Bytes.Num(), Schema);
	if (!Object)
	{
		return false;
	}
	Object->SetArrayField(TEXT("resourcePathPool"), Paths);
	Resources = MoveTemp(C.Parsed.ResourcePaths);
	return true;
}
