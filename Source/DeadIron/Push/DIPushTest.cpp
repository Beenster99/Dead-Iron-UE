#include "Push/DIPushTest.h"

#include "Avatar/DIAvatarComponent.h"
#include "Components/CapsuleComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Lights/DIWorkPower.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Push/DIPushHands.h"
#include "Push/DIPushSubsystem.h"
#include "Sim/Push/Push.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

namespace DIPushTestDetail
{
const TCHAR* PushTag = TEXT("push");
constexpr double MostSeconds = 420.0;
constexpr float Gap = 48.f;   // cm from her tail to the middle of the player's feet: his capsule just off her
} // namespace DIPushTestDetail
using namespace DIPushTestDetail;
using DeadIronPush::EPlace;
using DeadIronPush::EWhy;

ADIPushTest::ADIPushTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADIPushTest::StartIfAsked(UWorld* World)
{
	if (!World) return;
	FString Value;
	const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("DIPushTest")) || FParse::Value(FCommandLine::Get(), TEXT("-DIPushTest="), Value);
	if (!bAsked) return;
	for (TActorIterator<ADIPushTest> It(World); It; ++It) return;
	const EMode M = Value.Equals(TEXT("guest"), ESearchCase::IgnoreCase) ? EMode::Guest : (Value.Equals(TEXT("host"), ESearchCase::IgnoreCase) ? EMode::Host : EMode::Solo);
	if ((M == EMode::Guest) != (World->GetNetMode() == NM_Client)) return;
	ADIPushTest* T = World->SpawnActor<ADIPushTest>();
	if (!T) return;
	T->Mode = M;
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: push %s"), M == EMode::Guest ? TEXT("guest") : (M == EMode::Host ? TEXT("host") : TEXT("solo")));
}

ADICharacter* ADIPushTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

APawn* ADIPushTest::GuestPawn() const
{
	const APlayerController* Mine = GetWorld()->GetFirstPlayerController();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (PC && PC != Mine && Cast<ADICharacter>(PC->GetPawn())) return PC->GetPawn();
	}
	return nullptr;
}

void ADIPushTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), PushTag, *S); }

void ADIPushTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), PushTag, *S, *Why);
	Quit();
}

void ADIPushTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (EDIKey K : Held.Array()) Key(K, false);
	if (Helper.IsValid()) Helper->Destroy();
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), PushTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIPushTest::Next()
{
	++Step;
	StepAge = 0.0;
	Phase = 0;
}

bool ADIPushTest::LeanOn(APawn* P, ADITruck* T, float Side)
{
	// Stood behind her (after she has settled), then the Push key, then a moment for the host to have it;
	// true once they walk into her. (Phases, not time windows: a long frame mustn't skip one.)
	switch (Phase)
	{
	case 0:
		if (StepAge < 3.0) return false;
		StandBehind(P, T, Side);
		PhaseAt = StepAge;
		Phase = 1;
		return false;
	case 1:
		if (StepAge - PhaseAt < 0.6) return false;
		Tap(EDIKey::Push);
		PhaseAt = StepAge;
		Phase = 2;
		return false;
	case 2:
		if (StepAge - PhaseAt < 1.0) return false;
		From = T->GetActorLocation();
		PhaseAt = StepAge;
		Phase = 3;
		return true;
	default: return true;
	}
}

void ADIPushTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!PC || !Bound.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIPushTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

float ADIPushTest::NoseYaw(const ADITruck* T)
{
	// (Her nose is her actor's -Y: Vehicle/DITruckFrame.h.)
	const FVector N = T->GetActorQuat().RotateVector(FVector(0.f, -1.f, 0.f));
	return float(FMath::RadiansToDegrees(FMath::Atan2(N.Y, N.X)));
}

