#include "Library/REMovieThumbnail.h"
#include "Library/RELibraryThumbnailScene.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"

namespace
{
using Microsoft::WRL::ComPtr;

HRESULT SampleFrame(IMFSourceReader* Reader, LONGLONG TimeWanted, bool bSeek, TArray<FColor>& Pixels)
{
	HRESULT Hr;
	const DWORD Video = MF_SOURCE_READER_FIRST_VIDEO_STREAM;
	PROPVARIANT Position = {};
	Position.vt = VT_I8;
	Position.hVal.QuadPart = TimeWanted;
	if (bSeek && FAILED(Hr = Reader->SetCurrentPosition(GUID_NULL, Position))) return Hr;
	ComPtr<IMFSample> Sample;
	// A compressed stream seeks to the preceding keyframe. Decode forward to the chosen presentation time.
	for (;;)
	{
		DWORD Flags = 0;
		LONGLONG Time = 0;
		ComPtr<IMFSample> Next;
		if (FAILED(Hr = Reader->ReadSample(Video, 0, nullptr, &Flags, &Time, &Next))) return Hr;
		if (Flags & MF_SOURCE_READERF_ERROR) return E_FAIL;
		if (Next)
		{
			Sample = MoveTemp(Next);
			if (Time >= Position.hVal.QuadPart) break;
		}
		if (Flags & MF_SOURCE_READERF_ENDOFSTREAM)
		{
			if (!Sample) return E_FAIL;
			break;
		}
	}
	ComPtr<IMFMediaType> Format;
	if (FAILED(Hr = Reader->GetCurrentMediaType(Video, &Format))) return Hr;
	UINT32 Width = 0, Height = 0;
	if (FAILED(Hr = MFGetAttributeSize(Format.Get(), MF_MT_FRAME_SIZE, &Width, &Height))) return Hr;
	if (!Width || !Height || uint64(Width) * Height > MAX_int32 / sizeof(FColor)) return E_INVALIDARG;
	// RGB32 output may include H.264 macroblock padding outside the visible picture.
	FIntRect Visible(0, 0, Width, Height);
	MFVideoArea Area = {};
	Hr = Format->GetBlob(MF_MT_GEOMETRIC_APERTURE, reinterpret_cast<UINT8*>(&Area), sizeof(Area), nullptr);
	if (SUCCEEDED(Hr))
	{
		const int32 X = Area.OffsetX.value, Y = Area.OffsetY.value;
		if (X < 0 || Y < 0 || Area.Area.cx <= 0 || Area.Area.cy <= 0 ||
		    int64(X) + Area.Area.cx > Width || int64(Y) + Area.Area.cy > Height) return E_INVALIDARG;
		Visible = FIntRect(X, Y, X + Area.Area.cx, Y + Area.Area.cy);
	}
	else if (Hr != MF_E_ATTRIBUTENOTFOUND) return Hr;
	ComPtr<IMFMediaBuffer> Buffer;
	if (FAILED(Hr = Sample->ConvertToContiguousBuffer(&Buffer))) return Hr;
	BYTE* Data = nullptr;
	DWORD Length = 0;
	if (FAILED(Hr = Buffer->Lock(&Data, nullptr, &Length))) return Hr;
	ON_SCOPE_EXIT { Buffer->Unlock(); };
	const int32 Stride = static_cast<int32>(MFGetAttributeUINT32(Format.Get(), MF_MT_DEFAULT_STRIDE, Width * 4));
	const int64 Pitch = FMath::Abs(int64(Stride));
	if (Pitch < Width * 4 || Pitch * (Height - 1) + Width * 4 > Length) return E_INVALIDARG;
	TArray<FColor> Frame;
	Frame.SetNumUninitialized(Visible.Area());
	for (int32 Y = 0; Y < Visible.Height(); ++Y)
	{
		const int32 SourceY = Visible.Min.Y + Y;
		const BYTE* Row = Data + (Stride < 0 ? Height - 1 - SourceY : SourceY) * Pitch;
		FMemory::Memcpy(Frame.GetData() + Y * Visible.Width(), Row + Visible.Min.X * 4, Visible.Width() * 4);
	}
	for (FColor& Color : Frame) Color.A = 255;
	constexpr int32 Size = FRELibraryThumbnailScene::Size;
	const double Scale = double(Size) / Visible.Size().GetMax();
	const int32 W = FMath::Max(1, FMath::RoundToInt(Visible.Width() * Scale));
	const int32 H = FMath::Max(1, FMath::RoundToInt(Visible.Height() * Scale));
	TArray<FColor> Scaled;
	Scaled.SetNumUninitialized(W * H);
	FImageCore::ResizeImage(FImageView(Frame.GetData(), Visible.Width(), Visible.Height()), FImageView(Scaled.GetData(), W, H));
	Pixels.Init(FColor::Transparent, Size * Size);
	for (int32 Y = 0; Y < H; ++Y)
	{
		FMemory::Memcpy(Pixels.GetData() + ((Size - H) / 2 + Y) * Size + (Size - W) / 2, Scaled.GetData() + Y * W, W * sizeof(FColor));
	}
	return S_OK;
}

HRESULT ReadMovieFrame(const FString& File, TArray<FColor>& Pixels, bool& bFoundDetail)
{
	ComPtr<IMFByteStream> Stream;
	HRESULT Hr = MFCreateFile(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST, MF_FILEFLAGS_NONE, *File, &Stream);
	if (FAILED(Hr)) return Hr;
	ComPtr<IMFAttributes> StreamInfo;
	if (FAILED(Hr = Stream.As(&StreamInfo))) return Hr;
	if (FAILED(Hr = StreamInfo->SetString(MF_BYTESTREAM_CONTENT_TYPE, L"video/mp4"))) return Hr;
	ComPtr<IMFAttributes> Settings;
	if (FAILED(Hr = MFCreateAttributes(&Settings, 1))) return Hr;
	if (FAILED(Hr = Settings->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, 1))) return Hr;
	ComPtr<IMFSourceReader> Reader;
	if (FAILED(Hr = MFCreateSourceReaderFromByteStream(Stream.Get(), Settings.Get(), &Reader))) return Hr;
	const DWORD Video = MF_SOURCE_READER_FIRST_VIDEO_STREAM;
	ComPtr<IMFMediaType> Output;
	if (FAILED(Hr = MFCreateMediaType(&Output))) return Hr;
	if (FAILED(Hr = Output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video))) return Hr;
	if (FAILED(Hr = Output->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32))) return Hr;
	if (FAILED(Hr = Reader->SetCurrentMediaType(Video, nullptr, Output.Get()))) return Hr;
	PROPVARIANT Duration = {};
	if (FAILED(Hr = Reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &Duration))) return Hr;
	ON_SCOPE_EXIT { PropVariantClear(&Duration); };
	if (Duration.vt != VT_UI8) return E_UNEXPECTED;

	// Some cutscenes fade to black for most of their duration. Try the usual frame first,
	// then inspect evenly spaced positions for real picture detail.
	// If every quick sample hits a fade, scan sequentially at half-second intervals.
	// Sparse title overlays in PRAGMATA can fall between all of the quick samples.
	constexpr LONGLONG HalfSecond = 5000000; // Media Foundation uses 100 ns units.
	const LONGLONG Length = Duration.hVal.QuadPart;
	for (LONGLONG Probe = -1; ; ++Probe)
	{
		const bool bSequential = Probe >= 24;
		const LONGLONG Time = bSequential ? (Probe - 24) * HalfSecond :
		    (Probe < 0 ? Length / 3 : Length * (2 * Probe + 1) / 48);
		if (bSequential && Time >= Length) break;
		if (FAILED(Hr = SampleFrame(Reader.Get(), Time, Probe <= 24, Pixels))) return Hr;
		double Sum = 0.0, Squares = 0.0;
		int32 Count = 0;
		for (const FColor& Pixel : Pixels)
		{
			if (!Pixel.A) continue;
			const double Luma = (Pixel.R * 54 + Pixel.G * 183 + Pixel.B * 19) / 256.0;
			Sum += Luma;
			Squares += Luma * Luma;
			++Count;
		}
		if (Squares / Count - FMath::Square(Sum / Count) > 4.0)
		{
			bFoundDetail = true;
			break;
		}
	}
	return S_OK;
}
}

