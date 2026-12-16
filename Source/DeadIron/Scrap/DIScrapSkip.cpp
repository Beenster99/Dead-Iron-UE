#include "Scrap/DIScrapSkip.h"

#include "Components/AudioComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Game/DISoundBank.h"
#include "Game/DISoundReach.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Shop/DIShopSubsystem.h"
#include "Sound/SoundBase.h"
#include "Vehicle/DITruckPhysics.h"
#include "Vehicle/SimJson.h"
#include "Weather/DIWeather.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIWorkshopHands.h"

namespace DIScrapSkipDetail
{
using namespace DeadIronScrap;
// The lorry's engine: the person's own diesel six recordings (Data/Sounds/Engines, /Game/Fix/Sounds: Tools/ue_build_fix.py),
// its idle and a working note, crossfaded by how hard it works.
const TCHAR* IdlePath = TEXT("/Game/Fix/Sounds/diesel6_idle.diesel6_idle");
const TCHAR* WorkPath = TEXT("/Game/Fix/Sounds/diesel6_rev2.diesel6_rev2");
// Where on the lorry things are (its frame, cm: x forward from the rear axle, y to its right, z up).
constexpr double ArmTowerY = 0.0;    // (the arms' mesh is both arms, about its middle)
constexpr double LegY = 102.0;
constexpr double RamY = 100.0;
constexpr double RamLugDown = 16.0;  // the ram's pin under the arm's middle line
constexpr double TwinOff = 15.0;     // each rear twin either side of the track
const FVector EngineAt(380.0, 0.0, 90.0);
const FVector LampAt(490.0, 90.0, 73.0);
FString S(const std::string& X) { return UTF8_TO_TCHAR(X.c_str()); }
// A rotation from a mesh's own axes (where its X and Y go).
FQuat Axes(const FVector& MeshX, const FVector& MeshY) { return FRotationMatrix::MakeFromXY(MeshX, MeshY).ToQuat(); }
// The lorry's own meshes face +Y (the shed props' frame): turned to face its +x.
FQuat Base() { return Axes(FVector(0, -1, 0), FVector(1, 0, 0)); }
FVector In(const FTransform& L, double X, double Y, double Z) { return L.TransformPosition(FVector(X, Y, Z)); }
} // namespace DIScrapSkipDetail
using namespace DIScrapSkipDetail;

ADIScrapSkip::ADIScrapSkip()
{
	bReplicates = true;
	bAlwaysRelevant = true;   // (the lorry comes from far off; everyone sees it come)
	SetReplicateMovement(false);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Skip"));
	SetRootComponent(Body);
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionProfileName(TEXT("BlockAll"));
	Body->SetGenerateOverlapEvents(false);
	Chains = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chains"));
	Chains->SetupAttachment(Body);
	Chains->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Chains->SetVisibility(false);
	RunPlan = MakeUnique<DeadIronScrap::Run>(Tune());
	State.Theta = Tune().Lorry.RestTheta;
}

ADIScrapSkip* ADIScrapSkip::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIScrapSkip> It(W); It; ++It)
		if (IsValid(*It)) return *It;
	return nullptr;
}

const DeadIronScrap::Tuning& ADIScrapSkip::Tune()
{
	static DeadIronScrap::Tuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Scrap/skip.json"));
		DeadIronSim::Json J;
		std::string Err;
		if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) || !T.Read(J, &Err))
		{
			T = DeadIronScrap::Tuning();
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] scrap: can't read %s (%s): its defaults"), *Path, *S(Err));
		}
	}
	return T;
}

double ADIScrapSkip::PerKg() { return UDIShopSubsystem::TradeRules().ScrapPerKg; }

UStaticMesh* ADIScrapSkip::Model(const TCHAR* Id)
{
	const FString Path = FString::Printf(TEXT("/Game/Shed/Props/%s/SM_%s.SM_%s"), Id, Id, Id);
	return LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
}

void ADIScrapSkip::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIScrapSkip, HomeAt);
	DOREPLIFETIME(ADIScrapSkip, CallAt);
	DOREPLIFETIME(ADIScrapSkip, Paused);
}

void ADIScrapSkip::BeginPlay()
{
	Super::BeginPlay();
	BuildLorry();
	if (HasAuthority() && HomeAt.Equals(FTransform::Identity)) HomeAt = GetActorTransform();
	OnRep_Home();
}

void ADIScrapSkip::OnRep_Home()
{
	SetActorTransform(HomeAt, false, nullptr, ETeleportType::TeleportPhysics);
	GroundAtHome = HomeAt.GetLocation().Z;
}

void ADIScrapSkip::HostSetHome(const FTransform& Spot)
{
	if (!HasAuthority()) return;
	FTransform H = Spot;
	H.SetScale3D(FVector::OneVector);
	// Level: its spot's yaw only, its bottom on the ground under it.
	H.SetRotation(FRotator(0.0, Spot.Rotator().Yaw, 0.0).Quaternion());
	FVector At = H.GetLocation();
	At.Z = GroundZ(At, At.Z);
	H.SetLocation(At);
	HomeAt = H;
	OnRep_Home();
}

