#include "Recovery/DILiftBagHands.h"

#include "EngineUtils.h"
#include "Game/DIKeys.h"
#include "Game/DISoundBank.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Recovery/DILiftBag.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

const FName UDILiftBagHands::Claim(TEXT("liftBag"));

namespace DILiftBagHandsDetail
{
const FName Pump(TEXT("pump"));

// How far the look's ray passes from a point (cm), and how far along it that is (negative: behind the eye).
float Off(const FVector& Eye, const FVector& Dir, const FVector& At, float& Along)
{
	Along = float(FVector::DotProduct(At - Eye, Dir));
	return float(FVector::Dist(Eye + Dir * Along, At));
}
} // namespace DILiftBagHandsDetail
using namespace DILiftBagHandsDetail;

UDILiftBagHands::UDILiftBagHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears its prompt line; before the carry hands'.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDILiftBagHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDILiftBagHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Prompt.Reset();
	if (LocalPC()) Local(DeltaTime);
}

ADITruck* UDILiftBagHands::TruckToLay(const FVector& Eye, const FVector& Dir) const
{
	const UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const UDILiftBagSubsystem* Bags = UDILiftBagSubsystem::Get(this);
	const APawn* Me = Cast<APawn>(GetOwner());
	if (!Trucks || !Bags || !Me) return nullptr;
	// The nearest truck you stand by and look towards (her middle within 35 degrees of the look): lying over, or on her
	// wheels (the bag goes under her chassis there: 0.20.2, the person).
	const float LayReachCm = float((Bags->Tuning().LayNear + Bags->Tuning().LayReach) * 100.0) - 50.f;
	ADITruck* Best = nullptr;
	float BestD = LayReachCm;
	for (ADITruck* T : Trucks->All())
	{
		if (!IsValid(T)) continue;
		const float D = float(FVector::Dist2D(T->GetActorLocation(), Me->GetActorLocation()));
		const FVector To = (T->GetActorLocation() - Eye).GetSafeNormal();
		if (D < BestD && FVector::DotProduct(To, Dir) > 0.82f)
		{
			BestD = D;
			Best = T;
		}
	}
	return Best;
}

ADILiftBag* UDILiftBagHands::BagLooked(const FVector& Eye, const FVector& Dir, bool& bHose, float& Dist) const
{
	const UDILiftBagSubsystem* Bags = UDILiftBagSubsystem::Get(this);
	if (!Bags) return nullptr;
	ADILiftBag* Best = nullptr;
	float BestScore = 1e9f;
	for (TActorIterator<ADILiftBag> It(GetWorld()); It; ++It)
	{
		ADILiftBag* B = *It;
		// Its hose's end at its mouth (and on the exhaust or pump it is on), or anywhere along its body.
		const FVector Ends[2] = {B->Mouth(), B->HoseEnd()};
		for (int32 e = 0; e < 2; e++)
		{
			float Along = 0.f;
			const float O = Off(Eye, Dir, Ends[e], Along);
			if (Along < 0.f || Along > Reach || O > 30.f) continue;
			if (O + Along * 0.05f < BestScore)
			{
				BestScore = O + Along * 0.05f;
				Best = B;
				bHose = true;
				Dist = Along;
			}
		}
		// The body: the nearest point of its length (its middle line at half its height) to the look.
		const FVector A = B->Middle + FVector(0, 0, B->LiftCm * 0.5f) - B->Along() * B->HalfLengthCm();
		const FVector C = B->Middle + FVector(0, 0, B->LiftCm * 0.5f) + B->Along() * B->HalfLengthCm();
		FVector OnRay, OnBag;
		FMath::SegmentDistToSegmentSafe(Eye, Eye + Dir * Reach, A, C, OnRay, OnBag);
		const float O = float(FVector::Dist(OnRay, OnBag)), Along = float(FVector::Dist(Eye, OnRay));
		const float Within = FMath::Max(40.f, B->LiftCm * 0.6f + 20.f);
		if (O < Within && O + Along * 0.05f + 25.f < BestScore)
		{
			BestScore = O + Along * 0.05f + 25.f;
			Best = B;
			bHose = false;
			// (Its middle line lies deep in it, under the truck's side: the look meets the bag's skin, and the truck's
			// parts round it, well short of that. Claimed at its skin less a lead, so a click on the bag is the bag's
			// and never pulls a part off the truck it has just righted: liftbag_test rollup, 17 Dec 2026.)
			Dist = FMath::Max(1.f, Along - Within - 60.f);
		}
	}
	return Best;
}

