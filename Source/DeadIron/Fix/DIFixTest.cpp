#include "Fix/DIFixTest.h"
#include "Fix/DIBatteryLocker.h"
#include "Sim/Fix/Locker.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFillerCap.h"
#include "Fix/DIFillerLook.h"
#include "Sim/Fix/Dipstick.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixHands.h"
#include "Fix/DIFixSubsystem.h"
#include "Game/DICharacter.h"
#include "Game/DIPlayerController.h"
#include "Help/SDIHelpScreen.h"
#include "Sim/Fix/Diagnosis.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIFluidCan.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Kit/DIOilSquirt.h"
#include "Kit/DIKitTable.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DITeardownComponent.h"

namespace DIFixTestDetail
{
FString FixRole()
{
	FString R;
	FParse::Value(FCommandLine::Get(), TEXT("DIFixTest="), R);
	return R;
}
// How long the guest may take over a round's work, and the host to see her start (s).
constexpr float GuestTimeout = 240.f;
} // namespace DIFixTestDetail

using namespace DIFixTestDetail;

const TCHAR* const ADIFixTest::Conditions[4] = {TEXT("batteries"), TEXT("fuel"), TEXT("stop"), TEXT("forded")};

ADIFixTest::ADIFixTest()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIFixTest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIFixTest, Round);
	DOREPLIFETIME(ADIFixTest, bGuestsTurn);
	DOREPLIFETIME(ADIFixTest, Leg);
}

void ADIFixTest::StartIfAsked(UWorld* World)
{
	if (!World || World->IsPlayInEditor() || World->GetNetMode() != NM_ListenServer || FixRole() != TEXT("host")) return;
	for (TActorIterator<ADIFixTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADIFixTest>()) { UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: fix host")); }
}

void ADIFixTest::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step); }

void ADIFixTest::Fail(const FString& Step, const FString& Why)
{
	bFailed = true;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
	Quit();
}

void ADIFixTest::Quit()
{
	if (bQuitting) return;
	bQuitting = true;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

// ---- steps ----

void ADIFixTest::Add(const FString& Name, TFunction<bool(float)> Do, float Timeout) { Steps.Add(FStep{Name, MoveTemp(Do), Timeout}); }

void ADIFixTest::Wait(float Seconds)
{
	TSharedRef<float> Left = MakeShared<float>(Seconds);
	Add(TEXT("wait"), [Left](float Dt) { return (*Left -= Dt) <= 0.f; }, Seconds + 5.f);
}

void ADIFixTest::Call(const FString& Name, TFunction<void()> Do)
{
	Add(Name, [Do](float) { Do(); return true; });
}

void ADIFixTest::RunSteps(float Dt)
{
	if (Steps.Num() == 0) return;
	StepAge += Dt;
	if (StepAge > Steps[0].Timeout)
	{
		Fail(Steps[0].Name, FString::Printf(TEXT("not done in %.0f s"), Steps[0].Timeout));
		return;
	}
	// (A step may add more behind it.)
	TFunction<bool(float)> Do = Steps[0].Do;
	if (Do(Dt))
	{
		if (Steps.Num()) Steps.RemoveAt(0);
		StepAge = 0.f;
	}
}

// ---- finding things ----

ADITruck* ADIFixTest::TheTruck() const
{
	UDIFixComponent* F = Fix();
	return F ? F->Truck() : nullptr;
}

UDIFixComponent* ADIFixTest::Fix() const
{
	const UDIFixSubsystem* S = UDIFixSubsystem::Get(this);
	if (!S) return nullptr;
	for (const TWeakObjectPtr<UDIFixComponent>& F : S->All())
		if (F.IsValid() && F->KindFix()) return F.Get();
	return nullptr;
}

APawn* ADIFixTest::Me() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? PC->GetPawn() : nullptr;
}

UDIFixHands* ADIFixTest::Hands() const
{
	APawn* P = Me();
	return P ? P->FindComponentByClass<UDIFixHands>() : nullptr;
}

UDIKitComponent* ADIFixTest::Kit() const { return UDIKitComponent::Of(Me()); }

bool ADIFixTest::StandBy(const FVector& Point, float OutCm)
{
	// Host: stood OutCm out from her by Point, on the ground, facing it: whichever of her sides, nose or tail first
	// gives a clear look at it (nothing but her in the way: the hands look through her own meshes) within reach.
	// (0.13.0 fix_test: a fixed side stood the host under a shelf or with her body between it and her terminals.)
	const ADITruck* T = TheTruck();
	APawn* Me = HostPawn();
	if (!T || !Me) return false;
	const FVector Local = T->GetActorTransform().InverseTransformPosition(Point);
	// (Her actor's x is across her, y along her: Vehicle/DITruckFrame. The side Point is on first.)
	const FVector Across = T->GetActorForwardVector() * (Local.X >= 0.0 ? 1.0 : -1.0);
	const FVector Along = T->GetActorRightVector() * (Local.Y >= 0.0 ? 1.0 : -1.0);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIFixTestStandBy), false);
	Q.AddIgnoredActor(T);
	Q.AddIgnoredActor(Me);
	for (const FVector& Out : {Across, Along, -Along, -Across})
	{
		FVector Stand = Point + Out.GetSafeNormal2D() * OutCm;
		FHitResult Hit;
		// (The ground from just over the point down: not a roof or a shelf over it.)
		if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(Stand.X, Stand.Y, Point.Z + 60.0), Stand - FVector(0, 0, 1000), ECC_WorldStatic, Q)) Stand = Hit.ImpactPoint + FVector(0, 0, 95);
		const FVector Eye = Stand + FVector(0, 0, 65);
		if (FVector::Dist(Eye, Point) > 190.0) continue;   // (the hands reach 2 m: UDIFixHands::Reach)
		if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Q) && Hit.Distance < FVector::Dist(Eye, Point) - 8.0) continue;
		const FRotator Face = (Point - Eye).Rotation();
		Me->TeleportTo(Stand, FRotator(0.f, Face.Yaw, 0.f), false, true);
		if (AController* C = Me->GetController()) C->SetControlRotation(Face);
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST stand by: %.0f cm from %s, %.0f cm off"), OutCm, *Point.ToCompactString(), FVector::Dist(Me->GetActorLocation(), Point));
		return true;
	}
	UE_LOG(LogDeadIron, Warning, TEXT("DI TEST stand by: no clear place %.0f cm from %s"), OutCm, *Point.ToCompactString());
	return false;
}

bool ADIFixTest::AimMeter()
{
	// Host: the meter's look on her terminals (stood by them again if pushed off or crept against); whether the hands
	// find them now.
	APawn* P = HostPawn();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	FVector Term, Eye;
	FRotator Rot;
	if (!PC || !Fix()->PointAt(EDIServicePoint::Terminals, Term)) return false;
	PC->GetPlayerViewPoint(Eye, Rot);
	// (Pushed off by her locker's door as it dropped open, or she crept: stood by her terminals again, a little
	// further out, clear of the door. 0.13.0 fix_test: the host ended 2.6 m off with her side in the look, or 39 cm
	// off with its eye in her bodywork as she crept on the soft ground.)
	static double LastStood = 0.0;
	if ((FVector::Dist(Eye, Term) > 180.0 || FVector::Dist(Eye, Term) < 70.0) && FPlatformTime::Seconds() - LastStood > 1.0)
	{
		LastStood = FPlatformTime::Seconds();
		StandBy(Term, 130.f);
		PC->GetPlayerViewPoint(Eye, Rot);
	}
	PC->SetControlRotation((Term - Eye).Rotation());
	const bool bAimed = Hands()->Aimed() == EDIServicePoint::Terminals;
	// (Not yet: why, once a second, for the log: what's in hand, how far, what a look along it meets first.)
	static double LastSaid = 0.0;
	if (!bAimed && FPlatformTime::Seconds() - LastSaid > 1.0)
	{
		LastSaid = FPlatformTime::Seconds();
		const UDIKitComponent* K = UDIKitComponent::Of(P);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIFixTestMeterAim), false);
		Q.AddIgnoredActor(P);
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Term, ECC_Visibility, Q);
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST meter-aim: aimed %d, in hand %s, carrying %s, %.0f cm to her terminals, the look meets %s"), int32(Hands()->Aimed()),
			K ? *K->InHand().ToString() : TEXT("-"), K && K->Carrying() ? *K->Carrying()->GetName() : TEXT("nothing"), FVector::Dist(Eye, Term),
			bHit ? *FString::Printf(TEXT("%s/%s at %.0f cm"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("-"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("-"), Hit.Distance) : TEXT("nothing"));
	}
	return bAimed;
}

