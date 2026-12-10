#include "Upgrades/DIRollerDoor.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DISoundBank.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Map/DIEstate.h"
#include "Net/UnrealNetwork.h"
#include "Recovery/DIRecoverySound.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DISoundReach.h"
#include "TimerManager.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/DITruck.h"

namespace RD = DeadIronRollerDoor;

const FName ADIRollerDoor::MarkerTag(TEXT("DIRollerDoors"));
const TCHAR* ADIRollerDoor::UpgradeId = TEXT("fourth_wall");

namespace
{
// The doorway kept clear under a door coming down: this far either side of the curtain (cm: its bottom rail
// and a hand's width, what a real door's safety edge would meet), less this much in from each channel (cm, so
// the frame's column and the piers are never "in the doorway"). 0.13.0 playtest ("bigger roller door does not
// close when red button hit"): 40 cm either side refused the big door for a jerry can standing well clear of
// the curtain's line.
constexpr double DoorwayHalfCm = 15.0, DoorwayInsetCm = 4.0;

// What a thing in the doorway is, in the player's words.
FString WordsFor(const AActor* A)
{
	if (!A) return TEXT("something");
	const FString C = A->GetClass()->GetName();
	if (Cast<APawn>(A)) return Cast<ADITruck>(A) ? TEXT("a truck") : TEXT("someone");
	if (C.Contains(TEXT("Truck"))) return TEXT("a truck");
	if (C.Contains(TEXT("FluidCan"))) return TEXT("a can");
	if (C.Contains(TEXT("LoosePart"))) return TEXT("a part");
	if (C.Contains(TEXT("Light"))) return TEXT("a work light");
	if (C.Contains(TEXT("Trailer"))) return TEXT("a trailer");
	return TEXT("something");
}
// A curtain is reached from the floor only up to here (m).
constexpr double ReachUpM = 2.4;
} // namespace

ADIRollerDoor::ADIRollerDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(10.f);
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Curtain = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Curtain"));
	Curtain->SetupAttachment(Root);
	Curtain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Curtain->SetMobility(EComponentMobility::Movable);
	Block = CreateDefaultSubobject<UBoxComponent>(TEXT("Block"));
	Block->SetupAttachment(Root);
	Block->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Block->SetCanEverAffectNavigation(false);
	Block->SetHiddenInGame(true);
	Drum = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Drum"));
	Drum->SetupAttachment(Root);
	Drum->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Drum->SetMobility(EComponentMobility::Movable);
	Drum->SetCanEverAffectNavigation(false);
}

void ADIRollerDoor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIRollerDoor, DoorIndex);
	DOREPLIFETIME(ADIRollerDoor, RepUp);
	DOREPLIFETIME(ADIRollerDoor, RepDir);
}

void ADIRollerDoor::HostStandAll(UWorld& World)
{
	if (World.GetNetMode() == NM_Client) return;
	if (TActorIterator<ADIRollerDoor>(&World)) return;   // (stood already)
	int32 N = 0;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		if (!It->ActorHasTag(MarkerTag)) continue;
		const FTransform At(FRotator(0.f, It->GetActorRotation().Yaw, 0.f), It->GetActorLocation());
		for (int32 D = 0; D < RD::Doors; D++)
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			P.bDeferConstruction = true;
			if (ADIRollerDoor* Door = World.SpawnActor<ADIRollerDoor>(ADIRollerDoor::StaticClass(), At, P))
			{
				Door->DoorIndex = uint8(D);
				UGameplayStatics::FinishSpawningActor(Door, At);
				++N;
			}
		}
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] roller doors: %d stood%s"), N, N ? TEXT("") : TEXT(" (no DIRollerDoors marker: run Tools/shed/ue_shed.py)"));
}

TArray<ADIRollerDoor*> ADIRollerDoor::All(const UObject* WorldContext)
{
	TArray<ADIRollerDoor*> Out;
	if (const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr)
		for (TActorIterator<ADIRollerDoor> It(W); It; ++It) Out.Add(*It);
	return Out;
}

FVector ADIRollerDoor::Local(double X, double Y, double Z) const
{
	return GetActorTransform().TransformPosition(FVector(X * 100.0, Z * 100.0, Y * 100.0));
}

