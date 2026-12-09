#include "Lights/DIWorkPower.h"

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DICharacter.h"
#include "Game/DISoundReach.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Kit/DIFluidCan.h"
#include "Kit/DIFluidDraw.h"
#include "ProceduralMeshComponent.h"
#include "Sim/Kit/Fluids.h"
#include "Sim/Workshop/Threads.h"
#include "Lights/DIWorkLight.h"
#include "Lights/DIWorkLightHands.h"
#include "Lights/DIWorkLightSubsystem.h"
#include "Lights/Power.h"
#include "Map/DIMaps.h"
#include "Sim/Map/YardRig.h"
#include "Lights/WorkLights.h"
#include "GameFramework/Pawn.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Vehicle/SimJson.h"
#include "VehicleUpgrades/DIFitGenerator.h"
#include "Washer/DIPressureWasher.h"
#include "Bench/DIAirCompressor.h"
#include "Weld/DIWelder.h"
#include "Gear/DIGearSubsystem.h"
#include "Sim/Weld/Plate.h"

namespace DIWorkPowerDetail
{
// Who hears what a generator says (it ran dry, it tripped): everyone this near it (cm).
constexpr float TellNear = 1200.f;
// Its engine: Dead Iron's own engine loop, pitched up to a small one's (heard as far as a machine: Game/DISoundReach),
// where its own sounds (Data/Sounds/Workshop/gen_*.wav, Tools/lights/make_generator_sounds.py) aren't imported yet.
constexpr float EnginePitch = 1.75f;
constexpr float EngineVolume = 0.55f;
// How near the look must pass a control on its model to be on it (cm).
constexpr float PartNear = 6.f;
// How it shakes on its feet running (cm and degrees; the field generator, on its wheels, a little less), harder
// while the starter turns it over and when a load comes on.
constexpr float ShakeCm = 0.12f;
constexpr float ShakeDeg = 0.35f;

// A point on a generator's model (metres: x its right, y up, z out of its front) in the actor's frame (cm: x, y
// out of its front, z up), turned with the actor (its scale left out: a mirrored import is put right by its
// scale, so the model's frame is the actor's turned one).
FVector ModelToWorld(const AActor* Gen, const DeadIronLights::GenPoint& P)
{
	const FVector Local(P.X * 100.0, P.Z * 100.0, P.Y * 100.0);
	return Gen->GetActorLocation() + Gen->GetActorQuat().RotateVector(Local);
}

// A generator's own sound (/Game/Workshop/Sounds, Tools/ue_build_workshop.py), or null before it is imported.
USoundBase* GenSound(const FString& Name)
{
	return UDIEngineAudio::SoundOf(TEXT("Workshop"), Name);
}

const DeadIronLights::Placed& PlacedSpots()
{
	static DeadIronLights::Placed P;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Lights/placed.json"));
		DeadIronSim::Json J;
		std::string Err;
		if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) || !DeadIronLights::ReadPlaced(J, P, &Err))
			{ UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] work lights: can't read %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str())); }
	}
	return P;
}

UAudioComponent* Voice(AActor* On, const FString& Sound, float Pitch, float Volume, const TCHAR* Folder = TEXT("Fix"))
{
	USoundBase* S = UDIEngineAudio::SoundOf(Folder, Sound);
	if (!S || !On || !On->GetRootComponent()) return nullptr;
	UAudioComponent* A = NewObject<UAudioComponent>(On);
	A->SetupAttachment(On->GetRootComponent());
	A->bAutoActivate = false;
	DISoundReach::Apply(A, DeadIronSim::EReach::Machine);
	A->SetSound(S);
	A->SetPitchMultiplier(Pitch);
	A->SetVolumeMultiplier(Volume);
	A->RegisterComponent();
	return A;
}

// Everything with a 3-pin lead (the person, 2026-11-30: the welder "can be plugged into the mains at the yard
// and also into the bigger generator in the field"; 2026-12-01: the pressure washer "needs to be plugged in with
// a 3 pin for power"): the work lights, the welders (Weld/ADIWelder) and the pressure washers (Washer/).
struct FPlugged
{
	ADIWorkLight* Light = nullptr;
	ADIWelder* Welder = nullptr;
	ADIPressureWasher* Washer = nullptr;
	ADIAirCompressor* Compressor = nullptr;   // (3 Dec 2026: "needs to be plugged in")
// (The same call on whichever it is.)
#define DI_PLUGGED(Call) (Light ? Light->Call : Welder ? Welder->Call : Washer ? Washer->Call : Compressor->Call)
	AActor* Actor() const
	{
		return Light ? static_cast<AActor*>(Light) : Welder ? static_cast<AActor*>(Welder) : Washer ? static_cast<AActor*>(Washer) : static_cast<AActor*>(Compressor);
	}
	FVector LeadOut() const { return DI_PLUGGED(LeadOut()); }
	uint8 PlugAt() const { return DI_PLUGGED(PlugAt()); }
	int32 PlugSocket() const { return DI_PLUGGED(PlugSocket()); }
	AActor* PlugGenerator() const { return DI_PLUGGED(PlugGenerator()); }
	int32 PlugOutlet() const { return DI_PLUGGED(PlugOutlet()); }
	APawn* PlugHolder() const { return DI_PLUGGED(PlugHolder()); }
	FString Label() const { return DI_PLUGGED(Label()); }
	// What it draws now (W) and whether it is "on" (a light switched on; a welder or a washer always, its draw
	// idle or working).
	double Watts() const
	{
		if (Welder) return Welder->DrawW();
		if (Washer) return Washer->DrawW();
		if (Compressor) return Compressor->DrawW();
		const DeadIronLights::Kind* K = Light->Info();
		return K ? K->Watts : 0.0;
	}
	bool IsOn() const { return Light ? Light->IsOn() : true; }
	void HostCoil() const { DI_PLUGGED(HostCoil()); }
	void HostFeed(AActor* Gen, bool bPowered) const { DI_PLUGGED(HostFeed(Gen, bPowered)); }
#undef DI_PLUGGED
	void Tell(const FString& Say) const
	{
		APawn* By = Light ? Light->Pusher() : Welder ? Welder->TorchHolder() : Washer ? Washer->GunHolder() : Compressor->PlugHolder();
		if (By)
			if (UDIKitComponent* K = UDIKitComponent::Of(By)) K->ClientSay(Say);
	}
};

TArray<FPlugged> AllPlugged(UWorld* W)
{
	TArray<FPlugged> Out;
	if (!W) return Out;
	for (TActorIterator<ADIWorkLight> It(W); It; ++It) Out.Add(FPlugged{*It, nullptr, nullptr, nullptr});
	for (TActorIterator<ADIWelder> It(W); It; ++It)
		if (It->IsInUse()) Out.Add(FPlugged{nullptr, *It, nullptr, nullptr});
	for (TActorIterator<ADIPressureWasher> It(W); It; ++It)
		if (It->IsInUse()) Out.Add(FPlugged{nullptr, nullptr, *It, nullptr});
	for (TActorIterator<ADIAirCompressor> It(W); It; ++It)
		if (It->IsInUse()) Out.Add(FPlugged{nullptr, nullptr, nullptr, *It});
	return Out;
}
} // namespace DIWorkPowerDetail
using namespace DIWorkPowerDetail;

ADIWorkPower::ADIWorkPower()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIWorkPower::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIWorkPower, Gens);
}

ADIWorkPower* ADIWorkPower::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIWorkPower> It(W); It; ++It) return *It;
	return nullptr;
}