void ADIScrapSkip::BuildLorry()
{
	if (bBuilt) return;
	bBuilt = true;
	if (UStaticMesh* M = Model(TEXT("scrap_skip"))) Body->SetStaticMesh(M);
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] scrap: /Game/Shed/Props/scrap_skip isn't imported (run Tools/shed/ue_shed.py)"));
	}
	if (UStaticMesh* M = Model(TEXT("scrap_chains"))) Chains->SetStaticMesh(M);
	auto Part = [this](const TCHAR* Name, const TCHAR* Id, bool bCollide) {
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, Name);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(Body);
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		if (bCollide)
		{
			C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			C->SetCollisionProfileName(TEXT("BlockAll"));
		}
		else C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		if (UStaticMesh* M = Model(Id)) C->SetStaticMesh(M);
		else
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] scrap: /Game/Shed/Props/%s isn't imported (run Tools/shed/ue_shed.py)"), Id);
		}
		C->SetVisibility(false);
		C->RegisterComponent();
		AddInstanceComponent(C);
		return C;
	};
	Lorry = Part(TEXT("Lorry"), TEXT("skip_lorry"), true);
	Arms = Part(TEXT("Arms"), TEXT("skip_lorry_arms"), false);
	for (int32 i = 0; i < 2; ++i)
	{
		Legs.Add(Part(*FString::Printf(TEXT("Leg%d"), i), TEXT("skip_lorry_leg"), false));
		Barrels.Add(Part(*FString::Printf(TEXT("Barrel%d"), i), TEXT("skip_lorry_barrel"), false));
		Rods.Add(Part(*FString::Printf(TEXT("Rod%d"), i), TEXT("skip_lorry_rod"), false));
	}
	// The wheels: front left and right, then the rear twins (left outer, left inner, right inner, right outer).
	for (int32 i = 0; i < 6; ++i) Wheels.Add(Part(*FString::Printf(TEXT("Wheel%d"), i), TEXT("skip_lorry_wheel"), false));
	for (int32 i = 0; i < 2; ++i)
	{
		USpotLightComponent* L = NewObject<USpotLightComponent>(this, *FString::Printf(TEXT("Lamp%d"), i));
		L->SetupAttachment(Body);
		L->SetUsingAbsoluteLocation(true);
		L->SetUsingAbsoluteRotation(true);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(6000.f);   // (a 1970s sealed-beam headlamp, about 60 W)
		L->SetAttenuationRadius(4500.f);
		L->SetOuterConeAngle(28.f);
		L->SetInnerConeAngle(10.f);
		L->SetLightColor(FLinearColor(1.f, 0.88f, 0.7f));
		L->SetCastShadows(true);
		L->SetVisibility(false);
		L->RegisterComponent();
		AddInstanceComponent(L);
		Lamps.Add(L);
	}
	auto Voice = [this](const TCHAR* Name, const TCHAR* Path) {
		UAudioComponent* A = NewObject<UAudioComponent>(this, Name);
		A->SetupAttachment(Body);
		A->SetUsingAbsoluteLocation(true);
		A->bAutoActivate = false;
		A->bAllowSpatialization = true;
		if (USoundBase* Snd = LoadObject<USoundBase>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet)) A->SetSound(Snd);
		DISoundReach::Apply(A, DeadIronSim::EReach::Engine);
		A->RegisterComponent();
		AddInstanceComponent(A);
		return A;
	};
	EngineIdle = Voice(TEXT("EngineIdle"), IdlePath);
	EngineWork = Voice(TEXT("EngineWork"), WorkPath);
}

double ADIScrapSkip::ServerNow() const
{
	const UWorld* W = GetWorld();
	const AGameStateBase* GS = W ? W->GetGameState() : nullptr;
	return GS ? GS->GetServerWorldTimeSeconds() : (W ? W->GetTimeSeconds() : 0.0);
}

double ADIScrapSkip::GroundZ(const FVector& At, double Fallback) const
{
	const UWorld* W = GetWorld();
	if (!W) return Fallback;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIScrapGround), false, this);
	FCollisionObjectQueryParams Obj(ECC_WorldStatic);
	FHitResult Hit;
	if (W->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 400.0), At - FVector(0, 0, 1500.0), Obj, Q)) return Hit.ImpactPoint.Z;
	return Fallback;
}

FTransform ADIScrapSkip::LorryOnGround(const DeadIronScrap::Pose& P) const
{
	const DeadIronScrap::LorryShape& L = Tune().Lorry;
	// Its pose in the skip's home frame, then the ground under its four wheels for its height, pitch and roll.
	const FVector Flat = HomeAt.TransformPosition(FVector(P.X, P.Y, 0.0));
	const double Yaw = HomeAt.Rotator().Yaw + P.Yaw;
	const FTransform Y(FRotator(0.0, Yaw, 0.0), Flat);
	const double HalfT = L.Track * 0.5;
	const double Base = Flat.Z;
	const double RL = GroundZ(Y.TransformPosition(FVector(0, -HalfT, 0)), Base), RR = GroundZ(Y.TransformPosition(FVector(0, HalfT, 0)), Base);
	const double FL = GroundZ(Y.TransformPosition(FVector(L.FrontAxle, -HalfT, 0)), Base), FR = GroundZ(Y.TransformPosition(FVector(L.FrontAxle, HalfT, 0)), Base);
	const double Rear = 0.5 * (RL + RR), Front = 0.5 * (FL + FR);
	const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(Front - Rear, L.FrontAxle));
	// (Unreal's roll: positive takes its right side down.)
	const double Roll = -FMath::RadiansToDegrees(FMath::Atan2(0.5 * ((RR + FR) - (RL + FL)), L.Track));
	return FTransform(FRotator(Pitch, Yaw, Roll), FVector(Flat.X, Flat.Y, Rear));
}

