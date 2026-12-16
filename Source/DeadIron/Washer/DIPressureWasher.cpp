#include "Washer/DIPressureWasher.h"

#include "Physics/DIRope.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DISoundReach.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Lights/DIWorkPower.h"
#include "Lights/Power.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Fx/DIAuthoredFx.h"
#include "Mud/DIMudSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Vehicle/DITruck.h"
#include "Washer/DIWashSubsystem.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopSubsystem.h"

const FName ADIPressureWasher::PlugBusyName(TEXT("washer plug"));
const FName ADIPressureWasher::GunBusyName(TEXT("washer gun"));

namespace DIPressureWasherDetail
{
// Points on the machine, in its prop's frame (m: x right, y up, z front; Tools/washer/blender_pressure_washer.py).
const FVector HookAt(-0.19, 0.50, 0.0);        // the coiled plug, hung on the cable hook
const FVector LeadAt(-0.10, 0.12, -0.14);      // where the mains lead leaves it, low at the back
const FVector OutletAt(0.0, 0.105, 0.215);     // the high-pressure outlet's coupling, low on the front
const FVector HolsterAt(0.168, 0.80, -0.007);  // the gun's grip in its holster, the lance down through the clip
// The gun's own frame (cm: its .glb's, the lance along +Y, up +Z, the grip at the origin).
const FVector NozzleOnGun(0.0, 73.6, 2.2);
const FVector SwivelOnGun(0.0, -7.5, -15.0);   // where the hose comes into the grip's foot
// The gun in hand: low and right of the eye.
constexpr double HandAhead = 34.0, HandRight = 17.0, HandDown = 24.0;
// The jet drawn: the authored NS_DIWasher (Docs/WorkshopFx.md). A domestic washer at ~130 bar puts water out of
// its 25 degree fan tip at ~160 m/s; it slows in the air, so it is fed 120 m/s (the system flies each drop along
// its own line, as the blaster's grit: no streak needs it slowed). Its fan: 12.5 degrees each side in the lance's
// plane, about a degree thick. Rate: drops a second at full trigger (the system's detail; the scrubbing is
// NS_DIMudFling's own 1800 a second). Reach: Data/Washer/washer.json reachCm.
constexpr double JetSpeedCm = 12000.0, JetRate = 60000.0, JetCone = 0.018, JetFan = 0.218;
const TCHAR* LancePath = TEXT("/Game/Shed/Props/washer_lance/SM_washer_lance.SM_washer_lance");

FRotator ViewOf(const APawn* P)
{
	if (!P) return FRotator::ZeroRotator;
	return P->GetController() ? P->GetController()->GetControlRotation() : P->GetBaseAimRotation();
}
DeadIronSim::V3 SimDir(const FVector& V) { return DeadIronSim::V3(V.X, V.Z, V.Y); }
} // namespace DIPressureWasherDetail
using namespace DIPressureWasherDetail;

ADIPressureWasher::ADIPressureWasher()
{
	bReplicates = true;
	bAlwaysRelevant = true;   // (one in the shed; everyone near should see its jet)
	PrimaryActorTick.bCanEverTick = true;
	// (After the gear has put the machine where it is this frame.)
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	// Its UK 3-pin plug (the work lights' own, /Game/Lights/SM_DIPlug) and its mains lead.
	Plug = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plug"));
	Plug->SetupAttachment(Root);
	Plug->SetUsingAbsoluteLocation(true);
	Plug->SetUsingAbsoluteRotation(true);
	Plug->SetMobility(EComponentMobility::Movable);
	Plug->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Plug->SetCastShadow(false);
	// (A Chaos rope, Physics/DIRope: it lies on the floor and over things. Docs/Physics.md.)
	Lead = CreateDefaultSubobject<UDIRopeComponent>(TEXT("Lead"));
	Lead->SetupAttachment(Root);
	Lead->Init(TEXT("powerLead"), 1600.f);
	// The gun and lance, on its pivot (the gun's frame).
	GunPivot = CreateDefaultSubobject<USceneComponent>(TEXT("GunPivot"));
	GunPivot->SetupAttachment(Root);
	GunPivot->SetUsingAbsoluteLocation(true);
	GunPivot->SetUsingAbsoluteRotation(true);
	GunPivot->SetUsingAbsoluteScale(true);
	GunPivot->SetMobility(EComponentMobility::Movable);
	Gun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gun"));
	Gun->SetupAttachment(GunPivot);
	Gun->SetMobility(EComponentMobility::Movable);
	Gun->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Gun->SetCastShadow(false);
	// The high-pressure hose from the outlet to the gun.
	Hose = CreateDefaultSubobject<UDIRopeComponent>(TEXT("Hose"));
	Hose->SetupAttachment(Root);
	Hose->Init(TEXT("washerHose"), 1600.f);
}

