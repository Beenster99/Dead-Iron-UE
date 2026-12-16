// Dead Iron UE's look for its screens (DIStyle.h).
#include "UI/Front/DIStyle.h"

#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Game/DISettings.h"
#include "Fonts/CompositeFont.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundWaveProcedural.h"
#include "Styling/CoreStyle.h"
#include "UObject/StrongObjectPtr.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIStyle, Log, All);

const FLinearColor FDIStyle::Paint(0.80f, 0.75f, 0.62f);
const FLinearColor FDIStyle::PaintDim(0.52f, 0.50f, 0.41f);
const FLinearColor FDIStyle::Yellow(0.70f, 0.45f, 0.06f);
const FLinearColor FDIStyle::Tape(0.010f, 0.010f, 0.012f);
const FLinearColor FDIStyle::TapeOn(0.36f, 0.012f, 0.008f);
const FLinearColor FDIStyle::TapeOff(0.035f, 0.035f, 0.035f);
const FLinearColor FDIStyle::Emboss(0.88f, 0.87f, 0.83f);
const FLinearColor FDIStyle::Ink(0.025f, 0.018f, 0.014f);
const FLinearColor FDIStyle::Warn(1.0f, 0.42f, 0.10f);
const FLinearColor FDIStyle::Shade(0.0f, 0.0f, 0.0f, 0.55f);

namespace
{
const TCHAR* FaceFile(EDIFace F)
{
	switch (F)
	{
	case EDIFace::Stencil: return TEXT("StardosStencil-Bold.ttf");
	case EDIFace::Label: return TEXT("BarlowCondensed-SemiBold.ttf");
	case EDIFace::Value: return TEXT("BarlowCondensed-Medium.ttf");
	case EDIFace::Heading: return TEXT("BarlowCondensed-Bold.ttf");
	case EDIFace::Type: return TEXT("CourierPrime-Regular.ttf");
	case EDIFace::TypeBold: return TEXT("CourierPrime-Bold.ttf");
	default: return TEXT("");
	}
}
const TCHAR* SurfaceFile(EDISurface S) { return S == EDISurface::Plate ? TEXT("plate.jpg") : TEXT("paper.jpg"); }
const TCHAR* SoundFile(EDIMenuSound S)
{
	switch (S)
	{
	case EDIMenuSound::Move: return TEXT("menu_hover.wav");
	case EDIMenuSound::Choose: return TEXT("menu_choose.wav");
	case EDIMenuSound::Back: return TEXT("menu_back.wav");
	default: return TEXT("menu_step.wav");
	}
}

struct FLoaded
{
	TStrongObjectPtr<UFont> Fonts[int32(EDIFace::Count)];
	TStrongObjectPtr<UTexture2D> Textures[int32(EDISurface::Count)];
	bool bTexTried[int32(EDISurface::Count)] = {};
	// Each sound's 16-bit mono PCM (44.1 kHz), its header stripped.
	TArray<uint8> Pcm[int32(EDIMenuSound::Count)];
	bool bSoundTried[int32(EDIMenuSound::Count)] = {};
	double LastPlayed[int32(EDIMenuSound::Count)] = {};
};
FLoaded& Loaded()
{
	static FLoaded L;
	return L;
}

// A WAV's data chunk (PCM 16-bit mono, as Data/UI/Sounds holds).
bool ReadWav(const FString& Path, TArray<uint8>& Out)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path) || Bytes.Num() < 44) return false;
	int32 At = 12;
	while (At + 8 <= Bytes.Num())
	{
		const int32 Size = Bytes[At + 4] | (Bytes[At + 5] << 8) | (Bytes[At + 6] << 16) | (Bytes[At + 7] << 24);
		if (FMemory::Memcmp(&Bytes[At], "data", 4) == 0)
		{
			const int32 N = FMath::Min(Size, Bytes.Num() - At - 8);
			Out.Append(&Bytes[At + 8], N);
			return N > 0;
		}
		At += 8 + Size + (Size & 1);
	}
	return false;
}
} // namespace

FString FDIStyle::Dir()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/UI"));
}