FTransform ADIScrapSkip::SkipOnLorry(const FTransform& L, double Theta, bool bOnBed) const
{
	const DeadIronScrap::Tuning& T = Tune();
	const DeadIronScrap::P2 H = DeadIronScrap::SkipHung(T.Lorry, bOnBed ? T.Lorry.Theta1 : Theta);
	// The skip's long side along the lorry (its +y to the lorry's -x: as it stood when picked), its bottom under the lugs.
	const FTransform Local(FRotator(0.0, 90.0, 0.0), FVector(H.X, 0.0, H.Y - T.Skip.LugUp));
	FTransform W = Local * L;
	if (!bOnBed)
	{
		// Hung on chains it hangs level whatever the lorry stands on.
		W.SetRotation(FRotator(0.0, W.Rotator().Yaw, 0.0).Quaternion());
	}
	return W;
}

bool ADIScrapSkip::LorryWorld(FTransform& Out) const
{
	if (!State.bLorry) return false;
	Out = LorryOnGround(State.Lorry);
	return true;
}

void ADIScrapSkip::Tick(float Dt)
{
	Super::Tick(Dt);
	if (CallAt <= 0.0)
	{
		if (State.Phase != DeadIronScrap::EPhase::Waiting || State.bLorry)
		{
			State = DeadIronScrap::RunState();
			State.Theta = Tune().Lorry.RestTheta;
			RunT = 0.0;
		}
	}
	else
	{
		const double T = FMath::Max(0.0, ServerNow() - CallAt - double(Paused));
		// (Never backwards on a guest: the host's waiting reaches it a little late.)
		RunT = HasAuthority() ? T : FMath::Max(RunT, T);
		State = RunPlan->At(RunT);
	}
	Place(Dt);
	if (HasAuthority()) HostSteps();
	PlaySounds();
}