void ADIPressureWasher::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIPressureWasher, Machine);
	DOREPLIFETIME(ADIPressureWasher, bPowered);
	DOREPLIFETIME(ADIPressureWasher, Feed);
	DOREPLIFETIME(ADIPressureWasher, PlugState);
	DOREPLIFETIME(ADIPressureWasher, PlugHand);
	DOREPLIFETIME(ADIPressureWasher, PlugWall);
	DOREPLIFETIME(ADIPressureWasher, PlugGen);
	DOREPLIFETIME(ADIPressureWasher, PlugHole);
	DOREPLIFETIME(ADIPressureWasher, GunHand);
	DOREPLIFETIME(ADIPressureWasher, bSpraying);
	DOREPLIFETIME(ADIPressureWasher, Target);
	DOREPLIFETIME(ADIPressureWasher, Clean);
	DOREPLIFETIME(ADIPressureWasher, Finished);
	DOREPLIFETIME(ADIPressureWasher, FinishedTruck);
}

ADIPressureWasher* ADIPressureWasher::SpawnFor(AActor* InMachine)
{
	UWorld* W = InMachine ? InMachine->GetWorld() : nullptr;
	if (!W || W->GetNetMode() == NM_Client) return nullptr;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIPressureWasher* Wa = W->SpawnActor<ADIPressureWasher>(ADIPressureWasher::StaticClass(), InMachine->GetActorTransform(), SP);
	if (!Wa) return nullptr;
	Wa->Machine = InMachine;
	Wa->OnRep_Machine();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] washer: a pressure washer for %s"), *InMachine->GetName());
	return Wa;
}

void ADIPressureWasher::BeginPlay()
{
	Super::BeginPlay();
	if (UStaticMesh* PlugM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Lights/SM_DIPlug.SM_DIPlug"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Plug->SetStaticMesh(PlugM);
	else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] washer: /Game/Lights/SM_DIPlug isn't imported (run Tools/lights/ue_import_lights.py)")); }
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lights/M_DILead.M_DILead"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		// (The mains lead only: the high-pressure hose keeps its own black rubber, Data/Physics/ropes.json "washerHose".)
		Lead->SetLookMaterial(M);
	}
	// The gun and lance (Tools/washer: imported by Tools/shed/ue_shed.py); without it, a plain black rod as long.
	if (UStaticMesh* Lance = LoadObject<UStaticMesh>(nullptr, LancePath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		Gun->SetStaticMesh(Lance);
		Gun->SetRelativeTransform(FTransform::Identity);
	}
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] washer: %s isn't imported (run Tools/shed/ue_shed.py): a plain rod for the lance"), LancePath);
		if (UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"))) Gun->SetStaticMesh(Cyl);
		// (The cylinder's axis is its Z, 100 cm long about its middle: laid along the gun's Y to the nozzle.)
		Gun->SetRelativeTransform(FTransform(FRotator(0.f, 0.f, -90.f), FVector(0, NozzleOnGun.Y * 0.5, NozzleOnGun.Z), FVector(0.02, 0.02, NozzleOnGun.Y / 100.0)));
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			GunLook = UMaterialInstanceDynamic::Create(Base, this);
			GunLook->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.05f, 0.06f));
			Gun->SetMaterial(0, GunLook);
		}
	}
	// Its sounds, each a layer of its own (Tools/washer/make_washer_sounds.py): the motor at the machine, the
	// jet's hiss at the nozzle, the splash where it hits.
	if (GetNetMode() != NM_DedicatedServer)
	{
		auto Voice = [this](const TCHAR* Name, USceneComponent* On, DeadIronSim::EReach R) -> UAudioComponent* {
			USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), Name);
			if (!S) return nullptr;
			UAudioComponent* A = NewObject<UAudioComponent>(this);
			A->bAutoActivate = false;
			if (On) A->SetupAttachment(On);
			else
			{
				A->SetupAttachment(Root);
				A->SetUsingAbsoluteLocation(true);
			}
			A->SetSound(S);
			DISoundReach::Apply(A, R);
			A->RegisterComponent();
			return A;
		};
		MotorVoice = Voice(TEXT("washer_motor_0"), Root, DeadIronSim::EReach::Machine);
		JetVoice = Voice(TEXT("washer_jet_0"), GunPivot, DeadIronSim::EReach::Tool);
		SplashVoice = Voice(TEXT("washer_splash_0"), nullptr, DeadIronSim::EReach::Tool);
		if (!MotorVoice || !JetVoice || !SplashVoice)
			{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] washer: its sounds aren't imported (run Tools/ue_build_workshop.py)")); }
	}
	Follow();
	ApplyLeads();
}