const DeadIronLights::Power& ADIWorkPower::Rules()
{
	static DeadIronLights::Power P;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Lights/lights.json"));
		DeadIronSim::Json J;
		std::string Err;
		if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) || !DeadIronLights::ReadPower(J, P, &Err))
			{ UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] work lights: no power rules in %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str())); }
	}
	return P;
}

bool ADIWorkPower::IsGenerator(const AActor* A)
{
	return IsValid(A) && !A->IsHidden() && KindOf(A) >= 0;
}

int32 ADIWorkPower::KindOf(const AActor* A)
{
	if (!A) return -1;
	// (A trailer fit-out's generator is a field generator: a workshop trailer carries the welder.)
	if (A->ActorHasTag(FitTag())) return FMath::Max(0, Rules().KindById("field"));
	// Each kind's prop, by the shed builder's Prop:<prop> tag or a level actor's DIGearKind_<prop>.
	static TArray<TPair<FName, FName>> Tags;
	if (Tags.Num() == 0)
		for (const DeadIronLights::GenKind& K : Rules().Kinds)
		{
			const FString Prop = UTF8_TO_TCHAR(K.Prop.c_str());
			Tags.Add(TPair<FName, FName>(FName(*FString::Printf(TEXT("Prop:%s"), *Prop)), FName(*FString::Printf(TEXT("DIGearKind_%s"), *Prop))));
		}
	for (int32 I = 0; I < Tags.Num(); ++I)
		if (!Rules().Kinds[size_t(I)].Prop.empty() && (A->ActorHasTag(Tags[I].Key) || A->ActorHasTag(Tags[I].Value))) return I;
	return -1;
}

FString ADIWorkPower::NameOf(const AActor* Gen)
{
	return UTF8_TO_TCHAR(Rules().Kind(KindOf(Gen)).Name.c_str());
}

FName ADIWorkPower::KeyOf(const AActor* Gen)
{
	// (A trailer fit-out's generator is made at run time: its name isn't the same on every machine, its Key is.)
	if (const ADIFitGenerator* F = Cast<ADIFitGenerator>(Gen); F && !F->Key.IsNone()) return F->Key;
	return Gen ? Gen->GetFName() : NAME_None;
}

TArray<AActor*> ADIWorkPower::Generators() const
{
	TArray<AActor*> Out;
	UWorld* W = GetWorld();
	if (!W) return Out;
	// (The level's props are looked through now and then, not every frame: a big map has thousands.)
	const double Now = W->GetTimeSeconds();
	if (Now - FoundAt > FindEvery || FoundAt < 0.0)
	{
		FoundAt = Now;
		Found.Reset();
		for (TActorIterator<AActor> It(W); It; ++It)
			if (KindOf(*It) >= 0) Found.Add(*It);
	}
	for (const TWeakObjectPtr<AActor>& A : Found)
		if (IsGenerator(A.Get())) Out.Add(A.Get());
	return Out;
}

const FDIGenerator* ADIWorkPower::StateOf(const AActor* Gen) const
{
	if (!Gen) return nullptr;
	const FName Id = KeyOf(Gen);
	return Gens.FindByPredicate([Id](const FDIGenerator& G) { return G.Id == Id; });
}

FDIGenerator& ADIWorkPower::HostGen(const AActor* Gen)
{
	const FName Id = KeyOf(Gen);
	if (FDIGenerator* G = Gens.FindByPredicate([Id](const FDIGenerator& X) { return X.Id == Id; })) return *G;
	// A new one is delivered as a real one is: dry, its tank and its sump empty, switched off (the person,
	// 2026-12-03: "they need oil and petrol"). A trailer fit-out's has its oil in (part of the fit-out) and no petrol.
	FDIGenerator& G = Gens.AddDefaulted_GetRef();
	G.Id = Id;
	G.FuelL = 0.f;
	G.OilL = Cast<ADIFitGenerator>(Gen) ? float(Rules().Kind(KindOf(Gen)).OilL) : 0.f;
	return G;
}

ADIWorkPower::~ADIWorkPower() { delete ShedNow; }

bool ADIWorkPower::CarryToYard(const UObject* WorldContext, double& X, double& Y, double& Z, double& Yaw)
{
	const FDIMapInfo* Map = FDIMaps::ForWorld(WorldContext);
	const FDIMapInfo* Estate = FDIMaps::Find(FDIMaps::EstateId);
	if (!Map || !Estate || Map->Dir == Estate->Dir) return false;
	// (Each map's frames read once.)
	static FString ReadFor;
	static bool bOk = false;
	static DeadIronSim::FYardFrame From, To;
	if (ReadFor != Map->Dir)
	{
		ReadFor = Map->Dir;
		std::string Err;
		bOk = From.Read(TCHAR_TO_UTF8(*(Estate->Dir / TEXT("features.json"))), &Err) && To.Read(TCHAR_TO_UTF8(*(Map->Dir / TEXT("features.json"))), &Err);
		if (!bOk) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: the shed stays at the estate's yard on this map (%s)"), UTF8_TO_TCHAR(Err.c_str())); }
	}
	if (!bOk) return false;
	const DeadIronSim::FRigPlace P = DeadIronSim::CarryRig(From, To, {X, Y, Z, Yaw});
	X = P.X;
	Y = P.Y;
	Z = P.Z;
	Yaw = P.YawDeg;
	return true;
}

const DeadIronLights::ShedBox* ADIWorkPower::Shed() const
{
	if (!bShedRead)
	{
		bShedRead = true;
		if (const DeadIronLights::ShedBox* B = PlacedSpots().ShedOf(TCHAR_TO_UTF8(*UDIWorkLightSubsystem::MapOf(GetWorld()))))
		{
			ShedNow = new DeadIronLights::ShedBox(*B);
			// (A baked map's: carried with the shed to the map's yard, its frame's origin and heading.)
			CarryToYard(this, ShedNow->OX, ShedNow->OY, ShedNow->OZ, ShedNow->Yaw);
		}
	}
	return ShedNow;
}

bool ADIWorkPower::InShed(const FVector& At) const
{
	const DeadIronLights::ShedBox* B = Shed();
	return B && B->Inside(At.X, At.Y, At.Z);
}

bool ADIWorkPower::ShedSpace(FVector& Origin, FVector& Across, FVector4& Box, double& Height) const
{
	double Z;
	const DeadIronLights::ShedBox* B = Shed();
	if (!B || !ShedFloor(Z)) return false;
	double X, Y, Z0;
	B->ToLevel(0.0, 0.0, B->Floor, X, Y, Z0);
	Origin = FVector(X, Y, Z0);
	const double A = FMath::DegreesToRadians(B->Yaw);
	Across = FVector(FMath::Cos(A), FMath::Sin(A), 0.0);
	Box = FVector4(B->X0, B->Y0, B->X1, B->Y1);
	Height = B->Roof - B->Floor;
	return Height > 100.0 && B->X1 - B->X0 > 300.0 && B->Y1 - B->Y0 > 300.0;
}

