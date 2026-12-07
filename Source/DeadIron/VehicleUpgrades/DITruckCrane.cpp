#include "VehicleUpgrades/DITruckCrane.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Hoist/DIHoistRemote.h"
#include "Kit/DIKitItem.h"
#include "Sim/Fix/MachineRules.h"
#include "Net/UnrealNetwork.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"

namespace DITruckCraneDetail
{
using DeadIronSim::V3;
constexpr double G = 9.81;
// The column's turn (degrees per second at full, its soft start), the boom's run (m/s) and the hook's.
constexpr double SlewRate = 12.0, SlewAccel = 30.0;
constexpr double BoomSpeed = 0.25, LiftSpeed = 0.15;
// Her legs: seconds to run out, and as long again to let down; only with her stood still.
constexpr float LegsTime = 3.f;
constexpr double StillSpeed = 0.3;   // m/s
constexpr double InputHold = 0.35;
std::string U8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
} // namespace DITruckCraneDetail
using namespace DITruckCraneDetail;

ADITruckCrane::ADITruckCrane()
{
	// (Drawn with her: after the trucks have moved this frame, as the shed's hoist.)
	SetReplicateMovement(false);
}

void ADITruckCrane::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADITruckCrane, MountTruck);
	DOREPLIFETIME(ADITruckCrane, MountPart);
	DOREPLIFETIME(ADITruckCrane, Slew);
	DOREPLIFETIME(ADITruckCrane, Legs);
	DOREPLIFETIME(ADITruckCrane, RatedKg);
	DOREPLIFETIME(ADITruckCrane, bHasLegs);
}

void ADITruckCrane::HostMount(ADITruck* InTruck, FName InPart)
{
	if (!HasAuthority()) return;
	MountTruck = InTruck;
	MountPart = InPart;
	Mount();
	// (Stowed: straight back, boom in, hook up; her own crane as she is drawn, folded forward, boom out.)
	St.X = bModelOut ? Sp.RailMax : Sp.RailMin;
	St.Chain = Sp.ChainMin;
	Slew = float(Stow);
	SetActorRelativeTransform(RestOnHer(Slew));
	SpawnOwnRemote();
}

void ADITruckCrane::OnRep_Mount() { Mount(); }

void ADITruckCrane::OnRep_Setup()
{
	// (Not on a shed's runway: its boom is its runway, set as it is mounted.)
}

void ADITruckCrane::BuildLook()
{
	Super::BuildLook();
	// (No trolley: the boom's head is the crane's own model, a mover.)
	if (Trolley) Trolley->SetStaticMesh(nullptr);
}

