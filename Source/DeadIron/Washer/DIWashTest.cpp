#include "Washer/DIWashTest.h"

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Lights/DIWorkPower.h"
#include "Lights/Power.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RHI.h"
#include "Mud/DIMudSubsystem.h"
#include "Sim/Mud/MudBody.h"
#include "Sim/Wet/BodyWet.h"
#include "Shed/DIShedAir.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Washer/DIPressureWasher.h"
#include "Washer/DIWashSubsystem.h"
#include "Washer/DIWasherHands.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopSubsystem.h"
#include "Wet/DIWetSubsystem.h"

namespace DIWashTestDetail
{
const TCHAR* TestTag = TEXT("wash");
constexpr double MostSeconds = 480.0;
// The sweep: passes at these heights up her side (m), at this speed (m/s), the player this far off her side (m).
// The sweep's passes, m up from her ground line: her side first, at the height the aim step found it (a tall
// truck's body starts above 1 m), then low by her arches, higher up her side, and under her body by the wheels.
// (-1: where the aim step met her side.)
const double Heights[] = {-1.0, 0.75, -1.45, 0.3};
constexpr int32 Passes = UE_ARRAY_COUNT(Heights);
constexpr double SweepSpeed = 0.6;
constexpr double StandOff = 1.5;
} // namespace DIWashTestDetail
using namespace DIWashTestDetail;

ADIWashTest::ADIWashTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIWashTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIWashTest"))) return;
	for (TActorIterator<ADIWashTest> It(World); It; ++It) return;
	World->SpawnActor<ADIWashTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] wash check started"));
}

ADICharacter* ADIWashTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIWasherHands* ADIWashTest::Hands() const
{
	ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDIWasherHands>() : nullptr;
}

void ADIWashTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADIWashTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADIWashTest::Quit()
{
	if (bDone) return;
	bDone = true;
	ADIPressureWasher::ProfileOff = 0;
	if (!CostFailed.IsEmpty()) { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:cost: %s"), TestTag, *CostFailed); }
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIWashTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADIWashTest::StandPlayer(const FVector& At, float Yaw)
{
	ADICharacter* P = Player();
	if (!P) return;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWashTestStand), false, P);
	if (Truck.IsValid()) Q.AddIgnoredActor(Truck.Get());
	const float Ground = GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 150), At - FVector(0, 0, 400), ECC_WorldStatic, Q) ? float(Hit.ImpactPoint.Z) : float(At.Z);
	const float Half = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	P->SetActorLocationAndRotation(FVector(At.X, At.Y, Ground + Half + 2.f), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = P->GetController()) C->SetControlRotation(FRotator(-10.f, Yaw, 0.f));
}

void ADIWashTest::LookAt(const FVector& At)
{
	ADICharacter* P = Player();
	if (!P) return;
	const FRotator R = (At - P->GetPawnViewLocation()).Rotation();
	P->SetActorRotation(FRotator(0.f, R.Yaw, 0.f));
	if (AController* C = P->GetController()) C->SetControlRotation(R);
}

FString ADIWashTest::MissWhy(ADIPressureWasher* W, const FVector& From, const FVector& Dir) const
{
	// Why the jet from From along Dir doesn't meet her: what the washer's look-up has of her (0.11.0 build 19).
	if (!Truck.IsValid() || !W) return TEXT("no truck");
	const UDITeardownComponent* Tear = Truck->FindComponentByClass<UDITeardownComponent>();
	bool bListed = false;
	int32 Listed = 0;
	if (const UDIWorkshopSubsystem* WS = UDIWorkshopSubsystem::Get(this))
		for (const TWeakObjectPtr<UDITeardownComponent>& T : WS->All())
		{
			++Listed;
			bListed |= T.Get() == Tear;
		}
	const DeadIronWorkshop::Register* R = DIPartShapes::RegisterOf(Truck->Kind);
	const FVector Across = Truck->DesignFrame().GetUnitAxis(EAxis::X);
	FBox Drawn(ForceInit);
	int32 Ids = 0, Meshes = 0, Shown = 0, Shaped = 0, SelfHits = 0, SelfTried = 0;
	FString First;
	auto Look = [&](const std::string& Id)
	{
		++Ids;
		const FName N(UTF8_TO_TCHAR(Id.c_str()));
		UStaticMeshComponent* C = Truck->PartMesh(N);
		if (!C) return;
		++Meshes;
		if (!ADITruck::PartShown(C)) return;
		++Shown;
		Drawn += C->Bounds.GetBox();
		const FDIPartShape* S = DIPartShapes::ShapeOf(Truck->Kind, N, C->GetStaticMesh());
		if (!S) return;
		++Shaped;
		if (SelfTried >= 6 || C->Bounds.SphereRadius < 20.0) return;
		// Its own shape, met from 3 m beside it toward its middle?
		++SelfTried;
		const FVector Mid = C->Bounds.Origin;
		double D = 0;
		if (DIPartShapes::Trace(*S, C, Mid - Across * 300.0, Across, 600.0, D)) ++SelfHits;
		else if (First.IsEmpty())
			First = FString::Printf(TEXT(" (%s missed: shape box %s, mesh box %s, scale %s)"), *N.ToString(), *S->Box.GetSize().ToString(),
				C->GetStaticMesh() ? *C->GetStaticMesh()->GetBoundingBox().GetSize().ToString() : TEXT("-"), *C->GetComponentScale().ToString());
	};
	if (R)
	{
		for (const DeadIronWorkshop::Place& P : R->Places)
			if (!P.bLeftOff) Look(P.Id);
		for (const DeadIronWorkshop::Fixed& F : R->Shells) Look(F.Id);
	}
	double PD = 0;
	const FName Met = Tear ? Tear->PartAt(From, Dir, 1000.0, PD) : NAME_None;
	const FVector Mid = Drawn.IsValid ? Drawn.GetCenter() : Truck->GetActorLocation();
	return FString::Printf(TEXT("kind %s, teardown %s%s (%d listed), register %s: %d ids, %d meshes, %d shown, %d shapes, own shape met from beside %d of %d%s;")
		TEXT(" the ray starts %.1f m from her actor, %.1f m from where her parts are drawn (%.1f m from her design frame), %.0f deg off toward them; PartAt within 10 m: %s %.0f cm"),
		*Truck->Kind.ToString(), Tear ? TEXT("yes") : TEXT("NO"), bListed ? TEXT("") : TEXT(" NOT LISTED"), Listed, R ? TEXT("yes") : TEXT("NO"), Ids, Meshes, Shown, Shaped, SelfHits, SelfTried, *First,
		FVector::Dist(From, Truck->GetActorLocation()) / 100.0, FVector::Dist(From, Mid) / 100.0, FVector::Dist(Mid, Truck->DesignFrame().GetLocation()) / 100.0,
		FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Dir, (Mid - From).GetSafeNormal()), -1.0, 1.0))), *Met.ToString(), PD);
}