FVector ADIPushTest::Behind(const ADITruck* T, float GapCm, float Side)
{
	const FRotator R(0.f, NoseYaw(T), 0.f);
	const FVector Nose = R.Vector(), Right = FRotationMatrix(R).GetUnitAxis(EAxis::Y);
	// Her tail: the furthest back of her collision along her nose, from her middle.
	const FBox Box = T->GetComponentsBoundingBox(false);
	const FVector Mid = Box.GetCenter();
	double Back = 0.0;
	for (int32 I = 0; I < 8; ++I)
	{
		const FVector C((I & 1) ? Box.Max.X : Box.Min.X, (I & 2) ? Box.Max.Y : Box.Min.Y, Mid.Z);
		Back = FMath::Max(Back, -FVector::DotProduct(C - Mid, Nose));
	}
	// (An axis-aligned box over-reaches a turned truck: the tail found by tracing back to her along her middle.)
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPushTestTail), false);
	const FVector Far = Mid - Nose * (Back + 300.0) + Right * Side;
	const FVector Ground(T->GetActorLocation().X, T->GetActorLocation().Y, Box.Min.Z);
	double Tail = Back;
	for (float H : {110.f, 90.f, 70.f})
	{
		const FVector A(Far.X, Far.Y, Box.Min.Z + H), B(Mid.X + Right.X * Side, Mid.Y + Right.Y * Side, Box.Min.Z + H);
		if (T->ActorLineTraceSingle(Hit, A, B, ECC_Pawn, Q))
		{
			Tail = FMath::Min(Tail, double(-FVector::DotProduct(Hit.ImpactPoint - Mid, Nose)));
			break;
		}
	}
	const FVector At = Mid - Nose * (Tail + GapCm) + Right * Side;
	return FVector(At.X, At.Y, Ground.Z);
}

void ADIPushTest::StandBehind(APawn* P, const ADITruck* T, float Side)
{
	if (!P || !T) return;
	const ACharacter* Ch = Cast<ACharacter>(P);
	const float Half = Ch && Ch->GetCapsuleComponent() ? Ch->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	const FVector Feet = Behind(T, Gap, Side);
	// The floor there (her box's bottom is her wheels' feet, near enough; a trace finds it exactly).
	FVector At(Feet.X, Feet.Y, Feet.Z + Half + 3.f);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPushTestFloor), false, P);
	Q.AddIgnoredActor(T);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Feet + FVector(0, 0, 150), Feet - FVector(0, 0, 250), ECC_Pawn, Q)) At.Z = Hit.ImpactPoint.Z + Half + 3.f;
	const FRotator Face(0.f, NoseYaw(T), 0.f);
	P->SetActorLocationAndRotation(At, Face, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = P->GetController()) C->SetControlRotation(Face);
}

void ADIPushTest::StandTruck(ADITruck* T, const FVector& At, float Yaw)
{
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S) return;
	S->Pos.x = At.X / 100.0;
	S->Pos.z = At.Y / 100.0;
	S->Rot = DeadIronSim::Quat::FromAxisAngle(DeadIronSim::V3(0, 1, 0), DITruckFrame::SimYawOf(Yaw));
	T->RightHer();
}

void ADIPushTest::SetHandbrake(ADITruck* T, bool bOn)
{
	if (!T) return;
	FDITruckControls C = T->AppliedControls();
	C.bHandbrake = bOn;
	C.Gear = 0;
	C.Throttle = C.Brake = 0.f;
	T->HostSetControls(C);
}

