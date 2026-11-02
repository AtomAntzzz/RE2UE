#pragma once

#include "CoreMinimal.h"

namespace RE2UE
{
	// The extraction groups are independent of catalog categories and the browse whitelist.
	inline const TMap<FString, TSet<FString>>& PakCategories()
	{
		static const TMap<FString, TSet<FString>> Categories{{TEXT("Model Files"), {TEXT("mesh"), TEXT("stmesh"), TEXT("gtl"), TEXT("strands")}},
		    {TEXT("Model Related Files"),
		        {TEXT("mdf2"),
		            TEXT("chain"),
		            TEXT("chain2"),
		            TEXT("clsp"),
		            TEXT("sfur"),
		            TEXT("gpuc"),
		            TEXT("gpus"),
		            TEXT("vmap"),
		            TEXT("ziva"),
		            TEXT("zivacomb"),
		            TEXT("jntexprgraph"),
		            TEXT("jcns"),
		            TEXT("fbxskel"),
		            TEXT("refskel"),
		            TEXT("skeleton"),
		            TEXT("jmap"),
		            TEXT("mpci"),
		            TEXT("sbd"),
		            TEXT("cfil")}},
		    {TEXT("Texture Files"), {TEXT("tex")}},
		    {TEXT("Animation Files"),
		        {TEXT("mot"),
		            TEXT("clip"),
		            TEXT("motlist"),
		            TEXT("motfsm"),
		            TEXT("motfsmv2"),
		            TEXT("motfsm2"),
		            TEXT("motbank"),
		            TEXT("mcambank"),
		            TEXT("mcamlist"),
		            TEXT("ucurve"),
		            TEXT("ucurvelist"),
		            TEXT("bhvt"),
		            TEXT("fsmv2"),
		            TEXT("tmlfsm2"),
		            TEXT("tmlbld")}},
		    {TEXT("User Files"), {TEXT("user")}},
		    {TEXT("Prefab Files"), {TEXT("pfb")}},
		    {TEXT("Scene Files"), {TEXT("scn")}},
		    {TEXT("Text Files"), {TEXT("msg")}},
		    {TEXT("Effect Files"), {TEXT("efx")}},
		    {TEXT("Audio Files"), {TEXT("bnk"), TEXT("pck"), TEXT("spck"), TEXT("sbnk"), TEXT("wcbk"), TEXT("wcc"), TEXT("wcp"), TEXT("wel")}},
		    {TEXT("Video Files"), {TEXT("mov")}},
		    {TEXT("Other Files"), {TEXT("gui"), TEXT("mmtr")}}};
		return Categories;
	}

	inline FString PakCategory(const FString& Type)
	{
		for (const auto& Pair : PakCategories())
		{
			if (Pair.Value.Contains(Type))
			{
				return Pair.Key;
			}
		}
		return TEXT("Other Files");
	}
} // namespace RE2UE
