#include "Fix/DIFillerLook.h"

#include "Sim/Workshop/Threads.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFillerCap.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixSubsystem.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIFluidDraw.h"
#include "Kit/DIKitComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Sim/Fix/Dipstick.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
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
	// (Square to a sloping top, as its neck stands: Data/Fix/filler_necks.json.)
	FVector NeckAt, NeckUp;
	if ((P == EDIServicePoint::RadCap || P == EDIServicePoint::OilCap) && NeckFloorAt(P, NeckAt, NeckUp)) Up = NeckUp;
	// Where Dead Iron sat each cap (liveParts.ts: its middle 1.7 cm above the filler, the radiator's at
	// it, the oil filler's 1.2 cm above, each cap 3.4 cm tall): its underside.
	const float Down = P == EDIServicePoint::RadCap ? 1.7f : (P == EDIServicePoint::OilCap ? 0.5f : 0.f);
	At -= Up * Down;
	return true;
}

bool UDIFillerLook::NeckFloorAt(EDIServicePoint P, FVector& At, FVector& Up) const
{
	const UDIFixComponent* F = Fix();
	const AActor* T = GetOwner();
	const FDIKindFix* K = F ? F->KindFix() : nullptr;
	if (!K || !T || !F->PointAt(P, At)) return false;
	const int32 i = P == EDIServicePoint::RadCap ? 0 : 1;
	const FVector Local = DITruckFrame::DirToUnreal(K->Works.NeckUp[i]).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	Up = T->GetActorTransform().TransformVectorNoScale(Local);
	At += Up * float(K->Works.NeckFloor[i]);
	return true;
}

bool UDIFillerLook::PartGone(EDIServicePoint P) const
{
	const UDITeardownComponent* TD = GetOwner() ? GetOwner()->FindComponentByClass<UDITeardownComponent>() : nullptr;
	if (!TD) return false;
	if (P == EDIServicePoint::RadCap) return TD->IsGone(TEXT("radiator")) || TD->NoEngine();
	if (P == EDIServicePoint::OilCap) return TD->NoEngine();
	return false;
}

namespace
{
// The game's own plain shapes (Sim/Kit/Fluids): a 100 cm cube and cylinder like the engine's, and the dipstick's
// ring (2.4 cm through its tube's middle, a 0.35 cm round tube), built once.
struct FShapes
{
	DeadIronFluid::Geo Box, Cylinder, Ring;
	FShapes()
	{
		DeadIronFluid::BoxShape(Box);
		DeadIronFluid::CylinderShape(24, Cylinder);
		DeadIronFluid::TorusShape(2.4, 0.35, 24, 8, Ring);
	}
};
const FShapes& Shapes()
{
	static const FShapes S;
	return S;
}
} // namespace

void UDIFillerLook::Build()
{
	bBuilt = true;
	AActor* T = GetOwner();
	if (!T || !T->GetRootComponent()) return;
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
		// The open neck (the person, 1 Dec 2026: "the engine oil cap and radiator cap should show a hole (not a
		// flat surface)"): a short metal neck standing on her with its bore going down black (the radiator's
		// floor shows her water when it's up near the top). The game's own meshes (Sim/Kit/Fluids NeckShape),
		// not the engine's basic shapes, which count as grey boxes in the release's check.
		DeadIronFluid::Geo RimGeo, ThroatGeo, FloorGeo;
		DeadIronFluid::NeckShape(NeckInner(R), NeckOuter(R), NeckHeight, NeckSkirt, 32, RimGeo, ThroatGeo, FloorGeo);
		Fl.SurfaceLook = DIFluidDraw::Solid(this, FLinearColor::Black);
		UMaterialInstanceDynamic* BoreLook = DIFluidDraw::Solid(this, FLinearColor::Black);
		UMaterialInstanceDynamic* RimLook = DIFluidDraw::Solid(this, FLinearColor(0.32f, 0.31f, 0.29f));
		UProceduralMeshComponent* H = DIFluidDraw::Make(T, T->GetRootComponent(), ThroatGeo, BoreLook, *FString::Printf(TEXT("FillerNeck%d"), i));
		UProceduralMeshComponent* Fo = DIFluidDraw::Make(T, T->GetRootComponent(), FloorGeo, Fl.SurfaceLook, *FString::Printf(TEXT("FillerNeckFloor%d"), i));
		UProceduralMeshComponent* Rm = DIFluidDraw::Make(T, T->GetRootComponent(), RimGeo, RimLook, *FString::Printf(TEXT("FillerNeckRim%d"), i));
		for (UMaterialInstanceDynamic* Mi : {Fl.SurfaceLook, BoreLook, RimLook})
			if (Mi) Made.Add(Mi);
		for (UProceduralMeshComponent* C : {H, Fo, Rm})
			if (C)
			{
				C->SetUsingAbsoluteScale(true);
				C->SetCastShadow(false);
				C->SetVisibility(false);
				Made.Add(C);
			}
		Fl.Hole = H;
		Fl.Floor = Fo;
		Fl.Rim = Rm;
	}
	BuildDipstick();
}

