#include "Repair/DIRepairSound.h"

#include "Game/DISoundReach.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace DIRepairSound
{
USoundBase* Load(const TCHAR* Name)
{
	static TMap<FString, TWeakObjectPtr<USoundBase>> Cache;
	if (const TWeakObjectPtr<USoundBase>* Found = Cache.Find(Name)) return Found->Get();
	const FString Path = FString::Printf(TEXT("/Game/Workshop/Sounds/%s.%s"), Name, Name);
	USoundBase* S = Cast<USoundBase>(StaticLoadObject(USoundBase::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	if (S) S->AddToRoot();
	Cache.Add(Name, S);
	return S;
}

namespace
{
void One(const UObject* Context, const FString& Name, const FVector& At, float Volume, float Pitch)
{
	if (Volume <= 0.02f) return;
	if (USoundBase* S = Load(*Name)) DISoundReach::PlayAt(Context, S, At, DeadIronSim::EReach::Tool, Volume, Pitch);
}
FString HitA() { return FString::Printf(TEXT("hit_A_%02d"), FMath::RandRange(0, 9)); }
FString HitD() { return FString::Printf(TEXT("hit_D_%02d"), FMath::RandRange(0, 4)); }
} // namespace

void Play(const UObject* Context, EDIRepairSound Which, const FVector& At, float Tone)
{
	if (!Context) return;
	// (Each piece a few hundredths off its own speed, as Dead Iron plays them: no two taps the same.)
	const float Spread = FMath::FRandRange(0.97f, 1.03f);
	const float T = FMath::Clamp(Tone, 0.f, 1.f);
	switch (Which)
	{
	case EDIRepairSound::Tap:
		// A deep dent thuds; as it comes out the ring rises over it, a little higher each time.
		One(Context, HitD(), At, 0.9f * (1.f - T) + 0.15f, Spread * (0.92f + 0.08f * T));
		One(Context, HitA(), At, 0.8f * T, Spread * (0.95f + 0.2f * T));
		break;
	case EDIRepairSound::Ding: One(Context, HitA(), At, 1.f, 1.55f * Spread); break;
	case EDIRepairSound::Flat:
		One(Context, HitA(), At, 1.f, 1.55f * Spread);
		One(Context, HitA(), At + FVector(0, 0, 1), 0.8f, 2.05f * Spread);
		break;
	case EDIRepairSound::Pump: One(Context, FString::Printf(TEXT("pump_C_%02d"), FMath::RandRange(0, 9)), At, 0.8f, Spread); break;
	case EDIRepairSound::Creak: One(Context, FString::Printf(TEXT("jack_creak_%d"), FMath::RandRange(0, 1)), At, 0.7f, 0.8f * Spread); break;
	case EDIRepairSound::Stroke: One(Context, FString::Printf(TEXT("jack_stroke_%d"), FMath::RandRange(0, 3)), At, 0.8f, Spread); break;
	case EDIRepairSound::Clunk:
		One(Context, TEXT("drop_C"), At, 1.f, 0.62f);
		One(Context, HitD(), At, 0.9f, 0.7f);
		break;
	default: break;
	}
}
} // namespace DIRepairSound