void ADIRollerDoor::BeginPlay()
{
	Super::BeginPlay();
	Setup(DoorIndex);
	LoadSlat();
	LoadDrum();
	// The fourth wall's: hidden and without collision until it's bought.
	if (UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this)) U->Adopt(this, UpgradeId);
	if (GetNetMode() != NM_DedicatedServer)
	{
		Hum = UDIRecoverySound::NewWinch(this);
		HumPlayer = UGameplayStatics::SpawnSoundAttached(Hum, Root, NAME_None, FVector(Sp.Mid() * 100.0, RD::PlaneZ * 100.0, RD::Clear * 100.0 + 20.0),
			EAttachLocation::KeepRelativeOffset, false, 1.f, 1.f, 0.f, UDIRecoverySound::Outdoors(), nullptr, false);
		// The recorded layers over it (the person, 3 Dec 2026: "roller door sound need improving"): the motor
		// at the barrel's end, the curtain's rattle along the barrel.
		auto Voice = [this](const TCHAR* Name, const FVector& Rel) -> UAudioComponent* {
			USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), Name);
			if (!S) return nullptr;
			UAudioComponent* A = NewObject<UAudioComponent>(this);
			A->bAutoActivate = false;
			A->SetupAttachment(Root);
			A->SetRelativeLocation(Rel);
			A->SetSound(S);
			DISoundReach::Apply(A, DeadIronSim::EReach::Machine);
			A->RegisterComponent();
			return A;
		};
		const FVector Barrel(Sp.Mid() * 100.0, RD::PlaneZ * 100.0, RD::Clear * 100.0 + 20.0);
		MotorVoice = Voice(TEXT("door_motor_0"), Barrel + FVector(Sp.Width() * 50.0, 0.0, 0.0));
		RattleVoice = Voice(TEXT("door_rattle_0"), Barrel);
		if (!MotorVoice || !RattleVoice) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] roller door: its recorded sounds aren't imported (run Tools/ue_build_workshop.py)")); }
	}
	Draw();
}

void ADIRollerDoor::EndPlay(const EEndPlayReason::Type Reason)
{
	UnhookCircles();
	Super::EndPlay(Reason);
}

void ADIRollerDoor::Setup(int32 InIndex)
{
	Sp = RD::DoorSpan(FMath::Clamp(InIndex, 0, RD::Doors - 1));
	St.Up = RepUp;
	St.Dir = RepDir;
	WasDir = St.Dir;
}

void ADIRollerDoor::LoadSlat()
{
	// roller_slat (Tools/upgrades/make_upgrade_models.py), imported by Tools/shed/ue_shed.py like the
	// shed's other props: a metre long along its own x, 10 cm up its y, its ribbed face to -z.
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Shed/Props/roller_slat/SM_roller_slat.SM_roller_slat"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!M)
	{
		// Not imported: grey stand-ins, which the packaged game's placeholder check fails.
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] roller doors: roller_slat isn't in /Game/Shed/Props (run Tools/shed/ue_shed.py): drawn as boxes"));
		M = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Curtain->SetStaticMesh(M);
		// The cube: 100 cm each way about its middle. Along x, up z, thin in y.
		SlatAlong = 0;
		SlatFix = FTransform(FQuat::Identity, FVector::ZeroVector, FVector(1.0, RD::Thick, RD::Pitch));
		SlatBase = FVector(0.0, 0.0, -50.0);
		return;
	}
	Curtain->SetStaticMesh(M);
	// Which of the mesh's axes the importer put each of the slat's on: along the longest, up the middle
	// one (the side its origin is nearer is its bottom), through the shortest (its rib, on its face, makes
	// that side the further).
	const FBox B = M->GetBoundingBox();
	const FVector Lo = B.Min, Hi = B.Max, Ext = Hi - Lo;
	int32 A = 0;
	for (int32 k = 1; k < 3; k++)
		if (Ext[k] > Ext[A]) A = k;
	int32 U = (A + 1) % 3, T = (A + 2) % 3;
	if (Ext[T] > Ext[U]) Swap(U, T);
	auto Dir = [&](int32 k) {
		FVector V = FVector::ZeroVector;
		V[k] = FMath::Abs(Hi[k]) >= FMath::Abs(Lo[k]) ? 1.0 : -1.0;
		return V;
	};
	const FVector Up = Dir(U);
	FVector Face = Dir(T);   // the mesh's way out of the barn (its rib)
	// Mesh axis k goes to: along → door X, up → door Z, face → door -Y (out of the barn).
	FVector Rows[3];
	FVector Along = FVector::ZeroVector;
	Along[A] = 1.0;
	// (Symmetric along: choose its sign so the turn is a turn, not a mirror.)
	if (FVector::DotProduct(FVector::CrossProduct(Along, -Face), Up) < 0.0) Along = -Along;
	for (int32 k = 0; k < 3; k++)
	{
		Rows[k] = FVector(Along[k], -Face[k], Up[k]);
	}
	const FMatrix Mx(FPlane(Rows[0].X, Rows[0].Y, Rows[0].Z, 0), FPlane(Rows[1].X, Rows[1].Y, Rows[1].Z, 0), FPlane(Rows[2].X, Rows[2].Y, Rows[2].Z, 0), FPlane(0, 0, 0, 1));
	SlatFix = FTransform(Mx);
	SlatAlong = A;
	// Its bottom middle, in its own frame.
	SlatBase = (Lo + Hi) * 0.5;
	SlatBase[U] = Up[U] > 0.0 ? Lo[U] : Hi[U];
}