bool RE2UE::RenderMovieThumbnail(const FString& NativeFile, TArray<FColor>& Pixels, FString& Error)
{
	FString File = FPaths::ConvertRelativePathToFull(NativeFile);
	FPaths::NormalizeFilename(File);
	TUniquePtr<FArchive> Source(IFileManager::Get().CreateFileReader(*File));
	char Magic[4];
	if (!Source || Source->TotalSize() < sizeof(Magic))
	{
		Error = FString::Printf(TEXT("Cannot read movie: %s"), *File);
		return false;
	}
	Source->Serialize(Magic, sizeof(Magic));
	Source.Reset();
	if (FMemory::Memcmp(Magic, "REMV", sizeof(Magic)) == 0)
	{
		// REMV is the descriptor. The MP4 with the same name lives under natives/<platform>/streaming/.
		const int32 Natives = File.Find(TEXT("/natives/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		const int32 PlatformEnd = Natives == INDEX_NONE ? INDEX_NONE : File.Find(TEXT("/"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Natives + 9);
		if (PlatformEnd == INDEX_NONE) { Error = TEXT("REMV file is outside a native platform directory"); return false; }
		File.InsertAt(PlatformEnd, TEXT("/streaming"));
	}
	const HRESULT Apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	ON_SCOPE_EXIT { if (SUCCEEDED(Apartment)) CoUninitialize(); };
	bool bFoundDetail = false;
	HRESULT Hr = Apartment == RPC_E_CHANGED_MODE ? S_OK : Apartment;
	if (SUCCEEDED(Hr)) Hr = MFStartup(MF_VERSION);
	if (SUCCEEDED(Hr))
	{
		Hr = ReadMovieFrame(File, Pixels, bFoundDetail);
		MFShutdown();
	}
	if (FAILED(Hr)) Error = FString::Printf(TEXT("Cannot decode movie frame (0x%08X): %s"), uint32(Hr), *File);
	else if (!bFoundDetail) Error = FString::Printf(TEXT("No distinguishable video frame at the sampled positions: %s"), *File);
	return SUCCEEDED(Hr) && bFoundDetail;
}
