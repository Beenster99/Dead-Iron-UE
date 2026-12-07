#include "Washer/DIWasherHands.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gear/DIGearSubsystem.h"
#include "Kit/DIKitComponent.h"
#include "Lights/DIWorkPower.h"
#include "Lights/Power.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Washer/DIPressureWasher.h"
#include "Washer/DIWashSubsystem.h"

const FName UDIWasherHands::Claim(TEXT("washer"));

UDIWasherHands::UDIWasherHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears its prompt line; before the carry hands', which put down what's
	// held with whatever is left of the click.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDIWasherHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

ADIPressureWasher* UDIWasherHands::GunInHand() const
{
	const AActor* Me = GetOwner();
	UWorld* W = GetWorld();
	if (!Me || !W) return nullptr;
	for (TActorIterator<ADIPressureWasher> It(W); It; ++It)
		if (It->GunHolder() == Me) return *It;
	return nullptr;
}

ADIPressureWasher* UDIWasherHands::PlugInHand() const
{
	const AActor* Me = GetOwner();
	UWorld* W = GetWorld();
	if (!Me || !W) return nullptr;
	for (TActorIterator<ADIPressureWasher> It(W); It; ++It)
		if (It->PlugHolder() == Me && It->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand)) return *It;
	return nullptr;
}

void UDIWasherHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Host: key 1 with the gun or the plug in hand lets go of it (the kit's busy hands).
	if (GetOwner() && GetOwner()->HasAuthority() && !bBound)
		if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner()))
		{
			bBound = true;
			K->BusyLetGo.AddWeakLambda(this, [this](FName By) {
				if (By == ADIPressureWasher::GunBusyName) ServerHolster_Implementation();
				if (By == ADIPressureWasher::PlugBusyName)
					if (ADIPressureWasher* W = PlugInHand()) W->HostCoil();
			});
		}
	if (LocalPC()) Local(DeltaTime);
}

void UDIWasherHands::Local(float Dt)
{
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!PC || PC->bShowMouseCursor || (K && K->PanelOpen())) return;
	const bool bWorkJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	// (The gun's trigger: Work held, or Spray: the same left mouse, and RT on a pad.)
	const bool bWorkDown = FDIKeys::Down(PC, EDIKey::Work) || FDIKeys::PadDown(PC, EDIKey::Work) || FDIKeys::Down(PC, EDIKey::Spray) ||
						   FDIKeys::PadDown(PC, EDIKey::Spray);
	const bool bLetGoJust = FDIKeys::Just(PC, EDIKey::Drop) || FDIKeys::PadJust(PC, EDIKey::Drop);
	if (ADIPressureWasher* W = PlugInHand())
	{
		HoldingPlug(W, PC, bWorkJust, bLetGoJust);
		return;
	}
	if (ADIPressureWasher* W = GunInHand())
	{
		Gunning(W, bWorkJust, bWorkDown, bLetGoJust, Dt);
		return;
	}
	HeldFor = 0.0;
	bSaidNoPower = false;
	if (K && K->HandsEmpty()) AtWasher(PC, bWorkJust);
}