UFont* FDIStyle::Font(EDIFace Face)
{
	const int32 I = int32(Face);
	if (I < 0 || I >= int32(EDIFace::Count)) return nullptr;
	TStrongObjectPtr<UFont>& Slot = Loaded().Fonts[I];
	if (Slot.IsValid()) return Slot.Get();
	const FString Path = Dir() / TEXT("Fonts") / FaceFile(Face);
	UFont* F = NewObject<UFont>(GetTransientPackage(), NAME_None, RF_Transient);
	F->FontCacheType = EFontCacheType::Runtime;
	// (The canvas draws a font at its legacy size times the caller's scale: the engine's own HUD font's size,
	// so the HUD and the prompts keep their scales.)
	F->LegacyFontSize = GEngine && GEngine->GetMediumFont() ? GEngine->GetMediumFont()->LegacyFontSize : 24;
	if (FPaths::FileExists(Path))
	{
		// (As FCoreStyle makes Roboto: the file loaded lazily by the font cache, hinted for the screen.)
		F->GetMutableInternalCompositeFont().DefaultTypeface.Fonts.Reset();
		F->GetMutableInternalCompositeFont().DefaultTypeface.AppendFont(TEXT("Regular"), Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	}
	else
	{
		UE_LOG(LogDIStyle, Warning, TEXT("[DeadIron] style: %s is missing, using Roboto"), *Path);
		F->GetMutableInternalCompositeFont() = *FCoreStyle::GetDefaultFont();
	}
	Slot.Reset(F);
	return F;
}

FSlateFontInfo FDIStyle::Info(EDIFace Face, int32 Size, float LetterSpacing)
{
	FSlateFontInfo I(Font(Face), Size, TEXT("Regular"));
	I.LetterSpacing = int32(LetterSpacing);
	return I;
}

UTexture2D* FDIStyle::Texture(EDISurface Surface)
{
	const int32 I = int32(Surface);
	if (I < 0 || I >= int32(EDISurface::Count)) return nullptr;
	FLoaded& L = Loaded();
	if (!L.bTexTried[I])
	{
		L.bTexTried[I] = true;
		const FString Path = Dir() / TEXT("Textures") / SurfaceFile(Surface);
		UTexture2D* T = FPaths::FileExists(Path) ? FImageUtils::ImportFileAsTexture2D(Path) : nullptr;
		if (T)
		{
			T->SRGB = true;
			T->LODGroup = TEXTUREGROUP_UI;
			T->UpdateResource();
			L.Textures[I].Reset(T);
		}
		else
		{
			UE_LOG(LogDIStyle, Warning, TEXT("[DeadIron] style: %s won't load; plain colour instead"), *Path);
		}
	}
	return L.Textures[I].Get();
}

FSlateBrush FDIStyle::Brush(EDISurface Surface, const FLinearColor& Tint)
{
	FSlateBrush B;
	B.TintColor = FSlateColor(Tint);
	if (UTexture2D* T = Texture(Surface))
	{
		B.SetResourceObject(T);
		B.ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
		B.DrawAs = ESlateBrushDrawType::Image;
		// The plate's 2K scan covers about 1.3 m of steel: drawn at its own size and tiled, never stretched.
		B.Tiling = Surface == EDISurface::Plate ? ESlateBrushTileType::Both : ESlateBrushTileType::NoTile;
	}
	else
	{
		B.DrawAs = ESlateBrushDrawType::Box;
		B.TintColor = FSlateColor(Surface == EDISurface::Plate ? FLinearColor(0.05f, 0.08f, 0.05f) * Tint : FLinearColor(0.75f, 0.55f, 0.32f) * Tint);
	}
	return B;
}

static void DIStyleLoadSound(int32 I)
{
	FLoaded& L = Loaded();
	if (L.bSoundTried[I]) return;
	L.bSoundTried[I] = true;
	const EDIMenuSound Sound = EDIMenuSound(I);
	if (!ReadWav(FDIStyle::Dir() / TEXT("Sounds") / SoundFile(Sound), L.Pcm[I]))
	{
		UE_LOG(LogDIStyle, Warning, TEXT("[DeadIron] style: the menu sound %s won't load"), SoundFile(Sound));
	}
}

void FDIStyle::Warm()
{
	// Everything the menus read from disk on first use, read now, behind the loading screen (Docs/Loading.md):
	// the 2K plate and card scans decoded, the click sounds read, and each face's file opened and its common
	// letters measured at the menus' sizes. Otherwise the first page, the first hover and the first click each
	// stalled a frame or more.
	for (int32 I = 0; I < int32(EDISurface::Count); ++I) Texture(EDISurface(I));
	for (int32 I = 0; I < int32(EDIMenuSound::Count); ++I) DIStyleLoadSound(I);
	if (!FSlateApplication::IsInitialized()) return;
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	static const FString Letters = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 .,:;!?'\"()-+/%\u00a3&");
	for (int32 F = 0; F < int32(EDIFace::Count); ++F)
		for (const int32 Size : {11, 14, 16, 19, 22, 28, 40, 57})
			Measure->Measure(Letters, Info(EDIFace(F), Size));
}

void FDIStyle::Play(UWorld* World, EDIMenuSound Sound)
{
	const int32 I = int32(Sound);
	if (!World || I < 0 || I >= int32(EDIMenuSound::Count)) return;
	FLoaded& L = Loaded();
	DIStyleLoadSound(I);
	if (L.Pcm[I].Num() == 0) return;
	// (Not the same sound twice inside 40 ms: a mouse swept over the rows ticks, it doesn't buzz.)
	const double Now = FPlatformTime::Seconds();
	if (Now - L.LastPlayed[I] < 0.04) return;
	L.LastPlayed[I] = Now;
	USoundWaveProcedural* W = NewObject<USoundWaveProcedural>(GetTransientPackage());
	W->SetSampleRate(44100);
	W->NumChannels = 1;
	W->Duration = float(L.Pcm[I].Num() / 2) / 44100.f;
	W->SoundGroup = SOUNDGROUP_Default;
	W->bLooping = false;
	W->QueueAudio(L.Pcm[I].GetData(), L.Pcm[I].Num());
	// (At Settings' Sound effects volume, taken here: Game/DISettings.h OwnVolumeClass.)
	W->SoundClassObject = FDISettings::OwnVolumeClass();
	const float Volume = FMath::Max(0.0005f, FDISettings::Get().VolumeFor(FDISettings::SoundEffects));
	UGameplayStatics::PlaySound2D(World, W, Volume, 1.f, 0.f, nullptr, nullptr, true);   // sound-reach: 2D, a menu click (UI sound, heard with the game paused)
}