bool ADIPushTest::FindField(FVector& Out, EGround Want, const FVector* Not, const FVector* Not2)
{
	UWorld* W = GetWorld();
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPushTestField), false);
	static const float YardR[] = {1000.f, 1300.f, 1600.f, 2000.f, 2500.f, 3000.f};
	static const float Field[] = {2800.f, 3600.f, 4500.f, 6000.f, 8000.f, 10000.f, 13000.f};
	const TArrayView<const float> Radii = Want == EGround::Firm ? MakeArrayView(YardR) : MakeArrayView(Field);
	for (const float R : Radii)
		for (int32 A = 0; A < 12; ++A)
		{
			const FVector Dir = FRotator(0.f, ShedYaw + 30.f * A, 0.f).Vector();
			const FVector C = ShedAt + Dir * R;
			if ((Pw && Pw->InShed(C)) || (Not && FVector::Dist2D(C, *Not) < 1500.0) || (Not2 && FVector::Dist2D(C, *Not2) < 1500.0)) continue;
			// The ground's softness there, as the trucks' sim has it: the yard firm, the field soft.
			if (Want != EGround::Any)
			{
				if (!Trucks) return false;
				const double Soft = Trucks->GroundAround(ShedAt.Z / 100.0).Softness(C.X / 100.0, C.Y / 100.0);
				if ((Want == EGround::Firm) != (Soft < DeadIronPush::SoftFrom)) continue;
			}
			// Ground there, near the shed's height, and level enough for her to stand still on.
			double Lo = 1e9, Hi = -1e9;
			bool bGround = true;
			for (const FVector O : {FVector(0, 0, 0), FVector(250, 0, 0), FVector(-250, 0, 0), FVector(0, 250, 0), FVector(0, -250, 0)})
			{
				FHitResult Hit;
				const FVector P = C + O;
				if (!W->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, ShedAt.Z + 5000.0), FVector(P.X, P.Y, ShedAt.Z - 5000.0), ECC_WorldStatic, Q))
				{
					bGround = false;
					break;
				}
				Lo = FMath::Min(Lo, Hit.ImpactPoint.Z);
				Hi = FMath::Max(Hi, Hit.ImpactPoint.Z);
			}
			if (!bGround || Hi - Lo > 40.0 || FMath::Abs(Lo - ShedAt.Z) > 1500.0) continue;
			const FVector Floor(C.X, C.Y, Hi);
			FCollisionObjectQueryParams Objects;
			Objects.AddObjectTypesToQuery(ECC_WorldStatic);
			Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
			Objects.AddObjectTypesToQuery(ECC_Pawn);
			if (W->OverlapAnyTestByObjectType(Floor + FVector(0, 0, 200), FQuat::Identity, Objects, FCollisionShape::MakeBox(FVector(450, 450, 150)), Q)) continue;
			Out = Floor;
			return true;
		}
	return false;
}

double ADIPushTest::Moved(const ADITruck* T) const { return T ? FVector::Dist2D(T->GetActorLocation(), From) / 100.0 : 0.0; }

void ADIPushTest::Walk(APawn* P)
{
	if (P) P->AddMovementInput(FRotator(0.f, P->GetActorRotation().Yaw, 0.f).Vector(), 1.f);
}

void ADIPushTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	for (int32 i = Taps.Num() - 1; i >= 0; --i)
		if (--Taps[i].Value <= 0)
		{
			Key(Taps[i].Key, false);
			Taps.RemoveAt(i);
		}
	if (Age > MostSeconds) return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
	if (Mode == EMode::Guest) TickGuest(DeltaSeconds);
	else TickHost(DeltaSeconds);
}

