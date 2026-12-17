// The ripples round the action, drawn (DIWaterRipples.h).
#include "Water/DIWaterRipples.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Water/DIWaterBodies.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Water/DIWaterSubsystem.h"
#include "Weather/DIWeather.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIRipples, Log, All);

namespace DIRipples
{
const double TyreRadius = 0.3;      // m, a wheel's footprint in the water
const double LegsRadius = 0.25;     // m, a player's two legs
const double MinDepth = 0.03;       // m of water before anything ripples
const double FollowSlack = 6.0;     // m the focus may wander from the middle before the field moves
const double FocusReach = 120.0;    // m from the camera: a wader further off isn't worth the field
const double FordReach = 80.0;      // m from the camera: a ford nearer than this gets the field
} // namespace DIRipples

ADIWaterRipples::ADIWaterRipples()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the trucks and players have moved this frame.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

ADIWaterRipples* ADIWaterRipples::Find(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<ADIWaterRipples> It(World); It; ++It) return *It;
	return nullptr;
}

void ADIWaterRipples::BeginPlay()
{
	Super::BeginPlay();
	Field = MakeUnique<DeadIronSim::FRippleField>();
	const int32 N = Field->N();
	Texture = UTexture2D::CreateTransient(N, N, PF_FloatRGBA, TEXT("DIWaterRipples"));
	if (Texture)
	{
		Texture->SRGB = false;
		Texture->Filter = TF_Bilinear;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->CompressionSettings = TC_HDR;
		Texture->NeverStream = true;
		Texture->UpdateResource();
	}
}

void ADIWaterRipples::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bRunning) Running.Wait();
	bRunning = false;
	Super::EndPlay(Reason);
}

void ADIWaterRipples::AddDrop(const FVector& At, float RadiusM, float HeightM)
{
	Drops.Add({UDIWaterSubsystem::SimX(At), UDIWaterSubsystem::SimZ(At), (double)RadiusM, (double)HeightM});
}

FVector ADIWaterRipples::FieldCentre() const
{
	if (!Field) return FVector::ZeroVector;
	const double H = 0.5 * Field->Size();
	return FVector((PackedX0 + H) * 100.0, (PackedZ0 + H) * 100.0, 0.0);
}

float ADIWaterRipples::HeightAt(const FVector& At) const
{
	if (!Field || !bHavePacked || Packed.empty()) return 0.f;
	const int32 N = Field->N();
	const double C = Field->Config().Cell;
	const int32 I = FMath::FloorToInt32((UDIWaterSubsystem::SimX(At) - PackedX0) / C);
	const int32 J = FMath::FloorToInt32((UDIWaterSubsystem::SimZ(At) - PackedZ0) / C);
	if (I < 0 || J < 0 || I >= N || J >= N) return 0.f;
	return Packed[((size_t)J * N + I) * 4];
}

void ADIWaterRipples::FindWaterMeshes()
{
	// The water's meshes are always loaded (never streamed): give each of its two materials one
	// dynamic instance, shared by every mesh that uses it.
	TMap<UMaterialInterface*, UMaterialInstanceDynamic*> ByBase;
	int32 Meshes = 0;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<UStaticMeshComponent*> Comps(*It);
		for (UStaticMeshComponent* C : Comps)
		{
			for (int32 S = 0; S < C->GetNumMaterials(); ++S)
			{
				UMaterialInterface* M = C->GetMaterial(S);
				if (!M) continue;
				if (UMaterialInstanceDynamic* Already = Cast<UMaterialInstanceDynamic>(M))
				{
					if (Mids.Contains(Already)) continue;
					M = Already->Parent;
				}
				const FString Name = M ? M->GetName() : FString();
				if (Name != TEXT("MI_Burn") && Name != TEXT("MI_Sea")) continue;
				UMaterialInstanceDynamic*& Mid = ByBase.FindOrAdd(M);
				if (!Mid)
				{
					Mid = UMaterialInstanceDynamic::Create(M, this);
					Mid->SetTextureParameterValue(TEXT("Ripples"), Texture);
					Mid->SetScalarParameterValue(TEXT("RippleOn"), 0.f);
					Mids.Add(Mid);
				}
				C->SetMaterial(S, Mid);
				WaterComps.AddUnique(C);
				++Meshes;
			}
		}
	}
	// The Water plugin's sea, lochs and rivers: each body's own dynamic material takes the ripples too.
	int32 Bodies = 0;
	if (ADIWaterBodies* WB = ADIWaterBodies::Find(this))
	{
		for (UMaterialInstanceDynamic* Mid : WB->WaterMids())
		{
			if (!Mid || Mids.Contains(Mid)) continue;
			Mid->SetTextureParameterValue(TEXT("Ripples"), Texture);
			Mid->SetScalarParameterValue(TEXT("RippleOn"), 0.f);
			Mids.Add(Mid);
		}
		Bodies = WB->BodyCount();
	}
	bMeshesDone = Meshes > 0 || Bodies > 0;
	UE_LOG(LogDIRipples, Log, TEXT("ripples: %d water meshes and %d Water plugin bodies share %d dynamic materials"), Meshes, Bodies, Mids.Num());
}