void ADIRollerDoor::LoadDrum()
{
	// roller_drum (Tools/upgrades/make_upgrade_models.py), imported by Tools/shed/ue_shed.py: 2 m of coil
	// along its own axis (the longest), 0.5 m in radius. Else the engine's cylinder (1 m along z, 0.5 m radius).
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Shed/Props/roller_drum/SM_roller_drum.SM_roller_drum"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	double PerAlong = 0.5;   // mesh scale per metre of door
	if (!M)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] roller doors: roller_drum isn't in /Game/Shed/Props (run Tools/shed/ue_shed.py): a plain cylinder"));
		M = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		PerAlong = 1.0;
	}
	if (!M) return;
	Drum->SetStaticMesh(M);
	const FVector Ext = M->GetBoundingBox().GetSize();
	DrumAlong = 0;
	for (int32 k = 1; k < 3; k++)
		if (Ext[k] > Ext[DrumAlong]) DrumAlong = k;
	if (PerAlong == 1.0) DrumAlong = 2;   // (the cylinder is 1 m tall and 1 m across: its axis is z)
	// Its axis onto the door's x.
	DrumFix = DrumAlong == 0 ? FQuat::Identity
	        : DrumAlong == 1 ? FQuat(FVector::ZAxisVector, -UE_HALF_PI)
	                         : FQuat(FVector::YAxisVector, UE_HALF_PI);
	DrumScale = FVector(2.0);   // across: per metre of radius (0.5 m at 1)
	DrumScale[DrumAlong] = PerAlong;
}

void ADIRollerDoor::DrawDrum()
{
	if (!Drum || !Drum->GetStaticMesh()) return;
	const double R = RD::RollRadius(St);
	FVector Sc = DrumScale * R;
	Sc[DrumAlong] = DrumScale[DrumAlong] * (Sp.Width() - 0.02);
	Drum->SetRelativeLocation(FVector(Sp.Mid() * 100.0, RD::RollZ * 100.0, RD::RollY * 100.0));
	// Turned about the door's x by as much as has wound on (going up, its front face rolls up and back).
	Drum->SetRelativeRotation(FQuat(FVector::XAxisVector, -RD::RollAngle(St)) * DrumFix);
	Drum->SetRelativeScale3D(Sc);
}

bool ADIRollerDoor::Working() const
{
	const UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this);
	return U && U->Owns(UpgradeId);
}

void ADIRollerDoor::OnRep_Door()
{
	St.Up = RepUp;
	St.Dir = RepDir;
	Draw();
}

void ADIRollerDoor::HostPush()
{
	RepUp = float(St.Up);
	RepDir = int8(St.Dir);
	ForceNetUpdate();
}

void ADIRollerDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bShown = Working();
	if (HasAuthority())
	{
		if (!bShown)
		{
			// Not bought (or sold off by a test): up and still.
			if (St.Up < 1.0 || St.Dir != 0)
			{
				St = RD::State();
				HostPush();
			}
		}
		else if (St.Moving())
		{
			FString What;
			const bool bBlocked = St.Dir < 0 && HostBlocked(&What);
			const RD::EEvent E = RD::Step(St, DeltaSeconds, bBlocked);
			if (E == RD::EEvent::Reversed)
			{
				UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] roller doors: door %d stopped coming down on %s and went back up"), DoorIndex, *What);
			}
			if (E != RD::EEvent::None || FMath::Abs(RepUp - float(St.Up)) > 0.02f) HostPush();
		}
	}
	else if (St.Moving())
	{
		// Between the host's updates, it carries on the way it's going.
		RD::Step(St, DeltaSeconds, false);
	}
	if (bShown != bWasShown)
	{
		bWasShown = bShown;
		DrawnUp = -1.0;
	}
	Draw();
	Sounds();
	HookCircles();
}

bool ADIRollerDoor::HostBlocked(FString* What, FString* Words) const
{
	const UWorld* W = GetWorld();
	if (!W) return false;
	const double Bottom = RD::BottomY(St) * 100.0;
	const double HalfX = Sp.Width() * 50.0 - DoorwayInsetCm;
	const double HalfZ = FMath::Max(2.0, Bottom * 0.5 - 1.0);
	const FVector Mid = GetActorTransform().TransformPosition(FVector(Sp.Mid() * 100.0, RD::PlaneZ * 100.0, 2.0 + HalfZ));
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(ECC_Vehicle);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRollerDoor), false);
	for (TActorIterator<ADIRollerDoor> It(W); It; ++It) Q.AddIgnoredActor(*It);
	TArray<FOverlapResult> Hits;
	W->OverlapMultiByObjectType(Hits, Mid, GetActorQuat(), Objects, FCollisionShape::MakeBox(FVector(HalfX, DoorwayHalfCm, HalfZ)), Q);
	for (const FOverlapResult& H : Hits)
	{
		const UPrimitiveComponent* C = H.GetComponent();
		if (!C || C->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
		// (Something hidden, a can stowed out of sight on a truck, isn't there to meet. A player always is, whatever
		// their own camera hides of them: their capsule is never drawn.)
		const AActor* A = H.GetActor();
		if (A && A->IsHidden() && !A->IsA<APawn>()) continue;
		// (A thing riding on another, a can in a truck's rack, is that other: the truck is what's under it.)
		const AActor* Under = A;
		while (Under && Under->GetAttachParentActor()) Under = Under->GetAttachParentActor();
		if (What)
		{
			const FVector At = A ? A->GetActorLocation() : C->GetComponentLocation();
			*What = FString::Printf(TEXT("%s (%s) at %s"), Under ? *Under->GetName() : *C->GetName(), *WordsFor(Under), *At.ToCompactString());
		}
		if (Words) *Words = WordsFor(Under);
		return true;
	}
	return false;
}

bool ADIRollerDoor::HostPress(APawn* By, FString& Say, uint8 Button)
{
	if (!HasAuthority()) return false;
	if (!Working())
	{
		Say = TEXT("The shed has no front doors yet (the Fourth wall and doors upgrade).");
		return false;
	}
	FString What, Words;
	const bool bBlocked = HostBlocked(&What, &Words);
	const int32 Was = St.Dir;
	const RD::EEvent E = Button == BtnUp ? RD::PressUp(St) : Button == BtnDown ? RD::PressDown(St, bBlocked) : RD::Press(St, bBlocked);
	HostPush();
	switch (E)
	{
	case RD::EEvent::None:
		Say = Button == BtnUp ? (St.Dir > 0 ? TEXT("The door's already going up.") : TEXT("The door's up."))
		                   : (St.Dir < 0 ? TEXT("The door's already coming down.") : TEXT("The door's down."));
		return false;
	case RD::EEvent::Refused:
		// (Say what it is, so it can be found and moved.)
		{
			Say = Words.IsEmpty() || Words == TEXT("something") ? FString(TEXT("Something's under that door: it won't come down on it."))
			                                                    : FString::Printf(TEXT("There's %s under that door: it won't come down on it. Move it clear first."), *Words);
		}
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] roller doors: door %d won't come down on %s"), DoorIndex, *What);
		return false;
	case RD::EEvent::Turned:
		Say = Was < 0 ? TEXT("The door goes back up.") : TEXT("The door comes back down.");
		break;
	default:
		Say = St.Dir < 0 ? TEXT("The door's coming down.") : TEXT("The door's going up.");
		break;
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] roller doors: door %d %s by %s"), DoorIndex, St.Dir < 0 ? TEXT("down") : TEXT("up"), By ? *By->GetName() : TEXT("the host"));
	return true;
}

