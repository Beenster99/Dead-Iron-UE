#include "Lights/DIWorkLightSubsystem.h"

#include "DeadIron.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Charger/DIBatteryCharger.h"
#include "Bench/DIAirCompressor.h"
#include "Game/DICharacter.h"
#include "Lights/DIWorkLight.h"
#include "Lights/DIWorkLightHands.h"
#include "Lights/DIWorkLightTest.h"
#include "Lights/DIWorkPower.h"
#include "Game/DISaveGames.h"
#include "Vehicle/DITruck.h"
#include "Lights/Power.h"
#include "Lights/WorkLights.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Net/DISession.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/SimJson.h"

UDIWorkLightSubsystem* UDIWorkLightSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIWorkLightSubsystem>() : nullptr;
}

bool UDIWorkLightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIWorkLightSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIWorkLightSubsystem, STATGROUP_Tickables); }

bool UDIWorkLightSubsystem::Wanted()
{
	if (!UDISession::IsTestRun()) return true;
	const TCHAR* Cmd = FCommandLine::Get();
	FString Shots;
	return FParse::Param(Cmd, TEXT("DIWorkLightTest")) || FParse::Value(Cmd, TEXT("DIHelpShots="), Shots) || FParse::Param(Cmd, TEXT("DIHelpShots"))
		|| FParse::Param(Cmd, TEXT("DIPropCheck")) || FParse::Value(Cmd, TEXT("DILightRef="), Shots);   // (the lighting's reference moments: the shed at night with its work light)
}

FString UDIWorkLightSubsystem::MapOf(const UWorld* World)
{
	if (!World) return FString();
	return UWorld::RemovePIEPrefix(World->GetPackage()->GetName());
}

void UDIWorkLightSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	UDISaveGames::RegisterSection(TEXT("worklights"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDIWorkLightSubsystem* Sub = Get(W))
			{
				const FTCHARToUTF8 T(*Sub->SaveText());
				Bytes.Append(reinterpret_cast<const uint8*>(T.Get()), T.Length());
			}
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDIWorkLightSubsystem* Sub = Get(W))
			{
				const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
				Sub->HostLoad(FString(T.Length(), T.Get()));
			}
		});
}

void UDIWorkLightSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADIWorkLight::Kinds();   // (read now, not on the first look)
	ADIWorkPower::Rules();
	if (InWorld.GetNetMode() == NM_Client) return;
	// The level's power: the shed's sockets and its generator (every level; it costs nothing without lights).
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	InWorld.SpawnActor<ADIWorkPower>(ADIWorkPower::StaticClass(), FTransform::Identity, SP);
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) Arrived.Add(*It);
	ADIWorkLightTest::StartIfAsked(&InWorld);
}

void UDIWorkLightSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIWorkLightSubsystem::Tick(float)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	// (On the first tick, once the level's floors are all there.)
	// In a game they are the shed's "Work lights" upgrade (Data/Upgrades/upgrades.json): stood once the team
	// owns it, a saved game's too. A hands-off test run has them from the start, as its checks expect.
	if (!bStood)
	{
		const UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(this);
		if (!Wanted()) bStood = true;
		else if (UDISession::IsTestRun() || (Up && Up->Owns(TEXT("work_lights"))))
			bStood = StandLights(*W);
	}
	if (bPlugForShots) PlugInForShots();
	if (!PendingLoad.IsEmpty() && (bStood || !bPowerLoaded))
	{
		const FString T = MoveTemp(PendingLoad);
		PendingLoad.Reset();
		HostLoad(T);
	}
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
	{
		ADICharacter* P = Cast<ADICharacter>(A.Get());
		if (!P) continue;
		// (The battery charger's hands ride along here: one more left-click area on every player, Charger/.)
		if (!P->FindComponentByClass<UDIChargerHands>())
		{
			UDIChargerHands* Ch = NewObject<UDIChargerHands>(P, TEXT("ChargerHands"));
			P->AddInstanceComponent(Ch);
			Ch->RegisterComponent();
		}
		// (And the compressor's: its plug, switch and the impact wrench's hose, Bench/.)
		if (!P->FindComponentByClass<UDIBenchHands>())
		{
			UDIBenchHands* Bh = NewObject<UDIBenchHands>(P, TEXT("BenchHands"));
			P->AddInstanceComponent(Bh);
			Bh->RegisterComponent();
		}
		if (P->FindComponentByClass<UDIWorkLightHands>()) continue;
		UDIWorkLightHands* H = NewObject<UDIWorkLightHands>(P, TEXT("WorkLightHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

bool UDIWorkLightSubsystem::StandLights(UWorld& World)
{
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Lights/placed.json"));
	DeadIronSim::Json J;
	DeadIronLights::Placed Placed;
	std::string Err;
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) || !DeadIronLights::ReadPlaced(J, Placed, &Err))
	{
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] work lights: can't read %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		return true;
	}
	const FString Map = MapOf(&World);
	const std::vector<DeadIronLights::Spot>* Spots = Placed.Of(TCHAR_TO_UTF8(*Map));
	if (!Spots)
	{
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: none on %s"), *Map);
		return true;
	}
	// On the shed's real floor (0.5.2: ordered lights stood in the air, the planned height off the level's
	// floor, or on a bench or shelf bought since). Waited for a while, as the level streams in.
	const double Now = World.GetTimeSeconds();
	if (StandWaitFrom < 0.0) StandWaitFrom = Now;
	const ADIWorkPower* Pw = ADIWorkPower::Find(&World);
	double Floor = 0.0;
	const bool bFloor = Pw && Pw->ShedFloor(Floor);
	if (!bFloor && Now - StandWaitFrom < 10.0) return false;
	if (!bFloor) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: the shed's floor wasn't found; they stand where planned")); }
	// The help's pictures show them lit (plugged into the wall).
	FString Shots;
	const bool bOn = FParse::Value(FCommandLine::Get(), TEXT("DIHelpShots="), Shots) || FParse::Param(FCommandLine::Get(), TEXT("DIHelpShots"))
		|| FParse::Value(FCommandLine::Get(), TEXT("DILightRef="), Shots);
	for (const DeadIronLights::Spot& S : *Spots)
	{
		// (A baked map's shed is carried to its own yard at load: its lights with it.)
		double X = S.X, Y = S.Y, Z = S.Z, Yaw = S.Yaw;
		ADIWorkPower::CarryToYard(&World, X, Y, Z, Yaw);
		FVector At(X, Y, bFloor ? Floor : Z);
		// Down onto the floor from a little over it (not from over a bench's top), the found floor if it misses.
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightStand), false);
		if (World.LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 30), At - FVector(0, 0, 60), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) At.Z = Hit.ImpactPoint.Z;
		At.Z += ADIWorkLight::FloorLift;
		if (ADIWorkLight* L = ADIWorkLight::SpawnKind(&World, FName(UTF8_TO_TCHAR(S.Kind.c_str())), At, float(Yaw)))
		{
			// Clear of the shed's things (benches, racks: bought since placed.json was made).
			const FVector Clear = ClearSpot(World, L, At, float(Yaw));
			if (!Clear.Equals(At, 1.0))
			{
				UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: the %s's place is taken; it stands %.0f cm off it"), *L->Label(), FVector::Dist2D(Clear, At));
				L->HostLay(Clear, float(Yaw));
			}
			Stood.Add(L);
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: the %s stands at %s"), *L->Label(), *L->GetActorLocation().ToCompactString());
		}
	}
	bPlugForShots = bOn;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %d on %s"), Stood.Num(), *Map);
	return true;
}

