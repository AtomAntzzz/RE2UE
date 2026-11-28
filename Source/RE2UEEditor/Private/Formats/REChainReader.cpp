#include "Formats/REChainReader.h"
#include "Formats/REBinaryReader.h"
#include "Formats/REStringHash.h"
#include "Dom/JsonObject.h"
#include "Misc/Base64.h"
#include "Serialization/JsonSerializer.h"

namespace
{
// CHAIN21 and CHAIN53 are documented by NSACloud/RE-Chain-Editor (54ed5d4). CHAIN55 and CHAIN2 13/15/17 layouts checked against real source files and
// REE-Lib Chain2File.cs (9fe1901). Version 17 removes two header pointers and adds chain2lod.
bool Table(FREBinaryReader& R, uint64 Offset, uint64 Count, uint64 Stride, const TCHAR* Name)
{
	return (!Count || Offset) ? R.Range(Offset, Count, Stride, Name) : R.Fail(Name, Offset, TEXT("nonempty table has null offset"));
}

float Number(FREBinaryReader& R, uint64 At, const TCHAR* Name)
{
	const float Value = R.Read<float>(At, Name);
	if (!FMath::IsFinite(Value)) R.Fail(Name, At, TEXT("non-finite number"));
	return Value;
}

FVector3f Vector(FREBinaryReader& R, uint64 At, const TCHAR* Name)
{
	return FVector3f(Number(R, At, Name), Number(R, At + 4, Name), Number(R, At + 8, Name));
}

FQuat4f Quaternion(FREBinaryReader& R, uint64 At, const TCHAR* Name)
{
	// Preserve the source orientation; conversion to UE coordinates belongs to the builder.
	return FQuat4f(Number(R, At, Name), Number(R, At + 4, Name), Number(R, At + 8, Name), Number(R, At + 12, Name));
}

bool Nodes(FREBinaryReader& R, uint64 At, int32 Count, const FREChainFile& File, TArray<FREChainNode>& Out)
{
	const bool bChain21 = File.Version == 21;
	const uint64 Stride = File.bChain2 ? 96 : (bChain21 ? 64 : 80);
	if (!Table(R, At, Count, Stride, TEXT("nodes"))) return false;
	for (int32 I = 0; I < Count; ++I)
	{
		const uint64 P = At + I * Stride;
		FREChainNode N;
		N.AngleLimitDirection = Quaternion(R, P, TEXT("node orientation"));
		N.AngleLimitRad = Number(R, P + 16, TEXT("angle limit"));
		N.AngleLimitDistance = Number(R, P + 20, TEXT("angle distance"));
		N.AngleLimitRestitution = Number(R, P + 24, TEXT("angle restitution"));
		N.CollisionRadius = Number(R, P + 32, TEXT("node radius"));
		N.CollisionFilterFlags = R.Read<int32>(P + 36, TEXT("node collision filter"));
		N.AttrFlags = R.Read<uint32>(P + 48, TEXT("node flags"));
		N.ConstraintJointHash = R.Read<uint32>(P + 52, TEXT("constraint joint hash"));
		N.WindCoefficient = Number(R, P + 56, TEXT("node wind"));
		N.AngleMode = R.Read<uint8>(P + 60, TEXT("angle mode"));
		N.CollisionShape = R.Read<uint8>(P + 61, TEXT("node shape"));
		N.AttachType = R.Read<uint8>(P + 62, TEXT("attach type"));
		N.RotationType = R.Read<uint8>(P + 63, TEXT("rotation type"));
		const uint64 Jiggle = bChain21 ? 0 : R.Read<uint64>(P + 64, TEXT("jiggle offset"));
		N.bHasJiggle = Jiggle != 0;
		if (Jiggle) R.Range(Jiggle, 1, 72, TEXT("jiggle data"));
		N.GravityCoefficient = bChain21 ? 1.f : Number(R, P + 72, TEXT("gravity coefficient"));
		if (File.bChain2)
		{
			N.JointHash = R.Read<uint32>(P + 76, TEXT("joint hash"));
			N.BasePosition = Vector(R, P + 80, TEXT("node base position"));
		}
		if (N.CollisionRadius < 0 || N.AngleLimitRad < 0) R.Fail(TEXT("node"), P, TEXT("negative radius or angle limit"));
		if (N.AngleMode && N.AngleLimitDirection.SizeSquared() < SMALL_NUMBER) R.Fail(TEXT("node orientation"), P, TEXT("constrained node has a zero quaternion"));
		if (!R.Ok()) return false;
		Out.Add(N);
	}
	return true;
}
}