void ADIScrapSkip::Place(float Dt)
{
	const DeadIronScrap::Tuning& T = Tune();
	const DeadIronScrap::LorryShape& L = T.Lorry;
	const bool bShow = State.bLorry;
	for (UStaticMeshComponent* C : {Lorry.Get(), Arms.Get()})
		if (C) C->SetVisibility(bShow);
	for (UStaticMeshComponent* C : Legs) C->SetVisibility(bShow);
	for (UStaticMeshComponent* C : Wheels) C->SetVisibility(bShow);
	for (UStaticMeshComponent* C : Barrels) C->SetVisibility(bShow);
	for (UStaticMeshComponent* C : Rods) C->SetVisibility(bShow);
	if (Lorry) Lorry->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	const bool bAway = State.Skip == DeadIronScrap::ESkipAt::Away;
	Body->SetVisibility(!bAway, false);
	Body->SetCollisionEnabled(bAway ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	Chains->SetVisibility(State.bChains && !bAway);
	FTransform LW;
	if (!bShow)
	{
		for (USpotLightComponent* Lp : Lamps) Lp->SetVisibility(false);
		if (EngineIdle && EngineIdle->IsPlaying()) EngineIdle->Stop();
		if (EngineWork && EngineWork->IsPlaying()) EngineWork->Stop();
		if (!bAway && !GetActorTransform().Equals(HomeAt, 0.1)) SetActorTransform(HomeAt, false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	LW = LorryOnGround(State.Lorry);
	const FQuat Q = LW.GetRotation();
	const FQuat B = Base();
	Lorry->SetWorldTransform(FTransform(Q * B, LW.GetLocation()));
	// The arms about their pivot: pointing back at theta 0, up and over at more.
	const double Th = FMath::DegreesToRadians(State.Theta);
	const FVector D(-FMath::Cos(Th), 0.0, FMath::Sin(Th));         // along the arm (the lorry's frame)
	const FVector N(FMath::Sin(Th), 0.0, FMath::Cos(Th));          // the arm's up
	const FVector Pivot(L.PivotX, ArmTowerY, L.PivotZ);
	Arms->SetWorldTransform(FTransform(Q * Axes(FVector(0, -1, 0), -D), LW.TransformPosition(Pivot)));
	// The rams: barrel from the chassis pin, rod from the arm's pin, each aimed at the other.
	for (int32 i = 0; i < 2; ++i)
	{
		const double Side = i == 0 ? -RamY : RamY;
		const FVector A(L.RamAnchorX, Side, L.RamAnchorZ);
		const FVector P = FVector(L.PivotX, Side, L.PivotZ) + D * L.RamOnArm - N * RamLugDown;
		const FVector Aw = LW.TransformPosition(A), Pw = LW.TransformPosition(P);
		const FVector Dir = (Pw - Aw).GetSafeNormal();
		Barrels[i]->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Dir).ToQuat(), Aw));
		Rods[i]->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(-Dir).ToQuat(), Pw));
	}
	// The legs: down out of their housings.
	for (int32 i = 0; i < 2; ++i)
	{
		const double Side = i == 0 ? -LegY : LegY;
		const double Z = L.LegDrop * (1.0 - State.Legs);
		Legs[i]->SetWorldTransform(FTransform(Q * B, LW.TransformPosition(FVector(L.LegX, Side, Z))));
	}
	// The wheels: turned by the way it has come, the front ones steered.
	const double Spin = State.Travelled / FMath::Max(1.0, L.WheelR);
	const FQuat QSpin(FVector(0, 1, 0), Spin);
	const FQuat QSteer(FVector(0, 0, 1), FMath::DegreesToRadians(State.Steer));
	const double HalfT = L.Track * 0.5;
	struct FW
	{
		double X, Y;
		bool bRight, bFront;
	};
	const FW Ws[6] = {{L.FrontAxle, -HalfT, false, true}, {L.FrontAxle, HalfT, true, true}, {0, -HalfT - TwinOff, false, false},
	                  {0, -HalfT + TwinOff, true, false}, {0, HalfT - TwinOff, false, false}, {0, HalfT + TwinOff, true, false}};
	for (int32 i = 0; i < 6; ++i)
	{
		// (Each outer face out: the right-hand ones' +x to its right; the inner twins face each other.)
		const FQuat WB = Ws[i].bRight ? Axes(FVector(0, 1, 0), FVector(1, 0, 0)) : Axes(FVector(0, -1, 0), FVector(1, 0, 0));
		const FQuat Local = (Ws[i].bFront ? QSteer : FQuat::Identity) * QSpin * WB;
		Wheels[i]->SetWorldTransform(FTransform(Q * Local, LW.TransformPosition(FVector(Ws[i].X, Ws[i].Y, L.WheelR))));
	}
	// Its headlamps after dark while it drives.
	const ADIWeather* Wx = ADIWeather::Get(this);
	const double Hour = Wx ? Wx->ClockHour() : 12.0;
	const bool bDark = Hour < 7.5 || Hour > 16.5;
	for (int32 i = 0; i < Lamps.Num(); ++i)
	{
		const FVector At = LW.TransformPosition(FVector(LampAt.X, i == 0 ? -LampAt.Y : LampAt.Y, LampAt.Z));
		Lamps[i]->SetWorldLocationAndRotation(At, (Q * FRotator(-4.0, 0.0, 0.0).Quaternion()));
		Lamps[i]->SetVisibility(bDark);
	}
	// The skip: home on the ground, hung on the chains, or on the bed.
	if (State.Skip == DeadIronScrap::ESkipAt::Hung) SetActorTransform(SkipOnLorry(LW, State.Theta, false), false, nullptr, ETeleportType::TeleportPhysics);
	else if (State.Skip == DeadIronScrap::ESkipAt::Bed) SetActorTransform(SkipOnLorry(LW, State.Theta, true), false, nullptr, ETeleportType::TeleportPhysics);
	else if (!GetActorTransform().Equals(HomeAt, 0.1)) SetActorTransform(HomeAt, false, nullptr, ETeleportType::TeleportPhysics);
	// Its engine.
	const FVector EAt = LW.TransformPosition(EngineAt);
	for (UAudioComponent* A : {EngineIdle.Get(), EngineWork.Get()})
	{
		if (!A || !A->GetSound()) continue;
		A->SetWorldLocation(EAt);
		if (!A->IsPlaying()) A->Play(FMath::FRand() * 2.0f);
	}
	const float Load = float(FMath::Clamp(State.Load, 0.0, 1.0));
	if (EngineIdle) EngineIdle->SetVolumeMultiplier(FMath::Lerp(0.9f, 0.25f, Load));
	if (EngineWork)
	{
		EngineWork->SetVolumeMultiplier(FMath::Lerp(0.05f, 0.95f, Load));
		EngineWork->SetPitchMultiplier(FMath::Lerp(0.85f, 1.1f, Load));
	}
	(void)Dt;
}

// ---- what is in it ----------------------------------------------------------------------------------------

bool ADIScrapSkip::Locked(const ADILoosePart* L) const { return L && L->StowedOn() == this; }

bool ADIScrapSkip::InSkip(const ADILoosePart* L) const
{
	if (!L || L->IsActorBeingDestroyed()) return false;
	if (Locked(L)) return true;
	if (L->Holder() || L->Hook() || L->StowedOn()) return false;
	if (State.Skip == DeadIronScrap::ESkipAt::Away) return false;
	const FVector C = GetActorTransform().InverseTransformPosition(L->GetComponentsBoundingBox().GetCenter());
	return DeadIronScrap::Inside(Tune(), C.X, C.Y, C.Z);
}

