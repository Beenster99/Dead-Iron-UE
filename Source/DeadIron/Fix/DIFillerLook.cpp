#include "Fix/DIFillerLook.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFillerCap.h"
#include "Fix/DIFixComponent.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIFluidDraw.h"
#include "Kit/DIKitComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DITeardownComponent.h"

namespace
{
const EDIServicePoint Points[3] = {EDIServicePoint::FuelCap, EDIServicePoint::RadCap, EDIServicePoint::OilCap};

bool CapOff(const FDIFixView& V, EDIServicePoint P)
{
	return P == EDIServicePoint::FuelCap ? V.bFuelCap : (P == EDIServicePoint::RadCap ? V.bRadCap : V.bOilCap);
}
} // namespace

UDIFillerLook::UDIFillerLook()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UDIFixComponent* UDIFillerLook::Fix() const { return GetOwner() ? GetOwner()->FindComponentByClass<UDIFixComponent>() : nullptr; }

int32 UDIFillerLook::IndexOf(EDIServicePoint P)
{
	for (int32 i = 0; i < 3; i++)
		if (Points[i] == P) return i;
	return -1;
}

bool UDIFillerLook::SeatOf(EDIServicePoint P, FVector& At, FVector& Up) const
{
	const UDIFixComponent* F = Fix();
	const AActor* T = GetOwner();
	if (!F || !T || !F->PointAt(P, At)) return false;
	Up = T->GetActorUpVector();
	// Where Dead Iron sat each cap (liveParts.ts: its middle 1.7 cm above the filler, the radiator's at
	// it, the oil filler's 1.2 cm above, each cap 3.4 cm tall): its underside.
	const float Down = P == EDIServicePoint::RadCap ? 1.7f : (P == EDIServicePoint::OilCap ? 0.5f : 0.f);
	At -= Up * Down;
	return true;
}

bool UDIFillerLook::PartGone(EDIServicePoint P) const
{
	const UDITeardownComponent* TD = GetOwner() ? GetOwner()->FindComponentByClass<UDITeardownComponent>() : nullptr;
	if (!TD) return false;
	if (P == EDIServicePoint::RadCap) return TD->IsGone(TEXT("radiator")) || TD->IsGone(TEXT("engine"));
	if (P == EDIServicePoint::OilCap) return TD->IsGone(TEXT("engine"));
	return false;
}

void UDIFillerLook::Build()
{
	bBuilt = true;
	AActor* T = GetOwner();
	if (!T || !T->GetRootComponent()) return;
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	for (int32 i = 0; i < 3; i++)
	{
		FFiller& Fl = Fillers[i];
		Fl.Point = Points[i];
		const float R = ADIFillerCap::RadiusOf(Fl.Point);
		UMaterialInstanceDynamic* CapLook = DIFluidDraw::Solid(this, ADIFillerCap::ColourOf(Fl.Point));
		Fl.Cap = DIFluidDraw::Make(T, T->GetRootComponent(), DIFluidDraw::CapOf(R), CapLook, *FString::Printf(TEXT("FillerCap%d"), i));
		if (Fl.Cap)
		{
			Fl.Cap->SetUsingAbsoluteScale(true);
			Made.Add(Fl.Cap);
		}
		if (CapLook) Made.Add(CapLook);
		// The open neck: a dark disc just inside its mouth (the radiator's shows its water near the top).
		UStaticMeshComponent* H = NewObject<UStaticMeshComponent>(T, *FString::Printf(TEXT("FillerNeck%d"), i));
		H->SetupAttachment(T->GetRootComponent());
		H->SetUsingAbsoluteScale(true);
		if (Cyl) H->SetStaticMesh(Cyl);
		H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		H->SetCastShadow(false);
		Fl.SurfaceLook = DIFluidDraw::Solid(this, FLinearColor(0.02f, 0.02f, 0.02f));
		if (Fl.SurfaceLook)
		{
			H->SetMaterial(0, Fl.SurfaceLook);
			Made.Add(Fl.SurfaceLook);
		}
		H->SetWorldScale3D(FVector(R * 1.4f / 100.f, R * 1.4f / 100.f, 0.15f / 100.f));
		H->SetVisibility(false);
		H->RegisterComponent();
		Fl.Hole = H;
		Made.Add(H);
	}
}

bool UDIFillerLook::CapShown(EDIServicePoint P) const
{
	const int32 i = IndexOf(P);
	return i >= 0 && Fillers[i].Cap && Fillers[i].Cap->IsVisible();
}

bool UDIFillerLook::ScrewingOn(EDIServicePoint P) const
{
	const int32 i = IndexOf(P);
	const UWorld* W = GetWorld();
	return i >= 0 && W && W->GetTimeSeconds() - Fillers[i].OnAt < double(ADIFillerCap::ScrewOnTime);
}

