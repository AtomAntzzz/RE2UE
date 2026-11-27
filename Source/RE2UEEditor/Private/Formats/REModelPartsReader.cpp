#include "REModelPartsReader.h"
#include "REBinaryReader.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	struct FModelPartsField
	{
		FString Name;
		uint32 Size = 0, Align = 1;
		bool bArray = false, bString = false;
	};
	struct FLayout
	{
		FString Name;
		TArray<FModelPartsField> Fields;
	};
	struct FSchema
	{
		TMap<uint64, FLayout> Types;
		FString Error;
		explicit FSchema(const TCHAR* Filename)
		{
			FString Text;
			TSharedPtr<FJsonObject> Json;
			const FString Path = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Config/RSZ") / Filename;
			if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json))
			{
				Error = TEXT("Could not load exact RSZ schema: ") + Path;
				return;
			}
			for (const auto& Pair : Json->Values)
			{
				FString Id, Crc;
				FString(Pair.Key).Split(TEXT(":"), &Id, &Crc);
				const auto& J = Pair.Value->AsObject();
				FLayout Layout;
				Layout.Name = J->GetStringField(TEXT("name"));
				for (const auto& V : J->GetArrayField(TEXT("fields")))
				{
					const auto& F = V->AsObject();
					FModelPartsField Field;
					Field.Name = F->GetStringField(TEXT("name"));
					Field.Size = F->GetIntegerField(TEXT("size"));
					Field.Align = F->GetIntegerField(TEXT("align"));
					Field.bArray = F->GetBoolField(TEXT("array"));
					const FString Kind = F->GetStringField(TEXT("type"));
					Field.bString = Kind == TEXT("String") || Kind == TEXT("Resource");
					if (!Field.Size || !FMath::IsPowerOfTwo(Field.Align))
					{
						Error = TEXT("Invalid model-parts schema field");
						return;
					}
					Layout.Fields.Add(MoveTemp(Field));
				}
				Types.Add((FCString::Strtoui64(*Id, nullptr, 16) << 32) | FCString::Strtoui64(*Crc, nullptr, 16), MoveTemp(Layout));
			}
		}
	};
	struct FValue
	{
		TArray<uint64> Offsets;
		FString String;
	};
	struct FInstance
	{
		FString Name, External;
		TMap<FString, FValue> Fields;
	};
	struct FDocument
	{
		FREBinaryReader R;
		TArray<FInstance> Instances;
		TArray<int32> Objects;
		uint64 Base = 0;
		uint32 Count = 0;
		bool bPfb = false;
		FDocument(TConstArrayView<uint8> Bytes, const FString& Source, FString& Error) : R(Bytes, Source, Error) {}
		bool Read(TConstArrayView<uint8> Bytes, const TCHAR* RequiredType = nullptr, bool bChainOwner = false)
		{
			const uint32 Magic = R.Read<uint32>(0, TEXT("container magic"));
			bPfb = Magic == 0x00424650;
			if (Magic != 0x00525355 && !bPfb)
			{
				return R.Fail(TEXT("container"), 0, TEXT("expected USER3 or PFB18"));
			}
			Base = R.Read<uint64>(bPfb ? 48 : 32, TEXT("RSZ offset"));
			if (!R.Range(Base, 1, 48, TEXT("RSZ header")) || R.Read<uint32>(Base, TEXT("magic")) != 0x005a5352 || R.Read<uint32>(Base + 4, TEXT("version")) != 16)
			{
				return R.Fail(TEXT("RSZ"), Base, TEXT("expected RSZ16"));
			}
			Count = R.Read<uint32>(Base + 12, TEXT("instance count"));
			const uint32 ObjectCount = R.Read<uint32>(Base + 8, TEXT("object count")), ExternalCount = R.Read<uint32>(Base + 16, TEXT("external count"));
			auto Relative = [&](uint64 At, const TCHAR* Name)
			{
				const uint64 Offset = R.Read<uint64>(At, Name);
				if (Offset > uint64(Bytes.Num()) - Base)
				{
					R.Fail(Name, At, TEXT("relative offset outside RSZ container"));
					return Base;
				}
				return Base + Offset;
			};
			const uint64 Info = Relative(Base + 24, TEXT("instance info")), Data = Relative(Base + 32, TEXT("instance data")), External = Relative(Base + 40, TEXT("externals"));
			if (!Count || Info < Base + 48 || Data < Info + uint64(Count) * 8)
			{
				return R.Fail(TEXT("RSZ layout"), Base, TEXT("empty instances or overlapping tables/data"));
			}
			if (!Count || !R.Range(Info, Count, 8, TEXT("instance info")) || !R.Range(Base + 48, ObjectCount, 4, TEXT("objects")) || !R.Range(External, ExternalCount, 16, TEXT("externals")) ||
			    !R.Range(Data, 0, 1, TEXT("data")))
			{
				return false;
			}
			static const FSchema ModelPartsSchema(TEXT("OnimushaModelParts.json"));
			static const FSchema OwnerSchema(TEXT("ChainOwners.json"));
			const FSchema& Schema = bChainOwner ? OwnerSchema : ModelPartsSchema;
			if (!Schema.Error.IsEmpty())
			{
				return R.Fail(TEXT("schema"), 0, *Schema.Error);
			}
			if (RequiredType)
			{
				TSet<uint32> RequiredIds;
				for (const auto& Pair : Schema.Types)
				{
					if (Pair.Value.Name == RequiredType)
					{
						RequiredIds.Add(uint32(Pair.Key >> 32));
					}
				}
				bool bFound = false;
				for (uint32 I = 1; I < Count; ++I)
				{
					const uint64 Key = (uint64(R.Read<uint32>(Info + I * 8, TEXT("type"))) << 32) | R.Read<uint32>(Info + I * 8 + 4, TEXT("CRC"));
					if (RequiredIds.Contains(uint32(Key >> 32)))
					{
						bFound = true;
					}
				}
				if (!bFound)
				{
					return true;
				}
			}
			Instances.SetNum(Count);
			for (uint32 I = 0; I < ExternalCount; ++I)
			{
				const uint32 Id = R.Read<uint32>(External + I * 16, TEXT("external ID"));
				if (!Id || Id >= Count || !Instances[Id].External.IsEmpty())
				{
					return R.Fail(TEXT("external ID"), External + I * 16, TEXT("invalid or duplicate external"));
				}
				const uint64 Path = Relative(External + I * 16 + 8, TEXT("external path"));
				Instances[Id].External = R.String(Path, true, TEXT("external resource"));
				if (!R.Ok())
				{
					return false;
				}
			}
			uint64 Cursor = Data;
			for (uint32 I = 1; I < Count; ++I)
			{
				const uint32 Type = R.Read<uint32>(Info + I * 8, TEXT("type")), CRC = R.Read<uint32>(Info + I * 8 + 4, TEXT("CRC"));
				const FLayout* Layout = Schema.Types.Find((uint64(Type) << 32) | CRC);
				if (!Layout)
				{
					return R.Fail(TEXT("exact schema"), Info + I * 8, *FString::Printf(TEXT("unsupported RSZ type %08x / CRC %08x"), Type, CRC));
				}
				auto& Instance = Instances[I];
				Instance.Name = Layout->Name;
				if (!Instance.External.IsEmpty())
				{
					continue;
				}
				for (const auto& Field : Layout->Fields)
				{
					uint32 N = 1;
					if (Field.bArray)
					{
						Cursor = Align(Cursor, uint64(4));
						N = R.Read<uint32>(Cursor, TEXT("array length"));
						Cursor += 4;
					}
					if (!R.Range(Cursor, N, Field.Size, TEXT("array data")))
					{
						return false;
					}
					auto& Value = Instance.Fields.Add(Field.Name);
					for (uint32 A = 0; A < N; ++A)
					{
						Cursor = Align(Cursor, uint64(Field.Align));
						Value.Offsets.Add(Cursor);
						if (Field.bString)
						{
							const uint32 Length = R.Read<uint32>(Cursor, TEXT("string length"));
							Cursor += 4;
							if (!R.Range(Cursor, Length, 2, TEXT("string")))
							{
								return false;
							}
							if (Length && R.Read<uint16>(Cursor + (Length - 1) * 2, TEXT("terminator")) != 0)
							{
								return R.Fail(TEXT("string"), Cursor, TEXT("missing terminator"));
							}
							if (!Field.bArray)
							{
								Value.String = Length ? R.String(Cursor, true, TEXT("string")) : FString();
							}
							Cursor += uint64(Length) * 2;
						}
						else
						{
							if (!R.Range(Cursor, 1, Field.Size, TEXT("field")))
							{
								return false;
							}
							Cursor += Field.Size;
						}
					}
				}
			}
			if (!R.Ok() || Cursor != uint64(Bytes.Num()))
			{
				return R.Fail(TEXT("data extent"), Cursor, TEXT("schema did not consume the entire container"));
			}
			for (uint32 I = 0; I < ObjectCount; ++I)
			{
				const int32 Id = R.Read<int32>(Base + 48 + I * 4, TEXT("object ID"));
				if (Id <= 0 || Id >= int32(Count) || !Instances[Id].External.IsEmpty())
				{
					return R.Fail(TEXT("object ID"), Base + 48 + I * 4, TEXT("invalid local object"));
				}
				Objects.Add(Id);
			}
			return true;
		}
		const FInstance* Ref(int32 Id, const TCHAR* Name, bool bExternal = false)
		{
			if (!Instances.IsValidIndex(Id) || Id <= 0 || Instances[Id].Name != Name || Instances[Id].External.IsEmpty() == bExternal)
			{
				R.Fail(TEXT("object reference"), 0, TEXT("invalid model-parts reference or type"));
				return nullptr;
			}
			return &Instances[Id];
		}
		template <class T> T Scalar(const FInstance& I, const TCHAR* Field)
		{
			return R.Read<T>(I.Fields.FindChecked(Field).Offsets[0], Field);
		}
		TArray<int32> Refs(const FInstance& I, const TCHAR* Field)
		{
			TArray<int32> Out;
			for (uint64 At : I.Fields.FindChecked(Field).Offsets)
			{
				Out.Add(R.Read<int32>(At, Field));
			}
			return Out;
		}
	};
	FString Resource(FString Path)
	{
		Path.RemoveFromStart(TEXT("@"));
		Path.ReplaceInline(TEXT("\\"), TEXT("/"));
		Path.ToLowerInline();
		return Path;
	}
} // namespace