void ADIScrapSkip::Contents(TArray<ADILoosePart*>& Out) const
{
	Out.Reset();
	const UWorld* W = GetWorld();
	if (!W) return;
	const FVector Mid = GetActorLocation();
	for (TActorIterator<ADILoosePart> It(W); It; ++It)
	{
		ADILoosePart* L = *It;
		if (!IsValid(L) || FVector::DistSquared(L->GetActorLocation(), Mid) > FMath::Square(600.0)) continue;
		if (InSkip(L)) Out.Add(L);
	}
}

double ADIScrapSkip::ContentsKg() const
{
	TArray<ADILoosePart*> In;
	Contents(In);
	double Kg = 0.0;
	for (const ADILoosePart* L : In) Kg += L->Mass();
	return Kg;
}

int32 ADIScrapSkip::PenceFor(const ADILoosePart* L) { return L ? DeadIronScrap::Pence(L->Mass(), PerKg()) : 0; }

int32 ADIScrapSkip::ContentsPence() const
{
	TArray<ADILoosePart*> In;
	Contents(In);
	double Kg = 0.0;
	for (const ADILoosePart* L : In) Kg += L->Mass();
	// (By the whole load's weight, as the weighbridge does.)
	return DeadIronScrap::Pence(Kg, PerKg());
}

FString ADIScrapSkip::ListWords(int32 Most) const
{
	TArray<ADILoosePart*> In;
	Contents(In);
	In.Sort([](const ADILoosePart& A, const ADILoosePart& B) { return A.Mass() > B.Mass(); });
	FString List;
	double Kg = 0.0;
	for (int32 i = 0; i < In.Num(); ++i)
	{
		Kg += In[i]->Mass();
		if (i < Most) List += FString::Printf(TEXT("%s%s %.0f kg"), i ? TEXT(", ") : TEXT(""), *In[i]->Label(), In[i]->Mass());
	}
	if (In.Num() > Most) List += FString::Printf(TEXT(" and %d more"), In.Num() - Most);
	if (In.Num() == 0) return TEXT("The skip is empty");
	return FString::Printf(TEXT("In the skip: %s. %.0f kg in all, %s at Mr Hughes's %s a kilo"), *List, Kg,
		*S(DeadIronScrap::Money(DeadIronScrap::Pence(Kg, PerKg()))), *S(DeadIronScrap::Money(int(FMath::RoundToInt(PerKg() * 100.0)))));
}

FString ADIScrapSkip::StatusWords() const
{
	using DeadIronScrap::EPhase;
	if (CallAt <= 0.0)
	{
		TArray<ADILoosePart*> In;
		Contents(In);
		if (In.Num() == 0) return TEXT("The scrap skip: empty. Right click a loose part anywhere and choose Scrap to put it in here");
		return FString::Printf(TEXT("The scrap skip: %d part%s, %.0f of %.0f kg, %s of scrap"), In.Num(), In.Num() == 1 ? TEXT("") : TEXT("s"), ContentsKg(),
			Tune().Skip.MostKg, *S(DeadIronScrap::Money(ContentsPence())));
	}
	const DeadIronScrap::Run& R = *RunPlan;
	switch (State.Phase)
	{
	case EPhase::Waiting:
	case EPhase::Coming:
		return State.bReturning ? TEXT("Mr Hughes's lorry is bringing the skip back") : TEXT("Mr Hughes's lorry is on its way for the skip");
	case EPhase::Reversing:
	case EPhase::LegsDown:
		return State.bReturning ? TEXT("Mr Hughes's lorry is backing in with the skip") : TEXT("Mr Hughes's lorry is backing up to the skip");
	case EPhase::Swing:
	case EPhase::Hook:
	case EPhase::Lift:
	case EPhase::LegsUp:
		return State.bReturning ? TEXT("Mr Hughes's lorry is setting the skip down") : TEXT("Mr Hughes's lorry is lifting the skip");
	case EPhase::Leaving:
		return State.bReturning ? TEXT("The skip is back, empty") : TEXT("The skip is on its way to Mr Hughes's yard");
	case EPhase::Gone:
		return FString::Printf(TEXT("The skip is at Mr Hughes's yard: back empty in about %d minute%s"),
			FMath::Max(1, FMath::CeilToInt((R.GoneAt() + Tune().Away - RunT) / 60.0)), (R.GoneAt() + Tune().Away - RunT) > 60.0 ? TEXT("s") : TEXT(""));
	default:
		return TEXT("The scrap skip");
	}
}

bool ADIScrapSkip::LookedAt(const FVector& Eye, const FVector& Dir, float MaxCm, float& OutCm) const
{
	const UWorld* W = GetWorld();
	if (!W || !Body->IsVisible()) return false;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIScrapLook), true);
	if (const UWorld* Wd = GetWorld())
		if (const APlayerController* PC = Wd->GetFirstPlayerController())
			if (PC->GetPawn()) Q.AddIgnoredActor(PC->GetPawn());
	FHitResult Hit;
	if (!W->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * MaxCm, ECC_Visibility, Q)) return false;
	if (Hit.GetActor() != this || Hit.GetComponent() != Body) return false;
	OutCm = float(Hit.Distance);
	return true;
}

// ---- host ------------------------------------------------------------------------------------------------