void ADIFixTest::HostTo(EDIServicePoint P)
{
	// Host: stood by one of her places, as a player walks over to it. (The place the test first stood the host can be
	// past the hands' 4 m reach of a front filler, and she can creep on soft ground while the test works: 0.13.0.)
	FVector Place;
	if (Fix() && Fix()->PointAt(P, Place)) StandBy(Place, 110.f);
}

void ADIFixTest::HostCapOn(EDIServicePoint P)
{
	HostTo(P);
	// Host: its cap picked up from wherever it was put down and screwed back on from the hands.
	UDIKitComponent* K = UDIKitComponent::Of(HostPawn());
	UDIFillerLook* L = Fix() ? Fix()->FillerLook() : nullptr;
	ADIFillerCap* Cp = L ? L->LooseCap(P) : nullptr;
	if (!K || !Cp)
	{
		Fail(TEXT("cap-on"), TEXT("no cap of hers off to put back"));
		return;
	}
	if (K->Carrying() != Cp && !K->HostTake(Cp))
	{
		Fail(TEXT("cap-on"), TEXT("couldn't take the cap in hand"));
		return;
	}
	HostPawn()->FindComponentByClass<UDIFixHands>()->ServerCap_Implementation(Fix(), P, false);
}

ADIKitItem* ADIFixTest::Nearest(FName Kind) const
{
	const APawn* P = Me();
	if (!P) return nullptr;
	ADIKitItem* Best = nullptr;
	double BestD = 1e18;
	for (TActorIterator<ADIKitItem> It(GetWorld()); It; ++It)
	{
		if (It->Kind() != Kind || It->Holder() || It->FittedTo()) continue;
		if (It->Info() && It->Info()->Capacity > 0 && It->Amount() < 1.f) continue;
		const double D = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation());
		if (D < BestD)
		{
			BestD = D;
			Best = *It;
		}
	}
	return Best;
}

APawn* ADIFixTest::HostPawn() const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* P = PC ? PC->GetPawn() : nullptr;
	// (In her seat, the host's own character is the one she carries.)
	if (const ADITruck* T = Cast<ADITruck>(P))
		for (TActorIterator<ADICharacter> It(GetWorld()); It; ++It)
			if (It->GetAttachParentActor() == T) return *It;
	return P;
}

APawn* ADIFixTest::GuestPawn() const
{
	const APlayerController* Mine = GetWorld()->GetFirstPlayerController();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (PC && PC != Mine && Cast<ADICharacter>(PC->GetPawn())) return PC->GetPawn();
	}
	return nullptr;
}

// ---- tick ----

void ADIFixTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (bFailed || bQuitting) return;
	if (HasAuthority()) TickHost();
	else if (FixRole() == TEXT("guest")) TickGuest();
	RunSteps(DeltaSeconds);
}

// ---- host ----

void ADIFixTest::TickHost()
{
	if (Round < 0)
	{
		if (Age > 300.0)
		{
			Fail(TEXT("fix:joined"), TEXT("no guest with fixing hands, or no truck, in 300 s"));
			return;
		}
		APawn* G = GuestPawn();
		if (!G || !G->FindComponentByClass<UDIFixHands>() || !UDIKitComponent::Of(G) || !Fix() || !TheTruck()->SimState()) return;
		if (Age < 20.0) return; // (the guest's world settled: its truck, its bench)
		Pass(TEXT("fix:joined"));
		HostRound(0);
		return;
	}
	if (Round >= 0 && Round < Rounds && !GuestPawn())
	{
		// (The guest quits on a failure of its own: its log says what.)
		Fail(TEXT("fix:guest-left"), TEXT("the guest left before the rounds were done"));
		return;
	}
	if (Round >= Rounds && Steps.Num() == 0)
	{
		// Done: stays until the guest has gone (it quits on seeing the last round done), or a minute.
		PhaseAge += GetWorld()->GetDeltaSeconds();
		if (!GuestPawn() || PhaseAge > 60.0)
		{
			Pass(TEXT("fix:host-done"));
			Quit();
		}
	}
}

void ADIFixTest::HostPlace()
{
	// Both players by her: the host at her left front, the guest at her right (her nose is her actor's
	// -Y, her right +X), on the ground. (Placed by her heading alone, as the bench is laid.)
	ADITruck* T = TheTruck();
	if (!T) return;
	const FRotator Her = T->GetActorRotation();
	UE_LOG(LogDeadIron, Log, TEXT("DI TEST she is at %s, turned %s"), *T->GetActorLocation().ToString(), *Her.ToString());
	if (FMath::Abs(Her.Pitch) > 30.f || FMath::Abs(Her.Roll) > 30.f)
	{
		Fail(TEXT("fix:upright"), FString::Printf(TEXT("she isn't on her wheels (pitch %.0f, roll %.0f)"), Her.Pitch, Her.Roll));
		return;
	}
	const FTransform Frame(FRotator(0.f, Her.Yaw, 0.f), T->GetActorLocation());
	auto Put = [this, T, &Frame](APawn* P, const FVector& Local) {
		if (!P) return;
		FVector At = Frame.TransformPosition(Local);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIFixTestPlace), false);
		Q.AddIgnoredActor(T);
		Q.AddIgnoredActor(P);
		if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 1000), ECC_WorldStatic, Q)) At = Hit.ImpactPoint + FVector(0, 0, 100);
		const FRotator Face = (T->GetActorLocation() - At).GetSafeNormal2D().Rotation();
		// (Blocked where it would stand, it is put there anyway: the test must have them by her.)
		const bool bMoved = P->TeleportTo(At, Face) || P->TeleportTo(At, Face, false, true);
		if (AController* C = P->GetController()) C->SetControlRotation(Face);
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST place %s: %s, %.0f cm from her (wanted %s)"), *P->GetName(), bMoved ? TEXT("moved") : TEXT("NOT moved"),
			FVector::Dist(P->GetActorLocation(), T->GetActorLocation()), *At.ToString());
	};
	Put(HostPawn(), FVector(-210.f, -120.f, 0.f));
	Put(GuestPawn(), FVector(210.f, -60.f, 0.f));
	// The bench's things the guest takes, brought within its reach (a player walks over to them). In the
	// Yard the bench is laid at the shed's supplies spot, metres off, and the guest's take is a server call
	// that only works within UDIKitComponent::HostNear: build 20 failed "take booster: not done in 5 s".
	APawn* G = GuestPawn();
	if (!G) return;
	int32 N = 0;
	for (TActorIterator<ADIKitItem> It(GetWorld()); It; ++It)
	{
		const FName K = It->Kind();
		if ((K != TEXT("booster") && K != TEXT("jerry")) || It->Holder() || It->FittedTo()) continue;
		if (FVector::Dist(It->GetActorLocation(), G->GetActorLocation()) < UDIKitComponent::HostNear * 0.75f) continue;
		// (In a row out from its right, along her.)
		FVector At = Frame.TransformPosition(FVector(320.f, -60.f + (N++ - 1) * 70.f, 0.f));
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIFixTestBench), false);
		Q.AddIgnoredActor(T);
		Q.AddIgnoredActor(*It);
		if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 1000), ECC_WorldStatic, Q)) At = Hit.ImpactPoint + FVector(0, 0, 25);
		It->HostLay(FTransform(FRotator(0.f, Her.Yaw, 0.f), At));
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST bench: %s brought to the guest, %.0f cm off"), *K.ToString(), FVector::Dist(At, G->GetActorLocation()));
	}
}