FString ADIWashTest::Finds(ADIPressureWasher* W, const FVector& At, bool bWantGun)
{
	ADICharacter* P = Player();
	UDIWasherHands* H = Hands();
	if (!P || !H || !W) return TEXT("no player");
	LookAt(At);
	const FVector Eye = P->GetPawnViewLocation();
	bool bGun = false;
	float D = 0.f;
	const ADIPressureWasher* Got = H->LookedAt(Eye, (At - Eye).GetSafeNormal(), bGun, D);
	if (Got != W) return FString::Printf(TEXT("nothing offered (%.0f cm off)"), FVector::Dist(Eye, At));
	if (bGun != bWantGun) return FString::Printf(TEXT("it offers its %s, not its %s"), bGun ? TEXT("gun") : TEXT("plug"), bWantGun ? TEXT("gun") : TEXT("plug"));
	return FString();
}

FVector ADIWashTest::OnHer(double X, double Y, double Z) const
{
	return Truck.IsValid() ? Truck->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(DeadIronSim::V3(X, Y, Z))) : FVector::ZeroVector;
}

double ADIWashTest::CoatNow() const
{
	// (Her coat is the GPU's, read back now and then: Mud/DIMudSubsystem.h.)
	UDIMudSubsystem* M = UDIMudSubsystem::Get(this);
	return M && Truck.IsValid() ? FMath::Max(0.0, M->CoatVolume(Truck.Get())) : 0.0;
}

bool ADIWashTest::SweepStep(float Dt)
{
	ADIPressureWasher* W = Washer.Get();
	UDIWasherHands* H = Hands();
	if (!W || !H || !Truck.IsValid()) return false;
	double Z0 = 0, Z1 = 0, HalfX = 1;
	UDIWashSubsystem::Extent(Truck.Get(), Z0, Z1, HalfX);
	const double Len = FMath::Max(0.5, Z1 - Z0);
	const int32 Pass = int32(Sweep / Len);
	if (Pass >= Passes) return false;
	// Up and back along her, a pass at each height, the player walking with the jet.
	const double Along = FMath::Fmod(Sweep, Len);
	const double Z = Pass % 2 == 0 ? Z0 + Along : Z1 - Along;
	const double S = Side == 0 ? -1.0 : 1.0;
	// (Just inside her side where the aim step met it: b28's HalfX * 0.8 sweep took none of her coat off.)
	const double Up = Heights[Pass] < 0.0 ? AimUp - 1.0 - Heights[Pass] : Heights[Pass];
	const FVector Aim = OnHer(S * (SideX > 0.2 ? SideX - 0.05 : HalfX * 0.8), Up, Z);
	// (Stood off her as far as there's room: another truck parked close alongside, the player stands between
	// them, as a player would, not in it, looking at its side instead of hers.)
	double Off = StandOff;
	{
		const FVector Out = OnHer(S * (HalfX + 0.05), 1.0, Z);
		const FDIWasherHit Room = W->JetHit(Out, (OnHer(S * (HalfX + 1.0), 1.0, Z) - Out).GetSafeNormal());
		if (Room.bHit && Room.Truck.Get() != Truck.Get()) Off = FMath::Clamp(0.05 + Room.Dist / 100.0 * 0.5, 0.45, StandOff);
	}
	const FVector Stand = OnHer(S * (HalfX + Off), 0.0, Z);
	ADICharacter* P = Player();
	if (P && FVector::Dist2D(P->GetActorLocation(), Stand) > 40.0) StandPlayer(Stand, float((Aim - Stand).Rotation().Yaw));
	LookAt(Aim);
	Sweep += SweepSpeed * Dt;
	SinceSent += Dt;
	if (SinceSent >= UDIWashSubsystem::Tune().SendEvery)
	{
		H->ServerSpray(float(FMath::Min(SinceSent, 0.5)));
		SinceSent = 0.0;
	}
	return true;
}