void UDIFillerLook::Draw(FFiller& Fl, const FDIFixView& V)
{
	FVector At, Up;
	const bool bHere = SeatOf(Fl.Point, At, Up) && !PartGone(Fl.Point);
	const bool bOpen = CapOff(V, Fl.Point);
	const double Now = GetWorld()->GetTimeSeconds();
	// Seen go back on: it screws down onto its neck.
	if (Fl.bSeen && Fl.bWasOpen && !bOpen) Fl.OnAt = Now;
	Fl.bWasOpen = bOpen;
	Fl.bSeen = true;
	if (Fl.Cap)
	{
		const bool bShow = bHere && !bOpen;
		if (bShow)
		{
			const FQuat Seat = FRotationMatrix::MakeFromZ(Up).ToQuat();
			const float U = FMath::Clamp(float(Now - Fl.OnAt) / ADIFillerCap::ScrewOnTime, 0.f, 1.f);
			// (The unscrewing played backwards: from a turn and a half up, down onto its thread.)
			const float Left = 1.f - FMath::SmoothStep(0.f, 1.f, U);
			const FQuat Turned = FQuat(Up, -2.f * PI * ADIFillerCap::Turns * Left) * Seat;
			Fl.Cap->SetWorldLocationAndRotation(At + Up * (ADIFillerCap::Rise * Left), Turned);
		}
		if (Fl.Cap->IsVisible() != bShow) Fl.Cap->SetVisibility(bShow);
	}
	if (Fl.Hole)
	{
		const bool bShow = bHere && bOpen;
		if (bShow)
		{
			Fl.Hole->SetWorldLocationAndRotation(At + Up * 0.2f, FRotationMatrix::MakeFromZ(Up).ToQuat());
			// Down the radiator's neck the water shows only when it's up near the top (liveParts.ts `show`).
			FLinearColor C(0.02f, 0.02f, 0.02f);
			if (Fl.Point == EDIServicePoint::RadCap && V.Water > 0.02f)
				C = FMath::Lerp(C, DIFluidDraw::FluidColour(TEXT("water")) * 0.7f, FMath::Square(FMath::Clamp(V.Water, 0.f, 1.f)));
			if (Fl.SurfaceLook) Fl.SurfaceLook->SetVectorParameterValue(TEXT("Color"), C);
		}
		if (Fl.Hole->IsVisible() != bShow) Fl.Hole->SetVisibility(bShow);
	}
}

void UDIFillerLook::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UDIFixComponent* F = Fix();
	if (!F) return;
	if (GetOwnerRole() == ROLE_Authority)
	{
		HostCheck -= DeltaTime;
		if (HostCheck <= 0.f)
		{
			HostCheck = 1.f;
			HostKeep();
		}
	}
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!bBuilt) Build();
	const FDIFixView& V = F->View();
	for (FFiller& Fl : Fillers) Draw(Fl, V);
}

// ---- host ----

ADIFillerCap* UDIFillerLook::LooseCap(EDIServicePoint P) const
{
	const int32 i = IndexOf(P);
	if (i < 0) return nullptr;
	if (ADIFillerCap* C = Loose[i].Get()) return C;
	// (Found by whose it is, should the host have lost track of it.)
	for (TActorIterator<ADIFillerCap> It(GetWorld()); It; ++It)
		if (It->Truck() == GetOwner() && It->Point() == P && !It->IsActorBeingDestroyed()) return *It;
	return nullptr;
}

ADIFillerCap* UDIFillerLook::HostSpawnCap(EDIServicePoint P, bool bAnimate)
{
	const int32 i = IndexOf(P);
	FVector At, Up;
	if (i < 0 || GetOwnerRole() != ROLE_Authority || !SeatOf(P, At, Up)) return nullptr;
	const FName Kind = ADIFillerCap::KindOf(P);
	const float H = float(DeadIronFluid::CapHeight(ADIFillerCap::RadiusOf(P)));
	ADIFillerCap* C = Cast<ADIFillerCap>(ADIKitItem::SpawnKind(GetWorld(), Kind, FTransform(FRotationMatrix::MakeFromZ(Up).ToQuat(), At + Up * (H * 0.5f)), 0.f));
	if (!C)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] fix: no %s to spawn (Data/Kit/items.json)"), *Kind.ToString());
		return nullptr;
	}
	C->HostSetFrom(GetOwner(), P, At, Up, bAnimate);
	Loose[i] = C;
	if (!bAnimate)
	{
		// Lying on the ground beside her filler (her own meshes hold nothing up).
		const AActor* T = GetOwner();
		const FVector Aside = At + T->GetActorRightVector() * 30.f * (P == EDIServicePoint::FuelCap ? -1.f : 1.f);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIFillerCapLay), false);
		Q.AddIgnoredActor(T);
		Q.AddIgnoredActor(C);
		FHitResult Hit;
		FVector Lay = Aside;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Aside + FVector(0, 0, 40), Aside - FVector(0, 0, 500), ECC_WorldStatic, Q)) Lay = Hit.ImpactPoint + FVector(0, 0, H * 0.5f + 1.f);
		C->HostLay(FTransform(FRotator(0.f, T->GetActorRotation().Yaw, 0.f), Lay));
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] fix: %s's %s was off with no cap about: laid by her at %s"), *T->GetName(), *Kind.ToString(), *Lay.ToCompactString());
	}
	return C;
}

void UDIFillerLook::HostCapped(EDIServicePoint P)
{
	const int32 i = IndexOf(P);
	ADIFillerCap* C = LooseCap(P);
	if (i >= 0) Loose[i] = nullptr;
	if (!C) return;
	if (APawn* Who = C->Holder())
		if (UDIKitComponent* K = UDIKitComponent::Of(Who))
			if (K->Carrying() == C) K->HostReleaseCarried();
	C->Destroy();
}

void UDIFillerLook::HostKeep()
{
	const UDIFixComponent* F = Fix();
	if (!F || !F->HostReady()) return;
	const FDIFixView& V = F->View();
	for (int32 i = 0; i < 3; i++)
	{
		const EDIServicePoint P = Points[i];
		ADIFillerCap* C = LooseCap(P);
		if (C) Loose[i] = C;
		if (CapOff(V, P) && !C && !PartGone(P)) HostSpawnCap(P, false);
		else if (!CapOff(V, P) && C) HostCapped(P);
	}
}