void UDIFillerLook::BuildDipstick()
{
	AActor* T = GetOwner();
	if (!T) return;
	using namespace DeadIronFix;
	DipRoot = NewObject<USceneComponent>(T, TEXT("DipstickRoot"));
	DipRoot->SetupAttachment(T->GetRootComponent());
	DipRoot->SetUsingAbsoluteScale(true);
	DipRoot->RegisterComponent();
	Made.Add(DipRoot);
	// One box of the stick, in the root's frame (cm): its middle, its size (x across the blade, y through
	// it, z along it), its colour. The sizes step out from the blade to the oil to the notches so no two
	// faces lie together (the person: keep an eye on z-fighting).
	auto Box = [&](const TCHAR* Name, const FVector& Mid, const FVector& Size, const FLinearColor& C, UMaterialInstanceDynamic** OutLook = nullptr,
				   const DeadIronFluid::Geo* Shape = nullptr) -> UMeshComponent* {
		UMaterialInstanceDynamic* Look = DIFluidDraw::Solid(this, C);
		UProceduralMeshComponent* M = DIFluidDraw::Make(T, DipRoot, Shape ? *Shape : Shapes().Box, Look, Name);
		if (!M) return nullptr;
		M->SetCastShadow(false);
		M->SetRelativeLocation(Mid);
		M->SetRelativeScale3D(Size / 100.f);
		if (Look)
		{
			Made.Add(Look);
			if (OutLook) *OutLook = Look;
		}
		Made.Add(M);
		return M;
	};
	const float L = float(Dip::Length);
	DipBlade = Box(TEXT("DipstickBlade"), FVector(0, 0, -L * 0.5f), FVector(1.0f, 0.25f, L), FLinearColor(0.63f, 0.64f, 0.65f));
	UMaterialInstanceDynamic* OilLook = nullptr;
	DipFilm = Box(TEXT("DipstickOil"), FVector(0, 0, -L), FVector(1.3f, 0.55f, 1.f), FLinearColor(0.6f, 0.42f, 0.11f), &OilLook);
	DipOilLook = OilLook;
	for (const double Up : {Dip::Low, Dip::Full})
		DipBits.Add(Box(*FString::Printf(TEXT("DipstickNotch%d"), (int32)Up), FVector(0, 0, -L + float(Up)), FVector(1.6f, 0.85f, 0.3f), FLinearColor(0.16f, 0.17f, 0.18f)));
	// The ring to pull it by (Dead Iron's: orange, 2.4 cm round, in the blade's plane), its foot at the root.
	const float RingR = 2.4f;
	if (UMeshComponent* M = Box(TEXT("DipstickRing"), FVector(0, 0, RingR), FVector(100.f), FLinearColor(0.85f, 0.59f, 0.16f), nullptr, &Shapes().Ring))
		DipBits.Add(M);
	DipRoot->SetVisibility(false, true);
}

bool UDIFillerLook::NeckShown(EDIServicePoint P) const
{
	const int32 i = IndexOf(P);
	return i >= 0 && Fillers[i].Hole && Fillers[i].Rim && Fillers[i].Floor && Fillers[i].Hole->IsVisible() && Fillers[i].Rim->IsVisible() && Fillers[i].Floor->IsVisible();
}

bool UDIFillerLook::DipstickBladeShown() const { return DipBlade && DipBlade->IsVisible(); }