void ADIFixTest::MeterOnBatteries(const FString& Tag)
{
	// Her battery locker drawn, its door dropping open, the meter's probes on her terminals and its screen
	// reading her volts live; looked away, "0.0", and the door shut again (the person, 1 Dec 2026: "the meter
	// seems to show 12.6 v all the time and doesnt respond"; "make the battery locker door open and shut so
	// that I can see the battery and the terminals"). The host stands by her locker and looks at her terminals.
	TSharedRef<FTransform> Was = MakeShared<FTransform>();
	Call(Tag + TEXT(":locker-open"), [this, Was]() {
		APawn* P = HostPawn();
		*Was = P->GetActorTransform();
		FVector Term;
		if (!Fix()->PointAt(EDIServicePoint::Terminals, Term)) return;
		// (A metre out from her, on the ground, by the locker, with a clear look at her terminals.)
		StandBy(Term, 95.f);
		UDIFixHands* H = P->FindComponentByClass<UDIFixHands>();
		H->ServerCap_Implementation(Fix(), EDIServicePoint::Locker, true);
		UDIKitComponent::Of(P)->ServerSetTool(TEXT("multimeter"));
	});
	Add(Tag + TEXT(":locker-open"), [this, Tag](float) {
		const UDIBatteryLocker* L = Fix()->BatteryLocker();
		if (!L || !Fix()->View().bLocker || L->DoorOpen() < 1.f) return false;
		const double Off = L->OffFromWorks();
		if (!L->Drawn()) Fail(Tag + TEXT(":locker-drawn"), TEXT("her battery locker isn't drawn (SM_LockerBox, SM_LockerDoor, SM_LockerBatteries: Tools/tools/ue_import_tools.py)"));
		// (0.8.0: it floated over the Carrier's deck, her centre of mass too high and back.)
		else if (Off < 0.0 || Off > 12.0) Fail(Tag + TEXT(":locker-place"), FString::Printf(TEXT("her battery locker is drawn %.0f cm from where her works put it (floating off her)"), Off));
		else Pass(FString::Printf(TEXT("%s:locker-open (its door down %.0f degrees)"), *Tag, L->DoorDegrees()));
		return true;
	}, 5.f);
	// Looked at her terminals: the hands find them, the probes go on, the screen reads her.
	Add(Tag + TEXT(":meter-aim"), [this](float) { return AimMeter(); }, 10.f);   // (10 s: the meter's mesh may still be loading in an editor run)
	// (Held on her terminals 0.4 s, looking at them all the while: she can creep on soft ground under the test.)
	TSharedRef<float> Held = MakeShared<float>(0.f);
	Add(Tag + TEXT(":meter-reads"), [this, Tag, Held](float Dt) {
		if (!AimMeter())
		{
			*Held = 0.f;
			return false;
		}
		*Held += Dt;
		if (*Held < 0.4f) return false;
		const UDIBatteryLocker* L = Fix()->BatteryLocker();
		const FString Want = UTF8_TO_TCHAR(DeadIronFix::MultimeterLcd(true, double(Fix()->View().Volts)).c_str());
		if (!Hands()->MeterLcdShown()) Fail(Tag + TEXT(":meter-reads"), TEXT("no reading drawn on the meter's screen (its Lcd socket: import it again)"));
		else if (Hands()->MeterLcd() != Want) Fail(Tag + TEXT(":meter-reads"), FString::Printf(TEXT("the meter reads %s, her batteries are at %s"), *Hands()->MeterLcd(), *Want));
		else if (!L || !L->ProbesShown()) Fail(Tag + TEXT(":probes"), TEXT("the meter's probes aren't drawn on her terminals"));
		else Pass(FString::Printf(TEXT("%s:meter-reads (%s V, probes on her terminals)"), *Tag, *Hands()->MeterLcd()));
		return true;
	}, 8.f);
	// Looked away: nothing across the probes.
	Call(Tag + TEXT(":meter-off"), [this]() {
		APlayerController* PC = Cast<APlayerController>(HostPawn()->GetController());
		if (PC) PC->SetControlRotation(PC->GetControlRotation() + FRotator(0.f, 120.f, 0.f));
	});
	Wait(0.5f);
	Call(Tag + TEXT(":meter-off"), [this, Tag]() {
		const UDIBatteryLocker* L = Fix()->BatteryLocker();
		if (Hands()->MeterLcd() != TEXT("0.0")) Fail(Tag + TEXT(":meter-off"), FString::Printf(TEXT("looked away from her, the meter still reads %s"), *Hands()->MeterLcd()));
		else if (L && L->ProbesShown()) Fail(Tag + TEXT(":meter-off"), TEXT("looked away, the probes are still drawn on her terminals"));
		else Pass(Tag + TEXT(":meter-off"));
		UDIKitComponent::Of(HostPawn())->ServerEmptyHands();
		HostPawn()->FindComponentByClass<UDIFixHands>()->ServerCap_Implementation(Fix(), EDIServicePoint::Locker, false);
	});
	Add(Tag + TEXT(":locker-shut"), [this, Tag, Was](float) {
		const UDIBatteryLocker* L = Fix()->BatteryLocker();
		if (!L || Fix()->View().bLocker || L->DoorOpen() > 0.f) return false;
		Pass(Tag + TEXT(":locker-shut"));
		HostPawn()->TeleportTo(Was->GetLocation(), Was->Rotator(), false, true);
		return true;
	}, 5.f);
	Wait(0.5f);
}

