#include "Kit/DILcdScreen.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "TextureResource.h"

namespace
{
const TCHAR* LookPath = TEXT("/Game/Dash/M_DIDialFace.M_DIDialFace");
// (Over the glass by a hair: laid in it, not standing off it as the old letters did.)
constexpr float OverGlassCm = 0.02f;

UMaterialInterface* LookMaterial()
{
	static TWeakObjectPtr<UMaterialInterface> Have;
	static bool bWarned = false;
	if (!Have.IsValid()) Have = LoadObject<UMaterialInterface>(nullptr, LookPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Have.IsValid() && !bWarned)
	{
		bWarned = true;
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] lcd: %s is missing (Tools/dash/ue_build_dash.py): the tools' screens can't be drawn"), LookPath);
	}
	return Have.Get();
}

UTexture2D* WhiteDot()
{
	static TWeakObjectPtr<UTexture2D> Have;
	if (Have.IsValid()) return Have.Get();
	// A lamp's lens: round, bright in the middle (8 x 8, its alpha the round).
	UTexture2D* T = UTexture2D::CreateTransient(8, 8, PF_R8G8B8A8, TEXT("DILcdLed"));
	if (!T) return nullptr;
	T->SRGB = true;
	T->Filter = TF_Bilinear;
	uint8* P = static_cast<uint8*>(T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Y = 0; Y < 8; ++Y)
		for (int32 X = 0; X < 8; ++X)
		{
			const float Dx = (X - 3.5f) / 4.f, Dy = (Y - 3.5f) / 4.f, R = FMath::Sqrt(Dx * Dx + Dy * Dy);
			uint8* O = P + (Y * 8 + X) * 4;
			O[0] = O[1] = O[2] = uint8(FMath::Clamp(255.f * (1.15f - 0.4f * R), 0.f, 255.f));
			O[3] = R < 1.f ? 255 : 0;
		}
	T->GetPlatformData()->Mips[0].BulkData.Unlock();
	T->UpdateResource();
	T->AddToRoot();   // (one for the whole game, shared by every wrench)
	Have = T;
	return T;
}
} // namespace

UProceduralMeshComponent* UDILcdScreen::Quad(UStaticMeshComponent* On, FName Socket, const FVector& At, const FVector2D& SizeCm, const FLinearColor& Vertex, UMaterialInstanceDynamic* M)
{
	// In the socket's frame: x out of the glass, y across (to the right seen from in front), z up the figures.
	UProceduralMeshComponent* Q = NewObject<UProceduralMeshComponent>(On->GetOwner());
	Q->SetupAttachment(On, Socket);
	Q->SetRelativeLocation(At);
	Q->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Q->SetCastShadow(false);
	Q->SetMobility(EComponentMobility::Movable);
	Q->bUseAsyncCooking = false;
	const float Hw = SizeCm.X * 0.5f, Hh = SizeCm.Y * 0.5f;
	const TArray<FVector> Pos = {FVector(0, -Hw, Hh), FVector(0, Hw, Hh), FVector(0, Hw, -Hh), FVector(0, -Hw, -Hh)};
	const TArray<FVector2D> Uv = {FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1)};
	const TArray<FVector> Nrm = {FVector::ForwardVector, FVector::ForwardVector, FVector::ForwardVector, FVector::ForwardVector};
	const TArray<FLinearColor> Col = {Vertex, Vertex, Vertex, Vertex};
	const TArray<FProcMeshTangent> Tan = {FProcMeshTangent(0, 1, 0), FProcMeshTangent(0, 1, 0), FProcMeshTangent(0, 1, 0), FProcMeshTangent(0, 1, 0)};
	// (Both windings: whichever way the socket's frame turns it, the side you look at is drawn. Four triangles.)
	const TArray<int32> Tri = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};
	Q->CreateMeshSection_LinearColor(0, Pos, Tri, Nrm, Uv, Col, Tan, false);
	Q->SetMaterial(0, M);
	Q->RegisterComponent();
	return Q;
}

