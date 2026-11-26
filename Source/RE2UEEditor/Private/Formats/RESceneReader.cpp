#include "RESceneReader.h"
#include "Import/RECoordinates.h"
#include "REBinaryReader.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	constexpr uint32 GameObjectType = 0xc902a417, TransformType = 0xdfac3046, MeshType = 0xbe980941, FolderType = 0xaea2d9cc;
	constexpr uint32 PointLightType = 0xb4370344, SpotLightType = 0x08d6f0e8, ProjectionSpotLightType = 0x6c397362, DirectionalLightType = 0x47a4237d;
	bool IsLight(uint32 Type)
	{
		return Type == PointLightType || Type == SpotLightType || Type == ProjectionSpotLightType || Type == DirectionalLightType;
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
	};
	struct FSceneSchema
	{
		TMap<uint64, FSceneType> Types;
		FString Error;
		FSceneSchema()
		{
			for (const TCHAR* Filename : {TEXT("DD2Scene.json"), TEXT("AdditionalScenes.json")})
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
		bool bStaticSpeedTree = false;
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

bool RE2UE::ReadScene(TConstArrayView<uint8> Bytes, const FString& Source, FREScene& Out, FString& Error)
{
	Out = {};
	FREScene Scene;
	FREBinaryReader R(Bytes, Source, Error);
	if (!R.Range(0, 1, 64, TEXT("SCN header")))
	{
		return false;
	}
	if (R.Read<uint32>(0, TEXT("magic")) != 0x004e4353 || !Source.EndsWith(TEXT(".scn.21")))
	{
		return R.Fail(TEXT("SCN profile"), 0, TEXT("expected SCN21"));
	}
	const uint32 Objects = R.Read<uint32>(4, TEXT("objects")), Folders = R.Read<uint32>(12, TEXT("folders"));
	const uint64 FolderTable = R.Read<uint64>(24, TEXT("folder table")), Base = R.Read<uint64>(56, TEXT("RSZ offset"));
	if (!R.Range(64, Objects, 32, TEXT("object table")) || !R.Range(FolderTable, Folders, 8, TEXT("folder table")) || !R.Range(Base, 1, 48, TEXT("RSZ header")))
	{
		return false;
	}
	if (R.Read<uint32>(Base, TEXT("RSZ magic")) != 0x005a5352 || R.Read<uint32>(Base + 4, TEXT("RSZ version")) != 16)
	{
		return R.Fail(TEXT("RSZ header"), Base, TEXT("expected RSZ16"));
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
	const uint64 Info = Relative(24), Data = Relative(32), External = Relative(40);
	if (!R.Range(Base + 48, ObjectCount, 4, TEXT("object IDs")) || !R.Range(Info, InstanceCount, 8, TEXT("instance info")) || !R.Range(External, ExternalCount, 16, TEXT("external data")) ||
	    InstanceCount == 0)
	{
		return false;
	}
	TSet<uint32> ExternalInstances;
	for (uint32 I = 0; I < ExternalCount; ++I)
	{
		const uint32 Id = R.Read<uint32>(External + I * 16, TEXT("external instance"));
		if (Id == 0 || Id >= InstanceCount)
		{
			return R.Fail(TEXT("external instance"), External + I * 16, TEXT("invalid instance ID"));
		}
		ExternalInstances.Add(Id);
	}
	static const FSceneSchema Schema;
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
		Instance.Layout = Type;
		// Observed Oni SpeedTreeV8 layout: explicit STMESH/MDF resources at fields 13/14.
		Instance.bStaticSpeedTree = Instance.Type == 0x24b89299 && CRC == 0x45b472cd;
		const bool bCapture = Instance.bStaticSpeedTree || Instance.Type == GameObjectType || Instance.Type == TransformType || Instance.Type == MeshType || Instance.Type == FolderType || IsLight(Instance.Type);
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
			if (bCapture)
			{
				Instance.Fields.Add(Align(Cursor, uint64(Field.Alignment)));
			}
			for (uint32 A = 0; A < Count; ++A)
			{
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
	}
	if (!R.Ok() || Cursor != uint64(Bytes.Num()))
	{
		return R.Fail(TEXT("instance data"), Cursor, TEXT("schema did not consume the complete data"));
	}
	TArray<int32> ObjectIds;
	ObjectIds.Reserve(ObjectCount);
	for (uint32 I = 0; I < ObjectCount; ++I)
	{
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
		const uint64 At = 64 + I * 32;
		const int32 Id = R.Read<int32>(At + 16, TEXT("object index"));
		FRESceneNode* Node = AddNode(Id, R.Read<int32>(At + 20, TEXT("parent")), false);
		if (!Node)
		{
			return false;
		}
		Node->Guid = BytesToHex(Bytes.GetData() + At, 16);
		const uint16 Count = R.Read<uint16>(At + 24, TEXT("components"));
		if (uint64(Id) + Count >= uint64(ObjectIds.Num()))
		{
			return R.Fail(TEXT("component IDs"), At, TEXT("out of bounds"));
		}
		for (uint32 C = 1; C <= Count; ++C)
		{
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
				Mesh.Mesh = Instance.Strings.FindChecked(Instance.bStaticSpeedTree ? 13 : 2);
				Mesh.Material = Instance.Strings.FindChecked(Instance.bStaticSpeedTree ? 14 : 3);
				Mesh.bVisible = R.Read<uint8>(Instance.Fields[1], TEXT("mesh enabled")) != 0;
				if (Instance.bStaticSpeedTree)
				{
					Mesh.bVisible &= R.Read<uint8>(Instance.Fields[5], TEXT("SpeedTree default draw")) != 0;
					Scene.Diagnostics.AddUnique(NSLOCTEXT("RE2UE", "SceneSpeedTreeApproximation",
					    "SpeedTree uses static geometry and source MDF materials. Wind, billboarding, LOD transitions and component material overrides are not recreated.").ToString());
				}
				if (!ScenePath(Mesh.Mesh, Mesh.Mesh.EndsWith(TEXT(".stmesh"), ESearchCase::IgnoreCase) ? TEXT("stmesh") : TEXT("mesh"), R) || !ScenePath(Mesh.Material, TEXT("mdf2"), R))
				{
					return false;
				}
			}
			else if (IsLight(Instance.Type))
			{
				FRESceneLight Light;
				const bool bDirectional = Instance.Type == DirectionalLightType;
				Light.Type = bDirectional                      ? ERESceneLightType::Directional
				             : Instance.Type == PointLightType ? ERESceneLightType::Point
				             : Instance.Type == SpotLightType  ? ERESceneLightType::Spot
				                                               : ERESceneLightType::ProjectionSpot;
				auto LightField = [&](int32 F)
				{
					return F + (F >= 26 ? Instance.Layout->LightFieldOffset : 0) + (F >= 31 ? Instance.Layout->LightAttenuationOffset : 0);
				};
				auto Float = [&](int32 F) { return R.Read<float>(Instance.Fields[LightField(F)], TEXT("light parameter")); };
				auto Flag = [&](int32 F) { return R.Read<uint8>(Instance.Fields[LightField(F)], TEXT("light flag")) != 0; };
				Light.bEnabled = Flag(0);
				Light.Intensity = Float(1);
				const FVector3f RGB = R.Read<FVector3f>(Instance.Fields[3], TEXT("light color"));
				Light.Color = FLinearColor(RGB.X, RGB.Y, RGB.Z);
				Light.bTemperature = Flag(4);
				Light.Temperature = Float(5);
				Light.BounceIntensity = Float(6);
				Light.SpecularScale = Float(7);
				if (bDirectional)
				{
					// The dump calls this field v26. Treat it as a vector toward the sun in world space;
					// its sign/space are inferred from DD2 samples, not a verified runtime API contract.
					const FVector3f SourceDirection = R.Read<FVector3f>(Instance.Fields[LightField(26)], TEXT("light direction"));
					Light.Direction = -FVector(ConvertDirectionToUE(SourceDirection));
					Light.SourceAngle = Float(27);
					Light.bShadow = Flag(28);
				}
				else
				{
					Light.Unit = R.Read<int32>(Instance.Fields[LightField(26)], TEXT("light power unit"));
					Light.Range = Float(29) * 100.f;
					Light.SourceRadius = Float(28) * 100.f;
					Light.bShadow = Flag(Instance.Type == PointLightType ? 37 : 40);
					if (Instance.Type != PointLightType)
					{
						Light.Cone = Float(35);
						Light.Spread = Float(36);
					}
				}
				bool bValid = !RGB.ContainsNaN() && RGB.GetMin() >= 0 && !Light.Direction.ContainsNaN() && !Light.Direction.IsNearlyZero();
				for (float Value : {Light.Intensity, Light.BounceIntensity, Light.SpecularScale, Light.Range, Light.SourceRadius, Light.Cone, Light.Spread, Light.SourceAngle})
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
					if (Flag(31))
					{
						Scene.Diagnostics.AddUnique(
						    NSLOCTEXT("RE2UE", "SceneLightAttenuation", "Custom light attenuation is approximated with Unreal Engine falloff and the source reference effective range.").ToString());
					}
					if (!Instance.Strings.FindChecked(LightField(Instance.Type == PointLightType ? 35 : 38)).IsEmpty())
					{
						Scene.Diagnostics.AddUnique(NSLOCTEXT("RE2UE", "SceneLightIES", "IES light profiles are not imported. The lights are retained without the profiles.").ToString());
					}
					if (Instance.Type != PointLightType)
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
				++Scene.UnsupportedComponents.FindOrAdd(Instance.Layout->Name);
			}
		}
	}
	for (uint32 I = 0; I < Folders; ++I)
	{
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
		const FVector P = R.Read<FVector>(Instance.Fields[6], TEXT("universal offset"));
		if (P.ContainsNaN())
		{
			return R.Fail(TEXT("universal offset"), Instance.Fields[6], TEXT("invalid position"));
		}
		Node->LocalTransform.SetTranslation(ConvertPositionToUE(P));
	}
	for (int32 I = 0; I < Scene.Nodes.Num(); ++I)
	{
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
