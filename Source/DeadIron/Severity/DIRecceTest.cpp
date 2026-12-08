#include "Severity/DIRecceTest.h"

#include "Cargo/DICargoComponent.h"
#include "Cargo/DICargoHands.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixComponent.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "Severity/DISeverityComponent.h"
#include "Severity/DISeverityHands.h"
#include "Severity/DISeveritySubsystem.h"
#include "Trailer/DITrailerSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"

namespace DIRecceTestDetail
{
FString TestRole()
{
	FString R;
	FParse::Value(FCommandLine::Get(), TEXT("DIRecceTest="), R);
	return R;
}
// The phases the host sets for the guest.
enum : int32
{
	PReport = 1,    // report her a crane job, then carried parts
	PLocked = 2,    // try to change it once she has been moved: refused
	PPaid = 3,      // see the good report paid
	PPickUp = 4,    // pick up the door and put it in her bed
	PCheckBed = 5,  // see it in her bed, take it out again
	PTrailer = 6,   // put it in the trailer
	PDone = 7,
};
} // namespace DIRecceTestDetail

using namespace DIRecceTestDetail;

ADIRecceTest::ADIRecceTest()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIRecceTest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIRecceTest, Phase);
	DOREPLIFETIME(ADIRecceTest, Truck);
	DOREPLIFETIME(ADIRecceTest, Trailer);
	DOREPLIFETIME(ADIRecceTest, Part);
}

void ADIRecceTest::StartIfAsked(UWorld* World)
{
	if (!World || World->IsPlayInEditor() || World->GetNetMode() != NM_ListenServer || TestRole() != TEXT("host")) return;
	for (TActorIterator<ADIRecceTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADIRecceTest>()) { UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: recce host")); }
}

void ADIRecceTest::BeginPlay()
{
	Super::BeginPlay();
	bHost = HasAuthority();
	bGuest = !bHost && TestRole() == TEXT("guest");
	if (bHost) HostSteps();
	else if (bGuest)
	{
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: recce guest"));
		GuestSteps();
	}
}

void ADIRecceTest::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS recce:%s"), *Step); }

void ADIRecceTest::Fail(const FString& Step, const FString& Why)
{
	bFailed = true;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED recce:%s: %s"), *Step, *Why);
	Quit();
}

void ADIRecceTest::Quit()
{
	if (bDone) return;
	bDone = true;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIRecceTest::Add(const FString& Name, TFunction<bool(float)> Do, float Timeout) { Steps.Add(FStep{Name, MoveTemp(Do), Timeout}); }

void ADIRecceTest::Wait(float Seconds)
{
	TSharedRef<float> Left = MakeShared<float>(Seconds);
	Add(TEXT("wait"), [Left](float Dt) { return (*Left -= Dt) <= 0.f; }, Seconds + 5.f);
}

void ADIRecceTest::RunSteps(float Dt)
{
	if (Steps.Num() == 0) return;
	StepAge += Dt;
	if (StepAge > Steps[0].Timeout)
	{
		Fail(Steps[0].Name, FString::Printf(TEXT("not done in %.0f s"), Steps[0].Timeout));
		return;
	}
	TFunction<bool(float)> Do = Steps[0].Do;
	if (Do(Dt))
	{
		if (Steps.Num()) Steps.RemoveAt(0);
		StepAge = 0.f;
	}
}

void ADIRecceTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (bFailed || bDone || (!bHost && !bGuest)) return;
	if (bHost && Phase > 0 && Phase < PDone && !GuestPawn())
	{
		Fail(TEXT("guest-left"), TEXT("the guest left before the steps were done"));
		return;
	}
	RunSteps(DeltaSeconds);
}

APawn* ADIRecceTest::HostPawn() const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	return PC ? PC->GetPawn() : nullptr;
}