bool RE2UE::ReadChainOwner(TConstArrayView<uint8> Bytes, const FString& Source, const FString& MeshResource, TArray<FString>& References, FString& Error, bool bChain2)
{
	FDocument D(Bytes, Source, Error);
	const TCHAR* ChainType = bChain2 ? TEXT("via.motion.Chain2") : TEXT("via.motion.Chain");
	if (!D.Read(Bytes, ChainType, true))
	{
		return false;
	}
	if (!D.bPfb)
	{
		return D.R.Fail(TEXT("owner"), 0, TEXT("expected PFB18 game objects"));
	}
	if (D.Instances.IsEmpty())
	{
		// This mesh is in the candidate's resource table, but it declares no chain component.
		// Do not infer a universal default from a different prefab that does declare one.
		References.AddUnique(FString());
		return true;
	}
	const uint32 Count = D.R.Read<uint32>(4, TEXT("game-object count"));
	if (!D.R.Range(56, Count, 12, TEXT("game-object table")))
	{
		return false;
	}
	for (uint32 G = 0; G < Count; ++G)
	{
		const int32 First = D.R.Read<int32>(56 + G * 12, TEXT("object"));
		const int32 Components = D.R.Read<int32>(64 + G * 12, TEXT("component count"));
		if (First < 0 || Components < 0 || int64(First) + Components >= D.Objects.Num())
		{
			return D.R.Fail(TEXT("components"), 56 + G * 12, TEXT("invalid component range"));
		}
		int32 EnabledMeshes = 0;
		bool bMatches = false, bExternalTarget = false;
		TArray<FString> Chains;
		for (int32 C = 1; C <= Components; ++C)
		{
			const FInstance& I = D.Instances[D.Objects[First + C]];
			if (I.Name == TEXT("via.render.Mesh") && D.Scalar<uint8>(I, TEXT("Enabled")))
			{
				++EnabledMeshes;
				if (Resource(I.Fields.FindChecked(I.Fields.Contains(TEXT("Mesh")) ? TEXT("Mesh") : TEXT("v2")).String) == Resource(MeshResource))
				{
					bMatches = true;
					bExternalTarget |= D.Scalar<uint8>(I, TEXT("SharedSkeleton")) != 0;
				}
			}
			if (I.Name == ChainType && D.Scalar<uint8>(I, TEXT("Enabled")))
			{
				Chains.Add(Resource(I.Fields.FindChecked(bChain2 ? TEXT("v4") : TEXT("ChainAsset")).String));
				bExternalTarget |= D.Scalar<FGuid>(I, bChain2 ? TEXT("v29") : TEXT("ReduceParentObject")).IsValid();
			}
		}
		if (bMatches)
		{
			if (EnabledMeshes != 1 || Chains.Num() > 1 || bExternalTarget)
			{
				return D.R.Fail(TEXT("chain owner"), 56 + G * 12, TEXT("multiple active components or external target on the mesh owner"));
			}
			References.AddUnique(Chains.IsEmpty() ? FString() : Chains[0]);
		}
	}
	return D.R.Ok();
}

