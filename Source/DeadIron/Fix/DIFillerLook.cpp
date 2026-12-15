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

namespace
{
	// Set on her as a pose relative to what it hangs on (her root), from a world pose worked out from her
	// transform this frame. Set in world space, a cap kept the place her body had at this tick while Chaos and
	// the client's posing moved her on after it, so caps, necks and dipstick swam about as she drove (0.17.0,
	// the person: "all of the caps (Petrol, water, oil) move about when I drive the vehicle"). Relative, they
	// ride with her whenever she moves.
	void SetOnHer(USceneComponent* C, const FVector& At, const FQuat& Rot)
	{
		if (!C) return;
		const USceneComponent* Parent = C->GetAttachParent();
		if (!Parent)
		{
			C->SetWorldLocationAndRotation(At, Rot);
			return;
		}
		const FTransform P = Parent->GetComponentTransform();
		C->SetRelativeLocationAndRotation(P.InverseTransformPositionNoScale(At), P.GetRotation().Inverse() * Rot);
	}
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
		// flat surface)"): a short metal neck standing on her with its bore going down into nothing. Its wall and
		// floor are the void (unlit black, M_Void): no surface, no colour, no shine, torch or not (the person,
		// 0.9.0: "in real life the radiator and engine block are hollow ... You look in them they look back, even
		// if you shine a torch it's hard to see a surface, let alone a colour"). The game's own meshes
		// (Sim/Kit/Fluids NeckShape), not the engine's basic shapes, which count as grey boxes in the release's
		// check.
		DeadIronFluid::Geo RimGeo, ThroatGeo, FloorGeo;
		DeadIronFluid::NeckShape(NeckInner(R), NeckOuter(R), NeckHeight, NeckSkirt, 32, RimGeo, ThroatGeo, FloorGeo);
		UMaterialInterface* VoidLook = DIFluidDraw::Void(this);
		UMaterialInstanceDynamic* RimLook = DIFluidDraw::Solid(this, FLinearColor(0.32f, 0.31f, 0.29f));
		UProceduralMeshComponent* H = DIFluidDraw::Make(T, T->GetRootComponent(), ThroatGeo, VoidLook, *FString::Printf(TEXT("FillerNeck%d"), i));
		UProceduralMeshComponent* Fo = DIFluidDraw::Make(T, T->GetRootComponent(), FloorGeo, VoidLook, *FString::Printf(TEXT("FillerNeckFloor%d"), i));
		UProceduralMeshComponent* Rm = DIFluidDraw::Make(T, T->GetRootComponent(), RimGeo, RimLook, *FString::Printf(TEXT("FillerNeckRim%d"), i));
		if (VoidLook && VoidLook->GetOuter() == this) Made.Add(VoidLook);
		if (RimLook) Made.Add(RimLook);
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
	// Like a real one (the person's photos, 0.9.0): a thin steel blade with its hatched marks, a yellow collar
	// and ring (Sim/Fix/Dipstick StickShape), in the root's frame: z along it, the ring's foot at the root.
	DeadIronFluid::Geo Steel, Marks, Handle;
	StickShape(Steel, Marks, Handle);
	auto Piece = [&](const TCHAR* Name, const DeadIronFluid::Geo& G, UMaterialInterface* Look) -> UProceduralMeshComponent* {
		UProceduralMeshComponent* M = DIFluidDraw::Make(T, DipRoot, G, Look, Name);
		if (!M) return nullptr;
		M->SetCastShadow(false);
		Made.Add(M);
		return M;
	};
	UMaterialInstanceDynamic* SteelLook = DIFluidDraw::Solid(this, FLinearColor(0.6f, 0.61f, 0.63f));
	UMaterialInstanceDynamic* MarkLook = DIFluidDraw::Solid(this, FLinearColor(0.05f, 0.05f, 0.055f));
	UMaterialInstanceDynamic* HandleLook = DIFluidDraw::Solid(this, FLinearColor(0.88f, 0.6f, 0.08f));
	for (UMaterialInstanceDynamic* Mi : {SteelLook, MarkLook, HandleLook})
		if (Mi) Made.Add(Mi);
	DipBlade = Piece(TEXT("DipstickBlade"), Steel, SteelLook);
	DipMarks = Piece(TEXT("DipstickMarks"), Marks, MarkLook);
	DipHandle = Piece(TEXT("DipstickHandle"), Handle, HandleLook);
	// The oil on it: a wet film and a drop at its tip, glossy and see-through (the see-through plastic's
	// material, M_FluidShell; a plain colour until it's built), made over as the level it picked up changes.
	bool bSeeThrough = false;
	double R, G, B;
	OilColour(0.0, R, G, B);
	const FLinearColor Oil{float(R), float(G), float(B)};
	UMaterialInterface* OilLook = DIFluidDraw::Plastic(this, Oil, Oil, float(OilOpacity(0.0)), 0.06f, bSeeThrough);
	DipOilLook = Cast<UMaterialInstanceDynamic>(OilLook);
	if (DipOilLook) Made.Add(DipOilLook);
	DeadIronFluid::Geo Film;
	OilShape(WetLength(1.0), Film);
	DipFilm = Piece(TEXT("DipstickOil"), Film, OilLook);
	DipFilmCm = float(WetLength(1.0));
	DipRoot->SetVisibility(false, true);
}

