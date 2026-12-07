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
#include "Sim/Weld/Plate.h"

namespace DIWorkPowerDetail
{
// Who hears what a generator says (it ran dry, it tripped): everyone this near it (cm).
constexpr float TellNear = 1200.f;
// Its engine: Dead Iron's own engine loop, pitched up to a small one's (heard as far as a machine: Game/DISoundReach).
constexpr float EnginePitch = 1.75f;
constexpr float EngineVolume = 0.55f;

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

UAudioComponent* Voice(AActor* On, const FString& Sound, float Pitch, float Volume)
{
	USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Fix"), Sound);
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
	// A new one comes with a full tank (bought, it's delivered filled); a trailer fit-out's comes empty.
	FDIGenerator& G = Gens.AddDefaulted_GetRef();
	G.Id = Id;
	G.FuelL = Cast<ADIFitGenerator>(Gen) ? 0.f : float(Rules().Kind(KindOf(Gen)).TankL);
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
	// Its outlets in a row along the middle of its long side (its own +y), two thirds up.
	const FBox B = Gen->CalculateComponentsBoundingBoxInLocalSpace(true);
	if (!B.IsValid) return false;
	const FVector Lo = B.Min, Hi = B.Max;
	const int32 N = FMath::Max(1, Rules().Outlets);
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
	const int32 Has = Gen ? Rules().Outlets : Rules().SocketOutlets;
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
	if (!DeadIronLights::CanPlug(Rules(), Lamps, Which, At, Index, To.X, To.Y, To.Z, &Err))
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

FString ADIWorkPower::Describe(const AActor* Gen) const
{
	const FDIGenerator* G = StateOf(Gen);
	const DeadIronLights::GenKind& K = Rules().Kind(KindOf(Gen));
	const float Fuel = G ? G->FuelL : float(K.TankL);
	const FString Name = NameOf(Gen);
	FString S = FString::Printf(TEXT("The %s (%.0f kW): %s, %.1f l of %.0f"), *Name, K.RatedW / 1000.0,
		!G ? TEXT("stopped") : (G->Starting > 0.f ? TEXT("starting") : (G->bRunning ? TEXT("running") : TEXT("stopped"))), Fuel, K.TankL);
	if (G && G->bRunning) S += FString::Printf(TEXT(" (%d plugged in, %.0f W)"), int32(G->Plugged), G->LoadW);
	return S;
}

bool ADIWorkPower::HostToggle(AActor* Gen, FString& Say)
{
	if (!HasAuthority() || !IsGenerator(Gen)) return false;
	FDIGenerator& G = HostGen(Gen);
	if (G.bRunning || G.Starting > 0.f)
	{
		G.bRunning = false;
		G.Starting = 0.f;
		Say = FString::Printf(TEXT("The %s stops"), *NameOf(Gen));
	}
	else
	{
		DeadIronLights::Generator Sim{0, 0, 0, false, double(G.FuelL), KindOf(Gen)};
		std::string Why;
		if (!DeadIronLights::CanStart(Sim, &Why))
		{
			Say = FString(TEXT("It won't start: ")) + UTF8_TO_TCHAR(Why.c_str());
			return false;
		}
		G.Starting = FMath::Max(0.05f, float(Rules().StartSeconds));
		Say = TEXT("You pull it over...");
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: generator %s %s (%.2f l)"), *Gen->GetName(), G.Starting > 0.f ? TEXT("starting") : TEXT("stopped"), G.FuelL);
	ForceNetUpdate();
	return true;
}

float ADIWorkPower::HostPour(AActor* Gen, ADIKitItem* Can, float Dt, FString& Say)
{
	if (!HasAuthority() || !IsGenerator(Gen) || !Can) return 0.f;
	FDIGenerator& G = HostGen(Gen);
	DeadIronLights::Generator Sim{0, 0, 0, G.bRunning, double(G.FuelL), KindOf(Gen)};
	const float Moved = float(DeadIronLights::Pour(Rules(), Sim, double(Can->Amount()), double(Dt)));
	if (Moved <= 0.f)
	{
		Say = Can->Amount() <= 0.01f ? FString(TEXT("The can's empty")) : FString::Printf(TEXT("The %s's tank is full"), *NameOf(Gen));
		return 0.f;
	}
	G.FuelL = float(Sim.FuelL);
	Can->HostSetAmount(Can->Amount() - Moved);
	if (G.FuelL >= float(Rules().Kind(KindOf(Gen)).TankL) - 0.01f) Say = FString::Printf(TEXT("The %s's tank is full"), *NameOf(Gen));
	return Moved;
}

void ADIWorkPower::HostSet(AActor* Gen, float FuelL, bool bRunning)
{
	if (!HasAuthority() || !Gen) return;
	FDIGenerator& G = HostGen(Gen);
	G.FuelL = FMath::Clamp(FuelL, 0.f, float(Rules().Kind(KindOf(Gen)).TankL));
	G.bRunning = bRunning && G.FuelL > 0.f;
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
	Sounds();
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
		// Pulled over: it runs once the pull is done.
		if (G.Starting > 0.f)
		{
			G.Starting = FMath::Max(0.f, G.Starting - Dt);
			if (G.Starting <= 0.f)
			{
				G.bRunning = G.FuelL > 0.f;
				Tell(A, G.bRunning ? FString::Printf(TEXT("The %s runs"), *NameOf(A)) : FString(TEXT("It coughs and dies: no diesel")));
			}
		}
		const FVector L = A->GetActorLocation();
		Sim.push_back(DeadIronLights::Generator{L.X, L.Y, L.Z, G.bRunning, double(G.FuelL), KindOf(A)});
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
		G.FuelL = float(S.FuelL);
		G.bRunning = S.bRunning;
		const FString Name = NameOf(GenActors[I]);
		if (E == DeadIronLights::EGenEvent::RanDry) Tell(GenActors[I], FString::Printf(TEXT("The %s splutters and stops: its tank is dry (fill it from a jerry can)"), *Name));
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
				E == DeadIronLights::EGenEvent::RanDry ? TEXT("dry") : TEXT("overloaded")); }
	}
}