bool ADIWaterRipples::ChooseFocus(FVector& Out) const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return false;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const DeadIronSim::IWater* Water = UDIWaterSubsystem::WaterOf(this);
	if (!Water) return false;
	double Best = DIRipples::FocusReach * 100.0;
	bool bFound = false;
	DeadIronSim::WaterHere H;
	auto Consider = [&](const FVector& P) {
		const double D = FVector::Dist2D(P, Eye);
		if (D >= Best) return;
		if (!Water->At(UDIWaterSubsystem::SimX(P), UDIWaterSubsystem::SimZ(P), H)) return;
		if (H.Surface - P.Z / 100.0 < DIRipples::MinDepth) return;
		Best = D;
		Out = P;
		bFound = true;
	};
	if (const UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		for (const TObjectPtr<ADITruck>& T : Trucks->AllTrucks())
			if (IsValid(T))
				for (const FDIDrawnWheel& W : T->Wheels()) Consider(W.Foot);
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const ACharacter* C = *It;
		const float Half = C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		Consider(C->GetActorLocation() - FVector(0, 0, Half));
	}
	if (bFound) return true;
	// Nobody in the water: the ford nearest the camera, if one is near (its still water, rain rings, current).
	if (const UDIWaterSubsystem* S = UDIWaterSubsystem::Get(this))
		if (const DeadIronSim::FEstateWater* E = S->Estate())
		{
			double BestF = DIRipples::FordReach * 100.0;
			for (const DeadIronSim::FWaterFord& F : E->Fords)
			{
				const FVector P(F.X * 100.0, F.Z * 100.0, F.Water * 100.0);
				const double D = FVector::Dist(P, Eye);
				if (D < BestF) BestF = D, Out = P, bFound = true;
			}
		}
	return bFound;
}

void ADIWaterRipples::GatherMovers(double Dt)
{
	const DeadIronSim::IWater* Water = UDIWaterSubsystem::WaterOf(this);
	if (!Water || Dt <= 0) return;
	DeadIronSim::WaterHere H;
	TSet<TWeakObjectPtr<AActor>> Seen;
	auto Feet = [&](AActor* A, int32 K, const FVector& P, double R) {
		TArray<FVector>& Last = LastFeet.FindOrAdd(A);
		if (Last.Num() <= K) Last.SetNum(K + 1), Last[K] = P;
		const FVector V = (P - Last[K]) / (100.0 * Dt);   // m/s
		Last[K] = P;
		if (V.SizeSquared2D() > 400.0) return;   // a teleport, not a wade
		const double X = UDIWaterSubsystem::SimX(P), Z = UDIWaterSubsystem::SimZ(P);
		if (!Field->Inside(X, Z) || !Water->At(X, Z, H)) return;
		const double D = H.Surface - P.Z / 100.0;
		if (D < DIRipples::MinDepth) return;
		Moves.Add({X, Z, V.X, V.Y, R, FMath::Min(D, 1.2)});
	};
	if (const UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		for (const TObjectPtr<ADITruck>& T : Trucks->AllTrucks())
		{
			if (!IsValid(T)) continue;
			Seen.Add(T.Get());
			const TArray<FDIDrawnWheel>& Ws = T->Wheels();
			for (int32 K = 0; K < Ws.Num(); ++K) Feet(T.Get(), K, Ws[K].Foot, DIRipples::TyreRadius);
		}
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		ACharacter* C = *It;
		Seen.Add(C);
		const float Half = C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		Feet(C, 0, C->GetActorLocation() - FVector(0, 0, Half), DIRipples::LegsRadius);
	}
	for (auto It = LastFeet.CreateIterator(); It; ++It)
		if (!It.Key().IsValid() || !Seen.Contains(It.Key())) It.RemoveCurrent();

	// Rain on the water: small drops over the field, as many as it is raining hard.
	const ADIWeather* Weather = ADIWeather::Get(this);
	const double Rain = Weather ? Weather->Rain01Here() : 0.0;   // ([L4] the rain where the camera is)
	RainCarry += Rain * 260.0 * Dt;
	const double S = Field->Size();
	while (RainCarry >= 1.0)
	{
		RainCarry -= 1.0;
		Drops.Add({Field->OriginX() + Rand.FRand() * S, Field->OriginZ() + Rand.FRand() * S, 0.1, -0.004});
	}
}