void ADIPressureWasher::EndPlay(const EEndPlayReason::Type Reason)
{
	if (JetFx) JetFx->DestroyComponent();
	JetFx = nullptr;
	Super::EndPlay(Reason);
}

void ADIPressureWasher::OnRep_Machine()
{
	MachineMeshCache.Reset();
	Follow();
}

void ADIPressureWasher::OnRep_Finished()
{
	if (Finished == FinishedSeen) return;
	FinishedSeen = Finished;
	if (!IsValid(FinishedTruck)) return;
	// All her mud off (the rest comes off by itself at 80%: the wash bay's hose-down), on this machine's coat.
	if (UDIMudSubsystem* Mud = UDIMudSubsystem::Get(this)) Mud->CleanTruck(FinishedTruck);
	if (IsValid(GunHand) && GunHand->IsLocallyControlled())
		if (UDIKitComponent* K = UDIKitComponent::Of(GunHand)) K->Say(TEXT("She's clean: the rest of the mud comes off with a last hose down"), 4.f);
}

bool ADIPressureWasher::IsInUse() const { return IsValid(Machine) && !Machine->IsHidden(); }

UStaticMeshComponent* ADIPressureWasher::MachineMesh() const
{
	if (MachineMeshCache.IsValid()) return MachineMeshCache.Get();
	if (!IsValid(Machine)) return nullptr;
	TArray<UStaticMeshComponent*> Meshes;
	Machine->GetComponents<UStaticMeshComponent>(Meshes);
	UStaticMeshComponent* Best = nullptr;
	for (UStaticMeshComponent* C : Meshes)
	{
		if (!C || !C->GetStaticMesh()) continue;
		if (C->GetStaticMesh()->GetName().Contains(TEXT("pressure_washer"))) { Best = C; break; }
		if (!Best) Best = C;
	}
	if (Best)
	{
		// (Upright: its height on the mesh's Z, as the glTF importer lays the prop's y.)
		const FBox B = Best->GetStaticMesh()->GetBoundingBox();
		if (B.GetSize().Z < B.GetSize().Y)
			{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] washer: %s's mesh isn't upright on its Z (%s): its plug and gun may sit off it"), *Machine->GetName(), *B.GetSize().ToString()); }
		const_cast<ADIPressureWasher*>(this)->MachineMeshCache = Best;
	}
	return Best;
}

FVector ADIPressureWasher::OnMachine(const FVector& P) const
{
	const FVector Mesh(P.X * 100.0, P.Z * 100.0, P.Y * 100.0);
	if (const UStaticMeshComponent* M = MachineMesh()) return M->GetComponentTransform().TransformPosition(Mesh);
	return GetActorTransform().TransformPosition(Mesh);
}

FVector ADIPressureWasher::MachineUp() const
{
	const UStaticMeshComponent* M = MachineMesh();
	return (M ? M->GetComponentTransform() : GetActorTransform()).TransformVectorNoScale(FVector::UpVector).GetSafeNormal();
}

FVector ADIPressureWasher::MachineFront() const
{
	const UStaticMeshComponent* M = MachineMesh();
	return (M ? M->GetComponentTransform() : GetActorTransform()).TransformVectorNoScale(FVector(0, 1, 0)).GetSafeNormal();
}

double ADIPressureWasher::FloorZ() const { return OnMachine(FVector::ZeroVector).Z; }

void ADIPressureWasher::Follow()
{
	if (IsValid(Machine)) SetActorLocationAndRotation(Machine->GetActorLocation(), Machine->GetActorRotation());
	const bool bShow = IsInUse();
	if (IsHidden() == bShow) SetActorHiddenInGame(!bShow);
}