void ADIRollerDoor::HostSnap(double Up)
{
	if (!HasAuthority()) return;
	St.Up = FMath::Clamp(Up, 0.0, 1.0);
	St.Dir = 0;
	HostPush();
	Draw();
}

bool ADIRollerDoor::IsSolid() const { return Block->GetCollisionEnabled() != ECollisionEnabled::NoCollision && GetActorEnableCollision(); }

void ADIRollerDoor::Draw()
{
	if (FMath::Abs(DrawnUp - St.Up) < 1e-4) return;
	DrawnUp = St.Up;
	// The slats, from the bottom rail up to the hood.
	thread_local std::vector<double> Ys;
	RD::Slats(St, Ys);
	TArray<FTransform> Xf;
	Xf.Reserve(int32(Ys.size()));
	FVector Scale = FVector::OneVector;
	Scale[SlatAlong] = Sp.Width();
	if (Curtain->GetStaticMesh() && Curtain->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Engine/")))
	{
		Scale = FVector(Sp.Width(), RD::Thick, RD::Pitch);
		for (const double Y : Ys)
			Xf.Add(FTransform(FQuat::Identity, FVector(Sp.Mid() * 100.0, RD::PlaneZ * 100.0, (Y + RD::Pitch * 0.5) * 100.0), Scale));
	}
	else
	{
		const FQuat R = SlatFix.GetRotation();
		const FVector Base = R.RotateVector(Scale * SlatBase);
		for (const double Y : Ys)
			Xf.Add(FTransform(R, FVector(Sp.Mid() * 100.0, RD::PlaneZ * 100.0, Y * 100.0) - Base, Scale));
	}
	Curtain->ClearInstances();
	Curtain->AddInstances(Xf, false, false);
	Drawn = Xf.Num();
	DrawDrum();
	// The solid part: from the bottom rail up to the hood, while it's down at all.
	const double Bottom = RD::BottomY(St);
	if (St.Up >= 1.0 || !Working())
	{
		Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	else
	{
		const double Half = (RD::Clear - Bottom) * 50.0;
		Block->SetBoxExtent(FVector(Sp.Width() * 50.0, 6.0, FMath::Max(1.0, Half)), false);
		Block->SetRelativeLocation(FVector(Sp.Mid() * 100.0, RD::PlaneZ * 100.0, Bottom * 100.0 + Half));
		Block->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	UpdateCircles();
}

void ADIRollerDoor::UpdateCircles()
{
	Circles.clear();
	if (Working()) RD::Circles(DoorIndex, St, Circles);
	if (!Source) return;
	Source->Now.clear();
	for (const RD::Circle& C : Circles)
	{
		const FVector P = Local(C.X, 0.0, C.Z);
		Source->Now.push_back({P.X / 100.0, P.Y / 100.0, C.R});
	}
}

void ADIRollerDoor::HookCircles()
{
	if (bHooked) return;
	// (Looked for every 2 s until the estate's ground is there: the Yard has none.)
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Now - HookTried < 2.0) return;
	HookTried = Now;
	ADIEstate* Estate = ADIEstate::Find(this);
	DeadIronSim::FEstateGround* Ground = Estate ? Estate->MutableGround() : nullptr;
	if (!Ground) return;   // (the estate loads its ground in its BeginPlay; the Yard has none)
	Source = MakeUnique<FDIRollerDoorCircles>();
	Ground->AddObstacleSource(Source.Get());
	bHooked = true;
	UpdateCircles();
}

void ADIRollerDoor::UnhookCircles()
{
	if (bHooked && Source)
		if (ADIEstate* Estate = ADIEstate::Find(this))
			if (DeadIronSim::FEstateGround* Ground = Estate->MutableGround()) Ground->RemoveObstacleSource(Source.Get());
	bHooked = false;
	Source.Reset();
}

void ADIRollerDoor::Sounds()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	// The motor: the hoist's winch voice, a little higher going up, while it runs.
	const bool bRun = St.Moving() && Working();
	const bool bRecorded = MotorVoice && RattleVoice;
	if (Hum)
	{
		// (Under the recorded layers, quieter.)
		Hum->SetWinch(St.Dir > 0 ? 118.f : 104.f, bRun ? (bRecorded ? 0.015f : 0.05f) : 0.f);
		if (bRun && HumPlayer && !HumPlayer->IsPlaying()) HumPlayer->Play();
	}
	if (bRecorded)
	{
		// The motor works harder lifting (a touch higher); the rattle louder going up, the slats winding on.
		if (bRun)
		{
			MotorVoice->SetPitchMultiplier(St.Dir > 0 ? 1.04f : 0.96f);
			RattleVoice->SetVolumeMultiplier(St.Dir > 0 ? 0.85f : 0.65f);
			if (!MotorVoice->IsPlaying()) MotorVoice->FadeIn(0.15f, 0.9f);
			if (!RattleVoice->IsPlaying()) RattleVoice->FadeIn(0.25f, St.Dir > 0 ? 0.85f : 0.65f);
		}
		else
		{
			if (MotorVoice->IsPlaying()) MotorVoice->FadeOut(0.25f, 0.f);
			if (RattleVoice->IsPlaying()) RattleVoice->FadeOut(0.15f, 0.f);
		}
	}
	// The clunks: the brake letting go as it starts, the bottom rail on the floor, the stop at the top.
	if (St.Dir != WasDir && Working())
	{
		if (WasDir == 0) Thump(260.f, 0.35f, 0.12f);
		else if (St.Dir == 0 && St.Up <= 0.0)
		{
			Thump(150.f, bRecorded ? 0.35f : 0.7f, 0.30f);
			if (USoundBase* Stop = UDIEngineAudio::SoundOf(TEXT("Workshop"), TEXT("door_stop_0")))
				DISoundReach::PlayAt(this, Stop, Local(Sp.Mid(), RD::BottomY(St), RD::PlaneZ), DeadIronSim::EReach::Loud);
		}
		else if (St.Dir == 0) Thump(320.f, 0.4f, 0.15f);
		else Thump(220.f, 0.3f, 0.10f);   // turned round
	}
	WasDir = St.Dir;
}

void ADIRollerDoor::Thump(float Hz, float Gain, float Dur)
{
	const FVector At = Local(Sp.Mid(), RD::BottomY(St), RD::PlaneZ);
	// The soundscape's recording (Game/DISoundBank "door_thump"); the computed thump only if it isn't imported.
	if (DISoundBank::Play(this, TEXT("door_thump"), At, FMath::Clamp(Gain / 0.4f, 0.5f, 1.3f))) return;
	const UDIRecoverySound::FThump T{Hz, Gain, Dur};
	float Seconds = 0.f;
	UDIRecoverySound* S = UDIRecoverySound::NewBurst(this, MakeArrayView(&T, 1), Seconds);
	if (UAudioComponent* C = UGameplayStatics::SpawnSoundAtLocation(this, S, At, FRotator::ZeroRotator, 1.f, 1.f, 0.f, UDIRecoverySound::Outdoors(), nullptr, true))
	{
		TWeakObjectPtr<UAudioComponent> Weak(C);
		FTimerHandle Hd;
		GetWorldTimerManager().SetTimer(Hd, FTimerDelegate::CreateWeakLambda(this, [Weak]() {
			if (Weak.IsValid()) Weak->Stop();
		}), Seconds + 0.1f, false);
	}
}

FVector ADIRollerDoor::SwitchAt(bool bInside) const
{
	// The box on the pier's back (inside) or front (outside) face, its middle 5 cm proud of it (Tools/upgrades/
	// make_upgrade_models.py fourth_wall: the box stands 8.8 cm out).
	return Local(RD::SwitchX(DoorIndex), RD::SwitchY, bInside ? -6.005 + 0.05 : -6.11 - 0.05);
}

FVector ADIRollerDoor::ButtonAt(bool bInside, bool bUp) const
{
	// The mushroom heads: green UP over red DOWN, ButtonDY either side of the box's middle, 10 cm proud.
	return Local(RD::SwitchX(DoorIndex), RD::SwitchY + (bUp ? RD::ButtonDY : -RD::ButtonDY), bInside ? -6.005 + 0.10 : -6.11 - 0.10);
}

FVector ADIRollerDoor::DoorwayMid() const { return Local(Sp.Mid(), 1.0, RD::PlaneZ); }

bool ADIRollerDoor::LookedAt(const FVector& Eye, const FVector& Dir, float MaxCm, float& OutCm, uint8* OutButton) const
{
	if (!Working()) return false;
	bool bHit = false;
	OutCm = MaxCm;
	uint8 Which = BtnToggle;
	// A button: the look passes within 5 cm of its head (they are 15 cm apart); the nearest wins.
	double BestMiss = 5.0;
	for (const bool bIn : {true, false})
		for (const bool bUp : {true, false})
		{
			const FVector To = ButtonAt(bIn, bUp) - Eye;
			const double Along = FVector::DotProduct(To, Dir);
			if (Along < 1.0 || Along >= MaxCm) continue;
			const double Miss = (To - Dir * Along).Size();
			if (Miss < BestMiss)
			{
				BestMiss = Miss;
				OutCm = float(Along);
				Which = bUp ? BtnUp : BtnDown;
				bHit = true;
			}
		}
	if (!bHit)
		for (const bool bIn : {true, false})
		{
			const FVector To = SwitchAt(bIn) - Eye;
			const float D = float(To.Size());
			if (D < OutCm && D > 1.f && FVector::DotProduct(To / D, Dir) > 0.97f)
			{
				OutCm = D;
				bHit = true;
			}
		}
	if (OutButton) *OutButton = Which;
	if (Which != BtnToggle) return true;
	// The curtain, where it hangs low enough to reach.
	const double Bottom = RD::BottomY(St);
	if (Bottom < ReachUpM)
	{
		const FTransform& X = GetActorTransform();
		const FVector N = X.GetUnitAxis(EAxis::Y);
		const FVector P0 = Local(Sp.Mid(), 0.0, RD::PlaneZ);
		const double Den = FVector::DotProduct(Dir, N);
		if (FMath::Abs(Den) > 1e-3)
		{
			const double T = FVector::DotProduct(P0 - Eye, N) / Den;
			if (T > 1.0 && T < OutCm)
			{
				const FVector L = X.InverseTransformPosition(Eye + Dir * T) / 100.0;   // (x, z, y) in m
				if (L.X >= Sp.X0 && L.X <= Sp.X1 && L.Z >= Bottom && L.Z <= FMath::Min(RD::Clear, ReachUpM))
				{
					OutCm = float(T);
					bHit = true;
				}
			}
		}
	}
	return bHit;
}

FString ADIRollerDoor::PressWords(uint8 Button) const
{
	if (Button == BtnUp) return St.Dir > 0 ? TEXT("UP (it's going up)") : (St.Up >= 1.0 && St.Dir == 0) ? TEXT("UP (it's up)") : TEXT("UP: put it up");
	if (Button == BtnDown) return St.Dir < 0 ? TEXT("DOWN (it's coming down)") : (St.Up <= 0.0 && St.Dir == 0) ? TEXT("DOWN (it's down)") : TEXT("DOWN: bring it down");
	if (St.Dir < 0) return TEXT("send it back up");
	if (St.Dir > 0) return TEXT("bring it back down");
	if (St.Up >= 1.0) return TEXT("bring it down");
	return TEXT("put it up");
}