FVector UDIWorkLightSubsystem::ClearSpot(UWorld& World, ADIWorkLight* L, const FVector& At, float Yaw)
{
	UStaticMeshComponent* Body = L ? L->BodyMesh() : nullptr;
	if (!Body || !Body->GetStaticMesh()) return At;
	const ADIWorkPower* Pw = ADIWorkPower::Find(&World);
	FComponentQueryParams Q(SCENE_QUERY_STAT(DIWorkLightClear), L);
	FCollisionObjectQueryParams Objs;
	Objs.AddObjectTypesToQuery(ECC_WorldStatic);
	Objs.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objs.AddObjectTypesToQuery(ECC_PhysicsBody);
	const FQuat Rot = FRotator(0.f, Yaw, 0.f).Quaternion();
	auto Free = [&](const FVector& P)
	{
		if (Pw && !Pw->InShed(P + FVector(0, 0, 10))) return false;
		TArray<FOverlapResult> Hits;
		// (3 cm up: a hull that reaches the floor's plane doesn't count the floor as in the way; build 14's
		// tripod found no clear floor anywhere.)
		World.ComponentOverlapMulti(Hits, Body, P + FVector(0, 0, 3), Rot, Q, Objs);
		for (const FOverlapResult& H : Hits)
			if (H.GetActor() != L && H.Component.IsValid() && H.Component->IsCollisionEnabled()) return false;
		return true;
	};
	if (Free(At)) return At;
	// Rings out from it, 25 cm apart, to 2.5 m.
	for (int32 Ring = 1; Ring <= 10; ++Ring)
	{
		const int32 N = 8 * Ring;
		for (int32 I = 0; I < N; ++I)
		{
			const float A = 2.f * PI * float(I) / float(N);
			const FVector P = At + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * (25.f * float(Ring));
			if (Free(P)) return P;
		}
	}
	UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: no clear floor near %s for the %s"), *At.ToCompactString(), *L->Label());
	return At;
}

void UDIWorkLightSubsystem::PlugInForShots()
{
	ADIWorkPower* Pw = ADIWorkPower::Find(GetWorld());
	if (!Pw || Pw->NumSockets() == 0) return;
	bPlugForShots = false;
	for (ADIWorkLight* L : Lights())
	{
		int32 Best = -1;
		float BestD = TNumericLimits<float>::Max();
		for (int32 S = 0; S < Pw->NumSockets(); ++S)
		{
			FVector At;
			FRotator Rot;
			int32 Outlet;
			FString Why;
			if (!Pw->SocketOutlet(S, 0, At, Rot) || !Pw->CanPlug(L, S, nullptr, Outlet, Why)) continue;
			const float D = FVector::Dist(At, L->LeadOut());
			if (D < BestD) { BestD = D; Best = S; }
		}
		int32 Outlet = 0;
		FString Why;
		if (Best >= 0 && Pw->CanPlug(L, Best, nullptr, Outlet, Why))
		{
			L->HostPlugWall(Best, Outlet);
			L->HostFeed(nullptr, true);
			L->HostSwitch(true);
		}
	}
}

TArray<ADIWorkLight*> UDIWorkLightSubsystem::Lights() const
{
	TArray<ADIWorkLight*> Out;
	for (const TWeakObjectPtr<ADIWorkLight>& L : Stood)
		if (L.IsValid()) Out.Add(L.Get());
	return Out;
}

// ---- the save ----

FString UDIWorkLightSubsystem::SaveText() const
{
	// One light a line: "light <kind> x y z yaw tilt on riding plug socket outlet generator" (in the order they were
	// stood; plug: DeadIronLights::EPlugAt, a plug in someone's hand saved coiled; generator: its actor's name, or
	// "-"; then, since 0.12.0, "pan mast packed": a mast light's lamps turned, wound up its mast, and whether it is
	// folded up), then the generators. (Saves before 0.5.3 end at riding: their plugs coiled.)
	FString Out;
	for (const TWeakObjectPtr<ADIWorkLight>& W : Stood)
	{
		const ADIWorkLight* L = W.Get();
		if (!L) continue;
		const FVector P = L->GetActorLocation();
		uint8 Plug = L->PlugAt();
		if (Plug == uint8(DeadIronLights::EPlugAt::Hand)) Plug = uint8(DeadIronLights::EPlugAt::Coiled);
		const AActor* Gen = Plug == uint8(DeadIronLights::EPlugAt::Generator) ? L->PlugGenerator() : nullptr;
		Out += FString::Printf(TEXT("light %s %.1f %.1f %.1f %.2f %.1f %d %d %d %d %d %s %.1f %.1f %d\n"), *L->Kind().ToString(), P.X, P.Y, P.Z,
			L->GetActorRotation().Yaw, L->TiltDeg(), L->IsOn() ? 1 : 0, L->RidesOn() ? 1 : 0,
			int32(Plug), L->PlugSocket(), L->PlugOutlet(), Gen ? *Gen->GetName() : TEXT("-"), L->PanDeg(), L->MastCm(), L->IsPacked() ? 1 : 0);
	}
	if (const ADIWorkPower* Pw = ADIWorkPower::Find(GetWorld())) Out += Pw->SaveText();
	return Out;
}