bool ADIScrapSkip::FindLanding(const ADILoosePart* L, FTransform& OutAt, double& OutTopZ) const
{
	const UWorld* W = GetWorld();
	if (!W || !L) return false;
	const DeadIronScrap::Tuning& T = Tune();
	FVector Mid, Size;
	L->MeshBox(Mid, Size);
	const FVector Scale = L->GetActorScale3D();
	Size *= Scale.GetAbs();
	// Lying flat, its longest side along the skip: its own box turned so (the skip's frame: x across, y along).
	const bool bTurn = Size.X > Size.Y;
	const double Along = bTurn ? Size.X : Size.Y, Across = bTurn ? Size.Y : Size.X;
	double TopHY, TopHX;
	DeadIronScrap::InnerHalf(T, T.Skip.Height, TopHY, TopHX);
	if (Across * 0.5 > TopHX - 2.0 || Along * 0.5 > TopHY - 2.0) return false;   // (too big to go in at all)
	const FTransform Home = GetActorTransform();
	const FQuat Turn = Home.GetRotation() * FQuat(FVector::UpVector, bTurn ? HALF_PI : 0.0);
	const FVector Half(Size.X * 0.5, Size.Y * 0.5, Size.Z * 0.5);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIScrapLand), false, L);
	for (TActorIterator<APawn> It(W); It; ++It) Q.AddIgnoredActor(*It);
	const double MaxX = FMath::Max(0.0, TopHX - Across * 0.5 - 4.0), MaxY = FMath::Max(0.0, TopHY - Along * 0.5 - 4.0);
	double BestTop = 1e9;
	FVector BestAt = FVector::ZeroVector;
	const double Xs[] = {0.0, -0.55, 0.55};
	const double Ys[] = {0.0, -0.4, 0.4, -0.8, 0.8};
	for (double Fy : Ys)
		for (double Fx : Xs)
		{
			const FVector LocalTop(Fx * MaxX, Fy * MaxY, T.Skip.Height + T.Skip.Heap + Size.Z * 0.5 + 25.0);
			const FVector From = Home.TransformPosition(LocalTop);
			const FVector To = Home.TransformPosition(FVector(LocalTop.X, LocalTop.Y, T.Skip.Floor - 10.0 + Size.Z * 0.5));
			FHitResult Hit;
			FVector Land = To;
			if (W->SweepSingleByChannel(Hit, From, To, Turn, ECC_Visibility, FCollisionShape::MakeBox(Half), Q))
			{
				if (Hit.bStartPenetrating) continue;
				Land = Hit.Location;
			}
			// Its top over the skip's bottom where it lands (the box's middle is its mesh box's middle).
			const double Top = Home.InverseTransformPosition(Land).Z + Size.Z * 0.5;
			if (Top < BestTop - 1.0)
			{
				BestTop = Top;
				BestAt = Land;
			}
		}
	if (BestTop > 1e8) return false;
	OutTopZ = BestTop;
	// Its bottom's middle (as HostPutDown lays it), a little up so it drops in.
	OutAt = FTransform(Turn, BestAt - FVector(0, 0, Size.Z * 0.5) + FVector(0, 0, 12.0));
	return true;
}

bool ADIScrapSkip::HostScrap(ADILoosePart* L, APawn* By, FString& Say)
{
	if (!HasAuthority() || !IsValid(L)) return false;
	const DeadIronScrap::Tuning& T = Tune();
	if (Busy())
	{
		Say = S(DeadIronScrap::RoomWords(T, DeadIronScrap::ERoom::Away));
		return false;
	}
	if (InSkip(L))
	{
		Say = FString::Printf(TEXT("The %s is in the skip already"), *L->Label());
		return false;
	}
	if (L->Hook())
	{
		Say = FString::Printf(TEXT("The %s is on a hook: let it down first"), *L->Label());
		return false;
	}
	FTransform At;
	double Top = -1.0;
	if (!FindLanding(L, At, Top))
	{
		FVector Mid, Size;
		L->MeshBox(Mid, Size);
		double HY, HX;
		DeadIronScrap::InnerHalf(T, T.Skip.Height, HY, HX);
		Say = FMath::Min(Size.X, Size.Y) * 0.5 > HX - 2.0 || FMath::Max(Size.X, Size.Y) * 0.5 > HY - 2.0
			? FString::Printf(TEXT("The %s is too big for the skip"), *L->Label())
			: S(DeadIronScrap::RoomWords(T, DeadIronScrap::ERoom::NoSpace));
		return false;
	}
	const DeadIronScrap::ERoom R = DeadIronScrap::Room(T, ContentsKg(), L->Mass(), Top, false);
	if (R != DeadIronScrap::ERoom::Fits)
	{
		Say = S(DeadIronScrap::RoomWords(T, R));
		return false;
	}
	// Out of whoever's hands it is in, and in it goes: dropped in from just over where it lands, to settle on what's there.
	if (APawn* H = L->Holder())
		if (UDIWorkshopHands* WH = H->FindComponentByClass<UDIWorkshopHands>())
			if (WH->Carrying() == L) WH->HostHandOver();
	L->HostPutDown(At);
	MulticastClang(At.GetLocation(), L->Mass() > 40.f);
	const int32 P = PenceFor(L);
	Say = FString::Printf(TEXT("The %s is in the skip: %s of scrap (%s in it now)"), *L->Label(), *S(DeadIronScrap::Money(P)),
		*S(DeadIronScrap::Money(DeadIronScrap::Pence(ContentsKg() + L->Mass() * (InSkip(L) ? 0.0 : 1.0), PerKg()))));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] scrap: %s (%.0f kg) into the skip by %s, %d p, top %.0f cm"), *L->Label(), L->Mass(), By ? *By->GetName() : TEXT("?"), P, Top);
	return true;
}