void ADIPressureWasher::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Follow();
	if (HasAuthority())
	{
		// Put away (the upgrade sold): the plug and the gun come back.
		if (!IsInUse())
		{
			if (PlugState != uint8(DeadIronLights::EPlugAt::Coiled)) HostCoil();
			if (GunHand) HostHolster();
		}
		// The hose won't reach: the gun is pulled from the hand and goes back in its holster.
		if (GunHand)
		{
			const double Most = UDIWashSubsystem::Tune().HoseCm + 60.0;
			if (!IsValid(GunHand) || FVector::Dist(GunHand->GetActorLocation(), OnMachine(OutletAt)) > Most)
			{
				if (IsValid(GunHand))
					if (UDIKitComponent* K = UDIKitComponent::Of(GunHand)) K->ClientSay(TEXT("The pressure washer's hose won't reach: the gun's back in its holster"));
				HostHolster();
			}
		}
		if (bSpraying)
		{
			SprayFor -= DeltaSeconds;
			if (SprayFor <= 0.f || !bPowered || !GunHand)
			{
				bSpraying = false;
				SprayFor = 0.f;
				ForceNetUpdate();
			}
		}
	}
	ApplyLeads();
	if (GetNetMode() != NM_DedicatedServer) Spraying(DeltaSeconds);
	// (The finished count, on the host's own machine, as a client's OnRep.)
	if (Finished != FinishedSeen && GetNetMode() != NM_DedicatedServer) OnRep_Finished();
}

// ---- power ----

double ADIPressureWasher::DrawW() const
{
	const DeadIronWash::WashTuning& T = UDIWashSubsystem::Tune();
	return bSpraying ? T.RunW : T.IdleW;
}

void ADIPressureWasher::HostFeed(AActor* Gen, bool bNewPowered)
{
	if (!HasAuthority()) return;
	if (Feed.Get() == Gen && bPowered == bNewPowered) return;
	Feed = Gen;
	bPowered = bNewPowered;
	if (!bPowered) bSpraying = false;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] washer: %s %s"), *GetName(), bPowered ? TEXT("has power") : TEXT("lost its power"));
	ForceNetUpdate();
}

FVector ADIPressureWasher::LeadOut() const { return OnMachine(LeadAt); }

void ADIPressureWasher::PlugPlace(FVector& At, FRotator& Rot) const
{
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	switch (DeadIronLights::EPlugAt(PlugState))
	{
	case DeadIronLights::EPlugAt::Hand:
		if (IsValid(PlugHand))
		{
			// In the right hand, low in front of them, pins forward (as a work light's).
			const FRotator View = ViewOf(PlugHand);
			const FRotator Flat(0.f, View.Yaw, 0.f);
			At = PlugHand->GetPawnViewLocation() + View.Vector() * 42.0 + FRotationMatrix(Flat).GetUnitAxis(EAxis::Y) * 14.0 - FVector(0, 0, 24);
			Rot = FRotator(FMath::Clamp(View.Pitch, -40.f, 30.f), View.Yaw, 0.f);
			return;
		}
		break;
	case DeadIronLights::EPlugAt::Wall:
		if (Pw && Pw->SocketOutlet(PlugWall, PlugHole, At, Rot)) return;
		break;
	case DeadIronLights::EPlugAt::Generator:
		if (Pw && IsValid(PlugGen) && Pw->GenOutlet(PlugGen, PlugHole, At, Rot)) return;
		break;
	default:
		break;
	}
	// Coiled: hung on the cable hook high on its left side, pins down.
	At = OnMachine(HookAt);
	Rot = FRotationMatrix::MakeFromXZ(-MachineUp(), MachineFront()).Rotator();
}

void ADIPressureWasher::HostTakePlug(APawn* Who)
{
	if (!HasAuthority() || !Who) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Hand);
	PlugHand = Who;
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->SetHandsBusy(PlugBusyName);
	ForceNetUpdate();
}

void ADIPressureWasher::HostPlugWall(int32 Socket, int32 Outlet)
{
	if (!HasAuthority()) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Wall);
	PlugWall = Socket;
	PlugHole = Outlet;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] washer: %s plugged into wall socket %d (%d)"), *GetName(), Socket, Outlet);
	ForceNetUpdate();
}

void ADIPressureWasher::HostPlugGenerator(AActor* Gen, int32 Outlet)
{
	if (!HasAuthority() || !Gen) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Generator);
	PlugGen = Gen;
	PlugHole = Outlet;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] washer: %s plugged into %s (%d)"), *GetName(), *Gen->GetName(), Outlet);
	ForceNetUpdate();
}

