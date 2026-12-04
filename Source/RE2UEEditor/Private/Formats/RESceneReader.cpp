#include "RESceneReader.h"
#include "Operations/REGroomOwnerPreparation.h"
#include "Import/RECoordinates.h"
#include "REBinaryReader.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	constexpr uint32 GameObjectType = 0xc902a417, TransformType = 0xdfac3046, MeshType = 0xbe980941, FolderType = 0xaea2d9cc;
	constexpr uint32 PointLightType = 0xb4370344, SpotLightType = 0x08d6f0e8, ProjectionSpotLightType = 0x6c397362, DirectionalLightType = 0x47a4237d;
	constexpr uint32 CapsuleSpotType = 0x63242592, AreaLightType = 0x75937f34;
	bool IsLight(uint32 Type, bool bRE9)
	{
		return Type == PointLightType || Type == SpotLightType || Type == ProjectionSpotLightType || Type == DirectionalLightType || (bRE9 && (Type == CapsuleSpotType || Type == AreaLightType));
	}
	struct FSceneField
	{
		uint32 Size, Alignment;
		bool bArray, bString;
	};
	struct FSceneType
	{
		FString Name;
		// Exact older light schemas omit NotBeautyIntensityScale before the local-light fields.
		int32 LightFieldOffset = 0;
		// Wilds also omits InfluenceRadiusTail before custom attenuation.
		int32 LightAttenuationOffset = 0;
		TArray<FSceneField> Fields;
		TMap<uint32, TSet<FString>> RecordHashes;
		bool bPreserveBytes = false;
	};
	struct FSceneSchema
	{
		TMap<uint64, FSceneType> Types;
		FString Error;
		FSceneSchema()
		{
#include "Formats/RE9SceneSchema.inl"
			for (const auto& Layout : Layouts)
			{
				auto& Type = Types.Add(Layout.Key);
				Type.Name = Layout.Name;
				Type.bPreserveBytes = Layout.Historical;
				for (uint8 Field : Layout.Fields) Type.Fields.Add(FieldShapes[Field]);
			}
		}
		FSceneSchema(std::initializer_list<const TCHAR*> Filenames)
		{
			for (const TCHAR* Filename : Filenames)
			{
				FString Text;
				TSharedPtr<FJsonObject> Json;
				const FString Path = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Config/RSZ") / Filename;
				if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json))
				{
					Error = TEXT("Could not load the bundled scene schema: ") + Path;
					return;
				}
				for (const auto& Pair : Json->Values)
				{
					const auto& J = Pair.Value->AsObject();
					FSceneType Type;
					Type.Name = J->GetStringField(TEXT("name"));
					J->TryGetBoolField(TEXT("preserveBytes"), Type.bPreserveBytes);
					J->TryGetNumberField(TEXT("lightFieldOffset"), Type.LightFieldOffset);
					J->TryGetNumberField(TEXT("lightAttenuationOffset"), Type.LightAttenuationOffset);
					for (const auto& Field : J->GetArrayField(TEXT("fields")))
					{
						const auto& F = Field->AsArray();
						if (F.Num() != 4 || F[0]->AsNumber() < 1 || F[1]->AsNumber() < 1 || !FMath::IsPowerOfTwo(uint32(F[1]->AsNumber())))
						{
							Error = TEXT("Invalid bundled scene schema field: ") + Type.Name;
							return;
						}
						Type.Fields.Add({uint32(F[0]->AsNumber()), uint32(F[1]->AsNumber()), F[2]->AsNumber() != 0, F[3]->AsNumber() != 0});
					}
					const TSharedPtr<FJsonObject>* Hashes;
					if (J->TryGetObjectField(TEXT("recordHashes"), Hashes))
					{
						for (const auto& Group : (*Hashes)->Values)
						{
							auto& Set = Type.RecordHashes.Add(FCString::Atoi(*Group.Key));
							for (const auto& Hash : Group.Value->AsArray()) Set.Add(Hash->AsString());
						}
					}
					const uint32 Id = FCString::Strtoui64(*Pair.Key, nullptr, 16);
					for (const auto& CRC : J->GetArrayField(TEXT("crcs")))
					{
						Types.Add((uint64(Id) << 32) | FCString::Strtoui64(*CRC->AsString(), nullptr, 16), Type);
					}
				}
			}
		}
	};
	struct FSceneInstance
	{
		uint32 Type = 0;
		bool bStaticSpeedTree = false, bDmc5Chain = false;
		const FSceneType* Layout = nullptr;
		TArray<uint64> Fields;
		TMap<int32, FString> Strings;
	};

	bool ScenePath(FString& Path, const TCHAR* Extension, FREBinaryReader& R)
	{
		Path.RemoveFromStart(TEXT("@"));
		Path.ReplaceInline(TEXT("\\"), TEXT("/"));
		Path.ToLowerInline();
		if (Path.IsEmpty())
		{
			return true;
		}
		TArray<FString> Parts;
		Path.ParseIntoArray(Parts, TEXT("/"));
		if (Path.StartsWith(TEXT("/")) || Path.Contains(TEXT(":")) || Parts.Contains(TEXT("..")) || !Path.EndsWith(FString(TEXT(".")) + Extension))
		{
			return R.Fail(TEXT("resource path"), 0, *Path);
		}
		return true;
	}
} // namespace

