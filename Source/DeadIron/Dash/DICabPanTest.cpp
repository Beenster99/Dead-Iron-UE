// The cab's engine balance check (DICabPanTest.h).
#include "Dash/DICabPanTest.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIEngineAudio.h"
#include "Fix/DIFixSubsystem.h"
#include "Game/DICharacter.h"
#include "Game/DISoundReach.h"
#include "GameFramework/PlayerController.h"
#include "ISubmixBufferListener.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundSubmix.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

// The main submix's first two channels (left, right), summed apart on the audio thread.
class FDICabPanMeter : public ISubmixBufferListener
{
public:
	virtual void OnNewSubmixBuffer(const USoundSubmix* OwningSubmix, float* AudioData, int32 NumSamples, int32 NumChannels, const int32 SampleRate, double AudioClock) override
	{
		if (NumChannels < 2) return;
		double L = 0, R = 0;
		const int32 Frames = NumSamples / NumChannels;
		for (int32 F = 0; F < Frames; ++F)
		{
			const float* S = AudioData + F * NumChannels;
			L += double(S[0]) * S[0];
			R += double(S[1]) * S[1];
		}
		FScopeLock Lk(&Lock);
		SumL += L;
		SumR += R;
		Count += Frames;
		Channels = NumChannels;
	}
	void Reset()
	{
		FScopeLock Lk(&Lock);
		SumL = SumR = 0;
		Count = 0;
	}
	void Read(double& L, double& R, int32& OutChannels)
	{
		FScopeLock Lk(&Lock);
		L = Count ? SumL / double(Count) : 0.0;
		R = Count ? SumR / double(Count) : 0.0;
		OutChannels = Channels;
	}

private:
	FCriticalSection Lock;
	double SumL = 0, SumR = 0;
	int64 Count = 0;
	int32 Channels = 0;
};

namespace
{
	double Db(double Power) { return 10.0 * FMath::LogX(10.0, FMath::Max(Power, 1e-12)); }
}

ADICabPanTest::ADICabPanTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADICabPanTest::StartIfAsked(UWorld* World)
{
	FString K;
	if (!World || World->GetNetMode() == NM_Client || !FParse::Value(FCommandLine::Get(), TEXT("-DICabPanTest="), K) || K.IsEmpty()) return;
	for (TActorIterator<ADICabPanTest> It(World); It; ++It) return;
	if (ADICabPanTest* T = World->SpawnActor<ADICabPanTest>())
	{
		T->Kind = FName(*K);
		// (Heard with the window behind another: Unreal's UnfocusedVolumeMultiplier is 0 by default, as in the sound check.)
		FApp::SetUnfocusedVolumeMultiplier(1.0f);
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: cabpan:%s on %s"), *K, *World->GetMapName());
		if (FAudioDeviceHandle Dev = World->GetAudioDevice(); Dev.IsValid())
		{
			T->Meter = MakeShared<FDICabPanMeter, ESPMode::ThreadSafe>();
			Dev->RegisterSubmixBufferListener(T->Meter.ToSharedRef(), Dev->GetMainSubmixObject());
		}
	}
}

void ADICabPanTest::EndPlay(const EEndPlayReason::Type Reason)
{
	FAudioDeviceHandle Dev = GetWorld() ? GetWorld()->GetAudioDevice() : FAudioDeviceHandle();
	if (Dev.IsValid() && Meter.IsValid()) Dev->UnregisterSubmixBufferListener(Meter.ToSharedRef(), Dev->GetMainSubmixObject());
	Super::EndPlay(Reason);
}

void ADICabPanTest::Next(EStep S)
{
	Step = S;
	StepAge = 0.0;
	bMeasuring = false;
}

void ADICabPanTest::Fail(const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED cabpan:%s: %s"), *Kind.ToString(), *Why);
	Quit();
}