void ADIFixTest::HostRound(int32 R)
{
	Round = R;
	bGuestsTurn = false;
	Reported = -1;
	Leg = 0;
	const FString C = Conditions[R];
	const FString Tag = TEXT("fix:") + C;
	Call(Tag + TEXT(":deal"), [this, C, Tag]() {
		UDIFixComponent* F = Fix();
		const FString Said = F->HostDeal(C);
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST %s %s"), *Tag, *Said);
		if (!F->HostFaults().Num()) Fail(Tag + TEXT(":deal"), TEXT("nothing wrong with her: ") + Said);
		HostPlace();
	});
	Wait(1.5f);
	// "What's wrong with her?" (F1 beside her): her own help page names every fault dealt, and the help
	// opens at it (Sim/Fix/Diagnosis, Docs/Diagnosis.md).
	Call(Tag + TEXT(":her-page"), [this, Tag]() {
		UDIFixComponent* F = Fix();
		const FString Page = F->HerTopicText();
		FString Why;
		if (!F->HerTrouble()) Why = TEXT("she has faults but the page finds no trouble");
		for (const FString& Id : F->HostFaults())
		{
			if (!F->View().Faults.Contains(FName(*Id))) Why += TEXT(" ") + Id + TEXT(" not in her view;");
			const DeadIronFix::Diagnosis* D = DeadIronFix::DiagnosisOf(TCHAR_TO_UTF8(*Id));
			if (!D || !Page.Contains(UTF8_TO_TCHAR(D->Name))) Why += TEXT(" ") + Id + TEXT(" not on her page;");
		}
		ADIPlayerController* PC = Cast<ADIPlayerController>(HostPawn()->GetController());
		if (!PC) Why += TEXT(" no host controller;");
		else if (PC->HelpTruckFix() != F) Why += TEXT(" the help isn't about her from where the host stands;");
		else
		{
			PC->OpenHelp();
			const TSharedPtr<SDIHelpScreen> Screen = PC->GetHelpScreen();
			const FString At = Screen.IsValid() ? Screen->CurrentTopic() : FString(TEXT("(no help screen)"));
			if (At != UTF8_TO_TCHAR(DeadIronFix::HerFaultsId)) Why += TEXT(" F1 opened at ") + At + TEXT(";");
			PC->CloseHelp();
		}
		if (Why.IsEmpty()) Pass(Tag + TEXT(":her-page"));
		else Fail(Tag + TEXT(":her-page"), Why);
	});
	// On foot: her bonnet open, the dipstick out and the radiator's cap off (oil and water sound).
	Call(Tag + TEXT(":bonnet"), [this]() {
		UDITeardownComponent* TD = TheTruck()->FindComponentByClass<UDITeardownComponent>();
		if (!TD) return;
		for (const TCHAR* P : {TEXT("bonnetR"), TEXT("bonnetL"), TEXT("bonnetTop"), TEXT("lid")})
			if (!TD->IsGone(P) && !TD->IsOpen(P)) TD->HostSetOpen(P, true);
	});
	Add(Tag + TEXT(":bonnet"), [this](float) { return Fix()->View().bBonnetOpen; }, 5.f);
	Call(Tag + TEXT(":dipstick"), [this]() {
		UDIFixHands* H = HostPawn()->FindComponentByClass<UDIFixHands>();
		H->ServerCap_Implementation(Fix(), EDIServicePoint::Dipstick, true);
		H->ServerCap_Implementation(Fix(), EDIServicePoint::RadCap, true);
	});
	// The radiator's cap unscrews on her neck and comes up into the host's hands (the person, 2026-11-30).
	Call(Tag + TEXT(":cap-in-hand"), [this, Tag]() {
		UDIKitComponent* K = UDIKitComponent::Of(HostPawn());
		const ADIFillerCap* Cp = K ? Cast<ADIFillerCap>(K->Carrying()) : nullptr;
		const UDIFillerLook* L = Fix()->FillerLook();
		if (!Cp || Cp->Point() != EDIServicePoint::RadCap || Cp->Truck() != TheTruck()) Fail(Tag + TEXT(":cap-in-hand"), TEXT("the radiator's cap isn't in the host's hands"));
		else if (!Cp->Animating()) Fail(Tag + TEXT(":cap-in-hand"), TEXT("the cap didn't unscrew on her neck"));
		else if (L && L->CapShown(EDIServicePoint::RadCap)) Fail(Tag + TEXT(":cap-in-hand"), TEXT("her radiator still has a cap drawn on it"));
		else Pass(FString::Printf(TEXT("%s:cap-in-hand (unscrewing at %s)"), *Tag, *Cp->DrawnAt().ToCompactString()));
	});
	Wait(1.f);
	Call(Tag + TEXT(":oil-water"), [this, Tag]() {
		const FDIFixView& V = Fix()->View();
		if (!V.bDipstick || !V.bRadCap) Fail(Tag + TEXT(":oil-water"), TEXT("the dipstick or the radiator's cap didn't come out for the host's hands"));
		else Pass(FString::Printf(TEXT("%s:oil-water (oil at %.2f of the stick, water %.2f)"), *Tag, V.OilMark, V.Water));
		// Its cap off a second, her radiator shows an open neck going down dark, not a flat top (the person, 1 Dec
		// 2026: "the engine oil cap and radiator cap should show a hole").
		if (const UDIFillerLook* NL = Fix()->FillerLook())
		{
			// Its floor stands clear over her filler's point (her own filler's top showed through it as a flat
			// plate in 0.9.0: Data/Fix/filler_necks.json).
			FVector Point, Floor, Up;
			const bool bFloor = NL->NeckFloorAt(EDIServicePoint::RadCap, Floor, Up) && Fix()->PointAt(EDIServicePoint::RadCap, Point);
			const float Over = bFloor ? float(FVector::DotProduct(Floor - Point, Up)) : -1.f;
			if (V.bRadCap && !NL->NeckShown(EDIServicePoint::RadCap)) Fail(Tag + TEXT(":neck-open"), TEXT("her radiator's cap is off but no open neck is drawn"));
			else if (V.bRadCap && Over < 0.4f)
				Fail(Tag + TEXT(":neck-open"), FString::Printf(TEXT("her radiator's open neck's floor is %.1f cm over its filler: her own filler's top shows in it"), Over));
			else if (V.bRadCap) Pass(FString::Printf(TEXT("%s:neck-open (its floor %.1f cm over the filler)"), *Tag, Over));
		}
		// The dipstick drawn: lifted out of its tube and held up, the sump's oil on it (the person, 1 Dec 2026).
		if (const UDIFillerLook* L = Fix()->FillerLook())
		{
			const float Want = float(DeadIronFix::WetLength(V.OilMark));
			if (L->DipstickOut() < 0.85f) Fail(Tag + TEXT(":dipstick-up"), FString::Printf(TEXT("a second after it was drawn the dipstick is only %.0f%% of the way out"), L->DipstickOut() * 100.f));
			else if (!L->DipstickBladeShown()) Fail(Tag + TEXT(":dipstick-up"), TEXT("drawn out, its blade isn't drawn"));
			else if (FMath::Abs(L->DipstickWetCm() - Want) > 0.3f) Fail(Tag + TEXT(":dipstick-up"), FString::Printf(TEXT("the oil on it is %.1f cm, the sump says %.1f cm"), L->DipstickWetCm(), Want));
			else if (Want > 0.1f && !L->DipstickOilShown()) Fail(Tag + TEXT(":dipstick-up"), TEXT("its oil isn't drawn on it"));
			else if (float Over = 0.f; !L->DipstickUpright(Over))
				Fail(Tag + TEXT(":dipstick-up"), TEXT("drawn out, it isn't standing straight up over its tube (0.9.0: it went diagonal)"));
			else if (Over < float(DeadIronFix::OutHeight()) * 0.85f)
				Fail(Tag + TEXT(":dipstick-up"), FString::Printf(TEXT("drawn out, its handle is only %.0f cm over its tube"), Over));
			else Pass(FString::Printf(TEXT("%s:dipstick-up (%.1f cm of oil on it: %s)"), *Tag, L->DipstickWetCm(), UTF8_TO_TCHAR(DeadIronFix::MarkWords(V.OilMark))));
		}
	});
	// The cap reaches the hand once it has unscrewed and lifted (ADIFillerCap::UnscrewTime + ToHandTime, 1.1 s:
	// build 17 failed checking it at 1.0 s), then it is put down, so the hands are free for the dipstick.
	Add(Tag + TEXT(":cap-to-hand"), [this](float) {
		UDIKitComponent* K = UDIKitComponent::Of(HostPawn());
		const ADIFillerCap* Cp = K ? Cast<ADIFillerCap>(K->Carrying()) : nullptr;
		if (Cp && Cp->Animating()) return false;
		if (K) K->HostDropCarried();
		HostPawn()->FindComponentByClass<UDIFixHands>()->ServerCap_Implementation(Fix(), EDIServicePoint::Dipstick, false);
		return true;
	}, ADIFillerCap::UnscrewTime + ADIFillerCap::ToHandTime + 1.f);
	Wait(1.2f);
	Call(Tag + TEXT(":dipstick-home"), [this, Tag]() {
		const UDIFillerLook* L = Fix()->FillerLook();
		if (!L) return;
		float Over = 0.f;
		if (L->DipstickOut() > 0.f || L->DipstickBladeShown()) Fail(Tag + TEXT(":dipstick-home"), FString::Printf(TEXT("put back, the dipstick is still %.0f%% out"), L->DipstickOut() * 100.f));
		else if (!L->DipstickUpright(Over) || FMath::Abs(Over) > 0.5f) Fail(Tag + TEXT(":dipstick-home"), FString::Printf(TEXT("put back, its handle isn't on its tube (%.1f cm off)"), Over));
		else Pass(Tag + TEXT(":dipstick-home"));
	});
	// Drawn out and her bonnet shut on it: it goes home first (0.9.0: it stood out through the Wayfarer's shut
	// bonnet, where it couldn't be got at to put back).
	Call(Tag + TEXT(":dipstick-bonnet"), [this]() {
		HostPawn()->FindComponentByClass<UDIFixHands>()->ServerCap_Implementation(Fix(), EDIServicePoint::Dipstick, true);
	});
	Wait(1.f);
	Call(Tag + TEXT(":dipstick-bonnet"), [this]() {
		if (UDITeardownComponent* TD = TheTruck()->FindComponentByClass<UDITeardownComponent>())
			for (const TCHAR* P : {TEXT("bonnetR"), TEXT("bonnetL"), TEXT("bonnetTop"), TEXT("lid")})
				if (!TD->IsGone(P) && TD->IsOpen(P)) TD->HostSetOpen(P, false);
	});
	Wait(1.2f);
	Call(Tag + TEXT(":dipstick-bonnet"), [this, Tag]() {
		const FDIFixView& V = Fix()->View();
		const UDIFillerLook* L = Fix()->FillerLook();
		if (V.bBonnetOpen) Pass(Tag + TEXT(":dipstick-bonnet (her bonnet can't be shut here: skipped)"));
		else if (V.bDipstick || (L && L->DipstickBladeShown())) Fail(Tag + TEXT(":dipstick-bonnet"), TEXT("her bonnet shut, her dipstick is still drawn out"));
		else Pass(Tag + TEXT(":dipstick-bonnet"));
		if (UDITeardownComponent* TD = TheTruck()->FindComponentByClass<UDITeardownComponent>())
			for (const TCHAR* P : {TEXT("bonnetR"), TEXT("bonnetL"), TEXT("bonnetTop"), TEXT("lid")})
				if (!TD->IsGone(P) && !TD->IsOpen(P)) TD->HostSetOpen(P, true);
	});
	Add(Tag + TEXT(":bonnet-again"), [this](float) { return Fix()->View().bBonnetOpen; }, 5.f);
	if (R == 0) MeterOnBatteries(Tag);
	if (R == 0)
	{
		// Found low on both, as every old truck is: the host tops her up from the bench's cans.
		auto TopUp = [this, Tag](FName Kind, EDIServicePoint At) {
			const FString Step = Tag + TEXT(":top-up ") + Kind.ToString();
			Call(Step, [this, Kind, At, Step]() {
				UDIFixHands* H = HostPawn()->FindComponentByClass<UDIFixHands>();
				UDIKitComponent* K = UDIKitComponent::Of(HostPawn());
				// (Walked over to the filler first, as a player does.)
				HostTo(At);
				// (Its cap off into the hands, unless it is off already.)
				H->ServerCap_Implementation(Fix(), At, true);
				ADIKitItem* Can = nullptr;
				for (TActorIterator<ADIKitItem> It(GetWorld()); It; ++It)
					if (It->Kind() == Kind && !It->Holder() && !It->FittedTo() && It->Amount() > 0.5f) Can = *It;
				// (Carried over from the bench: taking it puts the cap in the hands down first.)
				if (Can) K->HostTake(Can);
				const ADIFillerCap* Cp = Fix()->FillerLook() ? Fix()->FillerLook()->LooseCap(At) : nullptr;
				if (!Cp) Fail(Step + TEXT(":cap"), TEXT("no cap of that filler off her"));
				else if (Cp->Holder()) Fail(Step + TEXT(":cap"), TEXT("the cap is still in someone's hands with the can carried"));
				else if (!Cast<ADIFluidCan>(Can)) Fail(Step + TEXT(":can"), TEXT("the can isn't drawn as a fluid can (Data/Kit/items.json actor)"));
				else Pass(Step + TEXT(":cap-put-down"));
				bSawPour = bSawStream = false;
			});
			// Poured until the can is empty or she takes no more (nothing has gone in for a second).
			TSharedRef<float> Idle = MakeShared<float>(0.f), Was = MakeShared<float>(-1.f);
			Add(Step, [this, At, Idle, Was](float Dt) {
				UDIKitComponent* K = UDIKitComponent::Of(HostPawn());
				ADIKitItem* Can = K ? K->Carrying() : nullptr;
				if (!Can) return true;
				Clock += Dt;
				if (Clock >= 0.2f)
				{
					HostPawn()->FindComponentByClass<UDIFixHands>()->ServerPour_Implementation(Fix(), At, Clock);
					Clock = 0.f;
				}
				if (const ADIFluidCan* FC = Cast<ADIFluidCan>(Can))
				{
					bSawPour |= FC->IsPouring() && FC->PourBlend() > 0.9f;
					bSawStream |= FC->StreamShown();
				}
				*Idle = Can->Amount() == *Was ? *Idle + Dt : 0.f;
				*Was = Can->Amount();
				return Can->Amount() < 0.1f || *Idle > 1.f;
			}, 30.f);
			Call(Step, [this, At, Step]() {
				if (!bSawPour) Fail(Step + TEXT(":pour-shown"), TEXT("the can never tipped over her filler"));
				else if (!bSawStream) Fail(Step + TEXT(":pour-shown"), TEXT("no stream ran from the can into her filler"));
				else Pass(Step + TEXT(":pour-shown"));
				if (UDIKitComponent* K = UDIKitComponent::Of(HostPawn())) K->HostDropCarried();
				HostCapOn(At);
			});
			Wait(0.2f);
			Call(Step, [this, At, Step]() {
				const UDIFillerLook* L = Fix()->FillerLook();
				const bool bOff = At == EDIServicePoint::RadCap ? Fix()->View().bRadCap : Fix()->View().bOilCap;
				if (bOff) Fail(Step + TEXT(":cap-on"), TEXT("the cap didn't go back on from the hands"));
				else if (L && L->LooseCap(At)) Fail(Step + TEXT(":cap-on"), TEXT("the cap went on but is still lying about"));
				else if (L && !L->CapShown(At)) Fail(Step + TEXT(":cap-on"), TEXT("no cap drawn on her filler"));
				else Pass(FString::Printf(TEXT("%s:cap-on%s"), *Step, L && L->ScrewingOn(At) ? TEXT(" (screwing down)") : TEXT("")));
			});
		};
		TopUp(TEXT("water"), EDIServicePoint::RadCap);
		TopUp(TEXT("engineOil"), EDIServicePoint::OilCap);
		Call(Tag + TEXT(":topped-up"), [this, Tag]() {
			const FDIFixView& V = Fix()->View();
			if (V.Water < 0.85f || V.OilMark < 0.6f) Fail(Tag + TEXT(":topped-up"), FString::Printf(TEXT("oil %.2f, water %.2f"), V.OilMark, V.Water));
			else Pass(FString::Printf(TEXT("%s:topped-up (oil %.2f, water %.2f)"), *Tag, V.OilMark, V.Water));
		});
		// The running gear's fillers (Docs/RunningGear.md "Topping up and bleeding"): each on her own part's mesh,
		// the gearbox's level plug out and back, and a beat of bleeding at the nipple seen.
		Call(Tag + TEXT(":running-fillers"), [this, Tag]() {
			UDIFixComponent* F = Fix();
			const EDIServicePoint Ps[4] = {EDIServicePoint::GearPlug, EDIServicePoint::AxlePlug, EDIServicePoint::BrakeCap, EDIServicePoint::BleedNipple};
			FString Missing;
			for (EDIServicePoint P : Ps)
			{
				FVector At;
				if (!F->PointAt(P, At)) Missing += FString::Printf(TEXT(" %d"), int32(P));
			}
			if (!Missing.IsEmpty()) { Fail(Tag + TEXT(":running-fillers"), TEXT("no place on her for fillers") + Missing + TEXT(" (her gearbox, axle1, masterCylinder or drum2 mesh not drawn?)")); return; }
			F->HostSetCap(EDIServicePoint::GearPlug, true);
			const bool bOut = F->View().bGearPlug;
			const float Level = F->View().GearLevel;
			F->HostSetCap(EDIServicePoint::GearPlug, false);
			const uint16 Beats = F->View().BrakeBeats;
			const FString Said = F->HostBleedBrakes(0.25f);
			if (!bOut || F->View().bGearPlug) Fail(Tag + TEXT(":running-fillers"), TEXT("the gearbox's level plug wouldn't come out and go back"));
			else if (F->View().BrakeBeats == Beats) Fail(Tag + TEXT(":running-fillers"), TEXT("bleeding at the nipple did nothing: ") + Said);
			else Pass(FString::Printf(TEXT("%s:running-fillers (gearbox %.2f full, reservoir %.2f)"), *Tag, Level, F->View().BrakeLevel));
		});
	}
	else Call(Tag + TEXT(":rad-cap"), [this]() { HostCapOn(EDIServicePoint::RadCap); });
	// In her seat: master on, and she won't start.
	Call(Tag + TEXT(":board"), [this, Tag]() {
		if (!TheTruck()->Board(HostPawn())) Fail(Tag + TEXT(":board"), TEXT("couldn't get in"));
	});
	Wait(1.f);
	// In the cab (Docs/CabView.md): the camera at her driver's eye, and her master switch clicked on and off.
	Call(Tag + TEXT(":cab-view"), [this, Tag]() {
		ADITruck* T = TheTruck();
		FString Why;
		if (!T->CheckCabView(Why)) Fail(Tag + TEXT(":cab-view"), Why);
		else
		{
			const bool bWas = T->TestControls().bMaster;
			const bool bPressed = T->PressCabControl(TEXT("master"));
			const bool bNow = T->TestControls().bMaster;
			T->PressCabControl(TEXT("master"));
			if (!bPressed || bNow == bWas || T->TestControls().bMaster != bWas) Fail(Tag + TEXT(":cab-view"), TEXT("a click on the master switch didn't throw it"));
			else Pass(Tag + TEXT(":cab-view"));
		}
	});
	Call(Tag + TEXT(":crank"), [this]() {
		FDITruckControls& W = TheTruck()->TestControls();
		W.bMaster = true;
		W.bStop = false;
		W.bHandbrake = true;
		W.Gear = 0;
		W.bStarter = true;
	});
	Wait(4.f);
	Call(Tag + TEXT(":wont-start"), [this, Tag]() {
		ADITruck* T = TheTruck();
		T->TestControls().bStarter = false;
		if (T->ShownRunning()) Fail(Tag + TEXT(":wont-start"), TEXT("she started as found"));
		else Pass(Tag + TEXT(":wont-start"));
		T->TestControls().bMaster = false;
		T->DriverLeavesGame();
	});
	Wait(1.f);
	Call(Tag + TEXT(":guests-turn"), [this]() {
		HostPlace();
		bGuestsTurn = true;
	});
	Add(Tag + TEXT(":guest-fixed"), [this, R](float) { return Reported == R; }, GuestTimeout);
	if (C == TEXT("forded"))
	{
		// The guest has dried her starter, drained and bled her fuel, and cracked her injectors: the host
		// turns her over to blow the water out of her cylinders, then hands her back to have them done up.
		Call(Tag + TEXT(":cracked"), [this, Tag]() {
			bGuestsTurn = false;
			if (GuestFound != TEXT("forded:cracked")) Fail(Tag + TEXT(":guest-cracked"), TEXT("the guest says ") + GuestFound);
			else Pass(Tag + TEXT(":guest-cracked"));
			UE_LOG(LogDeadIron, Log, TEXT("DI TEST %s left: %s"), *Tag, *Fix()->HostFaultsText());
			if (!TheTruck()->Board(HostPawn())) Fail(Tag + TEXT(":board"), TEXT("couldn't get in"));
		});
		Wait(1.f);
		TSharedRef<bool> SawWater = MakeShared<bool>(false);
		Call(Tag + TEXT(":blow-through"), [this]() {
			FDITruckControls& W = TheTruck()->TestControls();
			W.bMaster = true;
			W.bStop = false;
			W.bHandbrake = true;
			W.Gear = 0;
			W.bStarter = true;
		});
		Add(Tag + TEXT(":blow-through"), [this, SawWater](float) {
			*SawWater |= Fix()->View().Spit == EDIOutSeen::Water;
			const DeadIronSim::TruckState* S = TheTruck()->SimState();
			return S && S->FaultIn("engine", "water") <= 0;
		}, 25.f);
		Wait(1.5f);
		Call(Tag + TEXT(":blown-clear"), [this, Tag, SawWater]() {
			ADITruck* T = TheTruck();
			T->TestControls().bStarter = false;
			if (T->ShownRunning()) Fail(Tag + TEXT(":blown-clear"), TEXT("she fired with her injectors cracked"));
			else if (!*SawWater) Fail(Tag + TEXT(":blown-clear"), TEXT("no water seen at the cracked injectors"));
			else Pass(FString::Printf(TEXT("%s:blown-clear (%s at the injectors now)"), *Tag, *UEnum::GetValueAsString(Fix()->View().Spit)));
			T->TestControls().bMaster = false;
			T->DriverLeavesGame();
		});
		Wait(1.f);
		Call(Tag + TEXT(":guests-turn"), [this]() {
			HostPlace();
			Reported = -1;
			Leg = 1;
			bGuestsTurn = true;
		});
		Add(Tag + TEXT(":guest-fixed"), [this, R](float) { return Reported == R; }, GuestTimeout);
	}
	Call(Tag + TEXT(":found"), [this, Tag, C]() {
		bGuestsTurn = false;
		if (GuestFound == C) Pass(Tag + TEXT(":guest-found-it"));
		else Fail(Tag + TEXT(":guest-found-it"), TEXT("the guest found ") + GuestFound);
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST %s left: %s"), *Tag, *Fix()->HostFaultsText());
		if (!TheTruck()->Board(HostPawn())) Fail(Tag + TEXT(":board"), TEXT("couldn't get in"));
	});
	Wait(1.f);
	Call(Tag + TEXT(":start"), [this]() {
		FDITruckControls& W = TheTruck()->TestControls();
		W.bMaster = true;
		W.bStop = false;
		W.bStarter = true;
	});
	Add(Tag + TEXT(":starts"), [this](float) { return TheTruck()->ShownRunning(); }, 12.f);
	Call(Tag + TEXT(":started"), [this, Tag]() {
		TheTruck()->TestControls().bStarter = false;
		Pass(Tag + TEXT(":started"));
	});
	Wait(3.f);
	Call(Tag + TEXT(":runs"), [this, Tag]() {
		if (!TheTruck()->ShownRunning()) Fail(Tag + TEXT(":runs"), TEXT("she stalled"));
		else Pass(Tag + TEXT(":runs"));
	});
	if (R == Rounds - 1)
	{
		// Drive her out: first gear, the handbrake off, a steady foot.
		Call(TEXT("fix:drive-out"), [this]() {
			ADITruck* T = TheTruck();
			if (Fix()->Booster())
				if (ADIKitItem* B = Fix()->HostBoosterOff()) B->HostDrop();
			DriveFrom = T->GetActorLocation();
			FDITruckControls& W = T->TestControls();
			W.bHandbrake = false;
			W.Range = 0;
			W.Gear = 1;
			T->TestPedals(0.6f, 0.f, 0.f);
		});
		Add(TEXT("fix:drive-out"), [this](float) { return FVector::Dist(TheTruck()->GetActorLocation(), DriveFrom) >= 800.f; }, 25.f);
		Call(TEXT("fix:drove-out"), [this]() {
			ADITruck* T = TheTruck();
			T->TestPedals(0.f, 1.f, 0.f);
			Pass(FString::Printf(TEXT("fix:drove-out %.1f m"), FVector::Dist(T->GetActorLocation(), DriveFrom) / 100.f));
		});
		Wait(3.f);
	}
	// Stopped and left.
	Call(Tag + TEXT(":stop"), [this]() {
		FDITruckControls& W = TheTruck()->TestControls();
		W.Gear = 0;
		W.bHandbrake = true;
		W.bStop = true;
		TheTruck()->TestPedals(0.f, 0.f, 0.f);
	});
	Add(Tag + TEXT(":stops"), [this](float) { return !TheTruck()->ShownRunning(); }, 10.f);
	Call(Tag + TEXT(":leave"), [this]() {
		FDITruckControls& W = TheTruck()->TestControls();
		W.bStop = false;
		W.bMaster = false;
		TheTruck()->DriverLeavesGame();
	});
	Wait(1.f);
	Call(Tag + TEXT(":next"), [this, R]() {
		if (R < Rounds - 1) HostRound(R + 1);
		else
		{
			Round = Rounds;
			PhaseAge = 0.0;
		}
	});
}