void ADIPressureWasher::HostCoil()
{
	if (!HasAuthority()) return;
	if (PlugHand)
		if (UDIKitComponent* Kit = UDIKitComponent::Of(PlugHand)) Kit->ClearHandsBusy(PlugBusyName);
	PlugState = uint8(DeadIronLights::EPlugAt::Coiled);
	PlugHand = nullptr;
	PlugWall = -1;
	PlugGen = nullptr;
	PlugHole = 0;
	ForceNetUpdate();
}

// ---- the gun ----

FVector ADIPressureWasher::Holster() const { return OnMachine(HolsterAt) - MachineUp() * 30.0; }

FTransform ADIPressureWasher::GunFrame() const
{
	if (IsValid(GunHand))
	{
		// Low and right of the eye, the lance pointed where they look (at what the look meets, within its
		// reach, so the jet goes where the middle of the screen is).
		const FRotator View = ViewOf(GunHand);
		const FVector Eye = GunHand->GetPawnViewLocation();
		const FVector Dir = View.Vector();
		const FRotator Flat(0.f, View.Yaw, 0.f);
		const FVector Grip = Eye + Dir * HandAhead + FRotationMatrix(Flat).GetUnitAxis(EAxis::Y) * HandRight - FVector(0, 0, HandDown);
		// Always a point on the look's own line (never past it: close up, the jet would cross below it), and
		// not nearer than the lance is long.
		const FDIWasherHit H = AimHit();
		const double Reach = UDIWashSubsystem::Tune().ReachCm;
		const FVector Aim = Eye + Dir * FMath::Clamp(H.bHit ? double(H.Dist) : Reach, 110.0, Reach);
		const FVector Along = (Aim - Grip).GetSafeNormal();
		const FQuat Q = FRotationMatrix::MakeFromYZ(Along.IsNearlyZero() ? Dir : Along, FVector::UpVector).ToQuat();
		// (Held up to her, the lance stops at her steel, its tip a hand's breadth off it: pushed no further, as
		// steel stops it, so its water leaves in front of the panel, never from inside it.)
		FVector At = Grip;
		if (H.bHit)
		{
			const FVector N0 = H.Normal.GetSafeNormal();
			const FVector N = FVector::DotProduct(N0, Dir) > 0.0 ? -N0 : N0; // (her face toward the eye)
			const double Front = FVector::DotProduct(Grip + Q.RotateVector(NozzleOnGun) - H.At, N);
			if (Front < 8.0) At = Grip - Dir * ((8.0 - Front) / FMath::Max(0.25, FVector::DotProduct(-Dir, N)));
		}
		return FTransform(Q, At);
	}
	// In its holster: the lance down through the clip, the gun's top to the machine's front.
	return FTransform(FRotationMatrix::MakeFromYZ(-MachineUp(), MachineFront()).ToQuat(), OnMachine(HolsterAt));
}

FDIWasherHit ADIPressureWasher::AimHit() const
{
	if (!IsValid(GunHand)) return FDIWasherHit();
	return JetHit(GunHand->GetPawnViewLocation(), ViewOf(GunHand).Vector());
}

FVector ADIPressureWasher::Nozzle() const { return GunPivot->GetComponentTransform().TransformPosition(NozzleOnGun); }

FVector ADIPressureWasher::JetDir() const { return GunPivot->GetComponentTransform().TransformVectorNoScale(FVector(0, 1, 0)).GetSafeNormal(); }

void ADIPressureWasher::HostTakeGun(APawn* Who)
{
	if (!HasAuthority() || !Who) return;
	if (GunHand && GunHand != Who) HostHolster();
	GunHand = Who;
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->SetHandsBusy(GunBusyName);
	ForceNetUpdate();
}

void ADIPressureWasher::HostHolster()
{
	if (!HasAuthority()) return;
	if (IsValid(GunHand))
		if (UDIKitComponent* Kit = UDIKitComponent::Of(GunHand)) Kit->ClearHandsBusy(GunBusyName);
	GunHand = nullptr;
	bSpraying = false;
	Target = nullptr;
	Clean = 0;
	ForceNetUpdate();
}

// ---- the jet ----

void ADIPressureWasher::HostSpray()
{
	if (!HasAuthority() || !bPowered || !GunHand) return;
	if (!bSpraying) ForceNetUpdate();
	bSpraying = true;
	SprayFor = float(UDIWashSubsystem::Tune().SprayHold);
}