void ADIWorkPower::Sounds()
{
	for (AActor* A : Generators())
	{
		const FDIGenerator* G = StateOf(A);
		const FName Id = KeyOf(A);
		const bool bRun = G && G->bRunning;
		const bool bPull = G && G->Starting > 0.f;
		TWeakObjectPtr<UAudioComponent>& E = Engines.FindOrAdd(Id);
		if (bRun && !E.IsValid()) E = Voice(A, TEXT("mid"), EnginePitch, EngineVolume);
		if (E.IsValid())
		{
			if (bRun && !E->IsPlaying()) E->Play(FMath::FRandRange(0.f, 4.f));
			if (!bRun && E->IsPlaying()) E->Stop();
		}
		TWeakObjectPtr<UAudioComponent>& Pl = Pulls.FindOrAdd(Id);
		if (bPull && !Pl.IsValid()) Pl = Voice(A, TEXT("starter"), 1.6f, 0.5f);
		if (Pl.IsValid())
		{
			if (bPull && !Pl->IsPlaying()) Pl->Play();
			if (!bPull && Pl->IsPlaying()) Pl->Stop();
		}
	}
}

void ADIWorkPower::EndPlay(const EEndPlayReason::Type Reason)
{
	for (auto& It : Engines)
		if (It.Value.IsValid()) It.Value->DestroyComponent();
	for (auto& It : Pulls)
		if (It.Value.IsValid()) It.Value->DestroyComponent();
	Engines.Reset();
	Pulls.Reset();
	Super::EndPlay(Reason);
}

FString ADIWorkPower::SaveText() const
{
	FString Out;
	for (const FDIGenerator& G : Gens) Out += FString::Printf(TEXT("gen %s %.3f %d\n"), *G.Id.ToString(), G.FuelL, G.bRunning ? 1 : 0);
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
		if (F.Num() != 4 || F[0] != TEXT("gen")) continue;
		bool bFound = false;
		for (AActor* A : Generators())
			if (KeyOf(A) == FName(*F[1]))
			{
				HostSet(A, FCString::Atof(*F[2]), FCString::Atoi(*F[3]) != 0);
				bFound = true;
			}
		if (!bFound && F[1].StartsWith(TEXT("fitgen_"))) Later += Line + TEXT("\n");
	}
	PendingLoad = Later;
}