void ADIFixTest::HostReport(int32 InRound, const FString& Found)
{
	if (InRound != Round || !bGuestsTurn) return;
	GuestFound = Found;
	Reported = InRound;
	// (The forded round's first word is that her injectors are cracked, ready to be turned over.)
	Pass(FString::Printf(TEXT("fix:%s:%s"), Conditions[FMath::Clamp(InRound, 0, Rounds - 1)], Found.EndsWith(TEXT(":cracked")) ? TEXT("guest-says-cracked") : TEXT("guest-says-fixed")));
}

// ---- guest ----

void ADIFixTest::TickGuest()
{
	if (Round >= Rounds && Started >= Rounds - 1 && Steps.Num() == 0)
	{
		Pass(TEXT("fix:guest-done"));
		Quit();
		return;
	}
	if (Round >= 0 && Round < Rounds && bGuestsTurn && Started < Round && Steps.Num() == 0 && Fix() && Hands() && Kit())
	{
		Started = Round;
		GuestRound(Round);
	}
	if (Age > 1800.0) Fail(TEXT("fix:guest"), TEXT("the host never finished"));
}

void ADIFixTest::GuestRound(int32 R)
{
	const FString Tag = FString(TEXT("fix:")) + Conditions[R];
	UE_LOG(LogDeadIron, Log, TEXT("DI TEST %s: the guest's turn"), *Tag);
	// What anyone would do: the meter on her batteries, then the fuel at the bleed screw.
	Call(Tag + TEXT(":hands"), [this]() { Kit()->ServerEmptyHands(); });
	Wait(0.5f);
	Call(Tag + TEXT(":locker"), [this]() { Hands()->ServerCap(Fix(), EDIServicePoint::Locker, true); });
	Add(Tag + TEXT(":locker"), [this](float) { return Fix()->View().bLocker; }, 5.f);
	Call(Tag + TEXT(":meter"), [this]() { Kit()->ServerSetTool(TEXT("multimeter")); });
	Wait(1.5f);
	Call(Tag + TEXT(":meter"), [this, Tag]() {
		GuestVolts = Fix()->View().Volts;
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST %s: the multimeter reads %.1f V"), *Tag, GuestVolts);
		Kit()->ServerSetTool(TEXT("spanner"));
	});
	Wait(1.f);
	Call(Tag + TEXT(":bleed"), [this]() { Hands()->ServerBleed(Fix(), true); });
	Add(Tag + TEXT(":bleed"), [this](float) { return Fix()->View().bBleedOpen; }, 5.f);
	Call(Tag + TEXT(":hands"), [this]() {
		Kit()->ServerEmptyHands();
		LastStrokes = Fix()->View().Strokes;
	});
	Wait(0.6f);
	for (int32 i = 0; i < 3; i++)
	{
		Call(Tag + TEXT(":prime"), [this]() { Hands()->ServerPrime(Fix()); });
		Wait(0.85f);
	}
	Add(Tag + TEXT(":prime"), [this](float) { return Fix()->View().Strokes >= uint16(LastStrokes + 3); }, 5.f);
	Call(Tag + TEXT(":diagnose"), [this, R, Tag]() {
		const FDIFixView& V = Fix()->View();
		GuestBleed = V.Bleed;
		// (Through a ford: beads of water on her starter, or water in the filter's bowl, say so first.)
		const bool bForded = V.StarterDamp > 0.05f || V.BowlWater > 0.05f;
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST %s: her starter %.2f wet, the bowl %.2f water"), *Tag, V.StarterDamp, V.BowlWater);
		const FString Found = bForded ? TEXT("forded") : GuestVolts < 24.f ? TEXT("batteries") : (GuestBleed == EDIBleedSeen::Nothing || GuestBleed == EDIBleedSeen::Air) ? TEXT("fuel") : TEXT("stop");
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST %s: %.1f V, the bleed screw gives %d: the guest says %s"), *Tag, GuestVolts, int32(GuestBleed), *Found);
		Pass(Tag + TEXT(":diagnosed ") + Found);
		GuestFix(R, Found);
	});
}