void ADIPressureWasher::HostWashing(ADITruck* Truck, double Share)
{
	if (!HasAuthority()) return;
	const uint8 Pct = uint8(FMath::Clamp(FMath::FloorToInt(Share * 100.0), 0, 100));
	if (Target == Truck && Clean == Pct) return;
	Target = Truck;
	Clean = Pct;
}

void ADIPressureWasher::HostFinished(ADITruck* Truck)
{
	if (!HasAuthority() || !Truck) return;
	FinishedTruck = Truck;
	++Finished;
	Clean = 100;
	Target = Truck;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] washer: %s washed clean"), *Truck->GetName());
	ForceNetUpdate();
}

FDIWasherHit ADIPressureWasher::JetHit(const FVector& From, const FVector& Dir) const
{
	FDIWasherHit Out;
	UWorld* W = GetWorld();
	if (!W) return Out;
	double Best = UDIWashSubsystem::Tune().ReachCm;
	// Her panels, against their own triangles (the truck's part meshes have no collision).
	TArray<AActor*> Trucks;
	if (const UDIWorkshopSubsystem* WS = UDIWorkshopSubsystem::Get(this))
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : WS->All())
		{
			UDITeardownComponent* T = WT.Get();
			if (!T || !T->GetOwner()) continue;
			Trucks.Add(T->GetOwner());
			if (FVector::DistSquared(T->GetOwner()->GetActorLocation(), From) > FMath::Square(1500.0)) continue;
			double D = 0;
			FVector N = -Dir;
			const FName P = T->PartAt(From, Dir, Best, D, &N);
			if (!P.IsNone() && D < Best)
			{
				Best = D;
				Out.bHit = true;
				Out.Truck = Cast<ADITruck>(T->GetOwner());
				Out.Normal = N.IsNearlyZero() ? -Dir : N.GetSafeNormal();
				Out.Part = P;
			}
		}
	// Anything else in the way first: a wall, the floor, a bench.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWasherJet), false);
	Q.AddIgnoredActor(this);
	if (IsValid(Machine)) Q.AddIgnoredActor(Machine);
	if (IsValid(GunHand)) Q.AddIgnoredActor(GunHand);
	Q.AddIgnoredActors(Trucks);
	FHitResult Hit;
	if (W->LineTraceSingleByChannel(Hit, From, From + Dir * Best, ECC_Visibility, Q))
	{
		Best = Hit.Distance;
		Out.bHit = true;
		Out.Truck = nullptr;
		Out.Other = Hit.GetActor();
		Out.Normal = Hit.ImpactNormal;
		// (Kit carried on a truck, a crane, a generator, a part laid on her bed: the jet on it is on her.)
		for (AActor* A = Hit.GetActor(); A; A = A->GetAttachParentActor())
			if (ADITruck* T = Cast<ADITruck>(A))
			{
				Out.Truck = T;
				break;
			}
	}
	if (!Out.bHit) return Out;
	Out.Dist = float(Best);
	Out.At = From + Dir * Best;
	return Out;
}

void ADIPressureWasher::ApplyLeads()
{
	const bool bShow = !IsHidden();
	// The plug and its mains lead.
	FVector At;
	FRotator Rot;
	PlugPlace(At, Rot);
	Plug->SetWorldLocationAndRotation(At, Rot);
	const FVector From = LeadOut();
	const FVector To = Plug->GetStaticMesh() && Plug->DoesSocketExist(TEXT("Cord")) ? Plug->GetSocketLocation(TEXT("Cord")) : At;
	const float D = float(FVector::Dist(From, To));
	Lead->Lay(From, To, PlugState == uint8(DeadIronLights::EPlugAt::Coiled) ? D + 35.f : D * 1.06f + 30.f);
	// The gun, and its hose from the outlet.
	GunPivot->SetWorldTransform(GunFrame());
	const FVector Out = OnMachine(OutletAt);
	const FVector Swivel = GunPivot->GetComponentTransform().TransformPosition(SwivelOnGun);
	const float HD = float(FVector::Dist(Out, Swivel));
	Hose->Lay(Out, Swivel, IsValid(GunHand) ? HD * 1.06f + 60.f : HD + 45.f);
	for (USceneComponent* C : {static_cast<USceneComponent*>(Plug), static_cast<USceneComponent*>(Lead), static_cast<USceneComponent*>(Gun), static_cast<USceneComponent*>(Hose)})
		if (C->IsVisible() != bShow) C->SetVisibility(bShow);
}

