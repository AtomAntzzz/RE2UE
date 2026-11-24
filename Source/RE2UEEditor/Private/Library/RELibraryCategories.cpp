#include "RELibraryCategories.h"
#include "Misc/Paths.h"

namespace
{
struct FRule
{
	const TCHAR* Path;
	const TCHAR* Category;
};

// The upstream MHWilds and PRAG catalog generators match the most specific fragment first.
const FRule Wilds[] = {
	{TEXT("art/model/character/ch01/000/0"), TEXT("Player/Hair/Male")},
	{TEXT("art/model/character/ch01/001/0"), TEXT("Player/Hair/Female")},
	{TEXT("art/model/character/ch01/000/1"), TEXT("Player/Eyebrows/Male")},
	{TEXT("art/model/character/ch01/001/1"), TEXT("Player/Eyebrows/Female")},
	{TEXT("art/model/character/ch01/000/2"), TEXT("Player/Beards/Male")},
	{TEXT("art/model/character/ch01/001/2"), TEXT("Player/Beards/Female")},
	{TEXT("art/model/character/ch00/000"), TEXT("Player/Head/Male")},
	{TEXT("art/model/character/ch00/001"), TEXT("Player/Head/Female")},
	{TEXT("art/model/character/ch01/5"), TEXT("NPC/Hair")},
	{TEXT("art/model/character/ch01/9"), TEXT("NPC/Hair")},
	{TEXT("art/model/character/ch00/5"), TEXT("NPC/Head")},
	{TEXT("art/model/character/ch00/8"), TEXT("NPC/Head")},
	{TEXT("art/model/character/ch00/9"), TEXT("NPC/Head")},
	{TEXT("art/vfx/mesh/common/shell"), TEXT("VFX/Ammo")},
	{TEXT("art/model/character/ch02"), TEXT("Armors/Male")},
	{TEXT("art/model/character/ch03"), TEXT("Armors/Female")},
	{TEXT("art/model/character/ch04"), TEXT("NPC/Body")},
	{TEXT("art/model/character/ch05"), TEXT("Palico")},
	{TEXT("art/model/character/ch07"), TEXT("Seikret")},
	{TEXT("art/model/character/ch80"), TEXT("Monsters/Endemic Life")},
	{TEXT("art/model/character/ch90"), TEXT("Monsters/Large")},
	{TEXT("art/model/character/ch91"), TEXT("Monsters/Small")},
	{TEXT("art/model/item/it50/15/"), TEXT("Items/Talismans")},
	{TEXT("art/model/stagemodel/sm"), TEXT("Stage/Set Models")},
	{TEXT("gui/ui_mesh/ui060000/st"), TEXT("UI/Minimap")},
	{TEXT("art/model/item/it48/"), TEXT("Items/Pendants")},
	{TEXT("art/model/item/it00"), TEXT("Weapons/Great Sword")},
	{TEXT("art/model/item/it01"), TEXT("Weapons/Sword and Shield")},
	{TEXT("art/model/item/it02"), TEXT("Weapons/Dual Blades")},
	{TEXT("art/model/item/it03"), TEXT("Weapons/Long Sword")},
	{TEXT("art/model/item/it04"), TEXT("Weapons/Hammer")},
	{TEXT("art/model/item/it05"), TEXT("Weapons/Hunting Horn")},
	{TEXT("art/model/item/it06"), TEXT("Weapons/Lance")},
	{TEXT("art/model/item/it07"), TEXT("Weapons/Gun Lance")},
	{TEXT("art/model/item/it08"), TEXT("Weapons/Switch Axe")},
	{TEXT("art/model/item/it09"), TEXT("Weapons/Charge Blade")},
	{TEXT("art/model/item/it10"), TEXT("Weapons/Insect Glaive")},
	{TEXT("art/model/item/it11"), TEXT("Weapons/Bow")},
	{TEXT("art/model/item/it12"), TEXT("Weapons/Heavy Bowgun")},
	{TEXT("art/model/item/it13"), TEXT("Weapons/Light Bowgun")},
	{TEXT("gamedesign/stage"), TEXT("Stage/Base")},
	{TEXT("art/model/item"), TEXT("Items/Misc")},
	{TEXT("gui/ui_mesh"), TEXT("UI")},
	{TEXT("art/stage"), TEXT("Stage/Parts")},
	{TEXT("art/vfx"), TEXT("VFX")},
};
const FRule Pragmata[] = {
	{TEXT("character/ch/ch00"), TEXT("Characters/Hugh")},
	{TEXT("character/ch/ch01"), TEXT("Characters/Diana")},
	{TEXT("environment/sm"), TEXT("Props")},
	{TEXT("environment/st"), TEXT("Stage Models")},
	{TEXT("character/ch/"), TEXT("Characters/Other")},
	{TEXT("item/model"), TEXT("Items")},
	{TEXT("vfx/"), TEXT("VFX")},
};
const FRule Onimusha[] = {
	{TEXT("art/model/character/"), TEXT("Characters")},
	{TEXT("art/model/item/"), TEXT("Items")},
	{TEXT("art/model/stagemodel/"), TEXT("Stage/Set Models")},
	{TEXT("art/stage/"), TEXT("Stage/Base")},
	{TEXT("gamedesign/environment/stage/"), TEXT("Stage/Base")},
	{TEXT("art/vfx/"), TEXT("VFX")},
	{TEXT("art/light/"), TEXT("Lighting")},
	{TEXT("gui/"), TEXT("UI")},
	{TEXT("sound/"), TEXT("Sound")},
	{TEXT("motion/enemy/"), TEXT("Animations/Enemies")},
	{TEXT("motion/npc/"), TEXT("Animations/NPC")},
	{TEXT("motion/player/"), TEXT("Animations/Player")},
	{TEXT("motion/talk/"), TEXT("Animations/Dialogue")},
	{TEXT("motion/gimmick/"), TEXT("Animations/Gimmicks")},
	{TEXT("motion/acting/"), TEXT("Animations/Acting")},
	{TEXT("motion/"), TEXT("Animations")},
	{TEXT("gamedesign/event/"), TEXT("Events")},
	{TEXT("gamedesign/gimmick/"), TEXT("Gimmicks")},
	{TEXT("gamedesign/story/"), TEXT("Story")},
	{TEXT("gamedesign/dialogue/"), TEXT("Dialogue")},
};

const TCHAR* Match(const FString& Path, TConstArrayView<FRule> Rules)
{
	for (const auto& Rule : Rules)
	{
		if (Path.Contains(Rule.Path, ESearchCase::CaseSensitive)) return Rule.Category;
	}
	return nullptr;
}
} // namespace