void UDIWasherHands::Gunning(ADIPressureWasher* W, bool bWorkJust, bool bWorkDown, bool bLetGoJust, float Dt)
{
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (K) K->ClaimAim(0.f, Claim);
	if (bWorkJust && K) K->TakeWorkPress(Claim);
	if (bLetGoJust)
	{
		ServerHolster();
		return;
	}
	const FString Key = FDIPrompts::Key(EDIKey::Spray);
	const FString Back = TEXT("{Drop}: put the gun back in its holster");
	if (!W->HasPower())
	{
		HeldFor = 0.0;
		if (K)
		{
			K->SetPrompt(FString::Printf(TEXT("Pressure washer gun: the washer has no power. Plug it into a wall socket or a generator   %s"), *Back));
			if (bWorkJust && !bSaidNoPower) K->Say(TEXT("Nothing: the pressure washer isn't plugged in"));
		}
		bSaidNoPower = bSaidNoPower || bWorkJust;
		return;
	}
	bSaidNoPower = false;
	if (K)
	{
		const ADITruck* T = W->Washing();
		const double Auto = UDIWashSubsystem::Tune().AutoDone * 100.0;
		K->SetPrompt(IsValid(T) && W->CleanPct() > 0
				? (W->CleanPct() >= 100 ? FString::Printf(TEXT("Pressure washer: she's clean   %s"), *Back)
					: FString::Printf(TEXT("Pressure washer: hold %s to spray. She's %d%% clean (at %.0f%% the rest comes off)   %s"), *Key, W->CleanPct(), Auto, *Back))
				: FString::Printf(TEXT("Pressure washer: hold %s to spray the mud off a truck (aim at the muddy parts)   %s"), *Key, *Back));
	}
	if (!bWorkDown)
	{
		HeldFor = 0.0;
		return;
	}
	// The trigger held: a word to the host every SendEvery (it keeps the jet running SprayHold after the last).
	HeldFor += Dt;
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Now - LastSent >= UDIWashSubsystem::Tune().SendEvery)
	{
		ServerSpray(float(FMath::Min(HeldFor, 0.5)));
		HeldFor = 0.0;
		LastSent = Now;
	}
}

AActor* UDIWasherHands::GeneratorLookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const
{
	UWorld* W = GetWorld();
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	if (!W || !Pw) return nullptr;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWasherGenLook), false, GetOwner());
	FHitResult Hit;
	AActor* Best = nullptr;
	float BestD = Reach;
	const UDIGearSubsystem* Gear = UDIGearSubsystem::Get(this);
	for (AActor* G : Pw->Generators())
	{
		if (Gear && Gear->HolderOf(G)) continue;
		FVector Mid, Half;
		G->GetActorBounds(false, Mid, Half);
		const FVector To = Mid - Eye;
		const float D = float(To.Size());
		if (D >= BestD + Half.Size() * 0.5f || D < 1.f || FVector::DotProduct(To / D, Dir) < 0.9f) continue;
		if (W->LineTraceSingleByChannel(Hit, Eye, Mid, ECC_Visibility, Q) && Hit.GetActor() != G) continue;
		BestD = D;
		Best = G;
	}
	if (Best) Dist = BestD;
	return Best;
}

void UDIWasherHands::HoldingPlug(ADIPressureWasher* W, APlayerController* PC, bool bWorkJust, bool bLetGoJust)
{
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	float SD = Reach, GD = Reach;
	const int32 S = Pw ? Pw->SocketLookedAt(Eye, Look.Vector(), Reach, SD) : -1;
	AActor* Gen = GeneratorLookedAt(Eye, Look.Vector(), GD);
	const bool bGen = Gen && (S < 0 || GD < SD);
	const float Out = float(FVector::Dist(W->LeadOut(), GetOwner()->GetActorLocation())) / 100.f;
	const float Lead = float(ADIWorkPower::Rules().CableCm) / 100.f;
	if (K)
	{
		K->ClaimAim(0.f, Claim);
		const FString Key = FDIPrompts::Key(EDIKey::Work);
		const FString What = bGen ? FString::Printf(TEXT("%s: plug it into the %s"), *Key, *ADIWorkPower::NameOf(Gen))
			: S >= 0 ? FString::Printf(TEXT("%s: plug it into the socket"), *Key)
			: TEXT("Look at a wall socket or a generator to plug it in");
		K->SetPrompt(FString::Printf(TEXT("The pressure washer's 3-pin plug in your hand (%.0f of its %.0f m lead out)   %s   Left mouse anywhere else: hang it back on the washer"), Out, Lead, *What));
	}
	if (bWorkJust && !(K && K->WorkPressTaken()))
	{
		if (K) K->TakeWorkPress(Claim);
		if (bGen) ServerPlug(W, -1, Gen);
		else if (S >= 0) ServerPlug(W, S, nullptr);
		else ServerCoil(W);
	}
	else if (bLetGoJust) ServerCoil(W);
}