void ADIFixTest::GuestFix(int32 R, const FString& Found)
{
	const FString Tag = FString(TEXT("fix:")) + Conditions[R];
	auto Spanner = [this, Tag](bool bOpen) {
		Call(Tag + TEXT(":spanner"), [this]() { Kit()->ServerSetTool(TEXT("spanner")); });
		Wait(0.6f);
		Call(Tag + TEXT(":bleed"), [this, bOpen]() { Hands()->ServerBleed(Fix(), bOpen); });
		Add(Tag + TEXT(":bleed"), [this, bOpen](float) { return Fix()->View().bBleedOpen == bOpen; }, 5.f);
		Call(Tag + TEXT(":hands"), [this]() { Kit()->ServerEmptyHands(); });
		Wait(0.6f);
	};
	auto Take = [this, Tag](FName Kind) {
		Call(Tag + TEXT(":take ") + Kind.ToString(), [this, Tag, Kind]() {
			ADIKitItem* I = Nearest(Kind);
			if (!I) Fail(Tag + TEXT(":take ") + Kind.ToString(), TEXT("none on the bench"));
			else Kit()->ServerTake(I);
		});
		Add(Tag + TEXT(":take ") + Kind.ToString(), [this, Kind](float) { return Kit()->Carrying() && Kit()->Carrying()->Kind() == Kind; }, 5.f);
	};
	auto BleedThrough = [this, Tag]() {
		// Pump the primer with the screw cracked until it gives solid fuel.
		Clock = 0.f;
		Add(Tag + TEXT(":bleed-through"), [this](float Dt) {
			Clock -= Dt;
			const FDIFixView& V = Fix()->View();
			if (V.Strokes != LastStrokes)
			{
				LastStrokes = V.Strokes;
				if (V.Bleed == EDIBleedSeen::Fuel) return true;
			}
			if (Clock <= 0.f)
			{
				Hands()->ServerPrime(Fix());
				Clock = 0.85f;
			}
			return false;
		}, 60.f);
		Call(Tag + TEXT(":bled"), [this, Tag]() { Pass(FString::Printf(TEXT("%s:bled"), *Tag)); });
	};
	if (Found == TEXT("forded"))
	{
		// Her starter dried with the dispersant, so it turns her fast enough.
		Call(Tag + TEXT(":dispersant"), [this]() { Kit()->ServerSetTool(TEXT("dispersant")); });
		Wait(0.6f);
		Clock = 0.f;
		Add(Tag + TEXT(":dry"), [this](float Dt) {
			Clock += Dt;
			if (Clock >= 0.25f)
			{
				Hands()->ServerDry(Fix(), Clock);
				Clock = 0.f;
			}
			return Fix()->View().StarterDamp <= 0.f;
		}, 20.f);
		Call(Tag + TEXT(":dried"), [this, Tag]() {
			Pass(Tag + TEXT(":dried"));
			Kit()->ServerEmptyHands();
		});
		Wait(0.6f);
		// The bowl's drain tap open until diesel runs instead of water, and shut.
		Call(Tag + TEXT(":drain"), [this]() { Hands()->ServerDrain(Fix(), true); });
		TSharedRef<bool> SawWater = MakeShared<bool>(false);
		Add(Tag + TEXT(":drain"), [this, SawWater](float) {
			const FDIFixView& V = Fix()->View();
			*SawWater |= V.bDrainOpen && V.DrainOut == EDIOutSeen::Water;
			return V.bDrainOpen && V.DrainOut != EDIOutSeen::Water && V.DrainOut != EDIOutSeen::Nothing;
		}, 40.f);
		Call(Tag + TEXT(":drained"), [this, Tag, SawWater]() {
			Hands()->ServerDrain(Fix(), false);
			if (!*SawWater) Fail(Tag + TEXT(":drained"), TEXT("no water ran out of the bowl"));
			else Pass(FString::Printf(TEXT("%s:drained (the bowl %.2f water)"), *Tag, Fix()->View().BowlWater));
		});
		Add(Tag + TEXT(":drain shut"), [this](float) { return !Fix()->View().bDrainOpen; }, 5.f);
		// The drain drew air: bled through at the screw (cracked open since the diagnosis), done up.
		Call(Tag + TEXT(":hands"), [this]() { LastStrokes = Fix()->View().Strokes; });
		BleedThrough();
		Spanner(false);
		// Her injectors cracked with the spanner, for the host to turn her over.
		Call(Tag + TEXT(":spanner"), [this]() { Kit()->ServerSetTool(TEXT("spanner")); });
		Wait(0.6f);
		Call(Tag + TEXT(":crack"), [this]() { Hands()->ServerInjectors(Fix(), true); });
		Add(Tag + TEXT(":crack"), [this](float) { return Fix()->View().bCracked; }, 5.f);
		Call(Tag + TEXT(":report cracked"), [this, R]() { Hands()->ServerTestReport(R, TEXT("forded:cracked")); });
		Add(Tag + TEXT(":host-turns-her"), [this](float) { return Leg == 1 && bGuestsTurn; }, GuestTimeout);
		Call(Tag + TEXT(":do up"), [this]() { Hands()->ServerInjectors(Fix(), false); });
		Add(Tag + TEXT(":do up"), [this, Tag](float) {
			if (Fix()->View().bCracked) return false;
			Pass(Tag + TEXT(":done-up"));
			return true;
		}, 5.f);
		Call(Tag + TEXT(":hands"), [this]() { Kit()->ServerEmptyHands(); });
		Wait(0.6f);
	}
	else if (Found == TEXT("batteries"))
	{
		Spanner(false);
		Take(TEXT("booster"));
		Call(Tag + TEXT(":booster"), [this]() { Hands()->ServerTerminals(Fix()); });
		Add(Tag + TEXT(":booster"), [this](float) { return Fix()->View().bBooster; }, 5.f);
	}
	else if (Found == TEXT("fuel"))
	{
		// Fill her: the cap off, a jerry can poured in, put down.
		Call(Tag + TEXT(":fuel-cap"), [this]() { Hands()->ServerCap(Fix(), EDIServicePoint::FuelCap, true); });
		Add(Tag + TEXT(":fuel-cap"), [this](float) { return Fix()->View().bFuelCap; }, 5.f);
		// The guest sees its own hands take the cap as it unscrews (the host spawned it; it came over the wire).
		Add(Tag + TEXT(":fuel-cap-in-hand"), [this, Tag](float) {
			const ADIFillerCap* Cp = Cast<ADIFillerCap>(Kit()->Carrying());
			if (!Cp || Cp->Point() != EDIServicePoint::FuelCap) return false;
			Pass(Tag + TEXT(":fuel-cap-in-hand"));
			return true;
		}, 5.f);
		Take(TEXT("jerry"));
		Clock = 0.f;
		Call(Tag + TEXT(":pour"), [this]() { bSawPour = bSawStream = false; });
		Add(Tag + TEXT(":pour"), [this](float Dt) {
			Clock += Dt;
			if (Clock >= 0.2f)
			{
				Hands()->ServerPour(Fix(), EDIServicePoint::FuelCap, Clock);
				Clock = 0.f;
			}
			const ADIKitItem* Can = Kit()->Carrying();
			// (Seen here, on the guest's machine: the host said it pours.)
			if (const ADIFluidCan* FC = Cast<ADIFluidCan>(Can))
			{
				bSawPour |= FC->IsPouring() && FC->PourBlend() > 0.9f;
				bSawStream |= FC->StreamShown();
			}
			return !Can || Can->Amount() < 0.5f;
		}, 20.f);
		Call(Tag + TEXT(":pour-seen"), [this, Tag]() {
			if (!bSawPour || !bSawStream) Fail(Tag + TEXT(":pour-seen"), FString::Printf(TEXT("the guest saw the can tip %d, its stream %d"), bSawPour ? 1 : 0, bSawStream ? 1 : 0));
			else Pass(Tag + TEXT(":pour-seen"));
		});
		Call(Tag + TEXT(":put down"), [this]() { Kit()->ServerDrop(); });
		Wait(0.8f);
		// Its cap picked up from where it was put down, and screwed back on.
		Take(TEXT("fuelCap"));
		Call(Tag + TEXT(":fuel-cap"), [this]() { Hands()->ServerCap(Fix(), EDIServicePoint::FuelCap, false); });
		Add(Tag + TEXT(":fuel-cap on"), [this, Tag](float) {
			if (Fix()->View().bFuelCap || Kit()->Carrying()) return false;
			Pass(Tag + TEXT(":fuel-cap-on"));
			return true;
		}, 5.f);
		Wait(0.5f);
		// Bleed her: pump the primer with the screw cracked until it gives solid fuel.
		BleedThrough();
		Spanner(false);
	}
	else
	{
		// Her stop lever: penetrating oil, a minute to soak in, then worked by hand until it gives.
		Spanner(false);
		Call(Tag + TEXT(":oilcan"), [this]() { Kit()->ServerSetTool(TEXT("oilcan")); });
		Wait(0.6f);
		// The can held down (left mouse): oil squirts from its straw and it's heard; let go, it stops and
		// what's in the air lands (the person, 1 Dec 2026; Kit/DIOilSquirt).
		Call(Tag + TEXT(":squirt"), [this]() { Kit()->bTestSquirt = true; });
		Wait(0.7f);
		Call(Tag + TEXT(":squirt"), [this, Tag]() {
			UDIKitComponent* K = Kit();
			FVector At, Dir;
			if (!K->Squirting()) Fail(Tag + TEXT(":squirt"), TEXT("left mouse held with the oil can in hand, it isn't squirting"));
			else if (!FDIOilSquirt::NozzleOf(K, At, Dir)) Fail(Tag + TEXT(":squirt"), TEXT("no nozzle: the oil can isn't drawn in the hand"));
			else if (K->SquirtDrops() < 5) Fail(Tag + TEXT(":squirt"), FString::Printf(TEXT("only %d drops of oil in the air"), K->SquirtDrops()));
			else if (!K->SquirtSounding()) Fail(Tag + TEXT(":squirt"), TEXT("squirting, but its spray isn't heard (oil_squirt_0: Tools/ue_build_workshop.py)"));
			else Pass(FString::Printf(TEXT("%s:squirt (%d drops in the air from %s, heard)"), *Tag, K->SquirtDrops(), *At.ToCompactString()));
			K->bTestSquirt = false;
		});
		Wait(2.f);
		Call(Tag + TEXT(":squirt-stops"), [this, Tag]() {
			const UDIKitComponent* K = Kit();
			if (K->Squirting() || K->SquirtDrops() > 0 || K->SquirtSounding())
				Fail(Tag + TEXT(":squirt-stops"), FString::Printf(TEXT("let go two seconds ago: squirting %d, %d drops in the air, heard %d"), K->Squirting() ? 1 : 0, K->SquirtDrops(), K->SquirtSounding() ? 1 : 0));
			else Pass(Tag + TEXT(":squirt-stops"));
		});
		Call(Tag + TEXT(":oil"), [this]() { Hands()->ServerOilStop(Fix()); });
		Add(Tag + TEXT(":oil"), [this](float) { return Fix()->View().bStopWet; }, 5.f);
		Call(Tag + TEXT(":hands"), [this]() { Kit()->ServerEmptyHands(); });
		Wait(0.6f);
		Clock = 0.f;
		TSharedRef<float> Worked = MakeShared<float>(0.f);
		Add(Tag + TEXT(":work"), [this, Worked](float Dt) {
			Clock += Dt;
			*Worked += Dt;
			if (Clock >= 0.25f)
			{
				Hands()->ServerWorkStop(Fix(), 0.4f);
				Clock = 0.f;
			}
			return *Worked >= 10.f;
		}, 15.f);
	}
	Call(Tag + TEXT(":report"), [this, R, Found]() { Hands()->ServerTestReport(R, Found); });
}