void ADITruckCrane::Mount()
{
	ADITruck* T = MountTruck;
	if (!T || MountPart.IsNone() || !T->Sim()) return;
	const FDIUpgradeRig* R = T->UpgradeRig(MountPart);
	if (R && R->bOwn)
	{
		// (Her own crane: its row made from her vehicle.json, Tools/vehicles/drover_crane.py.)
		bOwn = true;
		OwnRow.Id = "own";
		OwnRow.Label = U8(R->OwnLabel.IsEmpty() ? FString(TEXT("crane")) : R->OwnLabel);
		OwnRow.bCrane = true;
		OwnRow.Crane.Post = R->Post;
		OwnRow.Crane.ReachMin = R->OwnReach[0];
		OwnRow.Crane.ReachMax = R->OwnReach[1];
		OwnRow.Crane.Stages = FMath::Max(1, R->OwnStages);
		OwnRow.Crane.Slew = R->OwnSlew;
		OwnRow.Crane.MomentKgm = R->OwnMomentKgm;
		OwnRow.Crane.MaxKg = R->OwnMaxKg;
		OwnRow.Crane.NoLegs = R->OwnNoLegs;
		OwnRow.Crane.Rigs = R->bOwnRigs;
		Stow = R->Stow;
		PitchDeg = R->Pitch;
		bModelOut = R->bModelOut;
	}
	const DeadIronVehicleUpgrades::Upgrade* U = bOwn ? &OwnRow : UDIVehicleUpgradeSubsystem::Upgrades().OfPlace(U8(MountPart.ToString()));
	if (!U || !U->bCrane || !R)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] truck crane: %s has no crane at %s (Tools/vehicle_upgrades/upgrades.py)"), *T->GetName(), *MountPart.ToString());
		return;
	}
	Crane = U->Crane;
	// Its boom is the runway: the hook from its least reach to its most, its chain from the head down to
	// a metre under her wheels (into a ditch beside her).
	Sp.RailMin = Crane.ReachMin;
	Sp.RailMax = Crane.ReachMax;
	Sp.BodyDrop = R->Drop;
	DrawnDrop = R->Drop;
	Sp.HookBelow = 0.47;
	Sp.ChainMin = 0.15;
	Sp.ChainMax = FMath::Max(1.0, R->Pivot.y + R->PinHeight - R->Drop - Sp.HookBelow + 1.0);
	Sp.TravelSpeed = BoomSpeed;
	Sp.LiftSpeed = LiftSpeed;
	Sp.RatingKg = Crane.MaxKg;
	Length = float(Sp.RailMax * 100.0);
	AttachToActor(T, FAttachmentTransformRules::KeepRelativeTransform);
	SetActorRelativeTransform(RestOnHer(Slew));
	// Its moving meshes, at rest about this actor with the crane straight back.
	if (!bMounted)
	{
		bMounted = true;
		const FTransform Here = RestOnHer(Stow);
		const FString Title = T->KindTitle();
		for (const FDIUpgradeMover& M : R->Moving)
		{
			UStaticMesh* Mesh = ADITruck::PartMeshOf(Title, M.Mesh);
			if (!Mesh)
			{
				UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] truck crane: no mesh %s for %s (Tools/vehicles/ue_import_vehicles.py)"), *M.Mesh, *T->GetName());
				continue;
			}
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Mesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(Root);
			FMover Mv;
			Mv.C = C;
			// (Where it is on her as stowed, made relative to this actor as it stands stowed.)
			Mv.Rest = FTransform(ADITruck::PartTurn(), T->PartLocal(M.Pivot)).GetRelativeTransform(Here);
			const FString N = M.Name.ToString();
			if (N.StartsWith(TEXT("stage"))) Mv.Stage = FCString::Atoi(*N.Mid(5));
			else if (N == TEXT("head")) Mv.Stage = -1;
			C->SetRelativeTransform(Mv.Rest);
			C->RegisterComponent();
			Movers.Add(Mv);
		}
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] truck crane: %s's %s mounted (reach %.1f-%.1f m, %d stages, slew %.0f deg)"), *T->GetName(), *MountPart.ToString(),
		Crane.ReachMin, Crane.ReachMax, Crane.Stages, Crane.Slew);
}

FTransform ADITruckCrane::RestOnHer(double SlewDeg) const
{
	const ADITruck* T = MountTruck;
	const FDIUpgradeRig* R = T ? T->UpgradeRig(MountPart) : nullptr;
	if (!R) return FTransform::Identity;
	// At its pin, over the slewing ring; its +X along the boom. Her frame: +X her right, +Y back, so
	// straight back is a yaw of 90, and turning toward her right takes from it.
	const V3 Pin(R->Pivot.x, R->Pivot.y + R->PinHeight, R->Pivot.z);
	return FTransform(FRotator(0.f, float(90.0 - SlewDeg), 0.f), T->PartLocal(Pin));
}

FVector ADITruckCrane::TurnDir() const
{
	// (Turning + takes the boom toward her right: its hook along this actor's -Y.)
	return (-GetActorRightVector()).GetSafeNormal2D();
}

bool ADITruckCrane::CanRigTruck(const ADITruck* T) const { return Crane.Rigs && T && T != MountTruck; }

bool ADITruckCrane::RemoteRest(FTransform& Out) const
{
	const ADITruck* T = MountTruck;
	const FDIUpgradeRig* R = T ? T->UpgradeRig(MountPart) : nullptr;
	if (!R) return false;
	// On her by the crane's base, to its left: a hand's breadth up.
	const V3 At(R->Pivot.x + 0.3, R->Pivot.y + 0.1, R->Pivot.z);
	Out = FTransform(ADITruck::PartTurn(), T->PartLocal(At)) * T->GetActorTransform();
	return true;
}

void ADITruckCrane::SpawnOwnRemote()
{
	if (!HasAuthority() || RemoteActor || !MountTruck) return;
	FTransform At;
	if (!RemoteRest(At)) return;
	ADIKitItem* I = ADIKitItem::SpawnKind(GetWorld(), ADIHoistRemote::KindId, At);
	ADIHoistRemote* R = Cast<ADIHoistRemote>(I);
	if (!R)
	{
		if (I) I->Destroy();
		return;
	}
	R->HostPair(this, MountTruck);
	R->HostStow();
	RemoteActor = R;
}