void ADIPushTest::TickHost(float Dt)
{
	ADICharacter* P = Player();
	UDIPushHands* H = UDIPushHands::Of(P);
	UDIPushSubsystem* Sub = UDIPushSubsystem::Get(this);
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	ADITruck* R = Ranger.Get();
	ADITruck* S = Scout.Get();
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	switch (Step)
	{
	case 0:   // setup: a Scout of its own on the shed's truck bay, a Ranger of its own out in the field
	{
		if (Age < 10.0 || !P || !H || !Sub || !Trucks) return;
		if (!Pw) return Fail(TEXT("setup"), TEXT("no ADIWorkPower: nothing knows where the shed is"));
		// The shed's truck bay (the actor tagged DITruckBay, where the noticeboard stands what is ordered). The
		// test stands its own trucks: whatever else the world has (a start truck, a job's trucks out on the
		// estate: 0.7.1 build 14 found a job's Ranger 1.3 km off) is left alone, and anything on the bay is
		// cleared off it.
		AActor* Bay = nullptr;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			if (It->ActorHasTag(FName(TEXT("DITruckBay")))) Bay = *It;
		if (!Bay) return Fail(TEXT("setup"), TEXT("this map has no truck bay (an actor tagged DITruckBay)"));
		ShedAt = Bay->GetActorLocation();
		const float BayYaw = float(Bay->GetActorRotation().Yaw);
		if (!Pw->InShed(ShedAt)) return Fail(TEXT("setup"), FString::Printf(TEXT("the truck bay isn't in the shed (%s)"), *ShedAt.ToString()));
		ShedYaw = BayYaw;
		// The Ranger's place out in the field (any ground), then the Scout's two: the flat yard just outside the
		// shed (firm ground) and soft ground further out.
		if (!FindField(FieldAt, EGround::Any)) return Fail(TEXT("setup"), TEXT("no clear, level place in the field within 80 m of the shed"));
		if (!FindField(YardAt, EGround::Firm, &FieldAt)) return Fail(TEXT("setup"), TEXT("no clear, level place on firm ground (the yard) within 30 m of the shed"));
		if (!FindField(FieldAt2, EGround::Soft, &FieldAt, &YardAt)) return Fail(TEXT("setup"), TEXT("no clear, level place on soft ground within 130 m of the shed"));
		for (ADITruck* T : TArray<TObjectPtr<ADITruck>>(Trucks->All()))   // (a copy: destroying one takes it off the list, 8 Dec)
			if (IsValid(T) && FVector::Dist2D(T->GetActorLocation(), ShedAt) < 900.0)
			{
				UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] push test: %s cleared off the truck bay"), *T->GetName());
				T->Destroy();
			}
		Scout = S = Trucks->Spawn(TEXT("scout"), ShedAt + FVector(0, 0, 50), BayYaw);
		if (!S || !S->SimState()) return Fail(TEXT("setup"), TEXT("couldn't stand a Scout (its kind not loaded?)"));
		ShedYaw = NoseYaw(S);
		StandTruck(S, ShedAt, ShedYaw);
		SetHandbrake(S, true);
		Ranger = R = Trucks->Spawn(TEXT("ranger"), FieldAt + FVector(0, 0, 50), BayYaw);
		if (!R || !R->SimState()) return Fail(TEXT("setup"), TEXT("couldn't stand a Ranger"));
		StandTruck(R, FieldAt, ShedYaw);
		SetHandbrake(R, true);
		Pass(FString::Printf(TEXT("setup (shed %s, yard %.0f m off, soft ground %.0f m off, the Ranger %.0f m off)"), *ShedAt.ToString(), FVector::Dist2D(ShedAt, YardAt) / 100.0,
			FVector::Dist2D(ShedAt, FieldAt2) / 100.0, FVector::Dist2D(ShedAt, FieldAt) / 100.0));
		Next();
		return;
	}
	case 1:   // stood behind the Scout: the prompt, then P
		if (!S || !R) return Fail(TEXT("setup"), TEXT("a truck went"));
		if (Phase == 1 && H->CanPush() == S) bSawPrompt = true;
		if (Phase == 1 && StepAge - PhaseAt > 0.5 && !bSawPrompt)
			return Fail(TEXT("handbrake"), TEXT("stood right behind the Scout facing her, the Push key had no vehicle in reach"));
		if (LeanOn(P, S)) Next();
		return;
	case 2:   // handbrake: walking into her with it on, she stays
		if (!S) return Fail(TEXT("handbrake"), TEXT("the Scout went"));
		if (H->Pushing() != S) return Fail(TEXT("handbrake"), FString::Printf(TEXT("P didn't lean on the Scout (%s)"), H->Pushing() ? *H->Pushing()->GetName() : TEXT("nothing")));
		Walk(P);
		if (StepAge < 3.0) return;
		if (Moved(S) > 0.05) return Fail(TEXT("handbrake"), FString::Printf(TEXT("her handbrake on, she moved %.2f m"), Moved(S)));
		if (H->Shown().Why != uint8(EWhy::Handbrake)) return Fail(TEXT("handbrake"), FString::Printf(TEXT("the player wasn't told her handbrake is on (why %d)"), int32(H->Shown().Why)));
		Pass(FString::Printf(TEXT("handbrake (moved %.3f m, told so)"), Moved(S)));
		SetHandbrake(S, false);
		From = S->GetActorLocation();
		Top = 0.0;
		Next();
		return;
	case 3:   // small: her handbrake off, one person rolls her
	{
		if (!S) return Fail(TEXT("small"), TEXT("the Scout went"));
		Walk(P);
		if (const DeadIronSim::TruckState* St = S->SimState()) Top = FMath::Max(Top, FMath::Sqrt(St->Vel.x * St->Vel.x + St->Vel.z * St->Vel.z));
		// lean: his avatar leans into her, both palms on her.
		if (const UDIAvatarComponent* A = P->FindComponentByClass<UDIAvatarComponent>(); A && StepAge > 1.5 && !bLeanSeen)
			if (A->PoseIn().PushLean > 0.5 && A->Pose().HandMiss[0] < 8.0 && A->Pose().HandMiss[1] < 8.0)
			{
				bLeanSeen = true;
				Pass(FString::Printf(TEXT("lean (%.2f, palms %.1f and %.1f cm off her)"), A->PoseIn().PushLean, A->Pose().HandMiss[0], A->Pose().HandMiss[1]));
			}
		if (StepAge < 5.0) return;
		ShedMoved = Moved(S);
		if (Sub->PlaceOf(S) != EPlace::Shed) return Fail(TEXT("small"), TEXT("the Scout isn't on the shed's floor"));
		if (ShedMoved < 1.0) return Fail(TEXT("small"), FString::Printf(TEXT("one person pushing 5 s moved her only %.2f m (why %d, effort %.2f)"), ShedMoved, int32(H->Shown().Why), H->Lean()));
		if (Top > DeadIronPush::Pace + 0.3) return Fail(TEXT("small"), FString::Printf(TEXT("pushed faster than a walk (%.2f m/s)"), Top));
		Pass(FString::Printf(TEXT("small (%.2f m in 5 s, top %.2f m/s)"), ShedMoved, Top));
		if (!bLeanSeen) return Fail(TEXT("lean"), TEXT("the avatar never leant on her with both palms on her (PushLean, HandMiss)"));
		Tap(EDIKey::Push);
		Next();
		return;
	}
	case 4:   // letgo: P again
		if (StepAge < 1.5) return;
		if (H->Pushing()) return Fail(TEXT("letgo"), TEXT("P again didn't let her go"));
		Pass(TEXT("letgo"));
		SetHandbrake(S, true);
		// The Scout out onto the yard, just outside the shed.
		StandTruck(S, YardAt, ShedYaw);
		Next();
		return;
	case 5:   // yard: the Scout on the flat yard outside the shed goes about as well as on its floor
		if (Phase == 0) SetHandbrake(S, false);
		if (!LeanOn(P, S)) return;
		Walk(P);
		if (StepAge - PhaseAt < 5.0) return;
		{
			const EPlace Pl = Sub->PlaceOf(S);
			YardMoved = Moved(S);
			if (H->Pushing() != S) return Fail(TEXT("yard"), TEXT("P didn't lean on her in the yard"));
			if (Pl != EPlace::Yard) return Fail(TEXT("yard"), FString::Printf(TEXT("the yard reads as %s, not firm ground"), Pl == EPlace::Shed ? TEXT("the shed") : TEXT("soft ground")));
			if (YardMoved < 1.0 || YardMoved < ShedMoved * 0.5)
				return Fail(TEXT("yard"), FString::Printf(TEXT("one person pushing 5 s in the yard moved her only %.2f m (the shed %.2f m; why %d)"), YardMoved, ShedMoved, int32(H->Shown().Why)));
			Pass(FString::Printf(TEXT("yard (%.2f m in 5 s against %.2f m in the shed)"), YardMoved, ShedMoved));
		}
		Tap(EDIKey::Push);
		SetHandbrake(S, true);
		Next();
		return;
	case 6:   // (let go, then the Scout out onto soft ground)
		if (StepAge < 1.5) return;
		if (H->Pushing()) return Fail(TEXT("yard"), TEXT("P again didn't let her go"));
		StandTruck(S, FieldAt2, ShedYaw);
		Next();
		return;
	case 7:   // soft: on soft ground she still goes, a little and slowly, and the player is told it's heavy going
		if (Phase == 0) SetHandbrake(S, false);
		if (!LeanOn(P, S)) return;
		Walk(P);
		if (StepAge - PhaseAt < 6.0) return;
		{
			const EPlace Pl = Sub->PlaceOf(S);
			const double M = Moved(S);
			if (H->Pushing() != S) return Fail(TEXT("soft"), TEXT("P didn't lean on her on soft ground"));
			if (Pl != EPlace::Soft) return Fail(TEXT("soft"), TEXT("the soft place doesn't read as soft ground"));
			if (M < 0.15) return Fail(TEXT("soft"), FString::Printf(TEXT("on soft ground one person pushing 6 s moved her only %.2f m (why %d)"), M, int32(H->Shown().Why)));
			if (M > YardMoved * 0.7) return Fail(TEXT("soft"), FString::Printf(TEXT("on soft ground she went %.2f m in 6 s, nearly as far as in the yard (%.2f m)"), M, YardMoved));
			if (H->Shown().Place != uint8(EPlace::Soft)) return Fail(TEXT("soft"), TEXT("the player wasn't told it's soft ground"));
			Pass(FString::Printf(TEXT("soft (%.2f m in 6 s against %.2f m in the yard; told it's heavy going)"), M, YardMoved));
		}
		Tap(EDIKey::Push);
		SetHandbrake(S, true);
		StandTruck(R, ShedAt, ShedYaw);
		Next();
		return;
	case 8:   // big-alone: the Ranger back in the shed, handbrake off, one person alone
		if (Phase == 0) SetHandbrake(R, false);
		if (!LeanOn(P, R, -45.f)) return;
		Walk(P);
		if (StepAge - PhaseAt < 4.0) return;
		if (H->Pushing() != R) return Fail(TEXT("big-alone"), TEXT("P didn't lean on the Ranger"));
		if (Moved(R) > 0.05) return Fail(TEXT("big-alone"), FString::Printf(TEXT("one person alone moved the Ranger %.2f m"), Moved(R)));
		if (H->Shown().Why != uint8(EWhy::TooHeavy) || H->Shown().Want != 2) return Fail(TEXT("big-alone"), FString::Printf(TEXT("not told she wants two (why %d, want %d)"), int32(H->Shown().Why), int32(H->Shown().Want)));
		Pass(TEXT("big-alone (she stays; told she wants 2)"));
		Next();
		return;
	case 9:   // big-two: the second person comes (the guest, or the stand-in)
	{
		Walk(P);
		if (Mode == EMode::Solo)
		{
			if (!Helper.IsValid())
			{
				if (bHelperTried) return Fail(TEXT("big-two"), TEXT("the second person went"));
				bHelperTried = true;
				FActorSpawnParameters SP;
				SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
				const FVector At = Behind(R, Gap, 45.f) + FVector(0, 0, 100);
				Helper = GetWorld()->SpawnActor<ADICharacter>(P->GetClass(), FTransform(FRotator(0.f, NoseYaw(R), 0.f), At), SP);
				if (!Helper.IsValid()) return Fail(TEXT("big-two"), TEXT("couldn't stand a second person"));
				Helper->GetCharacterMovement()->bRunPhysicsWithNoController = true;
				return;
			}
			ADICharacter* Two = Helper.Get();
			UDIPushHands* TH = UDIPushHands::Of(Two);
			if (!TH) return;   // (its hands come the next frame)
			if (!TH->Pushing())
			{
				TH->HostMakeStandIn();
				StandBehind(Two, R, 45.f);
				const FString Why = TH->HostPush(R);
				if (!Why.IsEmpty() && StepAge > 5.0) return Fail(TEXT("big-two"), FString::Printf(TEXT("the second person couldn't lean on her: %s"), *Why));
				return;
			}
			Walk(Two);
		}
		else
		{
			APawn* G = GuestPawn();
			if (!G)
			{
				if (StepAge > 240.0) return Fail(TEXT("big-two"), TEXT("no guest joined in 4 minutes"));
				return;
			}
			const UDIPushHands* GH = UDIPushHands::Of(G);
			// Stood beside the host behind her (again every 8 s until it leans on her).
			if ((!GH || GH->Pushing() != R) && FMath::Fmod(StepAge, 8.0) < Dt) StandBehind(G, R, 45.f);
		}
		const int32 Team = Sub->TeamOn(R);
		if (Team < 2)
		{
			From = R->GetActorLocation();
			if (StepAge > 280.0) return Fail(TEXT("big-two"), FString::Printf(TEXT("only %d leaning on her after %.0f s"), Team, StepAge));
			bGuestPushed = false;
			return;
		}
		if (!bGuestPushed)
		{
			bGuestPushed = true;   // (two on her from now: the run starts)
			From = R->GetActorLocation();
			TwoSince = StepAge;
			return;
		}
		if (StepAge - TwoSince < 7.0) return;
		if (Moved(R) < 0.6) return Fail(TEXT("big-two"), FString::Printf(TEXT("two pushing 7 s moved her %.2f m (why %d)"), Moved(R), int32(Sub->WhyOf(R))));
		Pass(FString::Printf(TEXT("big-two (%.2f m in 7 s, %s)"), Moved(R), Mode == EMode::Solo ? TEXT("with a stand-in") : TEXT("with the guest")));
		Tap(EDIKey::Push);
		if (UDIPushHands* TH = UDIPushHands::Of(Helper.Get())) TH->HostPush(nullptr);
		Next();
		return;
	}
	case 10:  // done: her handbrake on; the host waits for the guest to finish and go
		if (StepAge < 1.0) return;
		SetHandbrake(R, true);
		if (Mode == EMode::Host && GuestPawn() && StepAge < 60.0) return;
		if (Mode == EMode::Host && !GuestPawn()) Pass(TEXT("guest"));
		Quit();
		return;
	default: return;
	}
}