void UDILiftBagHands::Local(float Dt)
{
	APlayerController* PC = LocalPC();
	APawn* Me = Cast<APawn>(GetOwner());
	UDIKitComponent* K = UDIKitComponent::Of(Me);
	UDILiftBagSubsystem* Bags = UDILiftBagSubsystem::Get(this);
	if (!PC || !K || !Bags || PC->bShowMouseCursor || K->PanelOpen()) return;
	const FName Tool = K->InHand();
	const bool bJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	const bool bDown = FDIKeys::Down(PC, EDIKey::Work) || FDIKeys::PadDown(PC, EDIKey::Work);
	const FString Use = FDIPrompts::Key(EDIKey::Work);
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	TArray<FString> Lines;
	float Dist = 0.f;
	auto Press = [&]() {
		if (!bJust || K->WorkPressTaken()) return false;
		// (Only while the look is the bag's: nothing nearer has it.)
		K->ClaimAim(Dist, Claim);
		if (K->ClaimedBy() != Claim) return false;
		K->TakeWorkPress(Claim);
		return true;
	};
	auto Done = [&](float Dist) {
		K->ClaimAim(Dist, Claim);
		Prompt = FString::Join(Lines, TEXT("\n"));
		if (K->ClaimedBy() == Claim) K->SetPrompt(Prompt);
	};

	// The bag in hand: lay it by a truck lying over.
	if (Tool == ADILiftBag::Item)
	{
		if (Bags->BagOf(Me))
		{
			Lines.Add(TEXT("Your lifting bag is laid out already: roll it up there first"));
			Done(1e6f);
			return;
		}
		ADITruck* T = TruckToLay(Eye, Dir);
		if (!T)
		{
			Lines.Add(TEXT("Lifting bag: look at a truck to lay it under (lying over, to stand it up; on its wheels, to lift it out of the mud)"));
			Done(1e6f);
			return;
		}
		if (T->IsOver()) Lines.Add(FString::Printf(TEXT("%s: lay the lifting bag under the %s"), *Use, *T->KindTitle()));
		else Lines.Add(FString::Printf(TEXT("%s: lay the lifting bag under the %s's chassis, this side"), *Use, *T->KindTitle()));
		Lines.Add(T->IsOver() ? TEXT("(Then its hose on an exhaust, or tread it up with the foot pump)")
							  : TEXT("(Then its hose on an exhaust, or the foot pump: it lifts this side out of the ruts for planks or digging)"));
		Dist = FMath::Max(1.f, float(FVector::Dist(Eye, T->GetActorLocation())) - 300.f);
		if (Press()) ServerLay(T);
		Done(Dist);
		return;
	}

	bool bHose = false;
	ADILiftBag* B = BagLooked(Eye, Dir, bHose, Dist);
	if (!B)
	{
		StrokeFor = 0.f;
		return;
	}
	// What it is doing now.
	const DeadIronSim::LiftBagTuning& Tn = Bags->Tuning();
	const float Bar = B->Pressure / 100000.f;
	const TCHAR* Fed = B->Feed == uint8(DeadIronSim::EBagFeed::Exhaust) ? TEXT("on an exhaust")
		: B->Feed == uint8(DeadIronSim::EBagFeed::Pump) ? TEXT("on the foot pump") : TEXT("hose off");
	Lines.Add(FString::Printf(TEXT("Lifting bag (%s): %.2f m high, %.2f bar, pushing %.1f t"), Fed, B->LiftCm / 100.f, Bar, B->LoadN / 9806.65f));

	// The foot pump in hand: tread it up (held).
	if (Tool == Pump)
	{
		Lines.Add(FString::Printf(TEXT("Hold %s: tread the bag up with the foot pump"), *Use));
		if (B->Feed == uint8(DeadIronSim::EBagFeed::Exhaust)) Lines.Add(TEXT("(Its hose comes off the exhaust onto the pump)"));
		if (bDown)
		{
			if (bJust && !K->WorkPressTaken()) K->TakeWorkPress(Claim);
			SendClock += Dt;
			if (SendClock >= 0.1f)
			{
				ServerPump(B, SendClock);
				SendClock = 0.f;
			}
			StrokeFor -= Dt;
			if (StrokeFor <= 0.f)
			{
				DISoundBank::Play(this, TEXT("pump_whoosh"), Me->GetActorLocation() - FVector(0, 0, 80.f), 1.f);
				StrokeFor = 0.7f;
			}
		}
		else SendClock = StrokeFor = 0.f;
		Done(Dist);
		return;
	}
	if (!K->HandsEmpty() && Tool != ADILiftBag::Item)
	{
		// (Something else in hand: only the readout.)
		Done(Dist);
		return;
	}
	if (bHose)
	{
		if (B->Feed == uint8(DeadIronSim::EBagFeed::None))
		{
			ADITruck* T = Bags->ExhaustNear(B);
			if (T)
			{
				Lines.Add(FString::Printf(TEXT("%s: put the bag's hose on the %s's exhaust"), *Use, *T->KindTitle()));
				Lines.Add(T->ShownRunning() ? TEXT("(Its engine is running: the bag fills; more revs fill it faster)")
					: TEXT("(Start its engine to fill the bag, or tread it up with the foot pump)"));
				if (Press()) ServerHoseOn(B);
			}
			else Lines.Add(FString::Printf(TEXT("No exhaust within the hose's %.0f m: bring a truck alongside, or tread it up with the foot pump"), Tn.Hose));
		}
		else
		{
			Lines.Add(FString::Printf(TEXT("%s: take the hose off (the bag lets down)"), *Use));
			if (Press()) ServerHoseOff(B);
		}
	}
	else if (B->BagOwner == Me)
	{
		if (B->Feed == uint8(DeadIronSim::EBagFeed::None) && B->LiftCm <= Tn.Diameter * 25.0)
		{
			Lines.Add(FString::Printf(TEXT("%s: roll the lifting bag up and put it in your pack"), *Use));
			if (Press()) ServerRollUp(B);
		}
		else Lines.Add(TEXT("(Take its hose off and let it down to roll it up)"));
	}
	Done(Dist);
}

