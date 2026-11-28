#include "REMotbankReader.h"
#include "REBinaryReader.h"
#include "REPakReader.h"

bool RE2UE::ReadMotbank(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionBank& Out, FString& Error)
{
	FREBinaryReader Reader(Bytes, Source, Error);
	const uint32 Version = Reader.Read<uint32>(0, TEXT("version"));
	const uint32 HeaderSize = Version == 1 ? 36 : 44;
	if (!Reader.Range(0, HeaderSize, 1, TEXT("MOTBANK header")))
	{
		return false;
	}
	if ((Version != 1 && Version != 3 && Version != 4) || Reader.Read<uint32>(4, TEXT("magic")) != 0x6b6e626d)
	{
		return Reader.Fail(TEXT("MOTBANK header"), 0, TEXT("expected MOTBANK 1, 3 or 4"));
	}
	const uint64 Table = Reader.Read<uint64>(16, TEXT("entry table"));
	const uint32 Count = Reader.Read<uint32>(HeaderSize - 4, TEXT("entry count"));
	if ((Count && Table < HeaderSize) || !Reader.Range(Table, Count, 24, TEXT("entry table")))
	{
		return Reader.Fail(TEXT("entry table"), 16, TEXT("invalid entry table"));
	}
	auto Path = [&](uint64 Offset, const TCHAR* Extension, FString& Value, FString& RawValue) -> bool
	{
		if (Offset < HeaderSize)
		{
			return Reader.Fail(TEXT("resource path"), Offset, TEXT("path overlaps header"));
		}
		RawValue = Reader.String(Offset, true, TEXT("resource path"));
		if (!Reader.Ok())
		{
			return false;
		}
		// MOTBANK resource strings can carry a leading @ marker. Current MHW PAK
		// hashes and REE-Lib PrependBasePath agree on the unmarked lookup path.
		// Preserve the exact source string and validate the resulting resource path.
		const FString Lookup = RawValue.StartsWith(TEXT("@")) ? RawValue.Mid(1) : RawValue;
		if (!FREPakArchive::ValidateResourcePath(Lookup, Value, Error))
		{
			return false;
		}
		Value.ToLowerInline();
		if (!Value.EndsWith(Extension))
		{
			return Reader.Fail(TEXT("resource path"), Offset, TEXT("unexpected resource extension"));
		}
		return true;
	};
	FREMotionBank Parsed;
	Parsed.Version = Version;
	const uint64 Uvar = Reader.Read<uint64>(24, TEXT("UVAR path"));
	const uint64 Jmap = Version == 1 ? 0 : Reader.Read<uint64>(32, TEXT("JMAP path"));
	if (Uvar && !Path(Uvar, TEXT(".uvar"), Parsed.UserVariables, Parsed.RawUserVariables))
	{
		return false;
	}
	if (Jmap && !Path(Jmap, TEXT(".jmap"), Parsed.JointMap, Parsed.RawJointMap))
	{
		return false;
	}
	for (uint32 I = 0; I < Count; ++I)
	{
		const uint64 Offset = Table + uint64(I) * 24;
		FREMotionBankEntry Entry;
		if (!Path(Reader.Read<uint64>(Offset, TEXT("MOTLIST path")), TEXT(".motlist"), Entry.Path, Entry.RawPath))
		{
			return false;
		}
		Entry.Identity = Reader.Read<uint64>(Offset + 8, TEXT("identity"));
		Entry.Attributes = Reader.Read<uint64>(Offset + 16, TEXT("attributes"));
		Parsed.Entries.Add(MoveTemp(Entry));
	}
	Out = MoveTemp(Parsed);
	return true;
}
