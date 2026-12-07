// The water's sounds, played (DIWaterSound.h).
#include "Water/DIWaterSound.h"

#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "DeadIron.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "Sound/SoundAttenuation.h"
#include "Sim/Water/EstateWater.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Water/DIWaterSubsystem.h"

namespace DIWaterSoundDetail
{
// How loud Dead Iron's mixer levels come out here (its gains are into a master of about 0.25), as the
// recovery's sounds (Recovery/DIRecoverySound.cpp).
constexpr float Loudness = 2.5f;
// Dead Iron's CONFIG.audio: ambience.burn and layers.water.
constexpr float BurnGain = 0.5f, BurnRange = 140.f, BurnFloodK = 1.8f, BurnSwiftAt = 1.2f, BurnFarM = 45.f;
constexpr float WashGain = 0.32f, PlungeGain = 0.8f;
constexpr float LegsGain = 0.18f;      // a player's legs: a smaller wash than a truck's
constexpr float PlungeFrom = 1.0f;     // m/s into the water (Dead Iron's splash.plunge.speed)
constexpr float InWater = 0.04f;       // m over the foot before a wheel is in it (Dead Iron's)

// Heard round about, placed (the voices set their own level with distance, as Dead Iron's do: the burn
// by its fall; a truck's wash within 60 m).
USoundAttenuation* Placed(bool bOwnFall)
{
	static TWeakObjectPtr<USoundAttenuation> Kept[2];
	TWeakObjectPtr<USoundAttenuation>& K = Kept[bOwnFall ? 1 : 0];
	if (K.IsValid()) return K.Get();
	USoundAttenuation* A = NewObject<USoundAttenuation>(GetTransientPackage(), bOwnFall ? TEXT("DIWaterAmbiencePlaced") : TEXT("DIWaterWashPlaced"));
	A->AddToRoot();
	A->Attenuation.bSpatialize = true;
	A->Attenuation.bAttenuate = !bOwnFall;
	A->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
	A->Attenuation.AttenuationShapeExtents = FVector(400.f, 0.f, 0.f);
	A->Attenuation.FalloffDistance = 5600.f;
	K = A;
	return A;
}
} // namespace DIWaterSoundDetail
using namespace DIWaterSoundDetail;

// ---------------------------------------------------------------- the voice

UDIWaterVoice::UDIWaterVoice(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetSampleRate(Rate);
	NumChannels = 1;
	SoundGroup = SOUNDGROUP_Default;
	Duration = INDEFINITELY_LOOPING_DURATION;
	bLooping = true;
}

UDIWaterVoice* UDIWaterVoice::NewBurn(UObject* Outer)
{
	// (Named for the settings: "DIWaterAmbience" plays at the world's volume, Game/DISettings.cpp.)
	UDIWaterVoice* V = NewObject<UDIWaterVoice>(Outer, MakeUniqueObjectName(Outer, UDIWaterVoice::StaticClass(), TEXT("DIWaterAmbienceBurn")));
	V->bBurn = true;
	V->Burn.SetRecorded(Recorded());
	return V;
}

const DeadIronSim::FRecordedWater* UDIWaterVoice::Recorded()
{
	static const TUniquePtr<DeadIronSim::FRecordedWater> Loaded = []() {
		TUniquePtr<DeadIronSim::FRecordedWater> R = MakeUnique<DeadIronSim::FRecordedWater>();
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Water"));
		std::string Why;
		if (DeadIronSim::LoadRecordedWater(TCHAR_TO_UTF8(*Dir), *R, &Why)) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] water: recorded water read from %s"), *Dir); }
		else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] water: the recorded water is not all there (%s): %s"), *Dir, UTF8_TO_TCHAR(Why.c_str())); }
		if (!R->AnyBurn() && R->Wash.empty() && R->Plunges.empty()) R.Reset();
		return R;
	}();
	return Loaded.Get();
}

UDIWaterVoice* UDIWaterVoice::NewWash(UObject* Outer, uint32 Seed)
{
	UDIWaterVoice* V = NewObject<UDIWaterVoice>(Outer, MakeUniqueObjectName(Outer, UDIWaterVoice::StaticClass(), TEXT("DIWaterWash")));
	V->bBurn = false;
	V->Wash = DeadIronSim::FWashVoice(Rate, Seed);
	V->Wash.SetRecorded(Recorded());
	return V;
}