bool ADIWorkPower::ShedFloor(double& Z) const
{
	if (bFloorFound)
	{
		Z = FloorFound;
		return true;
	}
	const DeadIronLights::ShedBox* B = Shed();
	UWorld* W = GetWorld();
	if (!B || !W) return false;
	// Straight down onto the floor at a place always clear of things (the players' starts), from well over
	// where it was planned to well under it: the level's floor can sit off the planned height (0.5.2: the
	// lights stood in the air, 1.5 m over it).
	double X, Y, Z0;
	B->ToLevel(B->FloorX, B->FloorY, B->Floor, X, Y, Z0);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkShedFloor), false);
	if (!W->LineTraceSingleByObjectType(Hit, FVector(X, Y, Z0 + 200.0), FVector(X, Y, Z0 - 1500.0), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return false;
	bFloorFound = true;
	FloorFound = Hit.ImpactPoint.Z;
	if (FMath::Abs(FloorFound - Z0) > 2.0)
		{ UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: the shed's floor is at %.0f cm, %.0f cm off where it was planned"), FloorFound, FloorFound - Z0); }
	// (Its walls go with it.)
	ShedNow->OZ = FloorFound - ShedNow->Floor;
	Z = FloorFound;
	return true;
}

void ADIWorkPower::PutUpSockets()
{
	if (bSocketsUp) return;
	UWorld* W = GetWorld();
	if (!W) return;
	const DeadIronLights::ShedBox* B = Shed();
	// Planned: where placed.json has the floor; found: where it is (they go up from the found one). Tried for
	// a few seconds while the level streams in, then put up where planned.
	double Planned = 0.0, FoundZ = 0.0;
	if (B)
	{
		double X, Y;
		const double OZ = B->OZ;
		B->ToLevel(B->FloorX, B->FloorY, B->Floor, X, Y, Planned);
		if (!ShedFloor(FoundZ))
		{
			if (SocketsTried <= 0.0) SocketsTried = W->GetTimeSeconds();
			if (W->GetTimeSeconds() - SocketsTried < 10.0) return;
			FoundZ = Planned;
		}
		else Planned = OZ + B->Floor;   // (the box's own height before the floor was found)
	}
	bSocketsUp = true;
	const std::vector<DeadIronLights::SocketSpot>* Spots = PlacedSpots().SocketsOf(TCHAR_TO_UTF8(*UDIWorkLightSubsystem::MapOf(W)));
	if (!Spots) return;
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Lights/SM_DIWallSocket.SM_DIWallSocket"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!M) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: /Game/Lights/SM_DIWallSocket isn't imported (run Tools/lights/ue_import_lights.py)")); }
	for (const DeadIronLights::SocketSpot& S : *Spots)
	{
		double X = S.X, Y = S.Y, Z = S.Z, Yaw = S.Yaw;
		CarryToYard(this, X, Y, Z, Yaw);
		Z += FoundZ - Planned;
		SocketAt.Add(FVector(X, Y, Z));
		SocketRot.Add(FRotator(0.f, float(Yaw), 0.f));
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(GetRootComponent());
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		C->RegisterComponent();
		C->SetWorldLocationAndRotation(SocketAt.Last(), SocketRot.Last());
		Sockets.Add(C);
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %d wall sockets on %s"), Sockets.Num(), *UDIWorkLightSubsystem::MapOf(W));
}

int32 ADIWorkPower::NumSockets() const { return SocketAt.Num(); }

UStaticMeshComponent* ADIWorkPower::SocketMesh(int32 S) const { return Sockets.IsValidIndex(S) ? Sockets[S].Get() : nullptr; }

bool ADIWorkPower::SocketOutlet(int32 S, int32 Outlet, FVector& At, FRotator& Rot) const
{
	if (!SocketAt.IsValidIndex(S)) return false;
	const FName Name(*FString::Printf(TEXT("Outlet%d"), Outlet));
	const UStaticMeshComponent* C = SocketMesh(S);
	if (C && C->DoesSocketExist(Name)) At = C->GetSocketLocation(Name);
	else
	{
		const FRotationMatrix R(SocketRot[S]);
		At = SocketAt[S] + R.GetUnitAxis(EAxis::X) * FaceOut + R.GetUnitAxis(EAxis::Y) * (Outlet == 0 ? -OutletAcross : OutletAcross);
	}
	// (Pins into the wall: the plug faces back at it.)
	Rot = FRotator(0.f, SocketRot[S].Yaw + 180.f, 0.f);
	return true;
}

int32 ADIWorkPower::SocketLookedAt(const FVector& Eye, const FVector& Dir, float Reach, float& Dist) const
{
	UWorld* W = GetWorld();
	int32 Best = -1;
	float BestD = Reach;
	for (int32 S = 0; S < SocketAt.Num(); ++S)
	{
		FBox Box = FBox::BuildAABB(SocketAt[S] + SocketRot[S].Vector() * 2.5, FVector(9.0));
		if (const UStaticMeshComponent* C = SocketMesh(S))
			if (C->GetStaticMesh()) Box = C->Bounds.GetBox();
		Box = Box.ExpandBy(4.0);
		const FVector End = Eye + Dir * Reach;
		if (!FMath::LineBoxIntersection(Box, Eye, End, End - Eye)) continue;
		const float D = float(FVector::Dist(Eye, Box.GetCenter()));
		if (D >= BestD) continue;
		// (Not through a wall.)
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkSocketLook), false);
		if (W && W->LineTraceSingleByChannel(Hit, Eye, Box.GetCenter(), ECC_Visibility, Q) && Hit.Distance < D - 12.f && Hit.GetComponent() != SocketMesh(S)) continue;
		BestD = D;
		Best = S;
	}
	if (Best >= 0) Dist = BestD;
	return Best;
}

bool ADIWorkPower::GenOutlet(const AActor* Gen, int32 Outlet, FVector& At, FRotator& Rot) const
{
	if (!IsValid(Gen)) return false;
	// Its outlets' faces on its model, pins in (its front, the model's +z, is the actor's +y).
	if (HasPoints(Gen))
	{
		const DeadIronLights::GenKind& K = Rules().Kind(KindOf(Gen));
		const int32 O = FMath::Clamp(Outlet, 0, int32(K.Points.Outlets.size()) - 1);
		At = DIWorkPowerDetail::ModelToWorld(Gen, K.Points.Outlets[size_t(O)]);
		Rot = (-Gen->GetActorRightVector()).Rotation();
		Rot.Pitch = 0.f;
		return true;
	}
	// (No model points: a trailer fit-out's generator.) Its outlets in a row along the middle of its long side
	// (its own +y), two thirds up.
	const FBox B = Gen->CalculateComponentsBoundingBoxInLocalSpace(true);
	if (!B.IsValid) return false;
	const FVector Lo = B.Min, Hi = B.Max;
	const int32 N = FMath::Max(1, OutletsOf(Gen));
	const double Along = (Lo.X + Hi.X) / 2.0 + (double(Outlet) - (N - 1) / 2.0) * 7.0;
	const FVector Local(Along, Hi.Y + 0.5, Lo.Z + (Hi.Z - Lo.Z) * 0.62);
	const FTransform T = Gen->GetActorTransform();
	At = T.TransformPosition(Local);
	Rot = (-T.GetRotation().GetRightVector()).Rotation();
	Rot.Pitch = 0.f;
	return true;
}

bool ADIWorkPower::CanPlug(const ADIWorkLight* L, int32 S, const AActor* Gen, int32& Outlet, FString& Why) const
{
	return CanPlugThing(L, S, Gen, Outlet, Why);
}