void ADITruckCrane::EndPlay(const EEndPlayReason::Type Reason)
{
	// (Its remote goes with it: off her, the crane is a part on the floor.)
	if (HasAuthority() && RemoteActor) RemoteActor->Destroy();
	for (FMover& M : LegMovers)
		if (M.C) M.C->DestroyComponent();
	LegMovers.Reset();
	Super::EndPlay(Reason);
}

void ADITruckCrane::HostControl(int8 Travel, int8 Lift, int8 Turn)
{
	if (!HasAuthority()) return;
	Super::HostControl(Travel, Lift, Turn);
	TurnIn = int8(FMath::Clamp<int32>(Turn, -1, 1));
	TurnAge = 0.0;
}

void ADITruckCrane::HostTestSet(float InReachM, float InSlewDeg, float InChainM)
{
	if (!HasAuthority()) return;
	St.X = FMath::Clamp<double>(InReachM, Sp.RailMin, Sp.RailMax);
	St.Chain = FMath::Clamp<double>(InChainM, Sp.ChainMin, Sp.ChainMax);
	St.Vx = St.Vc = St.Swing = St.SwingV = St.SwingZ = St.SwingZV = 0.0;
	Slew = float(DeadIronVehicleUpgrades::ClampSlew(Crane, InSlewDeg));
	SlewV = 0.0;
	if (MountTruck) SetActorRelativeTransform(RestOnHer(Slew));
	Snap.X = float(St.X * 100.0);
	Snap.Chain = float(St.Chain * 100.0);
}

FString ADITruckCrane::HostTestHang(ADILoosePart* L)
{
	if (!HasAuthority() || !L || HungPart) return TEXT("nothing to hang, or something on the hook");
	const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(L->Kind(), L->Part());
	if (!P || !P->bEye) return TEXT("it has no lifting eye");
	L->HostHook(this, Hook, DIPartShapes::ToMesh(L->Kind(), P->Eye), true);
	HungPart = L;
	return FString();
}

FString ADITruckCrane::Refusal(float Kg) const
{
	if (Kg <= RatedKg + 0.5f) return FString();
	return FString::Printf(TEXT("%.0f kg is over the %.0f kg it lifts at %.1f m%s"), Kg, RatedKg, ReachM(),
		bHasLegs && !LegsDown() ? TEXT(": its legs down would take more (take its controls out of their rest with her stood still)")
								: (!bHasLegs && Crane.NoLegs < 1.0 ? TEXT(": stabiliser legs on her would take more") : TEXT(": bring the hook in")));
}

void ADITruckCrane::HostRigNow()
{
	const UDIVehicleUpgradeSubsystem* Ups = UDIVehicleUpgradeSubsystem::Get(this);
	if (!Ups || !MountTruck) return;
	const DeadIronVehicleUpgrades::Fitted F = Ups->FittedOn(MountTruck);
	Rig = DeadIronVehicleUpgrades::RigOf(UDIVehicleUpgradeSubsystem::Upgrades(), F);
	// (Her own crane is hers whatever else is on her; legs and counterweights help it as any.)
	if (bOwn)
	{
		Rig.Crane = &OwnRow;
		Rig.Effect = 1.0;
	}
	LegsPart = Rig.Legs ? FName(UTF8_TO_TCHAR(Rig.Legs->PlaceId().c_str())) : NAME_None;
	bHasLegs = Rig.Legs && Rig.LegsEffect > 0;
	// What it lifts at the hook's reach now, legs down or not: the hoist's limiter holds to it.
	RatedKg = float(DeadIronVehicleUpgrades::Rated(Rig, St.X, LegsDown()));
	// (D5) A worn hydraulic pump lifts only its share (Sim/Fix/MachineRules.h): it whines and stalls short.
	if (const DeadIronSim::TruckState* S = MountTruck->SimState()) RatedKg *= float(DeadIronFix::Machine::CraneLiftShare(*S));
	Sp.RatingKg = FMath::Max(1.0, double(RatedKg));
	// (The limiter stops lifting at 1.1 of the rating, as the shed's: its plate is the rating.)
}