bool UDIFillerLook::NeckShown(EDIServicePoint P) const
{
	const int32 i = IndexOf(P);
	return i >= 0 && Fillers[i].Hole && Fillers[i].Rim && Fillers[i].Floor && Fillers[i].Hole->IsVisible() && Fillers[i].Rim->IsVisible() && Fillers[i].Floor->IsVisible();
}

bool UDIFillerLook::DipstickBladeShown() const { return DipBlade && DipBlade->IsVisible(); }

bool UDIFillerLook::DipstickOilShown() const { return DipFilm && DipFilm->IsVisible(); }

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
	// Its flat side turned to whoever is looking on this machine.
	FVector Eye = Top + T->GetActorRightVector() * 100.f;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (PC->PlayerCameraManager) Eye = PC->PlayerCameraManager->GetCameraLocation();
	auto ToV = [](const FVector& X) { return DeadIronSim::V3(X.X, X.Y, X.Z); };
	const DipPose P = PoseAt(DipOut, ToV(Top), ToV(Up), ToV(Eye - Top));
	const FVector Along(P.Along.x, P.Along.y, P.Along.z), Face(P.Face.x, P.Face.y, P.Face.z);
	SetOnHer(DipRoot, FVector(P.Root.x, P.Root.y, P.Root.z), FRotationMatrix::MakeFromZY(Along, Face).ToQuat());
	if (!DipRoot->IsVisible()) DipRoot->SetVisibility(true, true);
	// Home, only its handle shows over the tube: the blade is down it.
	const bool bBlade = DipOut > 0.f;
	for (UMeshComponent* M : {DipBlade.Get(), DipMarks.Get()})
		if (M && M->IsVisible() != bBlade) M->SetVisibility(bBlade);
	if (DipHandle && !DipHandle->IsVisible()) DipHandle->SetVisibility(true);
	if (DipFilm)
	{
		const bool bWet = bBlade && DipWet > 0.05f;
		if (bWet && FMath::Abs(DipWet - DipFilmCm) > 0.05f)
		{
			DeadIronFluid::Geo Film;
			OilShape(DipWet, Film);
			DIFluidDraw::SetGeo(DipFilm, Film);
			DipFilmCm = DipWet;
		}
		if (DipFilm->IsVisible() != bWet) DipFilm->SetVisibility(bWet);
		// Fresh oil amber and see-through, old oil black and hiding the steel.
		double R, G, B;
		OilColour(V.OilDirt, R, G, B);
		if (DipOilLook)
		{
			const FLinearColor C{float(R), float(G), float(B)};
			DipOilLook->SetVectorParameterValue(TEXT("Color"), C);
			DipOilLook->SetVectorParameterValue(TEXT("LabelColor"), C);
			DipOilLook->SetScalarParameterValue(TEXT("Opacity"), float(OilOpacity(V.OilDirt)));
		}
	}
}

bool UDIFillerLook::DipstickUpright(float& OverTube) const
{
	FVector Top;
	const UDIFixComponent* F = Fix();
	if (!DipRoot || !GetOwner() || !F || !F->PointAt(EDIServicePoint::Dipstick, Top)) return false;
	const FVector Up = GetOwner()->GetActorUpVector();
	const FVector Off = DipRoot->GetComponentLocation() - Top;
	OverTube = float(FVector::DotProduct(Off, Up));
	const float Aside = float((Off - Up * OverTube).Size());
	return FVector::DotProduct(DipRoot->GetUpVector(), Up) > 0.999f && Aside < 0.5f;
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
			SetOnHer(Fl.Cap, At + Up * (ADIFillerCap::Rise * Left), Turned);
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
				SetOnHer(C, Floor, Rot);
		}
		for (UMeshComponent* C : {Fl.Hole, Fl.Floor, Fl.Rim})
			if (C && C->IsVisible() != bShow) C->SetVisibility(bShow);
	}
}

void UDIFillerLook::ShownOnHer(TArray<const USceneComponent*>& Out) const
{
	for (const FFiller& Fl : Fillers)
		for (const USceneComponent* C : {static_cast<const USceneComponent*>(Fl.Cap), static_cast<const USceneComponent*>(Fl.Hole), static_cast<const USceneComponent*>(Fl.Floor), static_cast<const USceneComponent*>(Fl.Rim)})
			if (C && C->IsVisible()) Out.Add(C);
	if (DipRoot && DipRoot->IsVisible()) Out.Add(DipRoot);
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