bool ADIWorkPower::CanPlugThing(const AActor* Thing, int32 S, const AActor* Gen, int32& Outlet, FString& Why) const
{
	if (!Thing) return false;
	const DeadIronLights::EPlugAt At = Gen ? DeadIronLights::EPlugAt::Generator : DeadIronLights::EPlugAt::Wall;
	const int32 Has = Gen ? OutletsOf(Gen) : Rules().SocketOutlets;
	if (Gen ? !IsGenerator(Gen) : !SocketAt.IsValidIndex(S))
	{
		Why = TEXT("Nothing to plug it into there");
		return false;
	}
	// Everything with a lead as the rules see it: where each stands and where its plug is (the generators by their order here).
	TArray<AActor*> GenActors = Generators();
	std::vector<DeadIronLights::Lamp> Lamps;
	size_t Which = 0;
	TArray<int32> Taken;
	for (const FPlugged& It : AllPlugged(GetWorld()))
	{
		DeadIronLights::Lamp Lp;
		const FVector P = It.LeadOut();
		Lp.X = P.X;
		Lp.Y = P.Y;
		Lp.Z = P.Z;
		Lp.P.At = DeadIronLights::EPlugAt(It.PlugAt());
		Lp.P.Index = Lp.P.At == DeadIronLights::EPlugAt::Wall ? It.PlugSocket() : (Lp.P.At == DeadIronLights::EPlugAt::Generator ? GenActors.IndexOfByKey(It.PlugGenerator()) : -1);
		if (It.Actor() == Thing) Which = Lamps.size();
		else if ((Gen && It.PlugGenerator() == Gen && Lp.P.At == DeadIronLights::EPlugAt::Generator) || (!Gen && Lp.P.At == DeadIronLights::EPlugAt::Wall && It.PlugSocket() == S))
			Taken.Add(It.PlugOutlet());
		Lamps.push_back(Lp);
	}
	const int32 Index = Gen ? GenActors.IndexOfByKey(const_cast<AActor*>(Gen)) : S;
	FVector To;
	FRotator Rot;
	if (Gen) GenOutlet(Gen, 0, To, Rot);
	else SocketOutlet(S, 0, To, Rot);
	std::string Err;
	if (!DeadIronLights::CanPlug(Rules(), Lamps, Which, At, Index, To.X, To.Y, To.Z, &Err, Gen ? OutletsOf(Gen) : -1))
	{
		Why = FString(UTF8_TO_TCHAR(Err.c_str()));
		Why = FString::Printf(TEXT("%s%s"), *Why.Left(1).ToUpper(), *Why.Mid(1));
		return false;
	}
	Outlet = -1;
	for (int32 O = 0; O < Has && Outlet < 0; ++O)
		if (!Taken.Contains(O)) Outlet = O;
	if (Outlet < 0)
	{
		Why = TEXT("Every outlet is in use");
		return false;
	}
	return true;
}

FVector ADIWorkPower::OutOfShed() const
{
	const DeadIronLights::ShedBox* B = Shed();
	if (!B) return FVector(0, -1, 0);
	const double A = FMath::DegreesToRadians(B->Yaw);
	return FVector(FMath::Sin(A), -FMath::Cos(A), 0.0);
}

int32 ADIWorkPower::OutletsOf(const AActor* Gen)
{
	return FMath::Max(1, Rules().Kind(KindOf(Gen)).Outlets);
}

bool ADIWorkPower::HasPoints(const AActor* Gen)
{
	return IsValid(Gen) && !Gen->ActorHasTag(FitTag()) && !Rules().Kind(KindOf(Gen)).Points.Outlets.empty();
}

bool ADIWorkPower::PartAt(const AActor* Gen, EDIGenPart Part, FVector& At)
{
	if (!HasPoints(Gen)) return false;
	const DeadIronLights::GenPoints& P = Rules().Kind(KindOf(Gen)).Points;
	const DeadIronLights::GenPoint* Pt = Part == EDIGenPart::Switch ? &P.Switch : Part == EDIGenPart::Start ? &P.Start
		: Part == EDIGenPart::Fuel ? &P.Fuel : Part == EDIGenPart::Oil ? &P.Oil : nullptr;
	if (!Pt) return false;
	At = DIWorkPowerDetail::ModelToWorld(Gen, *Pt);
	return true;
}

EDIGenPart ADIWorkPower::PartLookedAt(const AActor* Gen, const FVector& Eye, const FVector& Dir)
{
	EDIGenPart Best = EDIGenPart::None;
	float BestD = DIWorkPowerDetail::PartNear;
	for (EDIGenPart Part : {EDIGenPart::Switch, EDIGenPart::Start, EDIGenPart::Fuel, EDIGenPart::Oil})
	{
		FVector At;
		if (!PartAt(Gen, Part, At)) continue;
		const float Along = float(FVector::DotProduct(At - Eye, Dir));
		if (Along <= 0.f) continue;
		// (The caps are bigger than the switch and the button: a little more room.)
		const float D = float(FVector::Dist(Eye + Dir * Along, At)) - (Part == EDIGenPart::Fuel || Part == EDIGenPart::Oil ? 2.f : 0.f);
		if (D < BestD)
		{
			BestD = D;
			Best = Part;
		}
	}
	return Best;
}

FString ADIWorkPower::Describe(const AActor* Gen) const
{
	const FDIGenerator* G = StateOf(Gen);
	const DeadIronLights::GenKind& K = Rules().Kind(KindOf(Gen));
	const float Fuel = G ? G->FuelL : 0.f;
	const float Oil = G ? G->OilL : 0.f;
	const FString Name = NameOf(Gen);
	const TCHAR* Doing = !G ? TEXT("switched off") : (G->Starting > 0.f ? TEXT("turning over") : (G->bRunning ? TEXT("running") : (G->bSwitchOn ? TEXT("switched on") : TEXT("switched off"))));
	const TCHAR* Sump = Oil < float(K.OilMinL) ? (Oil < 0.02f ? TEXT("no oil") : TEXT("oil low")) : TEXT("oil OK");
	FString S = FString::Printf(TEXT("The %s (%.0f kW): %s, petrol %.1f of %.0f l, %s"), *Name, K.RatedW / 1000.0, Doing, Fuel, K.TankL, Sump);
	if (G && G->bRunning) S += FString::Printf(TEXT(" (%d plugged in, %.0f W)"), int32(G->Plugged), G->LoadW);
	return S;
}

void ADIWorkPower::HostBeat(FDIGenerator& G, EDIGenBeat What)
{
	G.BeatWhat = uint8(What);
	++G.Beat;
	ForceNetUpdate();
}

namespace DIWorkPowerDetail
{
DeadIronLights::Generator SimOf(const FDIGenerator& G, int32 Kind)
{
	DeadIronLights::Generator S;
	S.bRunning = G.bRunning;
	S.FuelL = G.FuelL;
	S.Kind = Kind;
	S.OilL = G.OilL;
	S.bSwitchOn = G.bSwitchOn;
	S.Warm = G.Warm;
	S.Tries = G.Tries;
	return S;
}
}

bool ADIWorkPower::HostSwitch(AActor* Gen, FString& Say)
{
	if (!HasAuthority() || !IsGenerator(Gen)) return false;
	FDIGenerator& G = HostGen(Gen);
	G.bSwitchOn = !G.bSwitchOn;
	HostBeat(G, EDIGenBeat::Switch);
	if (!G.bSwitchOn && (G.bRunning || G.Starting > 0.f))
	{
		G.bRunning = false;
		G.Starting = 0.f;
		HostBeat(G, EDIGenBeat::Stopped);
		Say = FString::Printf(TEXT("You switch the %s off: it runs down and stops"), *NameOf(Gen));
	}
	else Say = G.bSwitchOn ? FString::Printf(TEXT("Engine switch on: press its start button")) : FString(TEXT("Engine switch off"));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: generator %s switched %s"), *Gen->GetName(), G.bSwitchOn ? TEXT("on") : TEXT("off"));
	return true;
}