void ADIPushTest::TickGuest(float Dt)
{
	// The guest: when it finds itself behind the Ranger with her handbrake off and the host leaning on her,
	// it leans on her too with its own Push key and walks into her.
	ADICharacter* P = Player();
	UDIPushHands* H = UDIPushHands::Of(P);
	if (!P || !H) return;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	// The Ranger it is stood behind: the nearest one (the estate's jobs have Rangers of their own out on it).
	if (H->Pushing()) Ranger = H->Pushing();
	else if (Trucks)
	{
		double Best = 1e18;
		for (ADITruck* T : Trucks->All())
			if (IsValid(T) && T->Kind == FName(TEXT("ranger")))
			{
				const double D = FVector::DistSquared2D(T->GetActorLocation(), P->GetActorLocation());
				if (D < Best) Best = D, Ranger = T;
			}
	}
	ADITruck* R = Ranger.Get();
	APawn* Host = nullptr;
	for (TActorIterator<ADICharacter> It(GetWorld()); It; ++It)
		if (*It != P) Host = *It;
	const UDIPushHands* HH = UDIPushHands::Of(Host);
	if (!R) return;
	// The host's lean as this machine draws it.
	if (!bGuestSaw && HH && HH->Pushing() == R)
		if (const UDIAvatarComponent* A = Host->FindComponentByClass<UDIAvatarComponent>(); A && A->PoseIn().PushLean > 0.3)
		{
			bGuestSaw = true;
			Pass(FString::Printf(TEXT("guest-sees-lean (the host leans %.2f)"), A->PoseIn().PushLean));
		}
	const bool bOff = !R->ShownControls().bHandbrake;
	const bool bBehind = FVector::Dist2D(P->GetActorLocation(), Behind(R, Gap, 45.f)) < 120.0;
	if (H->Pushing() == R)
	{
		Walk(P);
		if (!bGuestPushed && Moved(R) > 0.5)
		{
			bGuestPushed = true;
			Pass(FString::Printf(TEXT("guest-push (she rolled %.2f m with us both on her)"), Moved(R)));
		}
		// The host let go: so do we.
		if (bGuestPushed && (!HH || HH->Pushing() != R))
		{
			Tap(EDIKey::Push);
			Step = 99;
			StepAge = 0.0;
		}
		return;
	}
	if (Step == 99)
	{
		if (StepAge < 3.0) return;
		if (!bGuestSaw) return Fail(TEXT("guest-sees-lean"), TEXT("never saw the host's avatar lean on her"));
		return Quit();
	}
	if (bOff && bBehind && HH && HH->Pushing() == R && StepAge > 2.0)
	{
		// Facing her, then the Push key (again every 2 s until the host has us on her).
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetControlRotation(FRotator(0.f, NoseYaw(R), 0.f));
		Tap(EDIKey::Push);
		From = R->GetActorLocation();
		StepAge = 0.0;
	}
	if (Age > MostSeconds - 20.0) Fail(TEXT("guest-push"), TEXT("never got to lean on the Ranger with the host"));
}