void ADICabPanTest::Quit()
{
	bDone = true;
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

bool ADICabPanTest::Measure(double Wait, double Hold, double& L, double& R)
{
	if (StepAge < Wait) return false;
	if (!bMeasuring)
	{
		Meter->Reset();
		bMeasuring = true;
		return false;
	}
	if (StepAge < Wait + Hold) return false;
	Meter->Read(L, R, Channels);
	return true;
}

void ADICabPanTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > Timeout) return Fail(FString::Printf(TEXT("timed out at step %d"), int32(Step)));
	if (!Meter.IsValid()) return Fail(TEXT("no audio device"));
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ADITruck* T = Truck.Get();
	if (Step > EStep::Truck && !T) return Fail(TEXT("the truck went"));

	switch (Step)
	{
	case EStep::Settle:
	{
		if (StepAge < 3.0) return;
		ADICharacter* M = PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
		if (!M)
		{
			if (StepAge > 25.0) return Fail(TEXT("no player character"));
			return;
		}
		Me = M;
		return Next(EStep::Truck);
	}
	case EStep::Truck:
	{
		ADICharacter* M = Me.Get();
		UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
		if (!M || !Trucks) return Fail(TEXT("no character or no trucks on this map"));
		for (int32 R = 0; R < 5 && !T; ++R)
			for (int32 I = 0; I < 12 && !T; ++I)
			{
				const float Yaw = M->GetActorRotation().Yaw + I * 30.f;
				const FVector At = M->GetActorLocation() + FRotator(0.f, Yaw, 0.f).Vector() * (700.f + R * 500.f);
				if (Trucks->ClearFor(Kind, At, Yaw + 90.f)) T = Trucks->Spawn(Kind, At, Yaw + 90.f);
			}
		if (!T) return Fail(TEXT("nowhere clear to stand her"));
		if (UDIFixSubsystem* F = UDIFixSubsystem::Get(this)) F->HostFitOutAs(T, TEXT("healthy"));
		Truck = T;
		return Next(EStep::Seat);
	}
	case EStep::Seat:
	{
		if (StepAge < 3.0) return;
		if (!bBoarded)
		{
			if (!T->Board(Me.Get())) return Fail(TEXT("couldn't get in"));
			bBoarded = true;
			return;
		}
		if (StepAge < 5.0) return;
		T->TestView(true);
		T->TestControls().bMaster = true;
		T->TestControls().bHandbrake = true;
		return Next(EStep::Quiet);
	}
	case EStep::Quiet:
	{
		if (!T->InCabView()) return Fail(TEXT("not in the cab view"));
		if (!Measure(2.0, 3.0, QuietL, QuietR)) return;
		return Next(EStep::Start);
	}
	case EStep::Start:
	{
		if (!T->ShownRunning())
		{
			T->TestControls().bStarter = true;
			if (StepAge > 15.0) return Fail(TEXT("she wouldn't start in 15 s"));
			return;
		}
		T->TestControls().bStarter = false;
		return Next(EStep::InCab);
	}
	case EStep::InCab:
	{
		if (!T->ShownRunning()) return Fail(TEXT("her engine died"));
		if (!Measure(4.0, 4.0, CabL, CabR)) return;
		// For comparing: her engine's voices put back to placed, as before the fix (UpdateInCab only acts on a change,
		// so this holds while she stays in the cab).
		int32 N = 0;
		if (UDIEngineAudio* E = T->FindComponentByClass<UDIEngineAudio>())
			for (USceneComponent* C : E->GetAttachChildren())
				if (UAudioComponent* A = Cast<UAudioComponent>(C)) { DISoundReach::SetInCab(A, DeadIronSim::EReach::Engine, false); ++N; }
		UE_LOG(LogDeadIron, Display, TEXT("cab pan: %d of her engine's voices put back to placed, for comparing"), N);
		return Next(EStep::Placed);
	}
	case EStep::Placed:
	{
		if (!Measure(1.0, 4.0, PlacedL, PlacedR)) return;
		// Her own sound: running less quiet, each side.
		const double EL = FMath::Max(CabL - QuietL, 1e-12), ER = FMath::Max(CabR - QuietR, 1e-12);
		const double PL = FMath::Max(PlacedL - QuietL, 1e-12), PR = FMath::Max(PlacedR - QuietR, 1e-12);
		const double CabDiff = Db(EL) - Db(ER), PlacedDiff = Db(PL) - Db(PR);
		const FString Detail = FString::Printf(
			TEXT("%d channels; quiet L %.1f R %.1f dB; in cab, all: L %.1f R %.1f dB, her own: L %.1f R %.1f dB (L-R %+.1f dB); placed as before, her own: L %.1f R %.1f dB (L-R %+.1f dB); %.0f rpm"),
			Channels, Db(QuietL), Db(QuietR), Db(CabL), Db(CabR), Db(EL), Db(ER), CabDiff, Db(PL), Db(PR), PlacedDiff, T->ShownRpm());
		if (Db(EL) < -70.0 && Db(ER) < -70.0) return Fail(TEXT("her engine wasn't heard in the cab: ") + Detail);
		if (FMath::Abs(CabDiff) > 3.0) return Fail(TEXT("her engine's left and right differ by more than 3 dB in the cab: ") + Detail);
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS cabpan:%s %s"), *Kind.ToString(), *Detail);
		Next(EStep::Done);
		return Quit();
	}
	default: return;
	}
}