bool ADIWorkPower::HostStart(AActor* Gen, FString& Say)
{
	if (!HasAuthority() || !IsGenerator(Gen)) return false;
	FDIGenerator& G = HostGen(Gen);
	if (G.Starting > 0.f) return false;
	const DeadIronLights::Generator Sim = DIWorkPowerDetail::SimOf(G, KindOf(Gen));
	std::string Why;
	if (!DeadIronLights::CanCrank(Rules(), Sim, &Why))
	{
		Say = G.bRunning ? FString(TEXT("It's already running")) : FString(TEXT("Nothing happens: ")) + UTF8_TO_TCHAR(Why.c_str());
		return false;
	}
	G.Starting = FMath::Max(0.05f, float(Rules().StartSeconds));
	Say = TEXT("The starter turns it over...");
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: generator %s turning over (%.2f l, oil %.2f l, warm %.2f, try %d)"), *Gen->GetName(), G.FuelL, G.OilL, G.Warm, int32(G.Tries) + 1);
	ForceNetUpdate();
	return true;
}

bool ADIWorkPower::HostToggle(AActor* Gen, FString& Say, bool bSure)
{
	if (!HasAuthority() || !IsGenerator(Gen)) return false;
	FDIGenerator& G = HostGen(Gen);
	if (G.bRunning || G.Starting > 0.f)
	{
		G.bSwitchOn = true;
		HostSwitch(Gen, Say);
		Say = FString::Printf(TEXT("The %s stops"), *NameOf(Gen));
		return true;
	}
	const bool bWasOn = G.bSwitchOn;
	G.bSwitchOn = true;
	if (!DeadIronLights::CanStart(Rules(), DIWorkPowerDetail::SimOf(G, KindOf(Gen))))
	{
		std::string Why;
		DeadIronLights::CanStart(Rules(), DIWorkPowerDetail::SimOf(G, KindOf(Gen)), &Why);
		G.bSwitchOn = bWasOn;
		Say = FString(TEXT("It won't start: ")) + UTF8_TO_TCHAR(Why.c_str());
		return false;
	}
	if (bSure) SureStart.Add(KeyOf(Gen));
	return HostStart(Gen, Say);
}

float ADIWorkPower::HostPour(AActor* Gen, ADIKitItem* Can, float Dt, FString& Say)
{
	if (!HasAuthority() || !IsGenerator(Gen) || !Can) return 0.f;
	FDIGenerator& G = HostGen(Gen);
	const DeadIronLights::Power& P = Rules();
	const DeadIronLights::GenKind& K = P.Kind(KindOf(Gen));
	const FString Kind = Can->Kind().ToString();
	const bool bFuel = Kind == UTF8_TO_TCHAR(P.Fuel.c_str());
	const bool bOil = Kind == UTF8_TO_TCHAR(P.OilKind.c_str());
	if (!bFuel && !bOil)
	{
		Say = Kind == TEXT("jerry") ? FString::Printf(TEXT("The %s runs on petrol, not diesel"), *NameOf(Gen))
									: FString::Printf(TEXT("That doesn't go in the %s: petrol in its tank, engine oil in its sump"), *NameOf(Gen));
		return 0.f;
	}
	if (HasPoints(Gen) && !(bFuel ? G.bFuelOpen : G.bOilOpen))
	{
		Say = FString::Printf(TEXT("Take the %s's %s cap off first (click it)"), *NameOf(Gen), bFuel ? TEXT("petrol") : TEXT("oil filler"));
		return 0.f;
	}
	// The can tips over the filler and pours, as at a truck's (Kit/ADIFluidCan: every machine sees it).
	if (ADIFluidCan* Fc = Cast<ADIFluidCan>(Can))
	{
		FVector Neck;
		if (PartAt(Gen, bFuel ? EDIGenPart::Fuel : EDIGenPart::Oil, Neck)) Fc->HostPourAt(Neck);
	}
	DeadIronLights::Generator Sim = DIWorkPowerDetail::SimOf(G, KindOf(Gen));
	const float Moved = float(bFuel ? DeadIronLights::Pour(P, Sim, double(Can->Amount()), double(Dt)) : DeadIronLights::PourOil(P, Sim, double(Can->Amount()), double(Dt)));
	const FString Full = bFuel ? FString::Printf(TEXT("The %s's tank is full"), *NameOf(Gen)) : FString::Printf(TEXT("The %s's sump is full (up to the filler's neck)"), *NameOf(Gen));
	if (Moved <= 0.f)
	{
		Say = Can->Amount() <= 0.01f ? FString(TEXT("The can's empty")) : Full;
		return 0.f;
	}
	G.FuelL = float(Sim.FuelL);
	G.OilL = float(Sim.OilL);
	Can->HostSetAmount(Can->Amount() - Moved);
	if (bFuel ? G.FuelL >= float(K.TankL) - 0.01f : G.OilL >= float(K.OilL) - 0.005f) Say = Full;
	return Moved;
}

bool ADIWorkPower::HostCap(AActor* Gen, bool bFuel, FString& Say)
{
	if (!HasAuthority() || !IsGenerator(Gen) || !HasPoints(Gen)) return false;
	FDIGenerator& G = HostGen(Gen);
	bool& bOpen = bFuel ? G.bFuelOpen : G.bOilOpen;
	bOpen = !bOpen;
	Say = FString::Printf(TEXT("The %s's %s cap %s"), *NameOf(Gen), bFuel ? TEXT("petrol") : TEXT("oil filler"), bOpen ? TEXT("off") : TEXT("back on"));
	ForceNetUpdate();
	return true;
}

namespace DIWorkPowerDetail
{
// A filler's way out of the generator (its kit frame: the petrol's up, the oil's out of its front) and its cap's radius (cm).
FVector CapAxis(const AActor* Gen, bool bFuel)
{
	return bFuel ? Gen->GetActorUpVector() : Gen->GetActorQuat().RotateVector(FVector(0, 1, 0));
}
float CapRadius(const AActor* Gen, bool bFuel)
{
	const DeadIronLights::GenKind& K = ADIWorkPower::Rules().Kind(ADIWorkPower::KindOf(Gen));
	return float((bFuel ? K.FuelCapR : K.OilCapR) * 100.0);
}
}

bool ADIWorkPower::CapDrawnAt(const AActor* Gen, bool bFuel, FVector& At) const
{
	const FName Key(*FString::Printf(TEXT("%s_%s"), *KeyOf(Gen).ToString(), bFuel ? TEXT("fuel") : TEXT("oil")));
	const TObjectPtr<UProceduralMeshComponent>* M = CapLooks.Find(Key);
	if (!M || !*M) return false;
	At = (*M)->GetComponentLocation();
	return true;
}