void ADIPressureWasher::Spraying(float Dt)
{
	const bool bJet = bSpraying && IsValid(GunHand) && !IsHidden();
	const FVector From = Nozzle(), Dir = JetDir();
	// (What it meets is where the look meets, the lance aimed at it; let go, the last of the jet carries on.)
	const FDIWasherHit H = !bJet ? FDIWasherHit() : IsValid(GunHand) ? AimHit() : JetHit(From, Dir);
	// The jet drawn and its water clearing her coat where its drops strike: NS_DIMudFling's own (Mud/, Docs/Mud.md),
	// each drop traced on the GPU to what it really meets, scrubbing her coat there, knocking the mud there off her
	// as flecks and globs, or bouncing back off as spray.
	const DeadIronWash::WashTuning& JT = UDIWashSubsystem::Tune();
	if (bJet)
		if (UDIMudSubsystem* Mud = UDIMudSubsystem::Get(this))
		{
			if (!(ProfileOff & 2)) Mud->JetWater(From, Dir, H.bHit, H.At, H.Normal, JT.SpotM + JT.FadeM * 0.25, JT.Rate, Dt);
			// (Her coat read back while the jet is on her: the washer's prompt and the checks read it.)
			if (H.Truck.IsValid() && !(ProfileOff & 4)) Mud->Watch(H.Truck.Get());
		}
	DrawJet(bJet, From, H, Dt);
	Sounds(bJet, H);
	bWasSpraying = bJet;
}

bool ADIPressureWasher::JetDrawn() const { return JetFx && JetFx->GetAsset() && JetFx->IsActive(); }

uint8 ADIPressureWasher::ProfileOff = 0;

ADIPressureWasher::FJetLook ADIPressureWasher::JetLook()
{
	FJetLook L;
	L.SpeedCm = JetSpeedCm;
	L.Rate = JetRate;
	L.Cone = JetCone;
	L.Fan = JetFan;
	L.ReachCm = UDIWashSubsystem::Tune().ReachCm;
	return L;
}

FLinearColor ADIPressureWasher::WaterColour(double Mud)
{
	// Clear water (a little blue-grey, as the shed's light shows it), browned by the mud it knocks off.
	const FLinearColor Clear(0.62f, 0.66f, 0.70f), Muddy(0.20f, 0.14f, 0.08f);
	return FMath::Lerp(Clear, Muddy, float(FMath::Clamp(Mud * 1.6, 0.0, 0.85)));
}