void UDILiftBagHands::Tell(const FString& Why)
{
	if (!Why.IsEmpty()) ClientSay(Why);
}

void UDILiftBagHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}

void UDILiftBagHands::ServerLay_Implementation(ADITruck* Truck)
{
	FString Why;
	if (UDILiftBagSubsystem* S = UDILiftBagSubsystem::Get(this))
		if (!S->HostLay(Cast<APawn>(GetOwner()), Truck, &Why)) Tell(Why);
}

void UDILiftBagHands::ServerHoseOn_Implementation(ADILiftBag* Bag)
{
	FString Why;
	if (UDILiftBagSubsystem* S = UDILiftBagSubsystem::Get(this))
		if (!S->HostHoseOn(Cast<APawn>(GetOwner()), Bag, &Why)) Tell(Why);
}

void UDILiftBagHands::ServerHoseOff_Implementation(ADILiftBag* Bag)
{
	FString Why;
	if (UDILiftBagSubsystem* S = UDILiftBagSubsystem::Get(this))
		if (!S->HostHoseOff(Cast<APawn>(GetOwner()), Bag, &Why)) Tell(Why);
}

void UDILiftBagHands::ServerPump_Implementation(ADILiftBag* Bag, float Seconds)
{
	if (UDILiftBagSubsystem* S = UDILiftBagSubsystem::Get(this)) S->HostPump(Cast<APawn>(GetOwner()), Bag, Seconds);
}

void UDILiftBagHands::ServerRollUp_Implementation(ADILiftBag* Bag)
{
	FString Why;
	if (UDILiftBagSubsystem* S = UDILiftBagSubsystem::Get(this))
		if (!S->HostRollUp(Cast<APawn>(GetOwner()), Bag, &Why)) Tell(Why);
}