void ADIWorkPower::DrawCaps(float Dt)
{
	using namespace DIWorkPowerDetail;
	for (AActor* Gen : Generators())
	{
		if (!HasPoints(Gen)) continue;
		const FDIGenerator* G = StateOf(Gen);
		FVector FuelAt;
		if (!PartAt(Gen, EDIGenPart::Fuel, FuelAt)) continue;
		for (const bool bFuel : {true, false})
		{
			FVector Neck;
			if (!PartAt(Gen, bFuel ? EDIGenPart::Fuel : EDIGenPart::Oil, Neck)) continue;
			const FName Key(*FString::Printf(TEXT("%s_%s"), *KeyOf(Gen).ToString(), bFuel ? TEXT("fuel") : TEXT("oil")));
			const float R = CapRadius(Gen, bFuel);
			const float H = float(DeadIronFluid::CapHeight(R));
			TObjectPtr<UProceduralMeshComponent>& Look = CapLooks.FindOrAdd(Key);
			if (!Look)
			{
				const FLinearColor Colour = bFuel ? FLinearColor(0.02f, 0.02f, 0.022f) : FLinearColor(0.85f, 0.62f, 0.05f);   // black petrol cap, yellow oil cap
				Look = DIFluidDraw::Make(this, GetRootComponent(), DIFluidDraw::CapOf(R), DIFluidDraw::Solid(this, Colour), Key);
				if (!Look) continue;
				Look->SetUsingAbsoluteLocation(true);
				Look->SetUsingAbsoluteRotation(true);
				Look->SetUsingAbsoluteScale(true);
				Look->SetCastShadow(true);
			}
			// 0 on its neck .. 1 set down beside the petrol filler on the tank, moving at the unscrewing's pace.
			float& Shown = CapShown.FindOrAdd(Key);
			const float Want = CapOff(G, bFuel) ? 1.f : 0.f;
			const float Span = CapUnscrew + CapMove;
			Shown = FMath::FInterpConstantTo(Shown, Want, Dt, 1.f / Span);
			const FVector Axis = CapAxis(Gen, bFuel);
			const FQuat Seat = FRotationMatrix::MakeFromZ(Axis).ToQuat();
			const FVector OnNeck = Neck - Axis * H;   // (its underside: its top at the filler's point)
			const float T = Shown * Span;
			if (T <= CapUnscrew)
			{
				// Unscrewing (or screwing down): a turn and a half, rising off its thread.
				const float U = T / CapUnscrew;
				const FQuat Turned = FQuat(Axis, float(DeadIronWorkshop::TurnAngleUE(DeadIronWorkshop::EThreadWay::Undo, 2.f * PI * 1.5f * U))) * Seat;
				Look->SetWorldLocationAndRotation(OnNeck + Axis * (2.2f * U), Turned);
				continue;
			}
			// Then across to its place on the tank's top, beside the petrol filler (the oil's a little further along).
			const FVector Up = Gen->GetActorUpVector();
			const FVector Side = -Gen->GetActorForwardVector();
			const FVector Rest = FuelAt - Up * 0.2f + Side * (CapRadius(Gen, true) * 2.4f + (bFuel ? 0.f : CapRadius(Gen, true) * 2.f + R * 1.3f));
			const float M = FMath::SmoothStep(0.f, 1.f, (T - CapUnscrew) / CapMove);
			const FVector From = OnNeck + Axis * 2.2f;
			const FVector Arc = FMath::Lerp(From, Rest, M) + Up * (6.f * FMath::Sin(PI * M));
			Look->SetWorldLocationAndRotation(Arc, FQuat::Slerp(Seat, FRotationMatrix::MakeFromZ(Up).ToQuat(), M));
		}
	}
}

void ADIWorkPower::HostSet(AActor* Gen, float FuelL, bool bRunning, float OilL)
{
	if (!HasAuthority() || !Gen) return;
	FDIGenerator& G = HostGen(Gen);
	const DeadIronLights::GenKind& K = Rules().Kind(KindOf(Gen));
	G.FuelL = FMath::Clamp(FuelL, 0.f, float(K.TankL));
	G.OilL = OilL < 0.f ? float(K.OilL) : FMath::Clamp(OilL, 0.f, float(K.OilL));
	G.bRunning = bRunning && G.FuelL > 0.f && G.OilL >= float(K.OilMinL);
	G.bSwitchOn = G.bSwitchOn || G.bRunning;
	G.Starting = 0.f;
	ForceNetUpdate();
}

void ADIWorkPower::Tell(const AActor* Gen, const FString& Say) const
{
	UWorld* W = GetWorld();
	if (!W || !Gen) return;
	for (TActorIterator<ADICharacter> It(W); It; ++It)
		if (FVector::Dist(It->GetActorLocation(), Gen->GetActorLocation()) < TellNear)
			if (UDIWorkLightHands* H = It->FindComponentByClass<UDIWorkLightHands>()) H->ClientSay(Say);
}

void ADIWorkPower::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bSocketsUp) PutUpSockets();
	if (HasAuthority())
	{
		if (!PendingLoad.IsEmpty() && Generators().Num() > 0)
		{
			const FString T = MoveTemp(PendingLoad);
			PendingLoad.Reset();
			HostLoad(T);
		}
		SinceStep += DeltaSeconds;
		if (SinceStep >= Step)
		{
			HostStep(SinceStep);
			SinceStep = 0.f;
		}
	}
	Sounds(DeltaSeconds);
	if (GetNetMode() != NM_DedicatedServer) DrawCaps(DeltaSeconds);
}

