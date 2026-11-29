#pragma once
#include "RE2UETypes.h"
#include "Formats/REFormats.h"
#include "Formats/REMotlistReader.h"
#include "Formats/REMotbankReader.h"
#include "Formats/REMotfsmReader.h"
#include "Formats/REChainReader.h"
#include "Formats/REStrandsReader.h"
#include "Formats/RESceneReader.h"
#include "Library/REAssetLibrary.h"
#include "ImageCore.h"

class FREMaterialResolver;

struct FREFileStamp
{
	FString Path;
	int64 Size = -1;
	FDateTime Modified;
};

struct FREPreparedTexture
{
	FString LogicalPath, Identity, BaseSource, UsedSource;
	bool bSRGB = false;
	bool bReuseExisting = false;
	bool bUncompressed = false;
	ERETextureShape Shape = ERETextureShape::Texture2D;
	FImage Image;
};

struct FREPreparedMaterial
{
	FREMaterial Data;
	FString BaseTexture, NormalTexture, MaskTexture, EmissiveTexture;
	FString BaseSlot, NormalSlot, MaskSlot, EmissiveSlot;
	FString Parent = TEXT("M_DD2SurfaceV3");
	TMap<FName, FString> ExtraTextureSlots, ExtraTextures;
	TSet<FName> ExtraSRGBTextures;
	TArray<FString> SurfaceWarnings;
	TMap<FName, float> Scalars;
	TMap<FName, FLinearColor> Vectors;
	bool bMasked = false, bTwoSided = false, bTranslucent = false;
	bool bConstantColor = false;
	bool bDefaultSlot = false;
	bool bReuseExisting = false;
};

struct FREPreparedAsset
{
	FREItemResult Result;
	FString Source, LogicalPath, Type;
	FREMesh Mesh;
	TSharedPtr<FREMesh> ShadowMesh;
	FREMotionList Motions;
	FREMotionBank MotionBank;
	TSharedPtr<FJsonObject> MotionUserVariables, MotionJointMap;
	TMap<FString, TSharedPtr<FJsonObject>> ClipJointMaps;
	FREMotionFsm MotionFsm;
	TMap<FName, int32> LocomotionRoles;
	TArray<FREMotionClip> PlayerLocomotionClips;
	FString PlayerLocomotionNotes, PlayerLocomotionError;
	// Successfully decoded references, in bank order, for bounded batch reloading.
	TMap<int32, FString> MotionBankSources;
	TMap<FString, FString> ExternalMotionSources;
	FREStrandsData Strands;
	FString GroomMaterialPath;
	TMap<FName, float> GroomShading;
	FREGroomPhysics GroomPhysics;
	TArray<TSharedPtr<FREPreparedAsset>> OwnedGrooms;
	FREChainFile Chain;
	TSharedPtr<FREPreparedAsset> OwnedChain;
	FREScene Scene;
	TMap<FString, TSharedPtr<FREPreparedAsset>> SceneMeshes;
	bool bAnimationMetadataOnly = false;
	// Source metadata can belong to a clip later removed by the selection or skeleton check.
	bool bKeepMotionSourceData = false;
	TArray<FREPreparedMaterial> Materials;
	TArray<FREPreparedTexture> Textures;
	TArray<FREFileStamp> Files;
};

namespace RE2UE
{
	bool ReadStandaloneMotion(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionList& List, FString& Error);
	void ResolveExternalMotionActions(FREMotionList& List, TFunctionRef<bool(const FString&, TArray<uint8>&, FString&)> Load);
	struct FREPrepareReuse
	{
		FREOperationRequest Request;
		TMap<FString, ERETextureShape> Textures;
		TSet<FString> Materials;
	};

	bool HasImportProfile(const FString& Game);
	FREPreparedAsset Prepare(const FREAssetLibrary& Library,
	    const FREAssetEntry& Entry,
	    const FRESourceBinding& Binding,
	    bool bDecode,
	    const FREPrepareReuse* Reuse = nullptr,
	    FREMaterialResolver* MaterialResolver = nullptr,
	    const FString& ExplicitMdf = FString(),
	    bool bSceneContext = false,
	    EREMeshReadMode Mode = EREMeshReadMode::Full,
	    bool bRequirePlayerProfile = false,
	    const FREOperationRequest* ImportRequest = nullptr);
	void Issue(FREItemResult& Result, const FString& Code, const FString& Stage, const FString& Path, const FString& Message, const FString& Action, bool bBlocking = true);
	FString TargetPackage(const FREOperationRequest& Request, const FString& LogicalPath, const FString& Prefix);
	FString MaterialTargetPackage(const FREOperationRequest& Request, const FString& LogicalPath, const FString& MaterialName);
	inline FString TextureTargetPackage(const FREOperationRequest& Request, const FString& LogicalPath, bool bSRGB)
	{
		return TargetPackage(Request, LogicalPath, bSRGB ? TEXT("T_") : TEXT("T_Linear_"));
	}
} // namespace RE2UE