bool RE2UE::ReadScene(TConstArrayView<uint8> Bytes, const FString& Source, FREScene& Out, FString& Error, const TAtomic<bool>* Cancel, bool bRE9)
{
	Out = {};
	if (Cancel && Cancel->Load()) return false;
	FREScene Scene;
	FREBinaryReader R(Bytes, Source, Error);
	const bool bDmc5Prefab = Source.EndsWith(TEXT(".pfb.16")) || Source.EndsWith(TEXT(".pfb.16.x64"));
	const bool bRe4Prefab = Source.EndsWith(TEXT(".pfb.17")) || Source.EndsWith(TEXT(".pfb.17.x64")) || Source.EndsWith(TEXT(".pfb.17.stm"));
	const bool bRE9Prefab = bRE9 && (Source.EndsWith(TEXT(".pfb.18")) || Source.EndsWith(TEXT(".pfb.18.x64")));
	const bool bGroomPrefab = bRE9Prefab || (Source.EndsWith(TEXT(".pfb.18")) && IsPragmataGroomPrefab(Source));
	const bool bPrefab = bDmc5Prefab || bRe4Prefab || bGroomPrefab;
	const bool bRe4 = bRe4Prefab || Source.EndsWith(TEXT(".scn.20")) || Source.EndsWith(TEXT(".scn.20.x64"));
	const bool bDmc5 = bDmc5Prefab || Source.EndsWith(TEXT(".scn.19"));
	const uint32 HeaderSize = bDmc5Prefab ? 40 : bPrefab ? 56 : 64;
	const uint32 ObjectStride = bPrefab ? 12 : 32;
	if (!R.Range(0, 1, HeaderSize, TEXT("scene header")))
	{
		return false;
	}
	if ((bRE9 && !bRE9Prefab && !Source.EndsWith(TEXT(".scn.21"))) || (!bDmc5 && !bRe4 && !bGroomPrefab && !Source.EndsWith(TEXT(".scn.21"))) || R.Read<uint32>(0, TEXT("magic")) != (bPrefab ? 0x00424650u : 0x004e4353u))
	{
		return R.Fail(TEXT("scene profile"), 0, TEXT("expected SCN19/20/21, PFB16/17 or a supported PFB18 with matching magic"));
	}
	const uint32 Objects = R.Read<uint32>(4, TEXT("objects")), Folders = bPrefab ? 0 : R.Read<uint32>(12, TEXT("folders"));
	const uint64 FolderTable = bPrefab ? 0 : R.Read<uint64>(24, TEXT("folder table")), Base = R.Read<uint64>(HeaderSize - 8, TEXT("RSZ offset"));
	if (!R.Range(HeaderSize, Objects, ObjectStride, TEXT("object table")) || !R.Range(FolderTable, Folders, 8, TEXT("folder table")) || !R.Range(Base, 1, 48, TEXT("RSZ header")))
	{
		return false;
	}
	if (R.Read<uint32>(Base, TEXT("RSZ magic")) != 0x005a5352 || R.Read<uint32>(Base + 4, TEXT("RSZ version")) != (bDmc5 ? 8u : 16u))
	{
		return R.Fail(TEXT("RSZ header"), Base, TEXT("RSZ version does not match scene profile"));
	}
	const uint32 ObjectCount = R.Read<uint32>(Base + 8, TEXT("object count")), InstanceCount = R.Read<uint32>(Base + 12, TEXT("instance count"));
	const uint32 ExternalCount = R.Read<uint32>(Base + 16, TEXT("external count"));
	auto Relative = [&](uint64 HeaderOffset)
	{
		const uint64 Offset = R.Read<uint64>(Base + HeaderOffset, TEXT("RSZ relative offset"));
		if (Offset > uint64(Bytes.Num()) - Base)
		{
			R.Fail(TEXT("RSZ relative offset"), Base + HeaderOffset, TEXT("out of bounds"));
		}
		return R.Ok() ? Base + Offset : uint64(0);
	};
	const uint32 ExternalStride = bDmc5 ? 24 : 16;
	const uint64 Info = Relative(24), Data = Relative(32), External = Relative(40);
	if (InstanceCount == 0)
	{
		return R.Fail(TEXT("instance count"), Base + 12, TEXT("empty RSZ instance table"));
	}
	if (!R.Range(Base + 48, ObjectCount, 4, TEXT("object IDs")) || !R.Range(Info, InstanceCount, 8, TEXT("instance info")) || !R.Range(External, ExternalCount, ExternalStride, TEXT("external data")))
	{
		return false;
	}
	TSet<uint32> ExternalInstances;
	for (uint32 I = 0; I < ExternalCount; ++I)
	{
		if (Cancel && Cancel->Load()) return false;
		const uint32 Id = R.Read<uint32>(External + uint64(I) * ExternalStride, TEXT("external instance"));
		if (Id == 0 || Id >= InstanceCount)
		{
			return R.Fail(TEXT("external instance"), External + uint64(I) * ExternalStride, TEXT("invalid instance ID"));
		}
		if (bDmc5)
		{
			const uint64 At = External + uint64(I) * ExternalStride;
			const uint64 Embedded = R.Read<uint64>(At + 16, TEXT("embedded RSZ offset"));
			const uint32 Size = R.Read<uint32>(At + 12, TEXT("embedded RSZ length"));
			if (Embedded > Data - Base || Size > Data - Base - Embedded || Size < 48 ||
			    R.Read<uint32>(Base + Embedded, TEXT("embedded RSZ magic")) != 0x005a5352)
			{
				return R.Fail(TEXT("embedded RSZ"), At, TEXT("invalid embedded user data block"));
			}
		}
		ExternalInstances.Add(Id);
	}
	static const FSceneSchema CurrentSchema({TEXT("DD2Scene.json"), TEXT("AdditionalScenes.json")});
	static const FSceneSchema Dmc5Schema({TEXT("DMC5Scene.json"), TEXT("DMC5SceneRecords.json")});
	static const FSceneSchema Re4Schema({TEXT("RE4Scene.json")});
	static const FSceneSchema GroomSchema({TEXT("PragmataGroomPrefabs.json")});
	static const FSceneSchema RE9Schema;
	const FSceneSchema& Schema = bRE9 ? RE9Schema : bGroomPrefab ? GroomSchema : bDmc5 ? Dmc5Schema : bRe4 ? Re4Schema : CurrentSchema;
	if (!Schema.Error.IsEmpty())
	{
		Error = Schema.Error;
		return false;
	}
	TArray<FSceneInstance> Instances;
	Instances.SetNum(InstanceCount);
	uint64 Cursor = Data;
	for (uint32 I = 1; I < InstanceCount; ++I)
	{
		if (Cancel && Cancel->Load()) return false;
		auto& Instance = Instances[I];
		Instance.Type = R.Read<uint32>(Info + I * 8, TEXT("instance type"));
		const uint32 CRC = R.Read<uint32>(Info + I * 8 + 4, TEXT("instance CRC"));
		if (ExternalInstances.Contains(I))
		{
			continue;
		}
		const FSceneType* Type = Schema.Types.Find((uint64(Instance.Type) << 32) | CRC);
		if (!Type)
		{
			return R.Fail(TEXT("RSZ layout"), Info + I * 8, *FString::Printf(TEXT("unsupported type %08x / CRC %08x; no exact bundled scene schema"), Instance.Type, CRC));
		}
		const uint64 RecordStart = Cursor;
		Instance.Layout = Type;
		if (!Type->RecordHashes.IsEmpty())
		{
			uint32 MatchedSize = 0;
			for (const auto& Group : Type->RecordHashes)
			{
				if (Cursor > uint64(Bytes.Num()) || Group.Key > uint64(Bytes.Num()) - Cursor) continue;
				FSHAHash Hash;
				FSHA1::HashBuffer(Bytes.GetData() + Cursor, Group.Key, Hash.Hash);
				if (Group.Value.Contains(Hash.ToString()))
				{
					if (MatchedSize) return R.Fail(TEXT("legacy RSZ record"), Cursor, TEXT("ambiguous record length"));
					MatchedSize = Group.Key;
				}
			}
			if (!MatchedSize) return R.Fail(TEXT("legacy RSZ record"), Cursor, TEXT("unrecognized serialized payload"));
			Scene.PreservedRecords.Add(FString::Printf(TEXT("%s\t%u\t%08x\t%08x\t%s"), *Source, I, Instance.Type, CRC, *BytesToHex(Bytes.GetData() + Cursor, MatchedSize)));
			++Scene.UnsupportedComponents.FindOrAdd(Type->Name);
			Cursor += MatchedSize;
			continue;
		}
		// Observed Oni SpeedTreeV8 layout: explicit STMESH/MDF resources at fields 13/14.
		Instance.bStaticSpeedTree = Instance.Type == 0x24b89299 && (CRC == 0x45b472cd || (bRe4 && CRC == 0xa7e6668c));
		Instance.bDmc5Chain = bDmc5Prefab && Instance.Type == 0x9d66dbb1 && CRC == 0x42859ad9;
		const bool bCapture = (bRE9Prefab && (Instance.Type == 0x9d66dbb1 || Instance.Type == 0x45301b93)) || Instance.Type == 0x39541a84 || Instance.Type == 0xbff8d396 || Instance.Type == 0xee3d7146 || (bRE9Prefab && Instance.Type == 0x0f875fd1) || Instance.bDmc5Chain || Instance.bStaticSpeedTree ||
		                      Instance.Type == GameObjectType || Instance.Type == TransformType || Instance.Type == MeshType || Instance.Type == FolderType || IsLight(Instance.Type, bRE9);
		for (int32 F = 0; F < Type->Fields.Num(); ++F)
		{
			const auto& Field = Type->Fields[F];
			uint32 Count = 1;
			if (Field.bArray)
			{
				Cursor = Align(Cursor, uint64(4));
				Count = R.Read<uint32>(Cursor, TEXT("array count"));
				Cursor += 4;
				if (!R.Range(Cursor, Count, Field.Size, TEXT("array storage")))
				{
					return false;
				}
			}
			if (bDmc5 && Instance.Type == 0xd4b6b73f && CRC == 0xcd6e9332 && F == 4)
			{
				// UnadaptedEstimation[] serializes its six fields individually with no trailing struct padding.
				if (!R.Range(Cursor, Count, 32, TEXT("inline estimation array"))) return false;
				for (uint32 A = 0; A < Count; ++A)
				{
					if (Cancel && Cancel->Load()) return false;
					Cursor = Align(Cursor + 1, uint64(4)) + 8; // bool, missionNo, playerId
					Cursor = Align(Cursor, uint64(8)) + 20;    // uniqueHash, ticks, difficulty
				}
				if (!R.Range(Cursor, 0, 1, TEXT("inline estimation end"))) return false;
				continue;
			}
			if (bCapture)
			{
				Instance.Fields.Add(Align(Cursor, uint64(Field.Alignment)));
			}
			for (uint32 A = 0; A < Count; ++A)
			{
				if (Cancel && Cancel->Load()) return false;
				Cursor = Align(Cursor, uint64(Field.Alignment));
				if (Field.bString)
				{
					const uint32 Length = R.Read<uint32>(Cursor, TEXT("string length"));
					Cursor += 4;
					if (!R.Range(Cursor, Length, 2, TEXT("string storage")))
					{
						return false;
					}
					if (Length && R.Read<uint16>(Cursor + (Length - 1) * 2, TEXT("string terminator")) != 0)
					{
						return R.Fail(TEXT("string"), Cursor, TEXT("missing terminator"));
					}
					if (bCapture && !Field.bArray)
					{
						Instance.Strings.Add(F, Length ? R.String(Cursor, true, TEXT("string")) : FString());
					}
					Cursor += uint64(Length) * 2;
				}
				else
				{
					if (!R.Range(Cursor, 1, Field.Size, TEXT("field storage")))
					{
						return false;
					}
					Cursor += Field.Size;
				}
			}
		}
		if (Type->bPreserveBytes && R.Ok())
		{
			Scene.PreservedRecords.Add(FString::Printf(TEXT("%s\t%u\t%08x\t%08x\t%s"), *Source, I, Instance.Type, CRC, *BytesToHex(Bytes.GetData() + RecordStart, Cursor - RecordStart)));
		}
	}
	if (!R.Ok() || Cursor != uint64(Bytes.Num()))
	{
		return R.Fail(TEXT("instance data"), Cursor, TEXT("schema did not consume the complete data"));
	}
	TArray<int32> ObjectIds;
	ObjectIds.Reserve(ObjectCount);
	for (uint32 I = 0; I < ObjectCount; ++I)
	{
		if (Cancel && Cancel->Load()) return false;
		const int32 Id = R.Read<int32>(Base + 48 + I * 4, TEXT("object ID"));
		if (Id <= 0 || Id >= int32(InstanceCount) || ExternalInstances.Contains(Id))
		{
			return R.Fail(TEXT("object ID"), Base + 48 + I * 4, TEXT("invalid local instance"));
		}
		ObjectIds.Add(Id);
	}
	TMap<int32, int32> NodeIndices;
	TArray<int32> ParentIds;
	auto AddNode = [&](int32 ObjectId, int32 ParentId, bool bFolder) -> FRESceneNode*
	{
		if (!ObjectIds.IsValidIndex(ObjectId) || NodeIndices.Contains(ObjectId))
		{
			R.Fail(TEXT("node ID"), 0, TEXT("invalid or duplicate object"));
			return nullptr;
		}
		const auto& Instance = Instances[ObjectIds[ObjectId]];
		if (Instance.Type != (bFolder ? FolderType : GameObjectType))
		{
			R.Fail(TEXT("node type"), 0, TEXT("object table points to the wrong instance type"));
			return nullptr;
		}
		NodeIndices.Add(ObjectId, Scene.Nodes.Num());
		ParentIds.Add(ParentId);
		auto& Node = Scene.Nodes.AddDefaulted_GetRef();
		Node.bFolder = bFolder;
		Node.Name = Instance.Strings.FindChecked(0);
		Node.bVisible = R.Read<uint8>(Instance.Fields[3], TEXT("draw flag")) != 0;
		return &Node;
	};
	for (uint32 I = 0; I < Objects; ++I)
	{
		if (Cancel && Cancel->Load()) return false;
		const uint64 At = HeaderSize + uint64(I) * ObjectStride;
		const uint64 IdAt = bPrefab ? At : At + 16;
		const int32 Id = R.Read<int32>(IdAt, TEXT("object index"));
		FRESceneNode* Node = AddNode(Id, R.Read<int32>(IdAt + 4, TEXT("parent")), false);
		if (!Node)
		{
			return false;
		}
		if (!bPrefab) Node->Guid = BytesToHex(Bytes.GetData() + At, 16);
		const uint32 Count = bPrefab ? R.Read<uint32>(IdAt + 8, TEXT("components")) : R.Read<uint16>(IdAt + 8, TEXT("components"));
		if (uint64(Id) + Count >= uint64(ObjectIds.Num()))
		{
			return R.Fail(TEXT("component IDs"), At, TEXT("out of bounds"));
		}
		TArray<FRESceneMesh> EnabledGrooms;
		FREGroomPhysics ModernPhysics;
		FString CostumeBinding;
		for (uint32 C = 1; C <= Count; ++C)
		{
			if (Cancel && Cancel->Load()) return false;
			const auto& Instance = Instances[ObjectIds[Id + C]];
			if (Instance.Type == TransformType)
			{
				const FVector3f P = R.Read<FVector3f>(Instance.Fields[0], TEXT("position")), S = R.Read<FVector3f>(Instance.Fields[2], TEXT("scale"));
				const FQuat4f Q = R.Read<FQuat4f>(Instance.Fields[1], TEXT("rotation"));
				if (P.ContainsNaN() || S.ContainsNaN() || Q.ContainsNaN() || Q.SizeSquared() < SMALL_NUMBER)
				{
					return R.Fail(TEXT("transform"), Instance.Fields[0], TEXT("invalid transform values"));
				}
				Node->LocalTransform = FTransform(FQuat(ConvertRotationToUE(Q)).GetNormalized(), ConvertPositionToUE(FVector(P)), FVector(S.X, S.Z, S.Y));
				Node->bAbsoluteScale = R.Read<uint8>(Instance.Fields[5], TEXT("absolute scale")) != 0;
				if (!Instance.Strings.FindChecked(3).IsEmpty())
				{
					Scene.Diagnostics.AddUnique(
					    NSLOCTEXT("RE2UE", "SceneJointConstraint", "Joint attachments use the authored local transform; source joint constraints are not recreated.").ToString());
				}
			}
			else if (Instance.Type == MeshType || Instance.bStaticSpeedTree)
			{
				auto& Mesh = Node->Meshes.AddDefaulted_GetRef();
				Mesh.Mesh = Instance.Strings.FindChecked(Instance.bStaticSpeedTree ? (bRe4 ? 11 : 13) : bDmc5 ? 20 : 2);
				Mesh.Material = Instance.Strings.FindChecked(Instance.bStaticSpeedTree ? (bRe4 ? 12 : 14) : bDmc5 ? 21 : 3);
				if (bRE9Prefab) Mesh.bSharedSkeleton = R.Read<uint8>(Instance.Fields[6], TEXT("shared skeleton")) != 0;
				Mesh.bVisible = R.Read<uint8>(Instance.Fields[bDmc5 ? 0 : 1], TEXT("mesh enabled")) != 0;
				if (Instance.bStaticSpeedTree)
				{
					Mesh.bVisible &= R.Read<uint8>(Instance.Fields[bRe4 ? 4 : 5], TEXT("SpeedTree default draw")) != 0;
					Scene.Diagnostics.AddUnique(NSLOCTEXT("RE2UE", "SceneSpeedTreeApproximation",
					    "SpeedTree uses static geometry and source MDF materials. Wind, billboarding, LOD transitions and component material overrides are not recreated.").ToString());
				}
				if (bRe4Prefab && Mesh.Material.EndsWith(TEXT(".mesh"), ESearchCase::IgnoreCase))
				{
					if (!ScenePath(Mesh.Material, TEXT("mesh"), R)) return false;
					Scene.Diagnostics.AddUnique(FText::Format(NSLOCTEXT("RE2UE", "Re4RendererMaterialReferencesModel", "The material field references a model. The renderer has no explicit MDF assignment: {0}."), FText::FromString(Mesh.Material)).ToString());
					Mesh.Material.Reset();
				}
				if (!ScenePath(Mesh.Mesh, Mesh.Mesh.EndsWith(TEXT(".stmesh"), ESearchCase::IgnoreCase) ? TEXT("stmesh") : TEXT("mesh"), R) || !ScenePath(Mesh.Material, TEXT("mdf2"), R))
				{
					return false;
				}
			}
			else if (bRE9Prefab && (Instance.Type == 0x9d66dbb1 || Instance.Type == 0x45301b93))
			{
				if (R.Read<uint8>(Instance.Fields[0], TEXT("chain enabled")))
				{
					const bool bChain2 = Instance.Type == 0x45301b93;
					FString Chain = Instance.Strings.FindChecked(4);
					if (!ScenePath(Chain, bChain2 ? TEXT("chain2") : TEXT("chain"), R)) return false;
					Node->EnabledChains.Add(MoveTemp(Chain));
					Node->bExternalChainTarget |= R.Read<FGuid>(Instance.Fields[bChain2 ? 28 : 25], TEXT("reduce parent")).IsValid();
				}
			}
			else if (Instance.Type == 0x39541a84 && (bRe4 || bGroomPrefab))
			{
				if (R.Read<uint8>(Instance.Fields[1], TEXT("strands enabled")))
				{
					FString Hair = Instance.Strings.FindChecked(bRe4 ? 11 : 13);
					if (!ScenePath(Hair, TEXT("strands"), R))
					{
						return false;
					}
					if (!Hair.IsEmpty())
					{
						auto& Ref = EnabledGrooms.AddDefaulted_GetRef();
						Ref.Strands = MoveTemp(Hair);
						Ref.GroomMaterial = Instance.Strings.FindChecked(bRe4 ? 12 : 14);
						if (!ScenePath(Ref.GroomMaterial, TEXT("mdf2"), R))
						{
							return false;
						}
						struct FShadingField
						{
							const TCHAR* Name;
							int32 RE4, Prag;
						};
						for (const auto& F : {FShadingField{TEXT("Melanin"), 25, 31},
						         {TEXT("MelaninRedness"), 26, 32},
						         {TEXT("Roughness"), 27, 33},
						         {TEXT("HairWidthScale"), 33, 41},
						         {TEXT("RandomRoughness"), 35, 44},
						         {TEXT("BackScatterScale"), 39, 48},
						         {TEXT("AlbedoBlendRate"), 62, bRE9Prefab ? 76 : 74}})
						{
							const float V = R.Read<float>(Instance.Fields[bRe4 ? F.RE4 : F.Prag], F.Name);
							if (!FMath::IsFinite(V))
							{
								return R.Fail(F.Name, Instance.Fields[bRe4 ? F.RE4 : F.Prag], TEXT("nonfinite value"));
							}
							Ref.GroomShading.Add(FName(F.Name), V);
						}
						if (bRe4)
						{
							auto& P = Ref.GroomPhysics;
							const auto& F = Instance.Fields;
							P.bPresent = true;
							P.bEnabled = R.Read<int32>(F[67], TEXT("simulation mode")) == 1;
							P.Radius = R.Read<float>(F[71], TEXT("radius"));
							P.Density = R.Read<float>(F[72], TEXT("density"));
							P.LinearDamping = P.AngularDamping = R.Read<float>(F[74], TEXT("damping"));
							P.Stretch = R.Read<float>(F[75], TEXT("stretch modulus"));
							P.Bend = R.Read<float>(F[76], TEXT("bend modulus"));
							P.Gravity = FVector(ConvertPositionToUE(R.Read<FVector3f>(F[77], TEXT("gravity"))));
							P.AirVelocity = FVector(ConvertPositionToUE(R.Read<FVector3f>(F[78], TEXT("wind"))));
							P.AirDrag = R.Read<float>(F[80], TEXT("air drag"));
							P.StaticFriction = R.Read<float>(F[86], TEXT("static friction"));
							P.KineticFriction = R.Read<float>(F[87], TEXT("kinetic friction"));
							P.bSolveStretch = R.Read<uint8>(F[91], TEXT("solve stretch")) != 0;
							P.bSolveBend = R.Read<uint8>(F[92], TEXT("solve bending")) != 0;
							P.SubSteps = R.Read<uint32>(F[96], TEXT("substeps"));
							P.Iterations = R.Read<uint32>(F[97], TEXT("iterations"));
							P.Size = R.Read<uint32>(F[100], TEXT("guide size enum"));
							const uint32 CapsuleCount = R.Read<uint32>(F[102] - 4, TEXT("capsule count"));
							for (uint32 Capsule = 0; Capsule < CapsuleCount; ++Capsule)
							{
								const uint32 ID = R.Read<uint32>(F[102] + 4ull * Capsule, TEXT("capsule wrapper"));
								if (!Instances.IsValidIndex(ID) || Instances[ID].Type != 0xee3d7146 || Instances[ID].Fields.Num() != 7)
								{
									return R.Fail(TEXT("capsule wrapper"), F[102], TEXT("incorrect instance type"));
								}
								const auto& Wrapper = Instances[ID];
								const auto& W = Wrapper.Fields;
								if (!R.Read<uint8>(W[1], TEXT("capsule enabled")))
								{
									continue;
								}
								if (!R.Read<uint8>(W[5], TEXT("capsule follows transform")))
								{
									return R.Fail(TEXT("capsule"), W[5], TEXT("world-space collider is unsupported"));
								}
								auto& Shape = P.Capsules.AddDefaulted_GetRef();
								Shape.Bone = FName(*Wrapper.Strings.FindChecked(6));
								Shape.Start = FVector(ConvertPositionToUE(R.Read<FVector3f>(W[2], TEXT("capsule local start"))));
								Shape.End = FVector(ConvertPositionToUE(R.Read<FVector3f>(W[3], TEXT("capsule local end"))));
								Shape.Radius = 100.f * R.Read<float>(W[4], TEXT("capsule radius"));
								if (Shape.Start.ContainsNaN() || Shape.End.ContainsNaN() || !FMath::IsFinite(Shape.Radius) || Shape.Radius <= 0)
								{
									return R.Fail(TEXT("capsule shape"), W[2], TEXT("invalid dimensions"));
								}
							}
							P.bSolveCollision = !P.Capsules.IsEmpty();
						}
						else
						{
							// SimulationOverridden delegates solver updates to the sibling dynamics component.
							Ref.GroomPhysics.bEnabled = R.Read<int32>(Instance.Fields[bRE9Prefab ? 87 : 85], TEXT("simulation mode")) == 3;
						}
					}
				}
			}
			else if (Instance.Type == 0xbff8d396 && bGroomPrefab)
			{
				const auto& F = Instance.Fields;
				if (bRE9Prefab)
				{
					CostumeBinding = Instance.Strings.FindChecked(13);
					if (!ScenePath(CostumeBinding, TEXT("sbd"), R)) return false;
				}
				auto& P = ModernPhysics;
				P.bPresent = P.bModern = true;
				P.bEnabled = R.Read<uint8>(F[1], TEXT("component enabled")) && R.Read<uint8>(F[72], TEXT("solver enabled")) && !R.Read<uint8>(F[73], TEXT("paused"));
				P.Size = R.Read<uint32>(F[15], TEXT("guide size enum"));
				P.Preset = Instance.Strings.FindChecked(16);
				if (!ScenePath(P.Preset, TEXT("gpus"), R))
				{
					return false;
				}
				if (R.Read<uint32>(F[18] - 4, TEXT("additional presets")))
				{
					return R.Fail(TEXT("physics presets"), F[18], TEXT("blended presets are unsupported"));
				}
				// When no GPUS is assigned the component supplies these physical constants itself.
				P.Radius = R.Read<float>(F[20], TEXT("radius"));
				P.Density = R.Read<float>(F[21], TEXT("density"));
				P.Stretch = R.Read<float>(F[22], TEXT("stretch stiffness"));
				P.Bend = R.Read<float>(F[23], TEXT("bend stiffness"));
				P.LinearDamping = R.Read<float>(F[26], TEXT("linear damping"));
				P.AngularDamping = R.Read<float>(F[27], TEXT("angular damping"));
				P.StaticFriction = R.Read<float>(F[60], TEXT("static friction"));
				P.KineticFriction = R.Read<float>(F[61], TEXT("kinetic friction"));
				P.Gravity = FVector(ConvertPositionToUE(R.Read<FVector3f>(F[36], TEXT("gravity"))));
				P.AirVelocity = FVector(ConvertPositionToUE(R.Read<FVector3f>(F[38], TEXT("wind"))));
				P.AirDrag = R.Read<uint8>(F[37], TEXT("air drag enabled")) ? R.Read<float>(F[40], TEXT("air drag")) : 0.f;
				P.SubSteps = R.Read<uint32>(F[81], TEXT("substeps"));
				P.Iterations = R.Read<uint32>(F[82], TEXT("iterations"));
				P.bSolveStretch = R.Read<uint8>(F[88], TEXT("solve stretch")) != 0;
				P.bSolveBend = R.Read<uint8>(F[89], TEXT("solve bending")) != 0;
				P.bSolveCollision = R.Read<uint8>(F[90], TEXT("solve collision")) != 0;
				P.CollisionMargin = R.Read<float>(F[bRE9Prefab ? 102 : 103], TEXT("collision margin"));
				if (bRE9Prefab)
				{
					for (const int32 Field : {124, 125})
					{
						const bool bSphere = Field == 124;
						const uint32 Num = R.Read<uint32>(F[Field] - 4, TEXT("collider count"));
						for (uint32 Index = 0; Index < Num; ++Index)
						{
							const uint32 Idx = R.Read<uint32>(F[Field] + Index * 4ull, TEXT("collider wrapper"));
							if (!Instances.IsValidIndex(Idx) || Instances[Idx].Type != (bSphere ? 0x0f875fd1u : 0xee3d7146u) ||
							    Instances[Idx].Fields.Num() != (bSphere ? 6 : 7))
								return R.Fail(TEXT("collider wrapper"), F[Field], TEXT("invalid local collider instance"));
							const auto& Wrapper = Instances[Idx];
							const auto& W = Wrapper.Fields;
							if (!R.Read<uint8>(W[1], TEXT("enabled"))) continue;
							if (!R.Read<uint8>(W[bSphere ? 4 : 5], TEXT("follow parent")))
							{
								Scene.Diagnostics.AddUnique(NSLOCTEXT("RE2UE", "GroomWorldSpaceColliderSkipped", "A world-space groom collider was skipped.").ToString());
								continue;
							}
							auto& Shape = P.Capsules.AddDefaulted_GetRef();
							Shape.Bone = FName(*Wrapper.Strings.FindChecked(bSphere ? 5 : 6));
							Shape.Start = FVector(ConvertPositionToUE(R.Read<FVector3f>(W[2], TEXT("collider start"))));
							Shape.End = bSphere ? Shape.Start : FVector(ConvertPositionToUE(R.Read<FVector3f>(W[3], TEXT("collider end"))));
							Shape.Radius = 100.f * R.Read<float>(W[bSphere ? 3 : 4], TEXT("radius"));
							if (Shape.Start.ContainsNaN() || Shape.End.ContainsNaN() || !FMath::IsFinite(Shape.Radius) || Shape.Radius <= 0)
								return R.Fail(TEXT("collider"), W[2], TEXT("invalid dimensions"));
						}
					}
				}
			}
			else if (IsLight(Instance.Type, bRE9))
			{
				FRESceneLight Light;
				const bool bDirectional = Instance.Type == DirectionalLightType;
				Light.Type = bDirectional                                                           ? ERESceneLightType::Directional
				             : Instance.Type == PointLightType                                      ? ERESceneLightType::Point
				             : Instance.Type == AreaLightType                                       ? ERESceneLightType::Area
				             : (Instance.Type == SpotLightType || Instance.Type == CapsuleSpotType) ? ERESceneLightType::Spot
				                                                                                    : ERESceneLightType::ProjectionSpot;
				auto LightField = [&](int32 F) { return F + (F >= 26 ? Instance.Layout->LightFieldOffset : 0) + (F >= 31 ? Instance.Layout->LightAttenuationOffset : 0); };
				auto Float = [&](int32 F) { return R.Read<float>(Instance.Fields[F], TEXT("light parameter")); };
				auto Flag = [&](int32 F) { return R.Read<uint8>(Instance.Fields[F], TEXT("light flag")) != 0; };
				Light.bEnabled = Flag(0);
				Light.Intensity = Float(1);
				const FVector3f RGB = R.Read<FVector3f>(Instance.Fields[bDmc5 ? 2 : 3], TEXT("light color"));
				Light.Color = FLinearColor(RGB.X, RGB.Y, RGB.Z);
				Light.bTemperature = Flag(bDmc5 ? 3 : 4);
				Light.Temperature = Float(bDmc5 ? 4 : 5);
				Light.BounceIntensity = Float(bDmc5 ? 5 : 6);
				if (!bDmc5)
				{
					Light.SpecularScale = Float(7);
				}
				if (Instance.Type == CapsuleSpotType || Instance.Type == AreaLightType)
				{
					Light.Unit = R.Read<int32>(Instance.Fields[26], TEXT("light unit"));
					if (Instance.Type == CapsuleSpotType)
					{
						Light.SourceLength = Float(27) * 100.f;
						Light.SourceRadius = Float(28) * 100.f;
						Light.Range = Float(31) * 100.f;
						Light.Cone = Float(34);
						Light.Spread = Float(35);
						Light.bShadow = Flag(37);
					}
					else
					{
						Light.bShadow = Flag(28);
						Scene.Diagnostics.AddUnique(NSLOCTEXT("RE2UE", "Re9AreaLightDefaults", "Area light shape and effective range use Unreal rectangular light defaults.").ToString());
					}
				}
				else if (bRe4)
				{
					// SCN20 shares the common light prefix but places local-light fields directly after it.
					if (bDirectional)
					{
						const FVector3f Direction = R.Read<FVector3f>(Instance.Fields[15], TEXT("light direction"));
						Light.Direction = -FVector(ConvertDirectionToUE(Direction));
						Light.bShadow = Flag(16);
					}
					else
					{
						Light.Unit = R.Read<int32>(Instance.Fields[15], TEXT("light unit"));
						Light.SourceRadius = Float(16) * 100.f;
						Light.Range = Float(17) * 100.f;
						Light.bShadow = Flag(Instance.Type == PointLightType ? 22 : 25);
						if (Instance.Type != PointLightType)
						{
							Light.Cone = Float(22);
							Light.Spread = Float(23);
						}
					}
				}
				else if (bDirectional)
				{
					// The dump calls this field v26. Treat it as a vector toward the sun in world space;
					// its sign/space are inferred from DD2 samples, not a verified runtime API contract.
					const FVector3f SourceDirection = R.Read<FVector3f>(Instance.Fields[bDmc5 ? 9 : LightField(26)], TEXT("light direction"));
					Light.Direction = -FVector(ConvertDirectionToUE(SourceDirection));
					if (!bDmc5) Light.SourceAngle = Float(LightField(27));
					Light.bShadow = Flag(bDmc5 ? 10 : LightField(28));
				}
				else
				{
					Light.Unit = R.Read<int32>(Instance.Fields[bDmc5 ? 9 : LightField(26)], TEXT("light power unit"));
					Light.Range = Float(bDmc5 ? 11 : LightField(29)) * 100.f;
					Light.SourceRadius = Float(bDmc5 ? 10 : LightField(28)) * 100.f;
					Light.bShadow = Flag(bDmc5 ? (Instance.Type == PointLightType ? 13 : 16) : LightField(Instance.Type == PointLightType ? 37 : 40));
					if (Instance.Type != PointLightType)
					{
						Light.Cone = Float(bDmc5 ? 13 : LightField(35));
						Light.Spread = Float(bDmc5 ? 14 : LightField(36));
					}
				}
				bool bValid = !RGB.ContainsNaN() && RGB.GetMin() >= 0 && !Light.Direction.ContainsNaN() && !Light.Direction.IsNearlyZero();
				for (float Value : {Light.Intensity, Light.BounceIntensity, Light.SpecularScale, Light.Range, Light.SourceRadius, Light.Cone, Light.Spread, Light.SourceAngle, Light.SourceLength})
				{
					bValid &= FMath::IsFinite(Value) && Value >= 0;
				}
				bValid &= FMath::IsFinite(Light.Temperature) && (!Light.bTemperature || Light.Temperature > 0) && Light.Unit >= 0 && Light.Unit <= 2;
				if (!bValid)
				{
					Scene.Diagnostics.Add(
					    FText::Format(NSLOCTEXT("RE2UE", "SceneInvalidLight", "{0}: a light has invalid parameters and was skipped. The scene node is retained."), FText::FromString(Node->Name))
					        .ToString());
					continue;
				}
				Node->Lights.Add(Light);
				Scene.Diagnostics.AddUnique(NSLOCTEXT("RE2UE",
				    "SceneLightApproximation",
				    "Lights use native Unreal Engine components. Source brightness, color response, attenuation, lighting targets and controller-driven changes may differ from the game.")
				        .ToString());
				if (bDirectional)
				{
					Scene.Diagnostics.AddUnique(NSLOCTEXT("RE2UE",
					    "SceneDirectionalApproximation",
					    "Directional lights use the serialized direction and intensity as a static approximation. Weather, time of day and shadow projection textures are not recreated.")
					        .ToString());
				}
				else
				{
					if (Light.Unit == 2)
					{
						Scene.Diagnostics.AddUnique(
						    NSLOCTEXT("RE2UE", "SceneUnitlessLight", "RE unitless light intensities are retained as Unreal Engine unitless values; their visual brightness is approximate.")
						        .ToString());
					}
					if (Instance.Type != AreaLightType && Instance.Type != CapsuleSpotType && !bDmc5 && Flag(bRe4 ? 18 : LightField(31)))
					{
						Scene.Diagnostics.AddUnique(
						    NSLOCTEXT("RE2UE", "SceneLightAttenuation", "Custom light attenuation is approximated with Unreal Engine falloff and the source reference effective range.").ToString());
					}
					if (Instance.Type != AreaLightType && Instance.Type != CapsuleSpotType && !bDmc5 && !bRe4 && !Instance.Strings.FindChecked(LightField(Instance.Type == PointLightType ? 35 : 38)).IsEmpty())
					{
						Scene.Diagnostics.AddUnique(NSLOCTEXT("RE2UE", "SceneLightIES", "IES light profiles are not imported. The lights are retained without the profiles.").ToString());
					}
					if (Instance.Type != PointLightType && Instance.Type != AreaLightType)
					{
						Scene.Diagnostics.AddUnique(NSLOCTEXT(
						    "RE2UE", "SceneSpotApproximation", "Spotlight cone and spread are approximated with Unreal Engine inner and outer cone angles; the source edge falloff is not reproduced.")
						        .ToString());
					}
				}
				if (Instance.Type == ProjectionSpotLightType)
				{
					Scene.Diagnostics.AddUnique(NSLOCTEXT("RE2UE", "SceneProjectionLight", "Projection spotlights are imported as spotlights without their projection textures.").ToString());
				}
			}
			else
			{
				if (Instance.bDmc5Chain && R.Read<uint8>(Instance.Fields[0], TEXT("chain enabled")))
				{
					FString Chain = Instance.Strings.FindChecked(4);
					if (!ScenePath(Chain, TEXT("chain"), R)) return false;
					Node->EnabledChains.Add(MoveTemp(Chain));
				}
				if (Instance.Layout->RecordHashes.IsEmpty()) ++Scene.UnsupportedComponents.FindOrAdd(Instance.Layout->Name);
			}
		}
		for (auto& Ref : EnabledGrooms)
		{
			const FString& Hair = Ref.Strands;
			const FString Owner = GroomOwnerMesh(bRE9Prefab ? TEXT("RE9") : bRe4 ? TEXT("RE4") : TEXT("PRAGMATA"), Hair, bRE9Prefab ? &CostumeBinding : nullptr);
			auto* Mesh = Owner.IsEmpty() ? nullptr : Node->Meshes.FindByPredicate([&](const FRESceneMesh& Candidate) { return Candidate.Mesh == Owner; });
			// These costume PFBs contain only a strand renderer. Its binding references an external head mesh.
			if (!Mesh && bGroomPrefab && !Owner.IsEmpty() && Node->Meshes.IsEmpty())
			{
				Mesh = &Node->Meshes.AddDefaulted_GetRef();
				Mesh->Mesh = Owner;
			}
			if (Mesh && Mesh->Strands.IsEmpty())
			{
				Mesh->Strands = Hair;
				Mesh->GroomMaterial = MoveTemp(Ref.GroomMaterial);
				Mesh->GroomShading = MoveTemp(Ref.GroomShading);
				if (bGroomPrefab)
				{
					Mesh->GroomPhysics = ModernPhysics;
					Mesh->GroomPhysics.bEnabled &= Ref.GroomPhysics.bEnabled;
				}
				else
				{
					Mesh->GroomPhysics = MoveTemp(Ref.GroomPhysics);
				}
				const auto& P = Mesh->GroomPhysics;
				if (P.bPresent && (P.Size > 2 || !P.SubSteps || !P.Iterations || P.Gravity.ContainsNaN() || P.AirVelocity.ContainsNaN() || !FMath::IsFinite(P.AirDrag)))
				{
					return R.Fail(TEXT("strand solver"), At, TEXT("invalid solver size, counts or forces"));
				}
			}
			else
			{
				Scene.Diagnostics.Add(FString::Printf(TEXT("No unique groom target on %s for %s"), *Node->Name, *Hair));
			}
		}
	}
	for (uint32 I = 0; I < Folders; ++I)
	{
		if (Cancel && Cancel->Load()) return false;
		const uint64 At = FolderTable + I * 8;
		const int32 Id = R.Read<int32>(At, TEXT("folder index"));
		FRESceneNode* Node = AddNode(Id, R.Read<int32>(At + 4, TEXT("folder parent")), true);
		if (!Node)
		{
			return false;
		}
		const auto& Instance = Instances[ObjectIds[Id]];
		Node->NestedScene = Instance.Strings.FindChecked(5);
		if (!ScenePath(Node->NestedScene, TEXT("scn"), R))
		{
			return false;
		}
		if (bDmc5) continue; // RSZ8 folders end at ScenePath and have no universal offset.
		const FVector P = R.Read<FVector>(Instance.Fields[6], TEXT("universal offset"));
		if (P.ContainsNaN())
		{
			return R.Fail(TEXT("universal offset"), Instance.Fields[6], TEXT("invalid position"));
		}
		Node->LocalTransform.SetTranslation(ConvertPositionToUE(P));
	}
	for (int32 I = 0; I < Scene.Nodes.Num(); ++I)
	{
		if (Cancel && Cancel->Load()) return false;
		if (ParentIds[I] == INDEX_NONE)
		{
			continue;
		}
		const int32* Parent = NodeIndices.Find(ParentIds[I]);
		if (!Parent)
		{
			return R.Fail(TEXT("parent"), 0, TEXT("node references an unknown parent"));
		}
		Scene.Nodes[I].Parent = *Parent;
	}
	TArray<uint8> Visited;
	Visited.SetNumZeroed(Scene.Nodes.Num());
	for (int32 I = 0; I < Scene.Nodes.Num(); ++I)
	{
		if (Cancel && Cancel->Load()) return false;
		int32 N = I;
		while (N != INDEX_NONE && Visited[N] == 0)
		{
			Visited[N] = 1;
			N = Scene.Nodes[N].Parent;
		}
		if (N != INDEX_NONE && Visited[N] == 1)
		{
			return R.Fail(TEXT("hierarchy"), 0, TEXT("parent cycle"));
		}
		N = I;
		while (N != INDEX_NONE && Visited[N] == 1)
		{
			Visited[N] = 2;
			N = Scene.Nodes[N].Parent;
		}
	}
	if (!R.Ok())
	{
		return false;
	}
	Out = MoveTemp(Scene);
	return true;
}