FString RE2UE::InferLibraryCategory(const FString& Game, const FString& SourcePath, const FString& Type, const FString& Category)
{
	if (Game != TEXT("MHWILDS") && Game != TEXT("PRAGMATA") && Game != TEXT("PRAG") && Game != TEXT("ONIMUSHA")) return {};
	// Only empty and standard, type-derived categories are candidates.
	if (!Category.IsEmpty() && Category != Type.ToUpper() + TEXT(" Files") &&
	    !(Type == TEXT("pfb") && Category == TEXT("Prefab Files")) &&
	    !(Type == TEXT("scn") && Category == TEXT("Scene Files")) &&
	    !(Type == TEXT("user") && Category == TEXT("UserData Files"))) return {};

	const FString Path = SourcePath.ToLower();
	if (Game == TEXT("ONIMUSHA"))
	{
		for (const auto& Rule : Onimusha)
		{
			if (Path.StartsWith(Rule.Path, ESearchCase::CaseSensitive)) return Rule.Category;
		}
		return {};
	}
	if (Game != TEXT("MHWILDS"))
	{
		const TCHAR* Found = Match(Path, Pragmata);
		return Found ? Found : FString();
	}
	// Published Wilds catalog corrections take precedence over its generator.
	static const TMap<FString, FString> Overrides = {
#include "REWildsCategoryOverrides.inl"
	};
	if (const auto* Exact = Overrides.Find(Path)) return *Exact;
	const TCHAR* Found = Match(Path, Wilds);
	if (!Found) return {};
	FString Result(Found);
	if (Type != TEXT("tex") && Result.StartsWith(TEXT("Armors/")))
	{
		TArray<FString> Parts;
		const FString Name = FPaths::GetBaseFilename(Path);
		Name.ParseIntoArray(Parts, TEXT("_"), false);
		if (Name.StartsWith(TEXT("ch")) && (Parts.Num() == 3 || Parts.Num() == 4) && Parts[2].Len() >= 4)
		{
			static const TCHAR* const Sections[] = {TEXT("Arms"), TEXT("Body"), TEXT("Helmet"), TEXT("Legs"), TEXT("Waist"), TEXT("Slinger")};
			const int32 Index = Parts[2][3] - TCHAR('1');
			Result /= Index >= 0 && Index < UE_ARRAY_COUNT(Sections) ? Sections[Index] : TEXT("Unknown Part");
		}
	}
	return Result;
}