bool ADIScrapSkip::HostTakeOut(ADILoosePart* L, APawn* By, FString& Say)
{
	if (!HasAuthority() || !IsValid(L) || !InSkip(L)) return false;
	if (Locked(L))
	{
		Say = FString::Printf(TEXT("The %s is going to Mr Hughes's yard"), *L->Label());
		return false;
	}
	const DeadIronScrap::Tuning& T = Tune();
	FVector Mid, Size;
	L->MeshBox(Mid, Size);
	// Beside it, on whichever side they stand.
	const FTransform Home = GetActorTransform();
	const double Side = By && Home.InverseTransformPosition(By->GetActorLocation()).X < 0.0 ? -1.0 : 1.0;
	FVector At = Home.TransformPosition(FVector(Side * (T.Skip.Width * 0.5 + T.Skip.Out + FMath::Min(Size.X, Size.Y) * 0.5), 0.0, 0.0));
	At.Z = GroundZ(At, At.Z);
	L->HostPutDown(FTransform(Home.GetRotation(), At));
	Say = FString::Printf(TEXT("The %s is out of the skip"), *L->Label());
	return true;
}

bool ADIScrapSkip::HostCall(APawn* By, FString& Say)
{
	if (!HasAuthority()) return false;
	if (Busy())
	{
		Say = StatusWords();
		return false;
	}
	TArray<ADILoosePart*> In;
	Contents(In);
	if (In.Num() == 0)
	{
		Say = TEXT("The skip is empty: nothing for Mr Hughes to collect");
		return false;
	}
	CallAt = ServerNow();
	Paused = 0.f;
	RunT = 0.0;
	bHooked = bPaid = bGone = false;
	RunPence = 0;
	RunParts = 0;
	RunKg = 0.0;
	CalledBy = By ? By->GetName() : FString();
	ForceNetUpdate();
	Say = FString::Printf(TEXT("Mr Hughes says his lorry is on its way for the skip (%d part%s, %s)"), In.Num(), In.Num() == 1 ? TEXT("") : TEXT("s"),
		*S(DeadIronScrap::Money(ContentsPence())));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] scrap: collection called by %s: %d part(s), %.0f kg"), *CalledBy, In.Num(), ContentsKg());
	return true;
}

bool ADIScrapSkip::HostBlocked(const FTransform& L, double Speed) const
{
	const UWorld* W = GetWorld();
	if (!W || FMath::Abs(Speed) < 1.0) return false;
	const DeadIronScrap::LorryShape& Ls = Tune().Lorry;
	// A box just ahead of the way it moves: its front's, or its back's when reversing.
	const double Ahead = Speed > 0.0 ? Ls.Front + 160.0 : Ls.Rear - 160.0;
	const FVector C = L.TransformPosition(FVector(Ahead, 0.0, 120.0));
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_Pawn);
	Obj.AddObjectTypesToQuery(ECC_PhysicsBody);
	Obj.AddObjectTypesToQuery(ECC_Vehicle);
	Obj.AddObjectTypesToQuery(DITruckPhysics::TruckChannel);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIScrapAhead), false, this);
	TArray<FOverlapResult> Hits;
	if (!W->OverlapMultiByObjectType(Hits, C, L.GetRotation(), Obj, FCollisionShape::MakeBox(FVector(150.0, Ls.Width * 0.5 + 40.0, 110.0)), Q)) return false;
	for (const FOverlapResult& H : Hits)
	{
		const AActor* A = H.GetActor();
		if (!A || A == this) continue;
		// (Its own load riding with it, and a small part lying in the way, don't stop it.)
		if (const ADILoosePart* P = Cast<ADILoosePart>(A))
			if (Locked(P) || InSkip(P) || P->Mass() < 60.f) continue;
		return true;
	}
	return false;
}

void ADIScrapSkip::HostSteps()
{
	if (CallAt <= 0.0) return;
	const DeadIronScrap::Run& R = *RunPlan;
	using DeadIronScrap::EPhase;
	// Something in its way while it drives: it waits (the run's clock held) until it's clear.
	if (State.bLorry && (State.Phase == EPhase::Coming || State.Phase == EPhase::Reversing || State.Phase == EPhase::Leaving))
	{
		FTransform LW;
		if (LorryWorld(LW) && HostBlocked(LW, State.Speed))
		{
			const UWorld* W = GetWorld();
			Paused += W ? W->GetDeltaSeconds() : 0.f;
			if (FMath::Fmod(double(Paused), 20.0) < (W ? W->GetDeltaSeconds() : 0.f) + 1e-3)
				MulticastSay(TEXT("Mr Hughes's driver is waiting: something is in the lorry's way"), LW.GetLocation(), 4000.f);
		}
	}
	if (!bHooked && RunT >= R.HookedAt())
	{
		bHooked = true;
		HostFreeze();
	}
	if (!bPaid && RunT >= R.PaidAt())
	{
		bPaid = true;
		HostPay();
	}
	if (!bGone && RunT >= R.GoneAt())
	{
		bGone = true;
		HostClear();
	}
	if (RunT >= R.DoneAt())
	{
		CallAt = 0.0;
		Paused = 0.f;
		ForceNetUpdate();
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] scrap: the skip is back, empty"));
	}
}