bool RE2UE::ReadModelPartsOwner(TConstArrayView<uint8> Bytes, const FString& Source, const FString& MeshResource, TArray<FString>& Infos, FString& Error)
{
	Infos.Reset();
	FDocument D(Bytes, Source, Error);
	if (!D.Read(Bytes, TEXT("ace.model_parts_manager.ModelPartsManager2")))
	{
		return false;
	}
	if (!D.bPfb)
	{
		return D.R.Fail(TEXT("owner"), 0, TEXT("only PFB18 model-parts owners supported"));
	}
	if (D.Instances.IsEmpty())
	{
		return true;
	}
	const uint32 N = D.R.Read<uint32>(4, TEXT("game-object count"));
	if (!D.R.Range(56, N, 12, TEXT("game-object table")))
	{
		return false;
	}
	for (uint32 G = 0; G < N; ++G)
	{
		const int32 First = D.R.Read<int32>(56 + G * 12, TEXT("object")), Count = D.R.Read<int32>(64 + G * 12, TEXT("component count"));
		if (First < 0 || Count < 0 || int64(First) + Count >= D.Objects.Num())
		{
			return D.R.Fail(TEXT("components"), 56 + G * 12, TEXT("invalid component range"));
		}
		bool bMatch = MeshResource.IsEmpty();
		for (int32 C = 1; C <= Count; ++C)
		{
			const auto& I = D.Instances[D.Objects[First + C]];
			if (I.Name == TEXT("via.render.Mesh") && Resource(I.Fields.FindChecked(TEXT("v2")).String) == Resource(MeshResource))
			{
				bMatch = true;
			}
		}
		if (!bMatch)
		{
			continue;
		}
		for (int32 C = 1; C <= Count; ++C)
		{
			const auto& I = D.Instances[D.Objects[First + C]];
			if (I.Name != TEXT("ace.model_parts_manager.ModelPartsManager2") || !D.Scalar<uint8>(I, TEXT("Enabled")))
			{
				continue;
			}
			const auto Holders = D.Refs(I, TEXT("_Holders"));
			if (Holders.Num() != 1)
			{
				return D.R.Fail(TEXT("holders"), 0, TEXT("multiple model-parts assets require runtime selection"));
			}
			const auto* Holder = D.Ref(Holders[0], TEXT("ace.model_parts_manager.ModelPartsManager2.AssetHolder"));
			if (!Holder)
			{
				return false;
			}
			if (D.Scalar<int32>(*Holder, TEXT("_Id")) != 0)
			{
				return D.R.Fail(TEXT("holder ID"), 0, TEXT("non-default model-parts asset selection is unsupported"));
			}
			const auto* Info = D.Ref(D.Scalar<int32>(*Holder, TEXT("_Data")), TEXT("ace.user_data.ModelPartsInfo2"), true);
			if (!Info)
			{
				return false;
			}
			Infos.AddUnique(Info->External);
		}
	}
	return D.R.Ok();
}
bool RE2UE::ReadModelPartsInfo(TConstArrayView<uint8> Bytes, const FString& Source, FREModelPartsInfo& Out, FString& Error)
{
	Out = {};
	FDocument D(Bytes, Source, Error);
	if (!D.Read(Bytes))
	{
		return false;
	}
	if (D.Objects.Num() != 1)
	{
		return D.R.Fail(TEXT("root"), 0, TEXT("expected one model-parts info root"));
	}
	const auto* Root = D.Ref(D.Objects[0], TEXT("ace.user_data.ModelPartsInfo2"));
	if (!Root)
	{
		return false;
	}
	const auto* Defs = D.Ref(D.Scalar<int32>(*Root, TEXT("_PartsGroupDefinitions")), TEXT("ace.user_data.ModelPartsGroupDefinitions"), true);
	if (!Defs)
	{
		return false;
	}
	Out.Definitions = Defs->External;
	const FInstance* Default = nullptr;
	for (int32 Id : D.Refs(*Root, TEXT("_Conditions")))
	{
		const auto* C = D.Ref(Id, TEXT("ace.model_parts_manager.cConditionInfo"));
		if (!C)
		{
			return false;
		}
		if (D.Scalar<uint8>(*C, TEXT("_IsDefault")))
		{
			if (Default)
			{
				return D.R.Fail(TEXT("default"), 0, TEXT("conflicting default conditions"));
			}
			Default = C;
		}
	}
	if (!Default)
	{
		return D.R.Fail(TEXT("default"), 0, TEXT("no declared default condition"));
	}
	// Only the observed default condition change type1 is supported; no runtime transitions.
	if (D.Scalar<int32>(*Default, TEXT("_ChangeType")) != 1)
	{
		return D.R.Fail(TEXT("change type"), 0, TEXT("unsupported default condition change type"));
	}
	TSet<FGuid> Groups;
	for (int32 Id : D.Refs(*Default, TEXT("_GroupConditions")))
	{
		const auto* C = D.Ref(Id, TEXT("ace.model_parts_manager.cGroupCondition"));
		if (!C)
		{
			return false;
		}
		FREModelPartRule Rule;
		Rule.Group = D.Scalar<FGuid>(*C, TEXT("_GroupId"));
		Rule.bAllInvisible = D.Scalar<uint8>(*C, TEXT("_OptionFlagAllInvisible")) != 0;
		if (Groups.Contains(Rule.Group))
		{
			return D.R.Fail(TEXT("group rule"), 0, TEXT("duplicate group in default condition"));
		}
		Groups.Add(Rule.Group);
		for (uint64 At : C->Fields.FindChecked(TEXT("_SetIds")).Offsets)
		{
			Rule.Sets.Add(D.R.Read<FGuid>(At, TEXT("set ID")));
		}
		Out.DefaultRules.Add(MoveTemp(Rule));
	}
	return D.R.Ok();
}
bool RE2UE::ReadModelPartDefinitions(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FREModelPart>& Out, FString& Error)
{
	Out.Reset();
	FDocument D(Bytes, Source, Error);
	if (!D.Read(Bytes))
	{
		return false;
	}
	if (D.Objects.Num() != 1)
	{
		return D.R.Fail(TEXT("root"), 0, TEXT("expected one definitions root"));
	}
	const auto* Root = D.Ref(D.Objects[0], TEXT("ace.user_data.ModelPartsGroupDefinitions"));
	if (!Root)
	{
		return false;
	}
	for (int32 Id : D.Refs(*Root, TEXT("_PartsInfos")))
	{
		const auto* P = D.Ref(Id, TEXT("ace.model_parts_manager.cPartsInfo"));
		if (!P)
		{
			return false;
		}
		FREModelPart Part;
		Part.Part = D.Scalar<int32>(*P, TEXT("_PartsNo"));
		Part.Group = D.Scalar<FGuid>(*P, TEXT("_GroupId"));
		Part.Set = D.Scalar<FGuid>(*P, TEXT("_PartsSetId"));
		if (Part.Part < 0 || Part.Part > 255)
		{
			return D.R.Fail(TEXT("part ID"), 0, TEXT("part ID outside source group-byte range"));
		}
		Out.Add(Part);
	}
	return D.R.Ok();
}
bool RE2UE::ResolveModelPartDefaults(const FREModelPartsInfo& Info, const TArray<FREModelPart>& Parts, TMap<int32, bool>& Out, FString& Error)
{
	Out.Reset();
	TSet<int32> Seen;
	for (const auto& Part : Parts)
	{
		if (Seen.Contains(Part.Part))
		{
			Error = TEXT("Duplicate model-parts definition for one source part");
			return false;
		}
		Seen.Add(Part.Part);
		const auto* Rule = Info.DefaultRules.FindByPredicate([&](const auto& R) { return R.Group == Part.Group; });
		if (Rule)
		{
			Out.Add(Part.Part, !Rule->bAllInvisible && Rule->Sets.Contains(Part.Set));
		}
	}
	return true;
}
bool RE2UE::ReadModelPartsDependencies(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FString>& Out, FString& Error)
{
	Out.Reset();
	FREBinaryReader R(Bytes, Source, Error);
	const uint32 Magic = R.Read<uint32>(0, TEXT("magic"));
	if (Magic == 0x00424650)
	{
		return ReadModelPartsOwner(Bytes, Source, FString(), Out, Error);
	}
	if (Magic != 0x00525355)
	{
		return R.Fail(TEXT("container"), 0, TEXT("expected USER3 or PFB18"));
	}
	FDocument D(Bytes, Source, Error);
	if (!D.Read(Bytes, TEXT("ace.user_data.ModelPartsInfo2")))
	{
		return false;
	}
	if (D.Instances.IsEmpty())
	{
		return true;
	}
	FREModelPartsInfo Info;
	if (!ReadModelPartsInfo(Bytes, Source, Info, Error))
	{
		return false;
	}
	Out.Add(Info.Definitions);
	return true;
}