void ADITruckCrane::HostLegs(float Dt)
{
	ADITruck* T = MountTruck;
	const DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!bHasLegs || !S || !T->Sim())
	{
		Legs = 0.f;
		Feet.clear();
		Heads.clear();
		return;
	}
	// Out with her controls out of their rest and her stood still; up with them back in it.
	const ADIHoistRemote* R = RemoteActor;
	// (D5) A stuck leg valve: they stay up whatever the remote does (Sim/Fix/MachineRules.h LegsWork).
	const bool bWant = ((R && !R->InCradle()) || bTestLegs) && DeadIronFix::Machine::LegsWork(*S);
	const bool bStill = FMath::Abs(S->Speed) < StillSpeed;
	const float Was = Legs;
	if (bWant && (bStill || Legs > 0.f)) Legs = FMath::Min(1.f, Legs + Dt / (2.f * LegsTime));
	else if (!bWant) Legs = FMath::Max(0.f, Legs - Dt / (2.f * LegsTime));
	// Let down: each foot's prop from where it stands now (its pad on the ground under it).
	if (Legs >= 1.f && Was < 1.f)
	{
		const FDIUpgradeRig* LR = T->UpgradeRig(LegsPart);
		Feet.clear();
		Heads.clear();
		const DeadIronVehicleUpgrades::LegsSpec& L = Rig.Legs->Legs;
		const V3 Com = T->Sim()->Kit().Com;
		if (LR)
			for (const V3& F : LR->Feet)
			{
				const V3 Out = DeadIronVehicleUpgrades::FootOut(F, L, 1.0);
				Feet.push_back(V3(-Out.x, Out.y, -Out.z) - Com);
				Heads.push_back((Feet.back().Rotated(S->Rot) + S->Pos).y + 0.005);
			}
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] truck crane: %s's legs down"), *T->GetName());
	}
	if (Legs < 1.f && Was >= 1.f)
	{
		Feet.clear();
		Heads.clear();
	}
}

void ADITruckCrane::AddPulls(ADITruck* InTruck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out)
{
	// A truck it has rigged: the shed hoist's legs on her.
	Super::AddPulls(InTruck, S, Out);
	if (!InTruck || InTruck != MountTruck || !InTruck->Sim()) return;
	// Her own: what hangs on the hook pulls her down where it hangs; her legs down push her up.
	const double Hung = HungPart ? HungPart->Mass() : 0.0;
	const V3 HookAt = DITruckFrame::FromUnreal(HookWorld());
	DeadIronVehicleUpgrades::HookLoad(Hung, RigTension, HookAt, Out);
	if (!Feet.empty()) DeadIronVehicleUpgrades::LegForces(InTruck->Sim()->Spec(), S, Feet, Heads, Out);
}

void ADITruckCrane::Tick(float DeltaSeconds)
{
	if (HasAuthority())
	{
		if (!MountTruck || !IsValid(MountTruck))
		{
			Destroy();
			return;
		}
		if (!bMounted) Mount();
		HostRigNow();
		HostLegs(DeltaSeconds);
		// (D5) Leaking ram seals: with a load on the hook the boom creeps down, the hook with it (the chain
		// let out as far as it sinks).
		if (HungPart && MountTruck->SimState())
		{
			const double Creep = DeadIronFix::Machine::CraneCreep(*MountTruck->SimState(), FMath::Clamp(HungPart->Mass() / FMath::Max(1.0, double(RatedKg)), 0.0, 1.0));
			if (Creep > 0.0) St.Chain = FMath::Min(St.Chain + Creep * DeltaSeconds, Sp.ChainMax);
		}
		// The column's turn: soft-started, inside its slew.
		TurnAge += DeltaSeconds;
		if (TurnAge > InputHold) TurnIn = 0;
		const double Want = TurnIn * SlewRate;
		SlewV += FMath::Clamp(Want - SlewV, -SlewAccel * DeltaSeconds, SlewAccel * DeltaSeconds);
		double NewSlew = Slew + SlewV * DeltaSeconds;
		const double Clamped = DeadIronVehicleUpgrades::ClampSlew(Crane, NewSlew);
		if (Clamped != NewSlew) SlewV = 0.0;
		Slew = float(Clamped);
	}
	if (MountTruck && bMounted)
	{
		if (GetAttachParentActor() != MountTruck) AttachToActor(MountTruck, FAttachmentTransformRules::KeepRelativeTransform);
		SetActorRelativeTransform(RestOnHer(Slew));
	}
	Super::Tick(DeltaSeconds);
}