void ADIPressureWasher::DrawJet(bool bJet, const FVector& From, const FDIWasherHit& H, float Dt)
{
	// (Made the first time it sprays: a shed's machine that's never used costs nothing. Missing, the error is in
	// the log once and nothing older stands in: Docs/Authoring.md rule 3; the wash test fails on it.)
	if (!JetFx && bJet && !bFxTried)
	{
		bFxTried = true;
		JetFx = DIAuthoredFx::Make(this, TEXT("NS_DIWasher"), TEXT("WasherJet"));
	}
	if (!JetFx) return;
	// The trigger eased: a squeeze and a let-go (the pump's pressure builds and drops), not a switch.
	Firing = FMath::FInterpConstantTo(Firing, bJet ? 1.f : 0.f, Dt, bJet ? 8.f : 5.f);
	const FJetLook L = JetLook();
	if (bJet)
	{
		// Where it meets, or the end of its reach; the jet straight there (the lance is aimed at what the look meets).
		LastAim = H.bHit ? H.At : From + JetDir() * L.ReachCm;
		LastNormal = H.bHit ? H.Normal.GetSafeNormal() : -JetDir();
		bLastHit = H.bHit;
		// The mud where it meets (her coat, read back), a few times a second: the water off her runs brown.
		MudAge += Dt;
		if (MudAge > 0.25)
		{
			MudAge = 0.0;
			// (Not asked while the wash test measures the jet without her coat read back: asking reads it back.)
			UDIMudSubsystem* Mud = H.Truck.IsValid() && !(ProfileOff & 4) ? UDIMudSubsystem::Get(this) : nullptr;
			const double T = Mud ? Mud->ThickAt(H.Truck.Get(), H.At, H.Normal) : 0.0;
			MudThere = FMath::Max(0.0, T);
			// (The floor under it: the spray falls and runs there.)
			FHitResult F;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWasherFloor), false, this);
			if (IsValid(GunHand)) Q.AddIgnoredActor(GunHand);
			const FVector Down = (H.bHit ? H.At : From) + FVector(0, 0, 5.0);
			JetFloorZ = GetWorld()->LineTraceSingleByChannel(F, Down, Down - FVector(0, 0, 600.0), ECC_WorldStatic, Q) ? F.ImpactPoint.Z : Down.Z - 300.0;
		}
	}
	const FVector Dir = (FVector::DistSquared(LastAim, From) > 1.0 ? LastAim - From : JetDir()).GetSafeNormal();
	// The fan's plane: across the lance (the gun's right), square to the jet.
	const FVector Right = GunPivot->GetComponentTransform().TransformVectorNoScale(FVector(1, 0, 0));
	const FVector FanAxis = (Right - Dir * FVector::DotProduct(Right, Dir)).GetSafeNormal();
	UNiagaraComponent* C = JetFx;
	C->SetVariablePosition(TEXT("User.Nozzle"), From);
	C->SetVariableVec3(TEXT("User.Aim"), Dir);
	C->SetVariableFloat(TEXT("User.Firing"), Firing);
	C->SetVariableFloat(TEXT("User.Rate"), float(L.Rate));
	C->SetVariableFloat(TEXT("User.Speed"), float(L.SpeedCm));
	C->SetVariableFloat(TEXT("User.Cone"), float(L.Cone));
	C->SetVariableFloat(TEXT("User.Fan"), float(L.Fan));
	C->SetVariableVec3(TEXT("User.FanAxis"), FanAxis.IsNearlyZero() ? FVector::UpVector : FanAxis);
	C->SetVariableFloat(TEXT("User.Reach"), float(L.ReachCm));
	C->SetVariableFloat(TEXT("User.Hit"), bLastHit ? 1.f : 0.f);
	C->SetVariablePosition(TEXT("User.HitAt"), LastAim);
	C->SetVariableVec3(TEXT("User.HitNormal"), LastNormal);
	C->SetVariableFloat(TEXT("User.FloorZ"), float(JetFloorZ));
	C->SetVariableLinearColor(TEXT("User.Colour"), WaterColour(MudThere));
	// The bounds: the nozzle, where it meets, the spray thrown back and out off it, the mist, down to the floor.
	FBox Box(EForceInit::ForceInit);
	Box += From;
	Box += LastAim;
	Box = Box.ExpandBy(250.0);
	Box.Min.Z = FMath::Min(Box.Min.Z, JetFloorZ - 20.0);
	DIAuthoredFx::Cover(C, Box);
	// On while spraying, and 5 s after (the mist hangs and drifts down; the last drops run off).
	DIAuthoredFx::Wake(C, (bJet || Firing > 0.f) && !(ProfileOff & 1), FxQuiet, Dt, 5.0);
	if ((ProfileOff & 1) && C->IsActive()) C->DeactivateImmediate();
}

void ADIPressureWasher::Sounds(bool bJet, const FDIWasherHit& H)
{
	// The trigger squeezed or let go: its one-offs at the machine (the motor starting, or winding down).
	if (bJet != bWasSpraying)
		if (USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), bJet ? TEXT("washer_start_0") : TEXT("washer_stop_0")))
			DISoundReach::PlayAt(this, S, OnMachine(FVector(0, 0.4, 0)), DeadIronSim::EReach::Machine, 0.8f);
	auto Run = [](UAudioComponent* A, bool bOn, float Volume) {
		if (!A) return;
		if (bOn && !A->IsPlaying()) A->Play(FMath::FRand() * 1.5f);
		else if (!bOn && A->IsPlaying()) A->FadeOut(0.15f, 0.f);
		if (bOn) A->SetVolumeMultiplier(Volume);
	};
	Run(MotorVoice, bJet, 0.75f);
	Run(JetVoice, bJet, 0.6f);
	// The splash where it hits: louder on her panels (metal and mud) than on the floor, quieter far off.
	const bool bSplash = bJet && H.bHit;
	if (SplashVoice && bSplash) SplashVoice->SetWorldLocation(H.At);
	Run(SplashVoice, bSplash, bSplash ? (H.Truck.IsValid() ? 0.85f : 0.55f) * FMath::GetMappedRangeValueClamped(FVector2f(80.f, 400.f), FVector2f(1.f, 0.6f), H.Dist) : 0.f);
}