int32 UDIWaterVoice::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	OutAudio.SetNumUninitialized(NumSamples * int32(sizeof(int16)));
	int16* Out = reinterpret_cast<int16*>(OutAudio.GetData());
	Buf.SetNumUninitialized(NumSamples);
	const float Want = WantLevel.load();
	// (The burn's level eases as Dead Iron's does, 0.35 s; a wash eases inside its voice, so here quickly.)
	const float Ease = 1.f - FMath::Exp(-1.f / ((bBurn ? 0.35f : 0.02f) * float(Rate)));
	if (bBurn)
	{
		Burn.Set(Want > 0.0005f || Level > 0.0005f, BurnSwift.load(), BurnSpate.load(), BurnFar.load());
		Burn.Render(Buf.GetData(), NumSamples);
	}
	else
	{
		Wash.Set(WashSwash.load(), 1.0);
		const float P = PendingPlunge.exchange(0.f);
		if (P > 0.f) Wash.Plunge(P, PlungeLevel.load() / FMath::Max(Want, 0.05f));
		Wash.Render(Buf.GetData(), NumSamples);
	}
	for (int32 i = 0; i < NumSamples; i++)
	{
		Level += (Want - Level) * Ease;
		Out[i] = int16(FMath::Clamp(Buf[i] * Level * Loudness, -1.f, 1.f) * 32767.f);
	}
	return NumSamples;
}

// ---------------------------------------------------------------- the actor

ADIWaterSound::ADIWaterSound()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

float ADIWaterSound::Fall(float D, float Range)
{
	return FMath::Clamp(1.f - D / Range, 0.f, 1.f) / (1.f + D / 6.f);
}

float ADIWaterSound::BurnLevelAt(float D, float Current, float Width, float Flood)
{
	const float Swift = 0.45f + 0.55f * FMath::Clamp(Current / BurnSwiftAt, 0.f, 1.f);
	const float Size = 0.8f + 0.2f * FMath::Clamp(Width / 4.f, 0.f, 1.f);
	return Fall(D, BurnRange) * Swift * Size * (1.f + (BurnFloodK - 1.f) * FMath::Clamp(Flood, 0.f, 1.f));
}

void ADIWaterSound::EndPlay(const EEndPlayReason::Type Reason)
{
	for (TObjectPtr<UObject>& O : Kept)
		if (UAudioComponent* C = Cast<UAudioComponent>(O)) C->Stop();
	if (BurnComp) BurnComp->Stop();
	Super::EndPlay(Reason);
}

// The nearest burn's edge to the listener: where it is, how far, how swift, how big, how high.
void ADIWaterSound::FindBurn()
{
	BurnD = 1e9f;
	const UDIWaterSubsystem* Sub = UDIWaterSubsystem::Get(this);
	const DeadIronSim::FEstateWater* W = Sub ? Sub->Estate() : nullptr;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!W || !PC) return;
	FVector Ear, Front, Right;
	PC->GetAudioListenerPosition(Ear, Front, Right);
	const double X = Ear.X / 100.0, Z = Ear.Y / 100.0, Y = Ear.Z / 100.0;
	for (int S = 0; S < (int)W->Streams.size(); ++S)
	{
		const DeadIronSim::FWaterStream& St = W->Streams[S];
		const double Half = St.Width * 0.5;
		for (int P = 0; P + 1 < (int)St.X.size(); ++P)
		{
			// The nearest point on this stretch of its line.
			const double Ax = St.X[P], Az = St.Z[P], Bx = St.X[P + 1], Bz = St.Z[P + 1];
			const double Dx = Bx - Ax, Dz = Bz - Az, L2 = Dx * Dx + Dz * Dz;
			const double T = L2 > 1e-9 ? FMath::Clamp(((X - Ax) * Dx + (Z - Az) * Dz) / L2, 0.0, 1.0) : 0.0;
			const double Px = Ax + Dx * T, Pz = Az + Dz * T;
			const double Py = St.Water[P] + (St.Water[P + 1] - St.Water[P]) * T + W->StreamRise(S);
			const double Flat = FMath::Sqrt((X - Px) * (X - Px) + (Z - Pz) * (Z - Pz));
			const double D = FMath::Max(0.0, FMath::Sqrt(FMath::Square(FMath::Max(0.0, Flat - Half)) + FMath::Square(Y - Py)));
			if (D >= BurnD) continue;
			BurnD = (float)D;
			// Its edge towards the listener, on the water.
			const double Ex = Flat > Half ? Px + (X - Px) * Half / Flat : X, Ez = Flat > Half ? Pz + (Z - Pz) * Half / Flat : Z;
			BurnAt = FVector(Ex * 100.0, Ez * 100.0, Py * 100.0);
			BurnCurrent = (float)W->DesignCurrent(S, P) * (1.f + 1.5f * (float)W->StreamFlood(S));
			BurnWidth = (float)St.Width;
			BurnFlood = (float)W->StreamFlood(S);
		}
	}
}

ADIWaterSound::FVoice& ADIWaterSound::VoiceFor(AActor* A, bool bTruck)
{
	FVoice& V = Voices.FindOrAdd(A);
	if (!V.Voice)
	{
		V.Voice = UDIWaterVoice::NewWash(this, NextSeed++);
		V.Comp = UGameplayStatics::SpawnSoundAttached(V.Voice, A->GetRootComponent(), NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
			false, 1.f, 1.f, 0.f, Placed(false), nullptr, false);
		Kept.Add(V.Voice);
		if (V.Comp) Kept.Add(V.Comp);
	}
	return V;
}