ADIPressureWasher* UDIWasherHands::LookedAt(const FVector& Eye, const FVector& Dir, bool& bGun, float& Dist) const
{
	UWorld* W = GetWorld();
	bGun = false;
	if (!W) return nullptr;
	// The washer's plug or its gun, whichever the look passes nearest to first (each a hand's breadth round).
	ADIPressureWasher* Best = nullptr;
	float BestD = Reach;
	for (TActorIterator<ADIPressureWasher> It(W); It; ++It)
	{
		if (!It->IsInUse()) continue;
		FVector PlugAt;
		FRotator Rot;
		It->PlugPlace(PlugAt, Rot);
		// (Unplugged with its plug on the hook, the plug is what's wanted first: the gun only when looked at squarely,
		// so a look at the body near the holster still offers the plug. 0.9.0's wash:find.)
		const bool bWantsPlug = !It->HasPower() && It->PlugAt() == uint8(DeadIronLights::EPlugAt::Coiled);
		const TPair<FVector, float> Things[2] = {{PlugAt, PlugGrab}, {It->Holster(), bWantsPlug ? GunGrabUnplugged : GunGrab}};
		for (int32 I = 0; I < 2; ++I)
		{
			if (I == 0 && It->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand)) continue;
			if (I == 1 && It->GunHolder()) continue;
			const float Along = float(FVector::DotProduct(Things[I].Key - Eye, Dir));
			if (Along <= 0.f || Along > Reach) continue;
			if (FVector::Dist(Eye + Dir * Along, Things[I].Key) > Things[I].Value) continue;
			const float D = float(FVector::Dist(Eye, Things[I].Key));
			if (D >= BestD) continue;
			BestD = D;
			Best = *It;
			bGun = I == 1;
		}
	}
	// Nothing that close: the look on the washer's body anywhere offers what's wanted next (0.8.0: the plug and
	// the gun were hard to find). Unplugged with its plug on the hook, the plug; else the gun in its holster.
	if (!Best)
		for (TActorIterator<ADIPressureWasher> It(W); It; ++It)
		{
			if (!It->IsInUse()) continue;
			int32 Pick = -1;
			if (!It->HasPower() && It->PlugAt() == uint8(DeadIronLights::EPlugAt::Coiled)) Pick = 0;
			else if (!It->GunHolder()) Pick = 1;
			if (Pick < 0) continue;
			const FVector Body = It->OnMachine(FVector(0.0, BodyMidM, 0.0));
			const float Along = float(FVector::DotProduct(Body - Eye, Dir));
			if (Along <= 0.f || Along > Reach) continue;
			if (FVector::Dist(Eye + Dir * Along, Body) > BodyGrab) continue;
			// (Counted from its face, not its middle, so the washer's own hands win the look over the shed's.)
			if (Along - 30.f >= BestD) continue;
			BestD = FMath::Max(5.f, Along - 30.f);
			Best = *It;
			bGun = Pick == 1;
		}
	if (Best) Dist = BestD;
	return Best;
}

bool UDIWasherHands::AtWasher(APlayerController* PC, bool bWorkJust)
{
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	bool bGun = false;
	float BestD = Reach;
	ADIPressureWasher* Best = LookedAt(Eye, Look.Vector(), bGun, BestD);
	if (!Best) return false;
	if (K)
	{
		K->ClaimAim(BestD - 5.f, Claim);
		if (K->ClaimedBy() != Claim) return false;
		const FString Key = FDIPrompts::Key(EDIKey::Work);
		if (bGun)
			K->SetPrompt(FString::Printf(TEXT("The pressure washer's gun and lance%s   %s: take it, to wash the mud off a truck"),
				Best->HasPower() ? TEXT(" (it has power)") : TEXT(" (no power: plug the washer in)"), *Key));
		else
			K->SetPrompt(Best->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled)
					? FString::Printf(TEXT("The pressure washer's plug%s   %s: pull it out"), Best->HasPower() ? TEXT(" (it has power)") : TEXT(""), *Key)
					: FString::Printf(TEXT("The pressure washer's 3-pin plug   %s: take it, to plug it into a wall socket or a generator"), *Key));
	}
	if (bWorkJust && !(K && K->WorkPressTaken()))
	{
		if (K) K->TakeWorkPress(Claim);
		if (bGun) ServerTakeGun(Best);
		else ServerTakePlug(Best);
	}
	return true;
}