void ADITruckCrane::Place()
{
	// (A boom that rises toward its head lifts its falls as it runs out: drawn from the head where it is.)
	if (bMounted && PitchDeg != 0.0)
		Sp.BodyDrop = DrawnDrop - (Snap.X / 100.0 - (bModelOut ? Crane.ReachMax : Crane.ReachMin)) * FMath::Tan(FMath::DegreesToRadians(PitchDeg));
	Super::Place();
	PlaceMovers();
}

void ADITruckCrane::PlaceMovers()
{
	if (!bMounted) return;
	// The stages run out together, each its share of the run; the head with the last.
	// (Drawn run out, her own crane's stages run back in from there: Run is then 0 or less.)
	Run = bModelOut ? FMath::Min(0.f, float(Snap.X / 100.0 - Crane.ReachMax)) : FMath::Max(0.f, float(Snap.X / 100.0 - Crane.ReachMin));
	const int32 N = FMath::Max(1, Crane.Stages);
	const double Rise = FMath::Tan(FMath::DegreesToRadians(PitchDeg));
	for (FMover& M : Movers)
	{
		if (!M.C) continue;
		const int32 K = M.Stage < 0 ? N : M.Stage;
		const double Along = K > 0 ? double(Run) * K / N : 0.0;
		M.C->SetRelativeTransform(M.Rest * FTransform(FVector(Along * 100.0, 0.0, Along * Rise * 100.0)));
	}
	// Her legs: made on her once she has them, run out from her, their feet let down to the ground.
	ADITruck* T = MountTruck;
	const FDIUpgradeRig* LR = T && !LegsPart.IsNone() ? T->UpgradeRig(LegsPart) : nullptr;
	if (!LR && HasAuthority()) return;
	if (!LR && T)
		for (const FDIUpgradeRig& R : T->UpgradeRigs())
			if (R.bLegs && bHasLegs) LR = &R;
	if (!LR || !T) return;
	if (!LegMovers.Num())
	{
		const FString Title = T->KindTitle();
		USceneComponent* Her = T->GetRootComponent();
		for (const FDIUpgradeMover& M : LR->Moving)
		{
			UStaticMesh* Mesh = ADITruck::PartMeshOf(Title, M.Mesh);
			if (!Mesh || !Her) continue;
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Mesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(Her);
			FMover Mv;
			Mv.C = C;
			Mv.Rest = FTransform(ADITruck::PartTurn(), T->PartLocal(M.Pivot));
			const FString Nm = M.Name.ToString();
			Mv.Side = Nm.EndsWith(TEXT("L")) ? 1 : -1;
			Mv.bFoot = Nm.StartsWith(TEXT("foot"));
			C->SetRelativeTransform(Mv.Rest);
			C->RegisterComponent();
			LegMovers.Add(Mv);
		}
	}
	const DeadIronVehicleUpgrades::Upgrade* LU = UDIVehicleUpgradeSubsystem::Upgrades().OfPlace(U8(LR->Part.ToString()));
	const double Out = LU ? LU->Legs.Out : 0.0;
	const float OutShare = FMath::Min(1.f, Legs * 2.f), DownShare = FMath::Clamp(Legs * 2.f - 1.f, 0.f, 1.f);
	for (FMover& M : LegMovers)
	{
		if (!M.C) continue;
		// (glTF x her left is her frame's -X: a leg on her left runs out along -X.)
		FVector D(-M.Side * Out * OutShare * 100.0, 0.0, 0.0);
		if (M.bFoot && DownShare > 0.f)
		{
			// Down to the ground under its pad (or as far as its jack reaches).
			FVector PadLocal = M.Rest.GetLocation() + D;
			for (const V3& F : LR->Feet)
				if ((F.x >= 0.0) == (M.Side > 0)) PadLocal = T->PartLocal(F) + FVector(-M.Side * Out * 100.0, 0.0, 0.0);
			const FVector Pad = T->GetActorTransform().TransformPosition(PadLocal);
			double Drop = LR->Drop * 100.0 * DownShare;
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DICraneFoot), false, T);
			Q.AddIgnoredActor(this);
			if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, Pad, Pad - FVector(0, 0, LR->Drop * 100.0), ECC_WorldStatic, Q))
				Drop = FMath::Min(Drop, double(Pad.Z - Hit.ImpactPoint.Z));
			D += T->GetActorTransform().InverseTransformVectorNoScale(FVector(0, 0, -Drop));
		}
		M.C->SetRelativeTransform(M.Rest * FTransform(D));
	}
}