void ADIWorkPower::HostStep(float Dt)
{
	const DeadIronLights::Power& P = Rules();
	// The generators, shown ones only (one not owned, or sold, is nothing).
	TArray<AActor*> GenActors = Generators();
	std::vector<DeadIronLights::Generator> Sim;
	for (AActor* A : GenActors)
	{
		FDIGenerator& G = HostGen(A);
		// Turned over by the starter: once it has turned, it catches or it doesn't (more often cold; the person,
		// 2026-12-03: "sometimes don't like to start first time").
		if (G.Starting > 0.f)
		{
			G.Starting = FMath::Max(0.f, G.Starting - Dt);
			if (G.Starting <= 0.f)
			{
				DeadIronLights::Generator S = DIWorkPowerDetail::SimOf(G, KindOf(A));
				const bool bSure = SureStart.Remove(KeyOf(A)) > 0;
				const bool bDry = S.FuelL <= 0.01;
				const bool bRuns = DeadIronLights::Crank(P, S, bSure ? 0.0 : double(FMath::FRand()));
				G.bRunning = S.bRunning;
				G.Tries = uint8(FMath::Min(S.Tries, 255));
				HostBeat(G, bRuns ? EDIGenBeat::Caught : EDIGenBeat::NoCatch);
				Tell(A, bRuns ? FString::Printf(TEXT("The %s catches and runs"), *NameOf(A))
					: bDry ? FString(TEXT("It turns over but won't catch: there's no petrol in its tank"))
						   : FString(TEXT("It turns over but doesn't catch. Press the start button again")));
				UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: generator %s %s"), *A->GetName(), bRuns ? TEXT("caught") : TEXT("didn't catch"));
			}
		}
		const FVector L = A->GetActorLocation();
		DeadIronLights::Generator S = DIWorkPowerDetail::SimOf(G, KindOf(A));
		S.X = L.X;
		S.Y = L.Y;
		S.Z = L.Z;
		Sim.push_back(S);
	}
	// The lights and welders: their power from where their plugs are (a plug its lead no longer reaches is pulled out).
	TArray<FPlugged> Things = AllPlugged(GetWorld());
	std::vector<DeadIronLights::Lamp> Want;
	std::vector<DeadIronLights::WallSocket> Walls;
	for (int32 S = 0; S < SocketAt.Num(); ++S)
	{
		FVector At;
		FRotator Rot;
		SocketOutlet(S, 0, At, Rot);
		Walls.push_back(DeadIronLights::WallSocket{At.X, At.Y, At.Z});
	}
	for (const FPlugged& It : Things)
	{
		const FVector L = It.LeadOut();
		DeadIronLights::Lamp Lp{L.X, L.Y, L.Z, It.Watts(), It.IsOn()};
		Lp.P.At = DeadIronLights::EPlugAt(It.PlugAt());
		Lp.P.Index = Lp.P.At == DeadIronLights::EPlugAt::Wall ? It.PlugSocket() : (Lp.P.At == DeadIronLights::EPlugAt::Generator ? GenActors.IndexOfByKey(It.PlugGenerator()) : -1);
		// (A wall socket not up yet, or a generator not shown yet: a loaded game's plug stays in, without power.)
		if ((Lp.P.At == DeadIronLights::EPlugAt::Wall && !bSocketsUp) || (Lp.P.At == DeadIronLights::EPlugAt::Generator && Lp.P.Index < 0 && IsValid(It.PlugGenerator())))
			Lp.P = DeadIronLights::Plug{};
		// (The generator's outlets are on its side: its lead reaches there.)
		if (Lp.P.At == DeadIronLights::EPlugAt::Generator && Lp.P.Index >= 0)
		{
			FVector At;
			FRotator Rot;
			if (GenOutlet(GenActors[Lp.P.Index], 0, At, Rot))
			{
				DeadIronLights::Generator& G = Sim[size_t(Lp.P.Index)];
				G.X = At.X;
				G.Y = At.Y;
				G.Z = At.Z;
			}
		}
		// In someone's hand: they may walk off with it no further than the lead.
		if (Lp.P.At == DeadIronLights::EPlugAt::Hand)
		{
			const APawn* H = It.PlugHolder();
			if (!IsValid(H) || !DeadIronLights::Reaches(P, L.X, L.Y, L.Z, H->GetActorLocation().X, H->GetActorLocation().Y, H->GetActorLocation().Z))
			{
				if (IsValid(H))
					if (UDIWorkLightHands* Hands = H->FindComponentByClass<UDIWorkLightHands>()) Hands->ClientSay(TEXT("The lead won't reach any further: the plug slips out of your hand"));
				It.HostCoil();
				Lp.P = DeadIronLights::Plug{};
			}
		}
		Want.push_back(Lp);
	}
	const std::vector<DeadIronLights::Fed> Fed = DeadIronLights::Feed(P, Want, Walls, Sim);
	const std::vector<double> Loads = DeadIronLights::Loads(Want, Fed, Sim.size());
	const std::vector<int> InGen = DeadIronLights::Plugged(Fed, Sim.size());
	for (int32 I = 0; I < Things.Num(); ++I)
	{
		const DeadIronLights::Fed& F = Fed[size_t(I)];
		if (F.bPulledOut)
		{
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %s's plug pulled out (the lead won't reach)"), *Things[I].Actor()->GetName());
			Things[I].Tell(FString::Printf(TEXT("The %s's plug pulls out: its lead won't reach"), *Things[I].Label()));
			Things[I].HostCoil();
		}
		Things[I].HostFeed(F.Generator >= 0 ? GenActors[F.Generator] : nullptr, F.bPowered && !F.bPulledOut);
	}
	// Each generator runs on for the step.
	for (int32 I = 0; I < GenActors.Num(); ++I)
	{
		FDIGenerator& G = HostGen(GenActors[I]);
		G.LoadW = float(Loads[size_t(I)]);
		G.Plugged = uint8(InGen[size_t(I)]);
		DeadIronLights::Generator& S = Sim[size_t(I)];
		const DeadIronLights::EGenEvent E = DeadIronLights::Run(P, S, Loads[size_t(I)], double(Dt));
		const bool bWasRunning = G.bRunning;
		G.FuelL = float(S.FuelL);
		G.OilL = float(S.OilL);
		G.Warm = float(S.Warm);
		G.bRunning = S.bRunning;
		if (bWasRunning && !G.bRunning) HostBeat(G, EDIGenBeat::Stopped);
		const FString Name = NameOf(GenActors[I]);
		if (E == DeadIronLights::EGenEvent::RanDry) Tell(GenActors[I], FString::Printf(TEXT("The %s splutters and stops: its tank is dry (fill it with petrol)"), *Name));
		if (E == DeadIronLights::EGenEvent::LowOil) Tell(GenActors[I], FString::Printf(TEXT("The %s's low-oil light comes on and it cuts out: top its sump up with engine oil"), *Name));
		if (E == DeadIronLights::EGenEvent::Overloaded)
		{
			// (The welder's arc on the small one: the person, 2026-11-30, "it shorts out the small generator".)
			bool bWelder = false;
			for (int32 J = 0; J < Things.Num(); ++J)
				bWelder = bWelder || (Things[J].Welder && Fed[size_t(J)].Generator == I && Things[J].Welder->IsArcing());
			Tell(GenActors[I], bWelder ? FString::Printf(TEXT("The welder's arc is too much for the %s: it trips. Plug the welder into the field generator or the mains"), *Name)
									   : FString::Printf(TEXT("The %s trips: too much plugged in"), *Name));
		}
		if (E != DeadIronLights::EGenEvent::None)
			{ UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: generator %s stopped (%s)"), *GenActors[I]->GetName(),
				E == DeadIronLights::EGenEvent::RanDry ? TEXT("dry") : E == DeadIronLights::EGenEvent::LowOil ? TEXT("low oil") : TEXT("overloaded")); }
	}
}