// ---- the host ----

bool UDIWasherHands::HostNearTo(const FVector& At) const
{
	const AActor* O = GetOwner();
	return O && FVector::DistSquared(O->GetActorLocation(), At) <= FMath::Square(HostNear);
}

void UDIWasherHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}

void UDIWasherHands::ServerTakePlug_Implementation(ADIPressureWasher* W)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Who || !W || !W->IsInUse()) return;
	FVector At;
	FRotator Rot;
	W->PlugPlace(At, Rot);
	if (!HostNearTo(At) || W->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand)) return;
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (K && !K->HandsEmpty())
	{
		ClientSay(TEXT("Empty your hands first (1) to take the plug"));
		return;
	}
	W->HostTakePlug(Who);
}

void UDIWasherHands::ServerPlug_Implementation(ADIPressureWasher* W, int32 Socket, AActor* Gen)
{
	APawn* Who = Cast<APawn>(GetOwner());
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	if (!Who || !W || !Pw || W->PlugHolder() != Who) return;
	FVector At;
	FRotator Rot;
	if (Gen ? !Pw->GenOutlet(Gen, 0, At, Rot) : !Pw->SocketOutlet(Socket, 0, At, Rot)) return;
	if (!HostNearTo(At)) return;
	int32 Outlet = 0;
	FString Why;
	if (!Pw->CanPlugThing(W, Socket, Gen, Outlet, Why))
	{
		ClientSay(Why);
		return;
	}
	if (Gen)
	{
		W->HostPlugGenerator(Gen, Outlet);
		const FDIGenerator* G = Pw->StateOf(Gen);
		const FString Name = ADIWorkPower::NameOf(Gen);
		ClientSay(G && G->bRunning ? FString::Printf(TEXT("The pressure washer is plugged into the %s: it has power"), *Name)
								   : FString::Printf(TEXT("The pressure washer is plugged into the %s: start it (%s) for power"), *Name, *FDIPrompts::Key(EDIKey::Interact)));
	}
	else
	{
		W->HostPlugWall(Socket, Outlet);
		ClientSay(TEXT("The pressure washer is plugged into the wall: it has power"));
	}
}

void UDIWasherHands::ServerCoil_Implementation(ADIPressureWasher* W)
{
	if (W && W->PlugHolder() == GetOwner()) W->HostCoil();
}

void UDIWasherHands::ServerTakeGun_Implementation(ADIPressureWasher* W)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Who || !W || !W->IsInUse() || !HostNearTo(W->Holster())) return;
	if (W->GunHolder() && W->GunHolder() != Who)
	{
		ClientSay(TEXT("Someone else has the pressure washer's gun"));
		return;
	}
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (K && !K->HandsEmpty())
	{
		ClientSay(TEXT("Empty your hands first (1) to take the gun"));
		return;
	}
	if (ADIPressureWasher* Had = GunInHand()) Had->HostHolster();
	W->HostTakeGun(Who);
	if (!W->HasPower()) ClientSay(TEXT("The pressure washer has no power: plug it into a wall socket or a generator"));
}

void UDIWasherHands::ServerHolster_Implementation()
{
	if (ADIPressureWasher* W = GunInHand()) W->HostHolster();
}

void UDIWasherHands::ServerSpray_Implementation(float Held)
{
	ADIPressureWasher* W = GunInHand();
	if (!W) return;
	if (UDIWashSubsystem* S = UDIWashSubsystem::Get(this)) S->HostSprayed(W, FMath::Clamp(Held, 0.f, 0.5f));
}