APawn* ADIRecceTest::GuestPawn() const
{
	const APlayerController* Mine = GetWorld()->GetFirstPlayerController();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (PC && PC != Mine && Cast<ADICharacter>(PC->GetPawn())) return PC->GetPawn();
	}
	return nullptr;
}

APawn* ADIRecceTest::Me() const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	return PC ? PC->GetPawn() : nullptr;
}

void ADIRecceTest::HostStandGuest(const FVector& At)
{
	APawn* G = GuestPawn();
	if (!G) return;
	FVector Where = At;
	Where.Z += 100.f;   // (on her feet, not in the ground)
	G->SetActorLocation(Where, false, nullptr, ETeleportType::TeleportPhysics);
}

// ---- host ----

void ADIRecceTest::HostSteps()
{
	Add(TEXT("joined"), [this](float) {
		APawn* G = GuestPawn();
		if (!G || !G->FindComponentByClass<UDISeverityHands>() || !G->FindComponentByClass<UDICargoHands>() || !HostPawn() || Age < 20.0) return false;
		Pass(TEXT("joined"));
		return true;
	}, 300.f);
	// A Ranger stood in front of the host, on her feet.
	Add(TEXT("truck"), [this](float) {
		UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
		APawn* P = HostPawn();
		if (!Trucks || !P) return false;
		if (!Truck)
		{
			const FRotator Yaw(0.f, P->GetActorRotation().Yaw, 0.f);
			for (const float Ahead : {1200.f, 1800.f, 2600.f, -1500.f})
			{
				const FVector At = P->GetActorLocation() + Yaw.Vector() * Ahead;
				if (!Trucks->ClearFor(TEXT("ranger"), At, Yaw.Yaw + 90.f)) continue;
				Truck = Trucks->Spawn(TEXT("ranger"), At, Yaw.Yaw + 90.f);
				if (Truck) break;
			}
			if (!Truck) return false;
		}
		const UDIFixComponent* F = Truck->FindComponentByClass<UDIFixComponent>();
		return F && F->HostReady() && UDISeverityComponent::Of(Truck) && UDICargoComponent::Of(Truck);
	}, 60.f);
	Add(TEXT("classes"), [this](float) {
		UDISeveritySubsystem* S = UDISeveritySubsystem::Get(this);
		UDISeverityComponent* C = UDISeverityComponent::Of(Truck);
		if (!S || !C) return false;
		if (!C->IsJob())
		{
			// Healthy first, so the job is the class dealt and nothing of the yard's starting faults.
			Truck->FindComponentByClass<UDIFixComponent>()->HostDeal(TEXT("healthy"));
			if (!S->HostMakeJob(Truck, 2, 77, TEXT("The test Ranger"))) Fail(TEXT("classes"), TEXT("she can't be made a job"));
			return false;
		}
		if (S->HostClassFound(Truck) != 2 || S->HostClassNow(Truck) != 2)
		{
			Fail(TEXT("classes"), FString::Printf(TEXT("dealt class 2, found %d, now %d"), S->HostClassFound(Truck), S->HostClassNow(Truck)));
			return true;
		}
		Pass(TEXT("classes"));
		Phase = PReport;
		return true;
	});
	Add(TEXT("report"), [this](float) {
		const UDISeverityComponent* C = UDISeverityComponent::Of(Truck);
		const APawn* G = GuestPawn();
		const FString Guest = G && G->GetPlayerState() ? G->GetPlayerState()->GetPlayerName() : FString();
		if (!C || C->Reported() != 2 || C->ReportedBy() != Guest) return false;
		if (!UDISeveritySubsystem::Get(this)->HostGoodReport(Truck))
		{
			Fail(TEXT("report"), TEXT("carried parts is her class, but not a good report"));
			return true;
		}
		Pass(TEXT("report"));
		// As if she had been dragged off 40 m: the report stands.
		UDISeverityComponent::Of(Truck)->At.X -= 40.0;
		return true;
	}, 60.f);
	Add(TEXT("locked"), [this](float) {
		if (UDISeverityComponent::Of(Truck)->ReportOpen()) return false;
		Phase = PLocked;
		return true;
	});
	Wait(4.f);
	Add(TEXT("locked"), [this](float) {
		if (UDISeverityComponent::Of(Truck)->Reported() != 2)
		{
			Fail(TEXT("locked"), TEXT("the report changed after she was moved"));
			return true;
		}
		Pass(TEXT("locked"));
		// Put right: the good report is paid.
		Truck->FindComponentByClass<UDIFixComponent>()->HostDeal(TEXT("healthy"));
		return true;
	});
	Add(TEXT("paid"), [this](float) {
		if (!UDISeverityComponent::Of(Truck)->ReportPaid()) return false;
		if (UDISeveritySubsystem::Get(this)->HostPayIfGood(Truck))
		{
			Fail(TEXT("paid"), TEXT("paid twice"));
			return true;
		}
		Pass(TEXT("paid"));
		Phase = PPaid;
		return true;
	}, 10.f);
	Wait(3.f);
	// A door off a Ranger, laid by her tail; the guest stood there.
	Add(TEXT("part"), [this](float) {
		UDICargoComponent* Cargo = UDICargoComponent::Of(Truck);
		APawn* G = GuestPawn();
		if (!Cargo || !G) return false;
		double D = 0;
		const FVector Tail = Truck->GetActorTransform().TransformPosition(FVector(0.0, 500.0, 0.0));
		const FVector Load = Cargo->LoadPoint(Tail, D);
		const FVector Stand = Load + (Tail - Load).GetSafeNormal2D() * 90.0;
		HostStandGuest(FVector(Stand.X, Stand.Y, Truck->GetActorLocation().Z));
		UStaticMeshComponent* M = Truck->PartMesh(TEXT("doorL"));
		UStaticMesh* Mesh = M ? M->GetStaticMesh().Get() : LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// (Its middle there: a part's mesh is built where it sits on her, so spawned at her own spot it lies in her
		// body, and on a Chaos truck that kicks her away. PR 567's runs: wheels 55 cm off their axles, 5.6 m off.)
		const FVector Off = Mesh ? Mesh->GetBounds().Origin : FVector::ZeroVector;
		// (Beside the guest, not in them: a Chaos door made inside a pawn shoves it metres away from her bed.)
		const FVector Aside = FVector::CrossProduct((Tail - Load).GetSafeNormal2D(), FVector::UpVector) * 90.0;
		Part = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(FVector(Stand.X, Stand.Y, Truck->GetActorLocation().Z + 40.0) + Aside - Off), SP);
		if (!Part || !Mesh)
		{
			Fail(TEXT("part"), TEXT("no loose part"));
			return true;
		}
		Part->HostInit(TEXT("ranger"), TEXT("doorL"), Mesh, 28.f, FDIPartFinish());
		Part->HostDrop();
		Phase = PPickUp;
		return true;
	});
	// Its weight reaches the truck's sim on the cargo's next tick (every 0.1 s): give it a second.
	TSharedRef<float> BedFor = MakeShared<float>(0.f);
	Add(TEXT("in-bed"), [this, BedFor](float Dt) {
		const UDICargoComponent* Cargo = UDICargoComponent::Of(Truck);
		const DeadIronSim::TruckState* S = Truck->SimState();
		if (!Part || Part->StowedOn() != Truck || !Cargo || !Cargo->Parts().Contains(Part) || !S) return false;
		// (On a Chaos truck the door lies loose on her bed and its weight is on her through Chaos, not her sim's
		// Cargo: Docs/Cargo.md "Loose on her".)
		const double Want = Truck->UsesPhysicsBody() ? 0.0 : 28.0;
		if (FMath::Abs(S->Cargo - Want) > 0.5)
		{
			if ((*BedFor += Dt) < 1.f) return false;
			Fail(TEXT("in-bed"), FString::Printf(TEXT("in its bed, but %.1f kg on its sim, not %.0f"), S->Cargo, Want));
			return true;
		}
		// Inside her bed's outline, above its floor.
		const FVector Rel = Truck->GetActorTransform().InverseTransformPosition(Part->GetComponentsBoundingBox(true).GetCenter());
		Pass(FString::Printf(TEXT("in-bed (at %.0f, %.0f, %.0f cm in her frame)"), Rel.X, Rel.Y, Rel.Z));
		Phase = PCheckBed;
		return true;
	}, 60.f);
	Add(TEXT("out-of-bed"), [this](float) {
		const UDICargoComponent* Cargo = UDICargoComponent::Of(Truck);
		const DeadIronSim::TruckState* S = Truck->SimState();
		if (!Part || Part->Holder() != GuestPawn() || !Cargo || Cargo->Parts().Num() != 0 || !S || S->Cargo > 0.01) return false;
		Pass(TEXT("out-of-bed"));
		return true;
	}, 60.f);
	// The box trailer behind her, a rear door open; the guest at her doors.
	Add(TEXT("trailer"), [this](float) {
		UDITrailerSubsystem* TS = UDITrailerSubsystem::Get(this);
		if (!TS) return false;
		if (!Trailer) Trailer = TS->StandBehind(Truck, TEXT("boxtrailer"), 1.5f);
		if (!Trailer)
		{
			Fail(TEXT("trailer"), TEXT("no room for the box trailer"));
			return true;
		}
		UDICargoComponent* Cargo = UDICargoComponent::Of(Trailer);
		UDITeardownComponent* W = Trailer->FindComponentByClass<UDITeardownComponent>();
		if (!Cargo) return false;
		if (W && !W->IsOpen(TEXT("doorL"))) W->HostSetOpen(TEXT("doorL"), true);
		if (!Cargo->Open()) return false;
		double D = 0;
		const FVector Doors = Cargo->LoadPoint(Trailer->GetActorLocation(), D);
		HostStandGuest(FVector(Doors.X, Doors.Y, Trailer->GetActorLocation().Z));
		Phase = PTrailer;
		return true;
	}, 30.f);
	TSharedRef<float> TrailerFor = MakeShared<float>(0.f);
	Add(TEXT("in-trailer"), [this, TrailerFor](float Dt) {
		const UDICargoComponent* Cargo = UDICargoComponent::Of(Trailer);
		const DeadIronSim::TruckState* S = Trailer->SimState();
		if (!Part || Part->StowedOn() != Trailer || !Cargo || !Cargo->Parts().Contains(Part) || !S) return false;
		// (The trailer's own kit is on her sim still; a part loose on a Chaos trailer is on her through Chaos.)
		if (!Trailer->UsesPhysicsBody() && S->Cargo < 27.5)
		{
			if ((*TrailerFor += Dt) < 1.f) return false;
			Fail(TEXT("in-trailer"), FString::Printf(TEXT("in the trailer, but %.1f kg on its sim"), S->Cargo));
			return true;
		}
		Pass(TEXT("in-trailer"));
		Phase = PDone;
		return true;
	}, 60.f);
	Wait(6.f);
	Add(TEXT("done"), [this](float) {
		Pass(TEXT("done"));
		Quit();
		return true;
	});
}

