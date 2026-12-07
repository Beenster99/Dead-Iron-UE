#include "Game/DIAcoustics.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Lights/DIWorkPower.h"
#include "Sound/ReverbEffect.h"
#include "Vehicle/DITruck.h"

namespace
{
const FName RoomTag(TEXT("DIRoom"));
constexpr float Settle = 0.3f;   // s in a room before it is heard as that room
constexpr float Fade = 0.5f;     // s to fade from one room's reverb to the next

struct FRoomVerb
{
	float Density, Diffusion, Gain, GainHF, Decay, DecayHF, Refl, ReflDelay, Late, LateDelay, Volume;
};
// The shed: a tall barn of corrugated steel on a concrete floor, a long bright tail with early slap off the walls.
// The cab: a small steel box, a short tight ring. Outdoors: open ground and trees, a faint late wash, no slap.
const FRoomVerb Shed{0.9f, 0.6f, 0.32f, 0.6f, 1.8f, 0.7f, 0.5f, 0.012f, 1.3f, 0.02f, 0.7f};
const FRoomVerb Cab{1.0f, 1.0f, 0.32f, 0.8f, 0.25f, 0.6f, 1.2f, 0.002f, 0.5f, 0.003f, 0.5f};
const FRoomVerb Outdoors{0.3f, 0.3f, 0.32f, 0.3f, 0.9f, 0.4f, 0.05f, 0.07f, 0.3f, 0.05f, 0.35f};

const FRoomVerb& VerbOf(EDIRoom R) { return R == EDIRoom::Shed ? Shed : (R == EDIRoom::Cab ? Cab : Outdoors); }
} // namespace

UDIAcoustics* UDIAcoustics::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIAcoustics>() : nullptr;
}

bool UDIAcoustics::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIAcoustics::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIAcoustics, STATGROUP_Tickables); }

void UDIAcoustics::Deinitialize()
{
	if (UWorld* W = GetWorld(); W && Now != EDIRoom::None) UGameplayStatics::DeactivateReverbEffect(W, RoomTag);
	Super::Deinitialize();
}

EDIRoom UDIAcoustics::Where() const
{
	UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->IsLocalController()) return EDIRoom::None;
	if (const ADITruck* T = Cast<ADITruck>(PC->GetPawn()); T && T->InCabView()) return EDIRoom::Cab;
	FVector At;
	FRotator Rot;
	PC->GetPlayerViewPoint(At, Rot);
	if (const ADIWorkPower* P = ADIWorkPower::Find(this); P && P->InShed(At)) return EDIRoom::Shed;
	return EDIRoom::Outdoors;
}

UReverbEffect* UDIAcoustics::EffectFor(EDIRoom R)
{
	const int32 I = int32(R);
	if (Made.Num() <= I) Made.SetNum(I + 1);
	if (Made[I]) return Made[I];
	const FRoomVerb& V = VerbOf(R);
	UReverbEffect* E = NewObject<UReverbEffect>(this);
	E->Density = V.Density;
	E->Diffusion = V.Diffusion;
	E->Gain = V.Gain;
	E->GainHF = V.GainHF;
	E->DecayTime = V.Decay;
	E->DecayHFRatio = V.DecayHF;
	E->ReflectionsGain = V.Refl;
	E->ReflectionsDelay = V.ReflDelay;
	E->LateGain = V.Late;
	E->LateDelay = V.LateDelay;
	Made[I] = E;
	return E;
}

void UDIAcoustics::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_DedicatedServer) return;
	const EDIRoom R = Where();
	if (R != Want)
	{
		Want = R;
		WantFor = 0.f;
	}
	WantFor += DeltaTime;
	if (Want == Now || WantFor < Settle) return;
	Now = Want;
	if (Now == EDIRoom::None)
	{
		UGameplayStatics::DeactivateReverbEffect(W, RoomTag);
		return;
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] room heard: %s"), Now == EDIRoom::Shed ? TEXT("shed") : (Now == EDIRoom::Cab ? TEXT("cab") : TEXT("outdoors")));
	// (One tag: the next room's reverb takes the last one's place, faded across.)
	UGameplayStatics::ActivateReverbEffect(W, EffectFor(Now), RoomTag, 1.f, VerbOf(Now).Volume, Fade);
}