void UDIFillerLook::DrawDipstick(const FDIFixView& V, float Dt)
{
	if (!DipRoot) return;
	using namespace DeadIronFix;
	const UDIFixComponent* F = Fix();
	const AActor* T = GetOwner();
	FVector Top;
	const UDITeardownComponent* TD = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const bool bHere = F && T && F->PointAt(EDIServicePoint::Dipstick, Top) && !(TD && TD->NoEngine());
	if (!bHere)
	{
		if (DipRoot->IsVisible()) DipRoot->SetVisibility(false, true);
		DipOut = 0.f;
		return;
	}
	DipOut = float(StepOut(DipOut, V.bDipstick, Dt));
	// The oil wets it only while it's home in the sump (Dead Iron's): what it shows is what it picked up.
	if (DipOut <= 0.f || DipWet < 0.f) DipWet = float(WetLength(V.OilMark));
	const FVector Up = T->GetActorUpVector();
	// Whoever is looking on this machine.
	FVector Eye = Top + T->GetActorRightVector() * 100.f;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (PC->PlayerCameraManager) Eye = PC->PlayerCameraManager->GetCameraLocation();
	auto ToV = [](const FVector& X) { return DeadIronSim::V3(X.X, X.Y, X.Z); };
	const DipPose P = PoseAt(DipOut, ToV(Top), ToV(Up), ToV(Eye - Top));
	const FVector Along(P.Along.x, P.Along.y, P.Along.z), Face(P.Face.x, P.Face.y, P.Face.z);
	DipRoot->SetWorldLocationAndRotation(FVector(P.Root.x, P.Root.y, P.Root.z), FRotationMatrix::MakeFromZY(Along, Face).ToQuat());
	if (!DipRoot->IsVisible()) DipRoot->SetVisibility(true, true);
	// Home, only the ring shows above the tube: the blade (wider than the tube) is hidden down it.
	const bool bBlade = DipOut > 0.f;
	if (DipBlade && DipBlade->IsVisible() != bBlade) DipBlade->SetVisibility(bBlade);
	for (int32 i = 0; i < 2 && i < DipBits.Num(); i++)
		if (DipBits[i] && DipBits[i]->IsVisible() != bBlade) DipBits[i]->SetVisibility(bBlade);
	if (DipFilm)
	{
		const bool bWet = bBlade && DipWet > 0.05f;
		if (DipFilm->IsVisible() != bWet) DipFilm->SetVisibility(bWet);
		// From just under the foot (it caps the tip) up to the wet length.
		DipFilm->SetRelativeLocation(FVector(0, 0, float(-Dip::Length) + DipWet * 0.5f - 0.05f));
		DipFilm->SetRelativeScale3D(FVector(1.3f, 0.55f, FMath::Max(0.1f, DipWet + 0.1f)) / 100.f);
		double R, G, B;
		OilColour(V.OilDirt, R, G, B);
		if (DipOilLook) DipOilLook->SetVectorParameterValue(TEXT("Color"), FLinearColor(float(R), float(G), float(B)));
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
			// (Screwing down: from a turn and a half undone, anticlockwise, round clockwise onto its thread.)
			const FQuat Turned = FQuat(Up, float(DeadIronWorkshop::TurnAngleUE(DeadIronWorkshop::EThreadWay::Undo, 2.f * PI * ADIFillerCap::Turns * Left))) * Seat;
			Fl.Cap->SetWorldLocationAndRotation(At + Up * (ADIFillerCap::Rise * Left), Turned);
		}
		if (Fl.Cap->IsVisible() != bShow) Fl.Cap->SetVisibility(bShow);
	}
	if (Fl.Hole)
	{
		FVector Floor, FloorUp;
		const bool bShow = bHere && bOpen && NeckFloorAt(Fl.Point, Floor, FloorUp);
		if (bShow)
		{
			const FQuat Rot = FRotationMatrix::MakeFromZ(FloorUp).ToQuat();
			for (UMeshComponent* C : {Fl.Hole, Fl.Floor, Fl.Rim})
				if (C) C->SetWorldLocationAndRotation(Floor, Rot);
			// Down the radiator's neck the water shows only when it's up near the top (liveParts.ts `show`).
			FLinearColor C = FLinearColor::Black;
			if (Fl.Point == EDIServicePoint::RadCap && V.Water > 0.02f)
				C = FMath::Lerp(C, DIFluidDraw::FluidColour(TEXT("water")) * 0.5f, FMath::Square(FMath::Clamp(V.Water, 0.f, 1.f)));
			if (Fl.SurfaceLook) Fl.SurfaceLook->SetVectorParameterValue(TEXT("Color"), C);
		}
		for (UMeshComponent* C : {Fl.Hole, Fl.Floor, Fl.Rim})
			if (C && C->IsVisible() != bShow) C->SetVisibility(bShow);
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
	DrawDipstick(V, DeltaTime);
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