bool ADIWashTest::Profile(float Dt)
{
	constexpr int32 Phases = 5, Rounds = 3;
	if (ProfVisit >= Phases * Rounds) return true;
	ADIPressureWasher* W = Washer.Get();
	UDIWasherHands* H = Hands();
	if (!W || !H) return true;
	const int32 Phase = ProfVisit % Phases, Round = ProfVisit / Phases;
	// The jet held on one place on her side (where step 7's sweep left it), the player still: only the washing changes.
	if (ProfVisit == 0 && ProfAge == 0.0) ProfAim = W->AimHit().bHit ? W->AimHit().At : W->Nozzle() + W->JetDir() * 150.0;
	static const uint8 Off[Phases] = {0, 0, 1, 2, 4};
	static const TCHAR* Names[Phases] = {TEXT("the jet off"), TEXT("all of it"), TEXT("without its Niagara water (NS_DIWasher)"),
		TEXT("without the scrubbing drops (NS_DIMudFling's)"), TEXT("without her coat read back")};
	ADIPressureWasher::ProfileOff = Off[Phase];
	// (Her coat is read back for 2 to 3 s after the jet last asked about it or scrubbed her: with the jet off, and
	// without the read-back, none is started, so neither phase carries the one before it.)
	UDIMudSubsystem::bProfileNoReadBack = Phase == 0 || (Off[Phase] & 4);
	LookAt(ProfAim);
	ProfAge += Dt;
	ProfSent += Dt;
	if (Phase > 0 && ProfSent >= UDIWashSubsystem::Tune().SendEvery)
	{
		H->ServerSpray(float(FMath::Min(ProfSent, 0.5)));
		ProfSent = 0.0;
	}
	// (Each visit settled 1 s, measured 2 s.)
	if (ProfAge > 1.0)
	{
		ProfMs[Round][Phase] += Dt * 1000.0;
		ProfGpu[Round][Phase] += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
		ProfN[Round][Phase] += 1;
	}
	if (ProfAge < 3.0) return false;
	ProfAge = 0.0;
	++ProfVisit;
	auto Line = [](const double* Ms, const double* Gpu) {
		FString Parts;
		for (int32 I = 2; I < Phases; ++I)
			Parts += FString::Printf(TEXT("; %s %.2f ms (gpu %.2f)"), Names[I], Ms[I], Gpu[I]);
		return FString::Printf(TEXT("%s %.2f ms a frame (gpu %.2f); %s %.2f ms (gpu %.2f)%s"), Names[0], Ms[0], Gpu[0], Names[1], Ms[1], Gpu[1], *Parts);
	};
	if (ProfVisit % Phases == 0)
	{
		// A round done: its own numbers, so drift between rounds shows.
		double Ms[Phases], Gpu[Phases];
		for (int32 I = 0; I < Phases; ++I)
		{
			Ms[I] = ProfN[Round][I] > 0 ? ProfMs[Round][I] / ProfN[Round][I] : 0.0;
			Gpu[I] = ProfN[Round][I] > 0 ? ProfGpu[Round][I] / ProfN[Round][I] : 0.0;
		}
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] wash check: cost round %d of %d: %s; shares: Niagara water %.2f, scrubbing drops %.2f, coat read-back %.2f ms"),
			Round + 1, Rounds, *Line(Ms, Gpu), Ms[1] - Ms[2], Ms[1] - Ms[3], Ms[1] - Ms[4]);
	}
	if (ProfVisit < Phases * Rounds) return false;
	ADIPressureWasher::ProfileOff = 0;
	UDIMudSubsystem::bProfileNoReadBack = false;
	// Every round's frames together, phase by phase.
	double Ms[Phases], Gpu[Phases];
	for (int32 I = 0; I < Phases; ++I)
	{
		double SM = 0.0, SG = 0.0;
		int32 SN = 0;
		for (int32 R = 0; R < Rounds; ++R) { SM += ProfMs[R][I]; SG += ProfGpu[R][I]; SN += ProfN[R][I]; }
		Ms[I] = SN > 0 ? SM / SN : 0.0;
		Gpu[I] = SN > 0 ? SG / SN : 0.0;
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] wash check: cost (%d rounds): %s"), Rounds, *Line(Ms, Gpu));
	// The parts' shares: what each one's absence saves.
	const double Cost = Ms[1] - Ms[0], GpuCost = Gpu[1] - Gpu[0];
	const FString Shares = FString::Printf(TEXT("Niagara water %.2f, scrubbing drops %.2f, coat read-back %.2f ms"), Ms[1] - Ms[2], Ms[1] - Ms[3], Ms[1] - Ms[4]);
	// (Washing a truck may cost at most 3.5 ms a frame over the shed's own, at the player's view: 0.17.0 dropped a lot more.)
	// (Too dear, the rest of the check still runs, the washing judged apart, and the failure is told at its end:
	// a FAILED line now would have wash_test.ps1's fail-fast end it a minute on, mid-wash.)
	if (FMath::Max(Cost, GpuCost) > 3.5)
	{
		bAll = false;
		CostFailed = FString::Printf(TEXT("washing costs %.2f ms a frame (gpu %.2f; 3.5 allowed): %s"), Cost, GpuCost, *Shares);
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] wash check: too dear: %s (failed at the end)"), *CostFailed);
	}
	else
		Pass(FString::Printf(TEXT("cost (washing costs %.2f ms a frame, gpu %.2f: %s)"), Cost, GpuCost, *Shares));
	StepAge = 0.0;
	return true;
}

void ADIWashTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	if (GetWorld()->GetTimeSeconds() > MostSeconds)
	{
		Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
		return;
	}
	ADICharacter* P = Player();
	UDIWasherHands* H = Hands();
	UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(this);
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	UDIKitComponent* K = UDIKitComponent::Of(P);
	UDIWetSubsystem* Wet = UDIWetSubsystem::Get(this);
	UDIMudSubsystem* Mud = UDIMudSubsystem::Get(this);
	const DeadIronWash::WashTuning& T = UDIWashSubsystem::Tune();
	ADIPressureWasher* W = Washer.Get();
	switch (Step)
	{
	case 0:   // settle; the wash bay owned
	{
		if (StepAge < 8.0 || !P || !H || !Up || !Pw || !K || !Wet || !Mud) return;
		FString Say;
		if (!Up->Owns(TEXT("wash_bay")) && !Up->HostGrant(TEXT("wash_bay"), Say)) return Fail(TEXT("washer"), TEXT("couldn't have the wash bay upgrade: ") + Say);
		Next();
		return;
	}
	case 1:   // a washer stands with the machine, unplugged, its gun holstered; a muddy ranger in front of it
	{
		if (UDIWashSubsystem* S = UDIWashSubsystem::Get(this))
			for (ADIPressureWasher* Wa : S->Washers())
				if (Wa->IsInUse()) Washer = Wa;
		W = Washer.Get();
		if (!W)
		{
			if (StepAge < 12.0) return;
			return Fail(TEXT("washer"), TEXT("once the wash bay is owned, no washer stands with its machine (the shed's prop: Prop:pressure_washer)"));
		}
		if (W->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled) || W->HasPower() || W->GunHolder() || W->IsSpraying())
			return Fail(TEXT("washer"), TEXT("it doesn't start unplugged with its gun in its holster"));
		if (!W->PlugMesh()->GetStaticMesh()) return Fail(TEXT("washer"), TEXT("its plug has no mesh (/Game/Lights/SM_DIPlug)"));
		if (!W->GunMesh()->GetStaticMesh() || !W->GunMesh()->GetStaticMesh()->GetName().Contains(TEXT("washer_lance")))
			return Fail(TEXT("washer"), TEXT("its gun isn't the washer_lance model (run Tools/shed/ue_shed.py)"));
		for (const TCHAR* S : {TEXT("washer_motor_0"), TEXT("washer_jet_0"), TEXT("washer_splash_0"), TEXT("washer_start_0"), TEXT("washer_stop_0")})
			if (!UDIEngineAudio::SoundOf(TEXT("Workshop"), S)) return Fail(TEXT("washer"), FString::Printf(TEXT("its sound %s isn't imported (run Tools/ue_build_workshop.py)"), S));
		if (FVector::Dist(W->GetActorLocation(), W->MachineOf()->GetActorLocation()) > 1.f) return Fail(TEXT("washer"), TEXT("it isn't with its machine"));
		// The holster and the hook on the machine, not off in the air: within its bounds.
		FVector Mid, Half;
		W->MachineOf()->GetActorBounds(true, Mid, Half);
		const FBox Box = FBox::BuildAABB(Mid, Half + FVector(15.0));
		FVector PlugAt;
		FRotator Rot;
		W->PlugPlace(PlugAt, Rot);
		if (!Box.IsInside(PlugAt) || !Box.IsInside(W->GunFrame().GetLocation()))
			return Fail(TEXT("washer"), FString::Printf(TEXT("its hook (%s) or holster (%s) is off the machine (%s)"), *PlugAt.ToString(), *W->GunFrame().GetLocation().ToString(), *Box.ToString()));
		// A ranger brought up in front of it, her side to it.
		UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
		const FVector Front = W->MachineFront();
		// (Tried further out until she stands clear: within the hose's reach.)
		for (const double Out : {4.2, 5.5, 7.0, 9.0})
		{
			const FVector Bay = W->OnMachine(FVector(0, 0, Out)) + FVector(0, 0, 60);
			const float Yaw = float(Front.Rotation().Yaw + 90.0);
			if (Trucks && (Out == 9.0 || Trucks->ClearFor(TEXT("ranger"), Bay, Yaw))) Truck = Trucks->Spawn(TEXT("ranger"), Bay, Yaw);
			if (Truck.IsValid()) break;
		}
		if (!Truck.IsValid()) return Fail(TEXT("washer"), TEXT("no ranger to wash"));
		Pass(TEXT("washer (with its machine, unplugged, its gun holstered, plug, lance and sounds loaded)"));
		Next();
		return;
	}
	case 2:   // she settles, then she's muddy: her bands and her coat
	{
		if (StepAge < 4.0) return;
		std::array<double, DeadIronSim::WetBands> Dirt{};
		for (int32 B = 0; B < DeadIronSim::WetBands; ++B) Dirt[size_t(B)] = FMath::Lerp(0.9, 0.2, double(B) / (DeadIronSim::WetBands - 1));
		if (!Wet->HostSetDirt(Truck.Get(), Dirt)) return Fail(TEXT("washer"), TEXT("her bands couldn't be muddied"));
		if (PlasteredAt < 0.0)
		{
			if (!Mud->Plaster(Truck.Get(), 500))
			{
				if (StepAge < 10.0) return;
				return Fail(TEXT("washer"), TEXT("her mud coat has no box to plaster"));
			}
			PlasteredAt = StepAge;
			return;
		}
		// (The daubs go to the GPU 32 a frame, and her coat is read back a moment later.)
		CoatAtStart = CoatNow();
		if (StepAge < PlasteredAt + 2.0 || (CoatAtStart <= 0.0 && StepAge < PlasteredAt + 8.0)) return;
		if (CoatAtStart <= 0.0) return Fail(TEXT("washer"), TEXT("no mud on her coat after plastering her"));
		Next();
		return;
	}
	case 3:   // the gun taken; the trigger held with no power: nothing
	{
		if (StepAge < 1.0) return;
		StandPlayer(W->Holster() + W->MachineFront() * 90.f, float((-W->MachineFront()).Rotation().Yaw));
		// (0.8.0: "click spots very difficult to find". Looked at anywhere on its body, unplugged, it offers its
		// plug; a look a little off the plug still finds it, the gun when looked at squarely.)
		{
			// (The middle of its front, clear of the holster: 0.9.0 looked low beside the holster and got the gun.)
			const FString Why = Finds(W, W->OnMachine(FVector(-0.05, 0.4, 0.12)), false);
			if (!Why.IsEmpty()) return Fail(TEXT("find"), TEXT("looking at the middle of its body unplugged: ") + Why);
			FVector PlugAt;
			FRotator PlugRot;
			W->PlugPlace(PlugAt, PlugRot);
			const FString WhyPlug = Finds(W, PlugAt + W->MachineUp() * 25.f, false);
			if (!WhyPlug.IsEmpty()) return Fail(TEXT("find"), TEXT("looking 25 cm above its plug: ") + WhyPlug);
			const FString WhyGun = Finds(W, W->Holster(), true);
			if (!WhyGun.IsEmpty()) return Fail(TEXT("find"), TEXT("looking straight at its gun unplugged: ") + WhyGun);
			Pass(TEXT("find (unplugged, its body offers the plug; the plug found from a hand's breadth off, the gun looked at squarely)"));
		}
		H->ServerTakeGun(W);
		if (W->GunHolder() != P) return Fail(TEXT("nopower"), TEXT("the gun wasn't taken from its holster"));
		if (K->HandsBusyWith() != ADIPressureWasher::GunBusyName) return Fail(TEXT("nopower"), TEXT("the kit doesn't know their hand holds the gun"));
		H->ServerSpray(0.1f);
		if (W->IsSpraying()) return Fail(TEXT("nopower"), TEXT("it sprays unplugged"));
		Pass(TEXT("nopower (the gun in hand; no jet without power)"));
		Next();
		return;
	}
	case 4:   // the plug into the nearest wall socket
	{
		FVector At;
		FRotator Rot;
		W->PlugPlace(At, Rot);
		int32 Best = -1;
		double BestD = 1e12;
		for (int32 S = 0; S < Pw->NumSockets(); ++S)
		{
			FVector SA;
			FRotator SR;
			if (Pw->SocketOutlet(S, 0, SA, SR) && FVector::Dist(SA, At) < BestD)
			{
				BestD = FVector::Dist(SA, At);
				Best = S;
			}
		}
		if (Best < 0) return Fail(TEXT("plug"), TEXT("no wall socket in the shed"));
		// (The gun goes back while the plug's in hand: one thing in the hands at a time.)
		H->ServerHolster();
		StandPlayer(At + W->MachineFront() * 80.f, float((-W->MachineFront()).Rotation().Yaw));
		H->ServerTakePlug(W);
		if (W->PlugHolder() != P) return Fail(TEXT("plug"), TEXT("the plug wasn't taken in hand"));
		FVector SA;
		FRotator SR;
		Pw->SocketOutlet(Best, 0, SA, SR);
		StandPlayer(SA + SR.Vector() * 90.f, float((-SR.Vector()).Rotation().Yaw));
		H->ServerPlug(W, Best, nullptr);
		if (W->PlugAt() != uint8(DeadIronLights::EPlugAt::Wall)) return Fail(TEXT("plug"), FString::Printf(TEXT("it didn't go into wall socket %d (%.0f m off: its lead short?)"), Best, BestD / 100.0));
		Next();
		return;
	}
	case 5:   // power; the gun taken again
	{
		if (!W->HasPower())
		{
			if (StepAge < 3.0) return;
			return Fail(TEXT("plug"), TEXT("plugged into the wall, it has no power"));
		}
		Pass(FString::Printf(TEXT("plug (into the wall: power, %.0f W idle)"), W->DrawW()));
		StandPlayer(W->Holster() + W->MachineFront() * 90.f, float((-W->MachineFront()).Rotation().Yaw));
		{
			const FString Why = Finds(W, W->OnMachine(FVector(0.12, 0.3, 0.1)), true);
			if (!Why.IsEmpty()) return Fail(TEXT("find"), TEXT("looking at its body with power: ") + Why);
			const FString WhyGun = Finds(W, W->Holster() + W->MachineUp() * 30.f, true);
			if (!WhyGun.IsEmpty()) return Fail(TEXT("find"), TEXT("looking 30 cm above its gun with power: ") + WhyGun);
			Pass(TEXT("find (with power, its body and a look near the gun offer the gun)"));
		}
		H->ServerTakeGun(W);
		if (W->GunHolder() != P) return Fail(TEXT("jet"), TEXT("the gun wasn't taken again"));
		Side = 0;
		Sweep = SinceSent = WashedFor = 0.0;
		Next();
		return;
	}
	case 6:   // aimed at her body: the jet washes there, not her wheels below (0.8.0: "it cleaned the wheels and not the body")
	{
		double Z0 = 0, Z1 = 0, HalfX = 1;
		UDIWashSubsystem::Extent(Truck.Get(), Z0, Z1, HalfX);
		if (StepAge < 0.5)
		{
			// A place on her side to wash: close to her, as a player stands (the old aim went low within 1.2 m),
			// a solid panel at about door-handle height. Found from her side, along her and either side, as her
			// doors, windows and kit vary (0.10.0 build 17: the one spot tried missed her).
			FString Tried;
			bool bFound = false;
			// Places on her side to try (x across where her face is, z along, how high), found two ways: in from
			// 3 m out along her design frame, and (0.11.0 build 19: every one of those met nothing) at each of her
			// shown panels from 3 m out to its side, from where the truck really draws it.
			struct FSpot { double S, Sx, Z, Up; FString Where; };
			TArray<FSpot> Spots;
			const double Alongs[] = {0.5, 0.4, 0.6, 0.3, 0.7};
			const FTransform Design = Truck->DesignFrame();
			for (int32 Si = 0; Si < 2; ++Si)
				for (const double Fa : Alongs)
				{
					const double S = Si == 0 ? -1.0 : 1.0, Z = FMath::Lerp(Z0, Z1, Fa);
					// (Her side at a height a player washes: the one standing furthest out, as a tall truck's body
					// starts above 1 m, where in from 3 m out meets only her chassis in under it.)
					FDIWasherHit Face;
					double Fx = 0.0, FUp = 1.0;
					for (const double Hy : {1.0, 1.2, 1.4, 0.8, 1.6})
					{
						const FVector From = OnHer(S * 3.0, Hy, Z);
						const FDIWasherHit F = W->JetHit(From, (OnHer(0.0, Hy, Z) - From).GetSafeNormal());
						const double X = F.bHit ? DITruckFrame::FromUnreal(Design.InverseTransformPosition(F.At)).x : 0.0;
						if (!Face.bHit || (F.bHit && F.Truck.Get() == Truck.Get() && (Face.Truck.Get() != Truck.Get() || X * S > Fx * S + 0.05)))
						{
							Face = F;
							Fx = X;
							FUp = Hy;
						}
					}
					const FString Where = FString::Printf(TEXT("%s side %.0f%% along"), Si == 0 ? TEXT("left") : TEXT("right"), Fa * 100.0);
					// (Her face on this side, not the far side's inside met through a gap or an open bed.)
					if (Face.bHit && Face.Truck.Get() == Truck.Get() && Fx * S >= 0.3)
					{
						Spots.Add({S, Fx, Z, FUp, Where});
						continue;
					}
					if (Tried.Len() < 200) Tried += FString::Printf(TEXT(" [%s: from 3 m out met %s]"), *Where,
						!Face.bHit ? TEXT("nothing") : Face.Truck.Get() == Truck.Get() ? *FString::Printf(TEXT("her far side (%.2f across)"), Fx) : Face.Other.IsValid() ? *Face.Other->GetName() : TEXT("another truck"));
				}
			if (Spots.Num() == 0)
			{
				Tried += TEXT(" {") + MissWhy(W, OnHer(-3.0, 1.0, (Z0 + Z1) * 0.5), (OnHer(0.0, 1.0, (Z0 + Z1) * 0.5) - OnHer(-3.0, 1.0, (Z0 + Z1) * 0.5)).GetSafeNormal()) + TEXT("}");
				const FVector Across = Design.GetUnitAxis(EAxis::X);
				TArray<UStaticMeshComponent*> Meshes;
				Truck->GetComponents<UStaticMeshComponent>(Meshes);
				int32 Panels = 0;
				for (UStaticMeshComponent* C : Meshes)
				{
					if (!ADITruck::PartShown(C) || !C->GetStaticMesh() || C->IsA<UInstancedStaticMeshComponent>() || C->Bounds.SphereRadius < 20.0 || C->Bounds.SphereRadius > 600.0) continue;
					const FVector Mid = C->Bounds.Origin;
					const DeadIronSim::V3 M = DITruckFrame::FromUnreal(Design.InverseTransformPosition(Mid));
					if (M.y < 0.5 || M.y > 1.6) continue;
					for (const double S : {-1.0, 1.0})
					{
						const FDIWasherHit Face = W->JetHit(Mid + Across * (S * 300.0), -Across * S);
						if (!Face.bHit || Face.Truck.Get() != Truck.Get()) continue;
						const DeadIronSim::V3 F = DITruckFrame::FromUnreal(Design.InverseTransformPosition(Face.At));
						if (F.x * S < 0.3) continue;   // (its outside, not in under her)
						Spots.Add({S, F.x, F.z, F.y, FString::Printf(TEXT("%s's %s side"), *C->GetName(), S < 0 ? TEXT("left") : TEXT("right"))});
						++Panels;
					}
				}
				Tried += FString::Printf(TEXT(" {%d panel faces met from beside them}"), Panels);
			}
			for (const FSpot& Sp : Spots)
			{
				if (bFound) break;
				StandPlayer(OnHer(Sp.Sx + Sp.S * 1.0, 0.0, Sp.Z), 0.f);
				for (const double UpM : {Sp.Up, Sp.Up - 0.15, Sp.Up + 0.15})
				{
					const FVector High = OnHer(Sp.Sx - Sp.S * 0.05, UpM, Sp.Z), Low = OnHer(Sp.Sx - Sp.S * 0.05, 0.3, Sp.Z);
					LookAt(Low);
					const FDIWasherHit L = W->AimHit();
					LookAt(High);
					const FDIWasherHit B = W->AimHit();
					const double Y = B.Truck.Get() == Truck.Get() ? DITruckFrame::FromUnreal(Design.InverseTransformPosition(B.At)).y : -1.0;
					if (B.Truck.Get() != Truck.Get() || L.Truck.Get() != Truck.Get() || FMath::Abs(Y - UpM) > 0.2 || UpM - 0.3 < 0.4)
					{
						if (Tried.Len() < 1500) Tried += FString::Printf(TEXT(" [%s, %.2f m up: the look met %s%s]"), *Sp.Where, UpM,
							B.Truck.Get() == Truck.Get() ? *FString::Printf(TEXT("her %s %.2f m up, %.2f across"), *B.Part.ToString(), Y, DITruckFrame::FromUnreal(Design.InverseTransformPosition(B.At)).x) : !B.bHit ? TEXT("nothing") : B.Other.IsValid() ? *B.Other->GetName() : TEXT("another truck"),
							L.Truck.Get() == Truck.Get() ? TEXT("") : TEXT(", low down not her"));
						continue;
					}
					AimUp = UpM;
					bFound = true;
					AimAt = B.At;
					AimN = B.Normal;
					LowAt = L.At;
					LowN = L.Normal;
					break;
				}
			}
			if (!bFound) return Fail(TEXT("aim"), TEXT("looking at her side, the jet's aim doesn't meet her:") + Tried);
			SideX = FMath::Abs(DITruckFrame::FromUnreal(Truck->DesignFrame().InverseTransformPosition(AimAt)).x);
			Mud->Daub(Truck.Get(), AimAt, AimN);
			Mud->Daub(Truck.Get(), LowAt, LowN);
			{
				DeadIronSim::FBodyWet Body;
				Wet->HostBody(Truck.Get(), Body);
				for (int32 Band = 0; Band < DeadIronSim::WetBands; ++Band) BandsAtStart[Band] = Body.Dirt[size_t(Band)];
			}
			AimThick0 = LowThick0 = -1.0;
			StepAge = 0.5;
			SinceSent = 0.0;
		}
		if (AimThick0 < 0.0)
		{
			// (Her coat is the GPU's: read back a moment after the daubs reach it.)
			Mud->ReadAge(Truck.Get());
			if (StepAge < 1.5) return;
			const double A0 = Mud->ThickAt(Truck.Get(), AimAt, AimN), L0 = Mud->ThickAt(Truck.Get(), LowAt, LowN);
			if ((A0 <= 0.2 || L0 <= 0.2) && StepAge < 5.0) return;
			if (A0 <= 0.2 || L0 <= 0.2)
				return Fail(TEXT("aim"), FString::Printf(TEXT("couldn't daub mud on her (%.2f up her side, %.2f low; coat tile %d, read %.1f s ago, her coat started again %d times)"), A0, L0,
					Mud->TileOf(Truck.Get()), Mud->ReadAge(Truck.Get()), Mud->CoatRestarts(Truck.Get())));
			CoatRestarts0 = Mud->CoatRestarts(Truck.Get());
			AimThick0 = A0;
			LowThick0 = L0;
			StepAge = 0.5;
			SinceSent = 0.0;
		}
		// The trigger held on the high spot for 2 s.
		LookAt(AimAt);
		SinceSent += DeltaSeconds;
		if (SinceSent >= T.SendEvery)
		{
			H->ServerSpray(float(FMath::Min(SinceSent, 0.5)));
			SinceSent = 0.0;
		}
		if (StepAge < 2.5) return;
		const double AimNow = Mud->ThickAt(Truck.Get(), AimAt, AimN), LowNow = Mud->ThickAt(Truck.Get(), LowAt, LowN);
		if (AimNow > AimThick0 * 0.5)
			return Fail(TEXT("aim"), FString::Printf(TEXT("2 s of the jet where she's looked at: its mud %.2f, was %.2f (its drops struck something %lld times, her %lld; %d drops sent the last half second)"),
				AimNow, AimThick0, Mud->JetStruck(false), Mud->JetStruck(true), Mud->JetDropsShown()));
		if (LowNow < LowThick0 * 0.9)
			return Fail(TEXT("aim"), FString::Printf(TEXT("the jet on her side at %.2f m took the mud off 0.3 m up as well (%.2f, was %.2f; washer says %d%% clean%s; her coat started again %d times since the daubs)"), AimUp, LowNow, LowThick0,
				W->CleanPct(), W->CleanPct() >= 100 ? TEXT(", finished") : TEXT(""), Mud->CoatRestarts(Truck.Get()) - CoatRestarts0));
		// Her band mud (drawn from her dirt bands everywhere at a height): washed off where it hit, not below,
		// and her bands themselves untouched (0.9.0: "power wash does not remove mud. Wheels instantly clean").
		const double AimWashed = Mud->WashedAt(Truck.Get(), AimAt, AimN), LowWashed = Mud->WashedAt(Truck.Get(), LowAt, LowN);
		// (b26: 82% after 2 s, the coat itself well under half: the band takes the same strokes, so a player
		// holds the jet there a moment longer. Up to 4 s on the spot.)
		if (AimWashed < 0.9 && StepAge < 4.5) return;
		if (AimWashed < 0.9) return Fail(TEXT("aim"), FString::Printf(TEXT("her band mud where the jet hit is only %.0f%% washed off"), AimWashed * 100.0));
		if (LowWashed > 0.1) return Fail(TEXT("aim"), FString::Printf(TEXT("her band mud 0.3 m up is %.0f%% washed off too"), LowWashed * 100.0));
		DeadIronSim::FBodyWet Body;
		if (!Wet->HostBody(Truck.Get(), Body)) return Fail(TEXT("aim"), TEXT("her wetness can't be read"));
		if (Body.Wet > 0.05 || Body.WetLine > 0.0) return Fail(TEXT("aim"), FString::Printf(TEXT("she's wet all over up to %.2f m (wet, her mud and tyres read as clean)"), Body.WetLine));
		for (int32 B = 0; B < DeadIronSim::WetBands; ++B)
			if (Body.Dirt[size_t(B)] < BandsAtStart[B] - 0.02)
				return Fail(TEXT("aim"), FString::Printf(TEXT("band %d's dirt fell from %.2f to %.2f: she comes clean all round at that height (her wheels)"), B, BandsAtStart[B], Body.Dirt[size_t(B)]));
		Pass(FString::Printf(TEXT("aim (%.2f m up her side: coat %.2f -> %.2f, band mud %.0f%% off; below it: coat %.2f -> %.2f, band mud %.0f%% off; not wet all over)"), AimUp, AimThick0, AimNow,
			AimWashed * 100.0, LowThick0, LowNow, LowWashed * 100.0));
		Side = 0;
		Sweep = SinceSent = WashedFor = 0.0;
		CoatAtStart = CoatNow();
		// (Mud along her side where the sweep's first pass runs, as the aim step daubs its own: the test's plaster
		// lies low, under a tall truck's body, so the jet's first seconds would meet none to wash.)
		{
			for (double Z = Z0 + 0.1; Z < Z1 - 0.1; Z += 0.25)
			{
				const FVector From = OnHer(-3.0, AimUp, Z);
				const FDIWasherHit F = W->JetHit(From, (OnHer(0.0, AimUp, Z) - From).GetSafeNormal());
				if (F.bHit && F.Truck.Get() == Truck.Get()) Mud->Daub(Truck.Get(), F.At, F.Normal);
			}
		}
		Next();
		return;
	}
	case 7:   // the jet on her side: it runs, is drawn with its mist, meets her, and her mud comes off
	{
		SweepStep(DeltaSeconds);
		WashedFor += DeltaSeconds;
		bSawMist = bSawMist || Mud->JetMistShown() > 0;
		bSawMud = bSawMud || Mud->InAir() > 0;
		bSawCoatOff = bSawCoatOff || CoatNow() < CoatAtStart * 0.97;
		// (Met at any moment of the sweep: b27 asked only at 3-6 s, while the low first pass ran along her tail.)
		{
			// (Where the aim really meets now: Washing() stays set from the aim step.)
			const FDIWasherHit A = W->AimHit();
			const bool bOnHer = A.Truck.Get() == Truck.Get();
			++JetTicks;
			JetOnHer += bOnHer ? 1 : 0;
			bSawHer = bSawHer || bOnHer;
			// (Her coat off where the jet has been: a place it meets marked with the coat there, every half second,
			// and looked at again 1.5 s on. Her coat's total is no measure of it on a tall truck: the sweep's first
			// pass runs low, over her tyres and in under her body, where her coat is mostly not drawn on anything.)
			if (bOnHer && !A.Part.ToString().StartsWith(TEXT("wheel")) && JetMarks.Num() < 24 && (JetMarks.Num() == 0 || StepAge - JetMarks.Last().When > 0.5))
			{
				const double T0 = Mud->ThickAt(Truck.Get(), A.At, A.Normal);
				JetMostThick = FMath::Max(JetMostThick, T0);
				if (T0 > 0.05) JetMarks.Add({A.At, A.Normal, T0, StepAge});
			}
			for (FJetMark& Mk : JetMarks)
				if (Mk.When >= 0.0 && StepAge - Mk.When > 1.5)
				{
					const double Now = Mud->ThickAt(Truck.Get(), Mk.At, Mk.N);
					JetMarksOff += Now >= 0.0 && Now < Mk.Thick0 * 0.6 ? 1 : 0;
					Mk.When = -1.0;   // (looked at)
				}
			bSawCoatOff = bSawCoatOff || JetMarksOff >= 2;
		}
		if (StepAge < 3.0) return;
		if (!W->IsSpraying()) return Fail(TEXT("jet"), TEXT("the trigger held with power: no jet"));
		if (W->DrawW() < T.RunW - 1.0) return Fail(TEXT("jet"), FString::Printf(TEXT("it draws %.0f W spraying, not its %.0f"), W->DrawW(), T.RunW));
		if (Mud->JetDropsShown() <= 0 || !Mud->DrawnByNiagara()) return Fail(TEXT("jet"), TEXT("no jet drawn (its drops are NS_DIMudFling's: Tools/ue_build_mud.py)"));
		if (!W->JetDrawn()) return Fail(TEXT("jet"), TEXT("its water isn't drawn (the authored NS_DIWasher under /Game/Authored/Niagara/Workshop: Docs/WorkshopFx.md)"));
		if (!bSawHer)
		{
			if (StepAge < 12.0) return;
			const FDIWasherHit A = W->AimHit();
			return Fail(TEXT("jet"), FString::Printf(TEXT("the jet doesn't meet her in 12 s of sweeping (its aim meets %s)"),
				A.Truck.IsValid() ? TEXT("a truck") : !A.bHit ? TEXT("nothing") : A.Other.IsValid() ? *A.Other->GetName() : TEXT("something")));
		}
		if (!bSawMist || !bSawMud || !bSawCoatOff)
		{
			if (StepAge < 8.0) return;
			return Fail(TEXT("jet"), FString::Printf(TEXT("%s mist, %s mud thrown off her, %s coat off (%.4f of %.4f m3 left; of %d places on her the jet met, %d came clean (her coat there at most %.2f); the aim met her %d of %d frames, her side at %.2f m)"), bSawMist ? TEXT("its") : TEXT("no"),
				bSawMud ? TEXT("") : TEXT("no"), bSawCoatOff ? TEXT("her") : TEXT("none of her"), CoatNow(), CoatAtStart, JetMarks.Num(), JetMarksOff, JetMostThick, JetOnHer, JetTicks, SideX));
		}
		Pass(FString::Printf(TEXT("jet (%d drops and %d of spray in half a second, Niagara's; mud thrown off; in %.1f s, of %d places on her the jet met %d came clean, her coat %.1f%% off in all, %d%% clean)"), Mud->JetDropsShown(), Mud->JetMistShown(),
			StepAge, JetMarks.Num(), JetMarksOff, 100.0 * (1.0 - CoatNow() / CoatAtStart), W->CleanPct()));
		Next();
		return;
	}
	case 8:   // both her sides swept: at 80% the rest comes off
	{
		// (First, what washing costs a frame, part by part.)
		if (!Profile(DeltaSeconds)) return;
		WashedFor += DeltaSeconds;
		// (How fast it draws in the shed meanwhile: its haze, the lamps, the jet and the mud all going.)
		SweepFrames += 1;
		SweepSeconds += DeltaSeconds;
		SlowestFrame = FMath::Max(SlowestFrame, double(DeltaSeconds));
		const int32 Pct = W->CleanPct();
		if (Pct / 20 > LastPct / 20)
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] wash check: %d%% clean after %.0f s"), Pct, WashedFor);
			LastPct = Pct;
		}
		if (Pct >= 100 && W->Washing() == Truck.Get())
		{
			DeadIronSim::FBodyWet B;
			Wet->HostBody(Truck.Get(), B);
			const double Clean = -DeadIronSim::BodyWetConfig().MostClean;
			for (int32 I = 0; I < DeadIronSim::WetBands; ++I)
				if (B.Dirt[size_t(I)] > Clean + 0.02) return Fail(TEXT("clean"), FString::Printf(TEXT("finished, but band %d's dirt is %.2f, not %.2f"), I, B.Dirt[size_t(I)], Clean));
			if (StepAge < 1.0) return;   // (her coat cleared on the next frame)
			if (CoatNow() > 1e-5) return Fail(TEXT("clean"), FString::Printf(TEXT("finished, but %.4f m3 of mud left on her coat"), CoatNow()));
			if (WashedFor < 15.0) return Fail(TEXT("clean"), FString::Printf(TEXT("clean in %.0f s: far too quick to be washing her"), WashedFor));
			int32 Haze = 0;
			for (TActorIterator<ADIShedAir> It(GetWorld()); It; ++It) Haze += It->Lumps();
			Pass(FString::Printf(TEXT("clean (at %.0f%% the rest came off: every band clean, her coat gone, in %.0f s of washing; %.0f fps in the shed meanwhile, slowest frame %.0f ms, %d lumps of haze)"),
				T.AutoDone * 100.0, WashedFor, SweepSeconds > 0.0 ? SweepFrames / SweepSeconds : 0.0, SlowestFrame * 1000.0, Haze));
			Next();
			return;
		}
		// (Her clean share only goes up as she's washed.)
		if (Pct < LastPct - 1)
		{
			const ADICharacter* Pl = Player();
			return Fail(TEXT("clean"), FString::Printf(TEXT("her clean share fell from %d%% to %d%% (side %d; the gun %s; washing %s; the player %.1f m from the machine)"), LastPct, Pct, Side,
				W->GunHolder() ? TEXT("in hand") : TEXT("holstered"), W->Washing() ? *W->Washing()->GetName() : TEXT("nothing"),
				Pl ? FVector::Dist(Pl->GetActorLocation(), W->GetActorLocation()) / 100.0 : -1.0));
		}
		LastPct = Pct;
		if (!SweepStep(DeltaSeconds))
		{
			if (Side == 0)
			{
				Side = 1;
				Sweep = 0.0;
				return;
			}
			return Fail(TEXT("clean"), FString::Printf(TEXT("both her sides swept: only %d%% clean (it finishes at %.0f%%)"), Pct, T.AutoDone * 100.0));
		}
		StepAge = 0.0;
		return;
	}
	case 9:   // the jet on her again: clean already
	{
		if (StepAge < 2.0) return;
		Sweep = 0.0;
		SweepStep(0.2f);
		H->ServerSpray(0.2f);
		if (W->CleanPct() < 100) return Fail(TEXT("again"), FString::Printf(TEXT("washed clean, she reads %d%%"), W->CleanPct()));
		Pass(TEXT("again (she's clean already)"));
		Next();
		return;
	}
	case 10:   // walked off with the gun: the hose won't reach
	{
		if (StepAge < 1.0) return;
		if (StepAge < 1.5)
		{
			StandPlayer(W->GetActorLocation() + W->MachineFront() * (T.HoseCm + 700.0), 0.f);
			return;
		}
		if (W->GunHolder())
		{
			if (StepAge < 5.0) return;
			return Fail(TEXT("hose"), FString::Printf(TEXT("%.0f m off, the gun's still in hand"), (T.HoseCm + 700.0) / 100.0));
		}
		if (K->HandsBusyWith() == ADIPressureWasher::GunBusyName) return Fail(TEXT("hose"), TEXT("the gun's back in its holster but the kit thinks it's in hand"));
		Pass(TEXT("hose (out of reach, the gun's back in its holster)"));
		if (Truck.IsValid()) Truck->Destroy();
		Quit();
		return;
	}
	default:
		return;
	}
}