uint32 RE2UE::HashChainBoneName(const FString& Name)
{
	return HashUTF16(Name);
}

bool RE2UE::ReadChain(TConstArrayView<uint8> Bytes, const FString& Source, FREChainFile& Out, FString& Error)
{
	Out = FREChainFile();
	FREBinaryReader R(Bytes, Source, Error);
	if (!R.Range(0, 1, 8, TEXT("chain signature"))) return false;
	FREChainFile File;
	File.Version = R.Read<uint32>(0, TEXT("version"));
	const uint32 Magic = R.Read<uint32>(4, TEXT("magic"));
	File.bChain2 = Magic == 0x326e6863;
	if (Magic != 0x6e616863 && !File.bChain2) return R.Fail(TEXT("magic"), 4, TEXT("not a chain or chain2 file"));
	if (File.bChain2 ? (File.Version != 13 && File.Version != 15 && File.Version != 17) : (File.Version != 21 && File.Version != 53 && File.Version != 55))
		return R.Fail(TEXT("version"), 0, TEXT("supported layouts: chain.21/53/55 and chain2.13/15/17"));
	const bool bChain21 = File.Version == 21;
	if (!R.Range(0, 1, bChain21 ? 104 : 112, TEXT("chain header"))) return false;
	const bool bCompactHeader = File.bChain2 && File.Version == 17;
	const uint64 SettingsAt = R.Read<uint64>(bCompactHeader ? 48 : (bChain21 ? 56 : 64), TEXT("settings offset"));
	const uint64 CollisionsAt = R.Read<uint64>(bCompactHeader ? 16 : 24, TEXT("collisions offset"));
	const uint64 GroupsAt = R.Read<uint64>(bCompactHeader ? 24 : 40, TEXT("groups offset"));
	const uint64 LinksAt = R.Read<uint64>(bCompactHeader ? 32 : 48, TEXT("links offset"));
	const uint64 WindAt = R.Read<uint64>(bCompactHeader ? 56 : (bChain21 ? 64 : 72), TEXT("wind offset"));
	const uint64 Counts = (bCompactHeader || bChain21) ? 72 : 80;
	File.GroupCount = R.Read<uint8>(Counts, TEXT("group count"));
	const int32 SettingCount = R.Read<uint8>(Counts + 1, TEXT("settings count"));
	const int32 CollisionCount = R.Read<uint8>(Counts + 2, TEXT("collision count"));
	const int32 WindCount = R.Read<uint8>(Counts + 3, TEXT("wind count"));
	const int32 LinkCount = R.Read<uint8>(Counts + 4, TEXT("link count"));
	const int32 SettingsStride = File.bChain2 ? 184 : (bChain21 ? 128 : 176);
	const int32 GroupStride = File.bChain2 ? 104 : (bChain21 ? 48 : 120);
	const int32 CollisionStride = bChain21 ? 56 : 80;
	const int32 LinkStride = File.bChain2 ? 40 : 32;
	if (!Table(R, SettingsAt, SettingCount, SettingsStride, TEXT("settings")) || !Table(R, GroupsAt, File.GroupCount, GroupStride, TEXT("groups")) ||
	    !Table(R, CollisionsAt, CollisionCount, CollisionStride, TEXT("collisions")) || !Table(R, LinksAt, LinkCount, LinkStride, TEXT("links")) ||
	    !Table(R, WindAt, WindCount, 184, TEXT("wind settings"))) return false;
	auto Diagnostic = [&](int32 GroupIndex, FString Message) { File.Diagnostics.Add({GroupIndex, MoveTemp(Message)}); };
	if (WindCount) Diagnostic(INDEX_NONE, TEXT("Wind settings retained in source metadata; native wind solver equivalence is unsupported."));
	if (!bCompactHeader && R.Read<uint64>(32, TEXT("extra data"))) Diagnostic(INDEX_NONE, TEXT("Extra chain data retained in source metadata; its semantics are unsupported."));
	if (bCompactHeader)
	{
		const uint64 Lod = R.Read<uint64>(64, TEXT("chain2 LOD path offset"));
		if (Lod)
		{
			R.String(Lod, true, TEXT("chain2 LOD path"));
			if (!R.Ok()) return false;
			Diagnostic(INDEX_NONE, TEXT("Chain2 LOD selection is retained in source metadata; simulation uses the authored chains."));
		}
	}
	if (File.bChain2 && R.Read<uint64>(bCompactHeader ? 40 : 56, TEXT("free links"))) Diagnostic(INDEX_NONE, TEXT("Free links retained in source metadata; native conversion is unsupported."));
	for (int32 I = 0; I < SettingCount; ++I)
	{
		FString RecordError;
		FREBinaryReader S(Bytes, Source, RecordError);
		const uint64 P = SettingsAt + I * SettingsStride;
		FREChainSettings Setting;
		Setting.Id = S.Read<uint32>(P + (File.bChain2 ? 8 : 24), TEXT("setting id"));
		Setting.Gravity = Vector(S, P + (File.bChain2 ? 16 : 32), TEXT("gravity"));
		Setting.Damping = Number(S, P + (File.bChain2 ? 32 : 56), TEXT("damping"));
		Setting.SpringForce = Number(S, P + (File.bChain2 ? 64 : (bChain21 ? 68 : 88)), TEXT("spring force"));
		Setting.Friction = Number(S, P + (File.bChain2 ? 84 : (bChain21 ? 84 : 124)), TEXT("friction"));
		Setting.ChainType = File.bChain2 ? 0 : S.Read<uint8>(P + 28, TEXT("chain type"));
		if (!bChain21) Setting.SpringCalcType = S.Read<uint8>(P + (File.bChain2 ? 13 : 100), TEXT("spring mode"));
		const uint64 Filter = S.Read<uint64>(P, TEXT("filter path offset"));
		if (Filter) S.String(Filter, true, TEXT("filter path"));
		if (File.bChain2) Table(S, S.Read<uint64>(P + 168, TEXT("settings subdata offset")), S.Read<uint32>(P + 136, TEXT("settings subdata count")), 16, TEXT("settings subdata"));
		if (File.Settings.ContainsByPredicate([&](const FREChainSettings& Other) { return Other.Id == Setting.Id; })) S.Fail(TEXT("setting id"), P, TEXT("duplicate id"));
		if (!S.Ok()) { Diagnostic(INDEX_NONE, FString::Printf(TEXT("Setting %d: %s"), I, *RecordError)); continue; }
		if (Setting.ChainType) Diagnostic(INDEX_NONE, FString::Printf(TEXT("Setting %u has unsupported chain type %u."), Setting.Id, Setting.ChainType));
		File.Settings.Add(Setting);
	}
	for (int32 I = 0; I < File.GroupCount; ++I)
	{
		FString RecordError;
		FREBinaryReader G(Bytes, Source, RecordError);
		const uint64 P = GroupsAt + I * GroupStride;
		FREChainGroup Group;
		Group.Index = I;
		Group.SettingId = G.Read<int32>(P + (File.bChain2 ? 8 : 16), TEXT("setting id"));
		const int32 Count = G.Read<uint8>(P + (File.bChain2 ? 12 : 20), TEXT("node count"));
		Group.WindId = G.Read<int8>(P + (File.bChain2 ? 15 : 23), TEXT("wind id"));
		Group.TerminateBoneHash = G.Read<uint32>(P + (File.bChain2 ? 88 : 24), TEXT("terminal hash"));
		Group.AttrFlags = G.Read<uint32>(P + (File.bChain2 ? 68 : 28), TEXT("group flags"));
		if (!bChain21)
		{
			Group.AngleLimitDirectionMode = G.Read<uint8>(P + (File.bChain2 ? 61 : 93), TEXT("angle direction mode"));
			Group.SubGroupCount = G.Read<uint16>(P + (File.bChain2 ? 62 : 94), TEXT("subgroup count"));
		}
		if (!File.bChain2)
		{
			const uint64 NameAt = G.Read<uint64>(P, TEXT("terminal name offset"));
			if (NameAt) Group.TerminateBoneName = G.String(NameAt, true, TEXT("terminal name"));
			Group.CollisionFilterFlags = G.Read<int32>(P + 32, TEXT("group filter"));
			Group.ExtraNodeLocalPosition = Vector(G, P + 36, TEXT("extra node position"));
		}
		if (!Count) G.Fail(TEXT("group"), P, TEXT("empty node chain"));
		if (!File.Settings.ContainsByPredicate([&](const FREChainSettings& Setting) { return int64(Setting.Id) == Group.SettingId; })) G.Fail(TEXT("setting id"), P, TEXT("missing or invalid setting"));
		Nodes(G, G.Read<uint64>(P + (File.bChain2 ? 0 : 8), TEXT("node offset")), Count, File, Group.Nodes);
		const uint64 SubAt = bChain21 ? 0 : G.Read<uint64>(P + (File.bChain2 ? 80 : 112), TEXT("subgroup offset"));
		if (Table(G, SubAt, Group.SubGroupCount, 16, TEXT("subgroups")))
		{
			for (int32 J = 0; J < Group.SubGroupCount && G.Ok(); ++J)
			{
				TArray<FREChainNode> SubNodes;
				Nodes(G, G.Read<uint64>(SubAt + J * 16, TEXT("subgroup node offset")), Count, File, SubNodes);
			}
		}
		if (!G.Ok()) { Diagnostic(I, MoveTemp(RecordError)); continue; }
		if (Group.SubGroupCount) Diagnostic(I, TEXT("Subgroup simulation retained in source metadata; native conversion is unsupported."));
		if (Group.Nodes.ContainsByPredicate([](const FREChainNode& N) { return N.bHasJiggle || N.AttachType || N.RotationType || N.ConstraintJointHash; })) Diagnostic(I, TEXT("Jiggle/attachment/rotation/constraint-joint semantics require approximation; original values retained."));
		if (Group.Nodes.ContainsByPredicate([](const FREChainNode& N) { return N.AngleMode > 2 || N.CollisionShape > 2; })) Diagnostic(I, TEXT("Non-cone/hinge angle mode or non-sphere/capsule node shape requires approximation; original values retained."));
		File.Groups.Add(MoveTemp(Group));
	}
	for (int32 I = 0; I < CollisionCount; ++I)
	{
		FString RecordError;
		FREBinaryReader C(Bytes, Source, RecordError);
		const uint64 P = CollisionsAt + I * CollisionStride;
		FREChainCollision Collision;
		Collision.Index = I;
		Collision.Position = Vector(C, P + 8, TEXT("collision position"));
		Collision.PairPosition = Vector(C, P + 20, TEXT("collision pair position"));
		if (!bChain21) Collision.Rotation = Quaternion(C, P + 32, TEXT("collision rotation"));
		Collision.JointHash = C.Read<uint32>(P + (bChain21 ? 32 : 52), TEXT("collision joint"));
		Collision.PairJointHash = C.Read<uint32>(P + (bChain21 ? 36 : 56), TEXT("collision pair joint"));
		Collision.Radius = Number(C, P + (bChain21 ? 40 : 60), TEXT("collision radius"));
		Collision.EndRadius = bChain21 ? Collision.Radius : Number(C, P + 64, TEXT("collision end radius"));
		Collision.Shape = C.Read<uint8>(P + (bChain21 ? 48 : 72), TEXT("collision shape"));
		Collision.SubDataCount = C.Read<uint16>(P + (bChain21 ? 50 : 74), TEXT("collision subdata count"));
		Collision.CollisionFilterFlags = C.Read<int32>(P + (bChain21 ? 52 : 76), TEXT("collision filter"));
		if (Collision.SubDataCount) Table(C, C.Read<uint64>(P, TEXT("collision subdata offset")), Collision.SubDataCount, 64, TEXT("collision subdata"));
		if (Collision.Radius < 0 || Collision.EndRadius < 0) C.Fail(TEXT("collision"), P, TEXT("negative radius"));
		if (!C.Ok()) { Diagnostic(INDEX_NONE, FString::Printf(TEXT("Collision %d: %s"), I, *RecordError)); continue; }
		if (Collision.Shape != 1 && Collision.Shape != 2) Diagnostic(INDEX_NONE, FString::Printf(TEXT("Collision %d shape %u has no exact native sphere/capsule equivalent."), I, Collision.Shape));
		if (Collision.SubDataCount) Diagnostic(INDEX_NONE, FString::Printf(TEXT("Collision %d subdata retained in source metadata; native conversion is unsupported."), I));
		File.Collisions.Add(Collision);
	}
	for (int32 I = 0; I < LinkCount; ++I)
	{
		FString RecordError;
		FREBinaryReader L(Bytes, Source, RecordError);
		const uint64 P = LinksAt + I * LinkStride;
		const uint64 Tail = P + (File.bChain2 ? 32 : 24);
		FREChainLink Link;
		Link.Index = I;
		Link.GroupHashA = L.Read<uint32>(P + 8, TEXT("link group A"));
		Link.GroupHashB = L.Read<uint32>(P + 12, TEXT("link group B"));
		Link.ShrinkLimit = Number(L, P + 16, TEXT("link shrink"));
		Link.ExpandLimit = Number(L, P + 20, TEXT("link expand"));
		Link.Mode = L.Read<uint8>(Tail, TEXT("link mode"));
		Link.NodeCount = L.Read<uint8>(Tail + 4, TEXT("link node count"));
		Link.SkipGroupA = L.Read<uint8>(Tail + 5, TEXT("link skip A"));
		Link.SkipGroupB = L.Read<uint8>(Tail + 6, TEXT("link skip B"));
		const uint64 NodeAt = L.Read<uint64>(P, TEXT("link nodes offset"));
		// Null node data is valid: count can refer to the linked groups without collision records.
		if (NodeAt && L.Range(NodeAt, Link.NodeCount, 8, TEXT("link nodes")))
			for (int32 J = 0; J < Link.NodeCount; ++J) Link.CollisionRadii.Add(Number(L, NodeAt + J * 8, TEXT("link radius")));
		if (!L.Ok()) { Diagnostic(INDEX_NONE, FString::Printf(TEXT("Link %d: %s"), I, *RecordError)); continue; }
		Diagnostic(INDEX_NONE, FString::Printf(TEXT("Link %d retained; cross-group solver equivalence is unsupported."), I));
		File.Links.Add(MoveTemp(Link));
	}
	TSharedRef<FJsonObject> Metadata = MakeShared<FJsonObject>();
	Metadata->SetStringField(TEXT("source"), Source);
	Metadata->SetStringField(TEXT("format"), File.bChain2 ? TEXT("chain2") : TEXT("chain"));
	Metadata->SetNumberField(TEXT("version"), File.Version);
	Metadata->SetStringField(TEXT("units"), TEXT("source RE axes; meters; radians"));
	Metadata->SetStringField(TEXT("sourceBytesBase64"), FBase64::Encode(Bytes.GetData(), Bytes.Num()));
	FJsonSerializer::Serialize(Metadata, TJsonWriterFactory<>::Create(&File.SourceMetadataJson));
	Out = MoveTemp(File);
	return true;
}