void ADIWorkPower::Sounds(float Dt)
{
	// Its own layers (Tools/lights/make_generator_sounds.py; the person, 2026-12-03: "Generator sounds when
	// running are very poor - they just whirr"): the engine's firing (a single cylinder's thump and its exhaust,
	// the small one's and the field one's), its frame's rattle over it, the electric starter turning it over, and
	// one-shots when it catches, doesn't, or runs down. The engine bogs (its pitch dips) when a load comes on
	// and the governor brings it back. Before they are imported: Dead Iron's engine loop and starter, pitched up.
	using namespace DIWorkPowerDetail;
	const bool bOwn = GenSound(TEXT("gen_small_run_0")) != nullptr;
	for (AActor* A : Generators())
	{
		const FDIGenerator* G = StateOf(A);
		const FName Id = KeyOf(A);
		const bool bRun = G && G->bRunning;
		const bool bPull = G && G->Starting > 0.f;
		const bool bField = KindOf(A) > 0;
		const float Rated = float(Rules().Kind(KindOf(A)).RatedW);
		FShake& Sh = Shakes.FindOrAdd(Id);
		// A load coming on bogs it down a moment.
		const float Load = G ? G->LoadW : 0.f;
		if (Load > Sh.LastLoad + 50.f) Sh.Bog = FMath::Min(1.f, Sh.Bog + (Load - Sh.LastLoad) / FMath::Max(1.f, Rated) * 2.5f);
		Sh.LastLoad = Load;
		Sh.Bog = FMath::Max(0.f, Sh.Bog - Dt * 1.6f);
		const float LoadFrac = FMath::Clamp(Load / FMath::Max(1.f, Rated), 0.f, 1.f);
		const float Pitch = 1.f - 0.035f * LoadFrac - 0.07f * Sh.Bog;
		TWeakObjectPtr<UAudioComponent>& E = Engines.FindOrAdd(Id);
		if (bRun && !E.IsValid())
			E = bOwn ? Voice(A, bField ? TEXT("gen_field_run_0") : TEXT("gen_small_run_0"), 1.f, 0.8f, TEXT("Workshop")) : Voice(A, TEXT("mid"), EnginePitch, EngineVolume);
		if (E.IsValid())
		{
			if (bRun && !E->IsPlaying()) E->FadeIn(0.25f, bOwn ? 0.8f : EngineVolume, FMath::FRandRange(0.f, 4.f));
			if (!bRun && E->IsPlaying()) E->Stop();   // (its run-down is gen_stop_0's)
			if (bRun) E->SetPitchMultiplier((bOwn ? 1.f : EnginePitch) * Pitch);
			if (bRun && bOwn) E->SetVolumeMultiplier(0.75f + 0.25f * LoadFrac);
		}
		TWeakObjectPtr<UAudioComponent>& Rt = Rattles.FindOrAdd(Id);
		if (bOwn && bRun && !Rt.IsValid()) Rt = Voice(A, TEXT("gen_rattle_0"), bField ? 0.85f : 1.f, 0.35f, TEXT("Workshop"));
		if (Rt.IsValid())
		{
			if (bRun && !Rt->IsPlaying()) Rt->FadeIn(0.4f, 0.35f, FMath::FRandRange(0.f, 2.f));
			if (!bRun && Rt->IsPlaying()) Rt->Stop();
			if (bRun) Rt->SetVolumeMultiplier(0.25f + 0.2f * LoadFrac + 0.3f * Sh.Bog);
		}
		TWeakObjectPtr<UAudioComponent>& Pl = Pulls.FindOrAdd(Id);
		if (bPull && !Pl.IsValid()) Pl = bOwn ? Voice(A, TEXT("gen_crank_0"), bField ? 0.9f : 1.f, 0.7f, TEXT("Workshop")) : Voice(A, TEXT("starter"), 1.6f, 0.5f);
		if (Pl.IsValid())
		{
			if (bPull && !Pl->IsPlaying()) Pl->Play();
			if (!bPull && Pl->IsPlaying()) Pl->Stop();
		}
		// Its one-shots, once each time it does something (BeatsHeard starts at what it had when first seen).
		if (G)
		{
			uint8* Heard = BeatsHeard.Find(Id);
			if (!Heard) BeatsHeard.Add(Id, G->Beat);
			else if (*Heard != G->Beat)
			{
				*Heard = G->Beat;
				const EDIGenBeat W = EDIGenBeat(G->BeatWhat);
				const TCHAR* Shot = W == EDIGenBeat::Caught ? TEXT("gen_catch_0") : W == EDIGenBeat::NoCatch ? TEXT("gen_nocatch_0")
					: W == EDIGenBeat::Stopped ? TEXT("gen_stop_0") : TEXT("gen_switch_0");
				// (On it, heard as far as a machine is, and gone when it's done.)
				const bool bBig = bField && W != EDIGenBeat::Switch;
				if (UAudioComponent* One = Voice(A, Shot, bBig ? 0.88f : 1.f, bBig ? 0.9f : 1.f, TEXT("Workshop")))
				{
					One->bAutoDestroy = true;
					One->Play();
				}
			}
		}
		Shake(A, G, Dt);
	}
}

void ADIWorkPower::Shake(AActor* Gen, const FDIGenerator* G, float Dt)
{
	// It shakes on its feet while it runs (the person, 2026-12-03: "They tend to vibrate when they are running"):
	// every machine nudges it a fraction of a millimetre and a fraction of a degree each frame, harder while the
	// starter turns it over or a load bogs it. What it was given last frame is taken off first, so it never
	// walks; in someone's arms (the carry hands place it) it is left alone. A trailer fit-out's is an invisible box.
	using namespace DIWorkPowerDetail;
	FShake& Sh = Shakes.FindOrAdd(KeyOf(Gen));
	USceneComponent* Root = Gen->GetRootComponent();
	const bool bCan = HasPoints(Gen) && Root && Root->Mobility == EComponentMobility::Movable;
	const UDIGearSubsystem* Gear = UDIGearSubsystem::Get(this);
	const bool bHeld = Gear && Gear->HolderOf(Gen);
	const bool bShake = bCan && !bHeld && G && (G->bRunning || G->Starting > 0.f);
	if (!bShake && Sh.Off.IsZero() && Sh.Turn.IsZero()) return;
	const FVector Base = Gen->GetActorLocation() - Sh.Off;
	const FRotator BaseRot = (Gen->GetActorQuat() * Sh.Turn.Quaternion().Inverse()).Rotator();
	if (!bShake || bHeld)
	{
		Sh.Off = FVector::ZeroVector;
		Sh.Turn = FRotator::ZeroRotator;
		if (!bHeld) Gen->SetActorLocationAndRotation(Base, BaseRot, false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	const float Scale = (KindOf(Gen) > 0 ? 0.8f : 1.f) * (G->Starting > 0.f ? 1.8f : 1.f + 1.5f * Sh.Bog);
	const double T = GetWorld()->GetTimeSeconds();
	// (A firing beat under the frame rate, and noise: it buzzes, not wobbles.)
	const float Beat = float(FMath::Sin(T * 2.0 * PI * 7.3)) * 0.5f;
	Sh.Off = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(0.f, 1.f) + Beat) * ShakeCm * Scale;
	Sh.Turn = FRotator(FMath::FRandRange(-1.f, 1.f) * ShakeDeg * Scale, FMath::FRandRange(-0.3f, 0.3f) * ShakeDeg * Scale, (FMath::FRandRange(-1.f, 1.f) + Beat) * ShakeDeg * Scale);
	Gen->SetActorLocationAndRotation(Base + Sh.Off, (BaseRot.Quaternion() * Sh.Turn.Quaternion()).Rotator(), false, nullptr, ETeleportType::TeleportPhysics);
}

void ADIWorkPower::EndPlay(const EEndPlayReason::Type Reason)
{
	for (auto& It : Engines)
		if (It.Value.IsValid()) It.Value->DestroyComponent();
	for (auto& It : Pulls)
		if (It.Value.IsValid()) It.Value->DestroyComponent();
	for (auto& It : Rattles)
		if (It.Value.IsValid()) It.Value->DestroyComponent();
	Engines.Reset();
	Pulls.Reset();
	Rattles.Reset();
	Super::EndPlay(Reason);
}

FString ADIWorkPower::SaveText() const
{
	FString Out;
	for (const FDIGenerator& G : Gens)
		Out += FString::Printf(TEXT("gen %s %.3f %d %.3f %d\n"), *G.Id.ToString(), G.FuelL, G.bRunning ? 1 : 0, G.OilL, G.bSwitchOn ? 1 : 0);
	return Out;
}

void ADIWorkPower::HostLoad(const FString& Text)
{
	if (Generators().Num() == 0)
	{
		PendingLoad = Text;
		return;
	}
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	// (A trailer fit-out's generator comes a moment after the level's: its line waits for it.)
	FString Later;
	for (const FString& Line : Lines)
	{
		TArray<FString> F;
		Line.ParseIntoArrayWS(F);
		// (Older lines, before oil and the switch: "gen <actor> <litres> <running>", their sump full.)
		if ((F.Num() != 4 && F.Num() != 6) || F[0] != TEXT("gen")) continue;
		bool bFound = false;
		for (AActor* A : Generators())
			if (KeyOf(A) == FName(*F[1]))
			{
				HostSet(A, FCString::Atof(*F[2]), FCString::Atoi(*F[3]) != 0, F.Num() == 6 ? FCString::Atof(*F[4]) : -1.f);
				HostGen(A).bSwitchOn = F.Num() == 6 ? FCString::Atoi(*F[5]) != 0 : HostGen(A).bRunning;
				bFound = true;
			}
		if (!bFound && F[1].StartsWith(TEXT("fitgen_"))) Later += Line + TEXT("\n");
	}
	PendingLoad = Later;
}