void UDIWorkLightSubsystem::HostLoad(const FString& Text)
{
	UWorld* W = GetWorld();
	if (!W) return;
	// The generators' tanks now (ADIWorkPower waits for its generator itself).
	if (!bPowerLoaded)
		if (ADIWorkPower* Pw = ADIWorkPower::Find(W))
		{
			bPowerLoaded = true;
			Pw->HostLoad(Text);
		}
	// The lights once they stand (the team owns them once its upgrades are loaded, or they never stand).
	if (!bStood || !bPowerLoaded)
	{
		PendingLoad = Text;
		return;
	}
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	TArray<ADIWorkLight*> Free = Lights();
	int32 N = 0;
	for (const FString& Line : Lines)
	{
		TArray<FString> F;
		Line.ParseIntoArrayWS(F);
		if ((F.Num() != 9 && F.Num() != 13 && F.Num() != 16) || F[0] != TEXT("light")) continue;
		const FName Kind(*F[1]);
		ADIWorkLight** Hit = Free.FindByPredicate([Kind](const ADIWorkLight* L) { return L->Kind() == Kind; });
		if (!Hit) continue;
		ADIWorkLight* L = *Hit;
		Free.Remove(L);
		const FVector At(FCString::Atof(*F[2]), FCString::Atof(*F[3]), FCString::Atof(*F[4]));
		const float Yaw = FCString::Atof(*F[5]);
		L->HostSetTilt(FCString::Atof(*F[6]));
		if (F.Num() == 16)
		{
			L->HostSetMast(FCString::Atof(*F[13]), FCString::Atof(*F[14]));
			L->HostPack(FCString::Atoi(*F[15]) != 0);
		}
		L->HostSwitch(FCString::Atoi(*F[7]) != 0, true);
		// On a truck when saved: back on her (she's back where she was saved), else on the ground there.
		ADITruck* T = nullptr;
		if (FCString::Atoi(*F[8]) != 0)
		{
			FHitResult Hit2;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightLoadSave), false, L);
			if (W->LineTraceSingleByChannel(Hit2, At + FVector(0, 0, 30), At - FVector(0, 0, 60), ECC_Visibility, Q)) T = Cast<ADITruck>(Hit2.GetActor());
		}
		if (T) L->HostLoadOn(T, At, Yaw);
		else L->HostLay(At, Yaw);
		// Its plug back where it was (ADIWorkPower's next step powers it, or pulls it out if it can't reach).
		L->HostCoil();
		const int32 Plug = F.Num() >= 13 && !L->IsPacked() ? FCString::Atoi(*F[9]) : 0;
		if (!T && Plug == int32(DeadIronLights::EPlugAt::Wall)) L->HostPlugWall(FCString::Atoi(*F[10]), FCString::Atoi(*F[11]));
		else if (!T && Plug == int32(DeadIronLights::EPlugAt::Generator))
			if (const ADIWorkPower* Pw = ADIWorkPower::Find(W))
				for (AActor* G : Pw->Generators())
					if (G->GetName() == F[12]) L->HostPlugGenerator(G, FCString::Atoi(*F[11]));
		++N;
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %d back where they were saved"), N);
}