UDILcdScreen* UDILcdScreen::Make(UStaticMeshComponent* On, FName Socket, const FVector2D& SizeCm, const FIntPoint& Px, float Backlight, const DeadIronLcd::Look& InColours)
{
	UMaterialInterface* Mat = LookMaterial();
	if (!On || !On->GetOwner() || !Mat || Px.X <= 0 || Px.Y <= 0) return nullptr;
	UDILcdScreen* S = NewObject<UDILcdScreen>(On->GetOwner());
	S->SetupAttachment(On, Socket);
	S->RegisterComponent();
	S->Tool = On;
	S->Size = Px;
	S->Colours = InColours;
	S->Picture = UTexture2D::CreateTransient(Px.X, Px.Y, PF_R8G8B8A8);
	if (!S->Picture)
	{
		S->DestroyComponent();
		return nullptr;
	}
	S->Picture->SRGB = true;
	S->Picture->Filter = TF_Bilinear;
	S->Picture->AddressX = TA_Clamp;
	S->Picture->AddressY = TA_Clamp;
	S->Picture->UpdateResource();
	S->Look = UMaterialInstanceDynamic::Create(Mat, S);
	S->Look->SetTextureParameterValue(TEXT("Face"), S->Picture);
	S->Look->SetScalarParameterValue(TEXT("Glow"), Backlight);
	S->Glass = Quad(On, Socket, FVector(OverGlassCm, 0, 0), SizeCm, FLinearColor::White, S->Look);
	return S;
}

void UDILcdScreen::Show(const std::vector<DeadIronLcd::Line>& Lines)
{
	FString Key;
	for (const DeadIronLcd::Line& L : Lines) Key += UTF8_TO_TCHAR(L.Text.c_str()) + FString(TEXT("|"));
	if (bPainted && Key == Shown) return;
	bPainted = true;
	Shown = Key;
	if (!Picture) return;
	std::vector<uint8_t> Rgba;
	DeadIronLcd::Paint(Lines, Size.X, Size.Y, Rgba, Colours);
	// (A new copy each time: the render thread frees it once it has been uploaded.)
	const uint32 Bytes = uint32(Rgba.size());
	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(Bytes));
	FMemory::Memcpy(Copy, Rgba.data(), Bytes);
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Size.X, Size.Y);
	Picture->UpdateTextureRegions(0, 1, Region, uint32(Size.X * 4), 4, Copy,
		[](uint8* Data, const FUpdateTextureRegion2D* Regions) {
			FMemory::Free(Data);
			delete Regions;
		});
}

int32 UDILcdScreen::AddLed(FName Socket, const FVector& At, const FVector2D& SizeCm, const FLinearColor& Colour)
{
	UMaterialInterface* Mat = LookMaterial();
	if (!Tool || !Mat) return INDEX_NONE;
	if (!LedLook)
	{
		LedLook = UMaterialInstanceDynamic::Create(Mat, this);
		if (UTexture2D* Dot = WhiteDot()) LedLook->SetTextureParameterValue(TEXT("Face"), Dot);
		LedLook->SetScalarParameterValue(TEXT("Glow"), 12.f);
	}
	UProceduralMeshComponent* Q = Quad(Tool, Socket, At + FVector(OverGlassCm, 0, 0), SizeCm, FLinearColor(Colour.R, Colour.G, Colour.B, 1.f), LedLook);
	Q->SetVisibility(false);
	return Leds.Add(Q);
}

void UDILcdScreen::SetLed(int32 Index, bool bLit)
{
	if (Leds.IsValidIndex(Index) && Leds[Index] && Leds[Index]->IsVisible() != bLit) Leds[Index]->SetVisibility(bLit);
}

void UDILcdScreen::Remove()
{
	if (Glass) Glass->DestroyComponent();
	for (UProceduralMeshComponent* L : Leds)
		if (L) L->DestroyComponent();
	Glass = nullptr;
	Leds.Reset();
	DestroyComponent();
}

int32 UDILcdScreen::Triangles() const
{
	return (Glass ? 4 : 0) + Leds.Num() * 4;
}