void ADIWaterRipples::Upload()
{
	if (!Texture || Packed.empty()) return;
	const int32 N = Field->N();
	// Half floats, handed to the render thread (which frees them).
	FFloat16* Data = new FFloat16[(size_t)N * N * 4];
	for (size_t K = 0; K < Packed.size(); ++K) Data[K] = FFloat16(Packed[K]);
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, N, N);
	Texture->UpdateTextureRegions(0, 1, Region, N * 4 * sizeof(FFloat16), 4 * sizeof(FFloat16), reinterpret_cast<uint8*>(Data),
		[](uint8* Src, const FUpdateTextureRegion2D* Regions) {
			delete[] reinterpret_cast<FFloat16*>(Src);
			delete Regions;
		});
	const float Size = (float)(Field->Size() * 100.0);
	for (UMaterialInstanceDynamic* Mid : Mids)
	{
		Mid->SetScalarParameterValue(TEXT("RippleX0"), (float)(PackedX0 * 100.0));
		Mid->SetScalarParameterValue(TEXT("RippleY0"), (float)(PackedZ0 * 100.0));
		Mid->SetScalarParameterValue(TEXT("RippleSize"), Size);
		Mid->SetScalarParameterValue(TEXT("RippleOn"), bDrawn ? 1.f : 0.f);
	}
}

void ADIWaterRipples::SetRipplesDrawn(bool bShow)
{
	bDrawn = bShow;
	if (bOn)
		for (UMaterialInstanceDynamic* Mid : Mids) Mid->SetScalarParameterValue(TEXT("RippleOn"), bDrawn ? 1.f : 0.f);
}

void ADIWaterRipples::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Field) return;
	// Last frame's step: hand it to the water.
	if (bRunning)
	{
		Running.Wait();
		bRunning = false;
		bHavePacked = true;
		Upload();
	}
	const DeadIronSim::IWater* Water = UDIWaterSubsystem::WaterOf(this);
	if (!Water) return;
	if (!bMeshesDone && GetWorld()->GetTimeSeconds() > NextMeshLook)
	{
		FindWaterMeshes();
		NextMeshLook = GetWorld()->GetTimeSeconds() + 5.0;
	}
	FVector Focus;
	if (!ChooseFocus(Focus))
	{
		if (bOn)
			for (UMaterialInstanceDynamic* Mid : Mids) Mid->SetScalarParameterValue(TEXT("RippleOn"), 0.f);
		bOn = false;
		Moves.Reset();
		Drops.Reset();
		return;
	}
	const double Dt = FMath::Clamp<double>(DeltaSeconds, 1e-4, 0.05);
	// Move the field (in whole metres) when the focus has wandered from its middle.
	const double Fx = UDIWaterSubsystem::SimX(Focus), Fz = UDIWaterSubsystem::SimZ(Focus);
	const double Half = 0.5 * Field->Size();
	const bool bFirst = !bOn;
	const bool bMove = bFirst || FMath::Abs(Fx - (Field->OriginX() + Half)) > DIRipples::FollowSlack ||
		FMath::Abs(Fz - (Field->OriginZ() + Half)) > DIRipples::FollowSlack;
	bOn = true;
	GatherMovers(Dt);
	TArray<FMove> M = MoveTemp(Moves);
	TArray<FDropIn> D = MoveTemp(Drops);
	Moves.Reset();
	Drops.Reset();
	const double Px = FMath::RoundToDouble(Fx), Pz = FMath::RoundToDouble(Fz);
	// The step runs on a worker while the game draws this frame; the next tick picks it up. (It reads
	// the water, which only its floods change, on the game thread between steps.)
	Running = UE::Tasks::Launch(UE_SOURCE_LOCATION, [this, M = MoveTemp(M), D = MoveTemp(D), bMove, bFirst, Px, Pz, Water, Dt]() {
		if (bMove) Field->Place(Px, Pz);
		if (bFirst) Field->SetWater(Water);   // (all of it asked of the water once, where it now is)
		for (const FDropIn& Q : D) Field->Drop(Q.X, Q.Z, Q.R, Q.H);
		for (const FMove& Q : M) Field->Mover(Q.X, Q.Z, Q.Vx, Q.Vz, Q.R, Q.D, Dt);
		Field->Step(Dt);
		Field->Pack(Packed);
		PackedX0 = Field->OriginX();
		PackedZ0 = Field->OriginZ();
		Energy = Field->Energy();
	});
	bRunning = true;
}

void ADIWaterRipples::SetWaterShown(bool bShown)
{
	if (!bMeshesDone) FindWaterMeshes();
	for (const TWeakObjectPtr<UStaticMeshComponent>& C : WaterComps)
		if (C.IsValid()) C->SetVisibility(bShown);
	if (ADIWaterBodies* WB = ADIWaterBodies::Find(this)) WB->SetShown(bShown);
}