void ADIWaterSound::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const DeadIronSim::IWater* Water = UDIWaterSubsystem::WaterOf(this);
	if (!Water) return;
	const double Dt = FMath::Clamp<double>(DeltaSeconds, 1e-4, 0.1);
	const double Now = GetWorld()->GetTimeSeconds();

	// The burn: placed at the nearest one's edge, looked for 4 times a second.
	if (Now >= NextLook)
	{
		NextLook = Now + 0.25;
		FindBurn();
	}
	const float Burn = BurnD < BurnRange ? BurnGain * BurnLevelAt(BurnD, BurnCurrent, BurnWidth, BurnFlood) : 0.f;
	if (Burn > 0.0005f && !BurnComp)
	{
		BurnVoice = UDIWaterVoice::NewBurn(this);
		BurnComp = UGameplayStatics::SpawnSoundAtLocation(this, BurnVoice, BurnAt, FRotator::ZeroRotator, 1.f, 1.f, 0.f, Placed(true), nullptr, false);
	}
	if (BurnVoice) BurnVoice->SetBurn(Burn, FMath::Min(1.f, BurnCurrent / BurnSwiftAt), BurnFlood, FMath::Clamp(BurnD / BurnFarM, 0.f, 1.f));
	if (BurnComp) BurnComp->SetWorldLocation(BurnAt);
	LastBurn = Burn;

	TSet<TWeakObjectPtr<AActor>> Seen;
	DeadIronSim::WaterHere H;
	// Each truck: the wash round her wheels, a plunge as one runs in fast.
	if (const UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		for (const TObjectPtr<ADITruck>& T : Trucks->AllTrucks())
		{
			if (!IsValid(T)) continue;
			const TArray<FDIDrawnWheel>& Ws = T->Wheels();
			const float Speed = T->GetVelocity().Size() / 100.f;
			float Swash = 0.f, Plunge = 0.f;
			bool bAny = false;
			for (const FDIDrawnWheel& Wh : Ws) bAny |= Wh.WaterDepth > InWater;
			if (!bAny && !Voices.Contains(T.Get())) continue;
			Seen.Add(T.Get());
			FVoice& V = VoiceFor(T.Get(), true);
			V.Depth.SetNum(Ws.Num());
			for (int32 K = 0; K < Ws.Num(); ++K)
			{
				const FDIDrawnWheel& Wh = Ws[K];
				const float D = Wh.WaterDepth;
				if (D > InWater)
				{
					const float Going = FMath::Max(Speed, FMath::Abs(Wh.Slip));
					Swash += D * Going;
					if (V.Depth[K] <= InWater && Speed > PlungeFrom) Plunge = FMath::Max(Plunge, FMath::Min(1.f, D * Speed / 1.2f));
				}
				V.Depth[K] = D;
			}
			if (V.Voice) V.Voice->SetWash(Swash, WashGain);
			if (Plunge > 0.f && V.Voice)
			{
				V.Voice->Plunge(Plunge, PlungeGain);
				++PlungeCount;
			}
			MostSwash = FMath::Max(MostSwash, Swash);
			V.Quiet = Swash > 0.f ? 0.f : V.Quiet + (float)Dt;
		}

	// Players wading: their legs; a plunge jumping in.
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		ACharacter* C = *It;
		const float Half = C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		const FVector Feet = C->GetActorLocation() - FVector(0, 0, Half);
		float D = 0.f;
		if (Water->At(Feet.X / 100.0, Feet.Y / 100.0, H)) D = (float)FMath::Max(0.0, H.Surface - Feet.Z / 100.0);
		if (D <= 0.05f && !Voices.Contains(C)) continue;
		Seen.Add(C);
		FVoice& V = VoiceFor(C, false);
		V.Depth.SetNum(1);
		const FVector Vel = C->GetVelocity() / 100.f;
		const float Swash = D > 0.05f ? FMath::Min(D, 0.8f) * (0.3f + (float)Vel.Size2D()) : 0.f;
		if (V.Voice) V.Voice->SetWash(Swash, LegsGain);
		if (V.Voice && V.Depth[0] <= 0.05f && D > 0.15f && Vel.Z < -1.5f)
		{
			V.Voice->Plunge(FMath::Min(1.f, D * -Vel.Z / 1.2f), PlungeGain * 0.6f);
			++PlungeCount;
		}
		V.Depth[0] = D;
		V.Quiet = Swash > 0.f ? 0.f : V.Quiet + (float)Dt;
	}

	// Voices with nothing to say for 2 s (out of the water, the plunge long done), or whose truck or
	// player has gone, stop.
	for (auto It = Voices.CreateIterator(); It; ++It)
	{
		FVoice& V = It.Value();
		if (It.Key().IsValid() && Seen.Contains(It.Key()) && V.Quiet < 2.f) continue;
		if (V.Comp)
		{
			V.Comp->Stop();
			V.Comp->DestroyComponent();
		}
		Kept.Remove(V.Voice);
		Kept.Remove(V.Comp);
		It.RemoveCurrent();
	}
}