void ADIScrapSkip::HostFreeze()
{
	TArray<ADILoosePart*> In;
	Contents(In);
	RunKg = 0.0;
	for (ADILoosePart* L : In)
	{
		RunKg += L->Mass();
		// Still, riding on the skip (stowed on it, attached to it) from here to Mr Hughes's yard.
		L->HostStow(this, L->GetActorTransform());
	}
	RunParts = In.Num();
	RunPence = DeadIronScrap::Pence(RunKg, PerKg());
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] scrap: hooked on: %d part(s), %.0f kg, %d p"), RunParts, RunKg, RunPence);
}

void ADIScrapSkip::HostPay()
{
	// (The purse holds whole pounds: the odd pence he keeps on his slate for next time.)
	const int32 Due = RunPence + OwedPence;
	const int32 Pounds = DeadIronScrap::PoundsPaid(Due);
	OwedPence = Due - Pounds * 100;
	if (Pounds > 0)
		if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(this)) Con->HostRefund(TEXT("Scrap: Mr Hughes's skip"), Pounds);
	PaidPounds += Pounds;
	const FString Slate = OwedPence > 0 ? FString::Printf(TEXT(", %s on his slate for next time"), *S(DeadIronScrap::Money(OwedPence))) : FString();
	const FString Words = FString::Printf(TEXT("Mr Hughes pays for the skip: %d part%s, %.0f kg of scrap at %s a kilo, %s (£%d in the purse%s)"),
		RunParts, RunParts == 1 ? TEXT("") : TEXT("s"), RunKg, *S(DeadIronScrap::Money(int(FMath::RoundToInt(PerKg() * 100.0)))),
		*S(DeadIronScrap::Money(RunPence)), Pounds, *Slate);
	MulticastSay(Words, GetActorLocation(), 0.f);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] scrap: paid %d p (%d pounds) for %d part(s)"), RunPence, Pounds, RunParts);
}

void ADIScrapSkip::HostClear()
{
	int32 N = 0;
	for (TActorIterator<ADILoosePart> It(GetWorld()); It; ++It)
		if (Locked(*It))
		{
			It->Destroy();
			++N;
		}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] scrap: %d part(s) gone to Mr Hughes's yard"), N);
}

void ADIScrapSkip::PlaySounds()
{
	using DeadIronScrap::EPhase;
	using DeadIronScrap::ESkipAt;
	FTransform LW;
	const bool bLorry = LorryWorld(LW);
	if (State.Phase != LastPhase && bLorry)
	{
		if (State.Phase == EPhase::LegsDown || State.Phase == EPhase::LegsUp)
			DISoundBank::Play(this, TEXT("jack_lower"), LW.TransformPosition(FVector(Tune().Lorry.LegX, 0.0, 40.0)));
	}
	if (State.bChains != bLastChains && bLorry)
		DISoundBank::Play(this, TEXT("hook"), GetActorLocation() + FVector(0, 0, 120.0));
	if (State.Skip != LastSkip && (State.Skip == ESkipAt::Bed || (State.Skip == ESkipAt::Ground && LastSkip == ESkipAt::Hung)))
	{
		DISoundBank::Play(this, TEXT("heavy_clunk"), GetActorLocation());
		DISoundBank::Play(this, TEXT("crunch"), GetActorLocation(), 0.7f);
	}
	LastPhase = State.Phase;
	LastSkip = State.Skip;
	bLastChains = State.bChains;
}

void ADIScrapSkip::MulticastClang_Implementation(FVector_NetQuantize At, bool bHeavy)
{
	DISoundBank::Play(this, bHeavy ? TEXT("heavy_clunk") : TEXT("drop"), FVector(At));
	if (bHeavy) DISoundBank::Play(this, TEXT("crunch"), FVector(At), 0.6f);
}

void ADIScrapSkip::MulticastSay_Implementation(const FString& Words, FVector_NetQuantize At, float Within)
{
	const UWorld* W = GetWorld();
	if (!W) return;
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController() || !PC->GetPawn()) continue;
		if (Within > 0.f && FVector::Dist(PC->GetPawn()->GetActorLocation(), FVector(At)) > Within) continue;
		if (UDIKitComponent* K = UDIKitComponent::Of(PC->GetPawn())) K->Say(Words, 7.f);
	}
}

void ADIScrapSkip::HostSkipAhead(double Seconds)
{
	if (!HasAuthority() || CallAt <= 0.0 || Seconds <= 0.0) return;
	CallAt -= Seconds;
	ForceNetUpdate();
}