// ---- guest ----

void ADIRecceTest::GuestSteps()
{
	auto Hands = [this]() { return UDISeverityHands::Of(Me()); };
	Add(TEXT("guest-report"), [this, Hands](float) {
		UDISeverityHands* H = Hands();
		const UDISeverityComponent* C = UDISeverityComponent::Of(Truck);
		if (Phase < PReport || !H || !C || !C->IsJob()) return false;
		if (C->Name() != TEXT("The test Ranger"))
		{
			Fail(TEXT("guest-report"), FString::Printf(TEXT("she is called '%s' on the board"), *C->Name()));
			return true;
		}
		H->ServerReport(Truck, 3);
		return true;
	}, 120.f);
	Add(TEXT("guest-report"), [this, Hands](float) {
		const UDISeverityComponent* C = UDISeverityComponent::Of(Truck);
		if (C->Reported() != 3) return false;
		Pass(TEXT("guest-sees-report"));
		Hands()->ServerReport(Truck, 2);
		return true;
	});
	Add(TEXT("guest-locked"), [this, Hands](float) {
		const UDISeverityComponent* C = UDISeverityComponent::Of(Truck);
		if (Phase < PLocked || C->ReportOpen()) return false;
		Hands()->ServerReport(Truck, 1);
		return true;
	}, 60.f);
	Add(TEXT("guest-locked"), [this, Hands](float) {
		if (Hands()->LastSaid().IsEmpty()) return false;
		Pass(FString::Printf(TEXT("guest-locked (told: %s)"), *Hands()->LastSaid()));
		return true;
	});
	Add(TEXT("guest-paid"), [this](float) {
		const UDISeverityComponent* C = UDISeverityComponent::Of(Truck);
		if (Phase < PPaid || !C->ReportPaid()) return false;
		Pass(TEXT("guest-paid"));
		return true;
	}, 60.f);
	Add(TEXT("guest-pick-up"), [this](float) {
		UDIWorkshopHands* W = Me() ? Me()->FindComponentByClass<UDIWorkshopHands>() : nullptr;
		if (Phase < PPickUp || !Part || !W) return false;
		W->ServerPickUp(Part);
		return true;
	}, 60.f);
	Add(TEXT("guest-stow"), [this](float) {
		UDIWorkshopHands* W = Me()->FindComponentByClass<UDIWorkshopHands>();
		UDICargoHands* H = Me()->FindComponentByClass<UDICargoHands>();
		UDICargoComponent* Cargo = UDICargoComponent::Of(Truck);
		if (W->Carrying() != Part || !H || !Cargo) return false;
		// (What J would do: the hands find her bed in reach.)
		if (H->At() != Cargo)
		{
			double D = 0;
			Cargo->LoadPoint(Me()->GetActorLocation(), D);
			UE_LOG(LogDeadIron, Log, TEXT("recce test: the cargo hands see no bed in reach (%.0f cm from it; guest at %s, her at %s)"), D,
				   *Me()->GetActorLocation().ToCompactString(), *Truck->GetActorLocation().ToCompactString());
		}
		H->ServerStow(Cargo);
		return true;
	}, 20.f);
	Add(TEXT("guest-bed"), [this](float) {
		const UDICargoComponent* Cargo = UDICargoComponent::Of(Truck);
		// (On her by StowedOn: loose on a Chaos truck's bed it is its own body, not attached to her.)
		if (Phase < PCheckBed || Part->StowedOn() != Truck || Cargo->Parts().Num() != 1) return false;
		Pass(TEXT("guest-sees-it-in-her-bed"));
		Me()->FindComponentByClass<UDIWorkshopHands>()->ServerPickUp(Part);
		return true;
	}, 60.f);
	Add(TEXT("guest-trailer"), [this](float) {
		UDIWorkshopHands* W = Me()->FindComponentByClass<UDIWorkshopHands>();
		UDICargoComponent* Cargo = Trailer ? UDICargoComponent::Of(Trailer) : nullptr;
		if (Phase < PTrailer || W->Carrying() != Part || !Cargo || !Cargo->Open()) return false;
		Me()->FindComponentByClass<UDICargoHands>()->ServerStow(Cargo);
		return true;
	}, 90.f);
	Add(TEXT("guest-in-trailer"), [this](float) {
		if (!Part || Part->StowedOn() != Trailer) return false;
		Pass(TEXT("guest-sees-it-in-the-trailer"));
		return true;
	}, 30.f);
	Add(TEXT("guest-done"), [this](float) {
		if (Phase < PDone) return false;
		Pass(TEXT("guest-done"));
		Quit();
		return true;
	}, 60.f);
}
