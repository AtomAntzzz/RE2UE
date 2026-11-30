#pragma once
#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "ImageCore.h"

struct FREThumbnail
{
	TSharedPtr<FSlateDynamicImageBrush> Brush;
	FString Error;
	FString Package, Member;
	bool bRequested = false;
	int64 Bytes = 0;
};

class FREThumbnailCache
{
	struct FDecoded
	{
		FImage Image;
		FString Error;
	};

	struct FPending
	{
		TSharedPtr<FREThumbnail> Thumbnail;
		FString Name;
		TFuture<FDecoded> Future;
	};

	TMap<FString, TSharedPtr<FREThumbnail>> Images;
	TArray<FPending> Pending;

public:
	~FREThumbnailCache();
	TSharedPtr<FREThumbnail> Request(const FString& Package, const FString& Member);
	void Invalidate(const FString& Member);
	void Tick();
};
