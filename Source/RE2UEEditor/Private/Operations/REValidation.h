#pragma once
#include "RE2UETypes.h"
#include "Formats/REFormats.h"
#include "Library/REAssetLibrary.h"
#include "ImageCore.h"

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
	FImage Image;
};

struct FREPreparedMaterial
{
	FREMaterial Data;
	FString BaseTexture, NormalTexture;
	bool bNRRA = false, bMasked = false, bTwoSided = false;
	bool bReuseExisting = false;
};

struct FREPreparedAsset
{
	FREItemResult Result;
	FString Source, LogicalPath, Type;
	FREMesh Mesh;
	TArray<FREPreparedMaterial> Materials;
	TArray<FREPreparedTexture> Textures;
	TArray<FREFileStamp> Files;
};

namespace RE2UE
{
	struct FREPrepareReuse
	{
		FREOperationRequest Request;
		TSet<FString> Textures, Materials;
	};

	FREPreparedAsset Prepare(const FREAssetLibrary& Library,
	    const FREAssetEntry& Entry,
	    const FRESourceBinding& Binding,
	    bool bDecode,
	    const FREPrepareReuse* Reuse = nullptr);
	void Issue(FREItemResult& Result,
	    const FString& Code,
	    const FString& Stage,
	    const FString& Path,
	    const FString& Message,
	    const FString& Action,
	    bool bBlocking = true);
	FString TargetPackage(const FREOperationRequest& Request, const FString& LogicalPath, const FString& Prefix);
} // namespace RE2UE
