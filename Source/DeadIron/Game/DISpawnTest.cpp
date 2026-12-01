#include "Game/DISpawnTest.h"

#include "DeadIron.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/DISession.h"
#include "Shed/DIShedSubsystem.h"
#include "Vehicle/DITruck.h"

ADISpawnTest::ADISpawnTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADISpawnTest::StartIfAsked(UWorld* World, bool bTitle)
{
	if (!World || !FParse::Param(FCommandLine::Get(), TEXT("DISpawnTest"))) return;
	for (TActorIterator<ADISpawnTest> It(World); It; ++It) return;   // already running
	ADISpawnTest* T = World->SpawnActor<ADISpawnTest>();
	if (!T) return;
	T->bTitle = bTitle;
	UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: spawn on %s (%s)"), *World->GetMapName(), bTitle ? TEXT("from the title") : TEXT("playing"));
}

void ADISpawnTest::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step); }

void ADISpawnTest::Fail(const FString& Step, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
	bDone = true;
}

void ADISpawnTest::Quit()
{
	bDone = true;
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

bool ADISpawnTest::Near(const ADITruck* T, const AActor* Me)
{
	// Trucks at the start only: the estate's recovery jobs stand theirs (one on its side) hundreds of metres off.
	return T && Me && !T->IsTrailer() && FVector::Dist2D(T->GetActorLocation(), Me->GetActorLocation()) < StartReach;
}

float ADISpawnTest::GapUnder(const ACharacter* C) const
{
	const UCapsuleComponent* Cap = C->GetCapsuleComponent();
	const FVector Foot = C->GetActorLocation() - FVector(0, 0, Cap ? Cap->GetScaledCapsuleHalfHeight() : 90.f);
	FHitResult Hit;
	FCollisionQueryParams Q(TEXT("DISpawnTest"), false, C);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Foot + FVector(0, 0, 5), Foot - FVector(0, 0, 10000), ECC_Visibility, Q)) return 1e6f;
	return float(Hit.Distance) - 5.f;
}

bool ADISpawnTest::RoofOver(const ACharacter* C) const
{
	FHitResult Hit;
	FCollisionQueryParams Q(TEXT("DISpawnTest"), false, C);
	const FVector Head = C->GetActorLocation();
	return GetWorld()->LineTraceSingleByChannel(Hit, Head, Head + FVector(0, 0, 2000), ECC_Visibility, Q);
}

void ADISpawnTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	ACharacter* Me = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;

	// At the title: press Start Solo after a moment, as a player would.
	if (bTitle && !bPressedPlay && !Me)
	{
		if (Age < 3.0) return;
		UDISession* S = UDISession::Get(this);
		if (!S)
		{
			Fail(TEXT("spawn:play"), TEXT("no session to play with"));
			return Quit();
		}
		bPressedPlay = true;
		// (This map, the one the check was started on: Tools/spawn_test.ps1 checks each built map in turn.)
		S->StartMap = UWorld::RemovePIEPrefix(W->GetOutermost()->GetName());
		UE_LOG(LogDeadIron, Log, TEXT("spawn: Start Solo from the title, on %s"), *S->StartMap);
		S->PlaySolo();   // (the same map: a character at once; another: travel, and this check starts again there)
		return;
	}
	if (!Me)
	{
		if (Age > Timeout)
		{
			Fail(TEXT("spawn:play"), TEXT("no character to play after Start Solo"));
			Quit();
		}
		return;
	}
	if (!bSawPlayer)
	{
		bSawPlayer = true;
		StartZ = float(Me->GetActorLocation().Z);
		Pass(TEXT("spawn:play"));
		const float Gap = GapUnder(Me);
		UE_LOG(LogDeadIron, Log, TEXT("spawn: player at %s, %.0f cm over the floor"), *Me->GetActorLocation().ToString(), Gap);
		if (Gap > 30.f) Fail(TEXT("spawn:grounded"), FString::Printf(TEXT("started %.0f cm above the floor (dropped from the sky)"), Gap));
		if (bDone) return Quit();
		// A lonely shed: nothing in the yard, and a noticeboard to walk up to in the shed.
		int32 AtStart = 0;
		for (TActorIterator<ADITruck> It(W); It; ++It)
			if (Near(*It, Me)) ++AtStart;
		if (AtStart == 0) Pass(TEXT("spawn:empty-yard"));
		else Fail(TEXT("spawn:empty-yard"), FString::Printf(TEXT("%d trucks stand near the start before anyone ordered one"), AtStart));
		float BoardAway = 1e9f;
		if (UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this))
			for (const TWeakObjectPtr<AActor>& B : Shed->Boards())
				if (B.IsValid()) BoardAway = FMath::Min(BoardAway, float(FVector::Dist(B->GetActorLocation(), Me->GetActorLocation())));
		if (BoardAway < BoardReach) Pass(TEXT("spawn:noticeboard"));
		else Fail(TEXT("spawn:noticeboard"), BoardAway > 1e8f ? FString(TEXT("no noticeboard in the level (Tools/shed/ue_shed.py run since?)"))
			: FString::Printf(TEXT("the nearest noticeboard is %.0f m from the start"), BoardAway / 100.f));
		if (bDone) return Quit();
	}
	if (!bOrdered)
	{
		// Walk up to the board and order the Ranger, as a player does (the board's button: HostOrder).
		if (PlayerAge + DeltaSeconds < 2.0)
		{
			PlayerAge += DeltaSeconds;
			return;
		}
		bOrdered = true;
		FString Why;
		ADITruck* T = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), Me, &Why);
		if (T) Pass(TEXT("spawn:order"));
		else
		{
			Fail(TEXT("spawn:order"), FString::Printf(TEXT("the noticeboard stood no Ranger: %s"), *Why));
			return Quit();
		}
		UE_LOG(LogDeadIron, Log, TEXT("spawn: ordered at the noticeboard: %s"), *Why);
		PlayerAge = 0.0;
	}
	PlayerAge += DeltaSeconds;
	// Her, every frame: never over.
	for (TActorIterator<ADITruck> It(W); It; ++It)
		if (Near(*It, Me) && It->IsOver() && OverWhy.IsEmpty())
		{
			const FRotator R = It->GetActorRotation();
			OverWhy = FString::Printf(TEXT("%s went over %.1f s in (pitch %.0f, roll %.0f)"), *It->GetName(), PlayerAge, R.Pitch, R.Roll);
		}
	if (PlayerAge < Watch) return;
	Finish(Me);
	Quit();
}

void ADISpawnTest::Finish(ACharacter* Me)
{
	UWorld* W = GetWorld();
	bool bAll = true;
	// The player: on the floor, where they started.
	const UCharacterMovementComponent* Move = Me->GetCharacterMovement();
	const float Drop = StartZ - float(Me->GetActorLocation().Z);
	if (Move && Move->IsMovingOnGround() && FMath::Abs(Drop) < 50.f) Pass(TEXT("spawn:grounded"));
	else
	{
		Fail(TEXT("spawn:grounded"), FString::Printf(TEXT("%s, %.0f cm lower than they started"), Move && Move->IsMovingOnGround() ? TEXT("on the ground") : TEXT("not on the ground"), Drop));
		bAll = false;
	}
	if (RoofOver(Me)) Pass(TEXT("spawn:in-shed"));
	else
	{
		Fail(TEXT("spawn:in-shed"), FString::Printf(TEXT("no roof over the player at %s: out in the open"), *Me->GetActorLocation().ToString()));
		bAll = false;
	}
	// The trucks.
	TArray<ADITruck*> Trucks;
	for (TActorIterator<ADITruck> It(W); It; ++It)
		if (Near(*It, Me)) Trucks.Add(*It);
	if (Trucks.Num() == 1) Pass(TEXT("spawn:one-truck"));
	else
	{
		Fail(TEXT("spawn:one-truck"), FString::Printf(TEXT("%d trucks within %.0f m of the start"), Trucks.Num(), StartReach / 100.f));
		bAll = false;
	}
	for (ADITruck* T : Trucks)
	{
		UE_LOG(LogDeadIron, Log, TEXT("spawn: %s (%s) at %s, turned %s, %d model parts"), *T->GetName(), *T->Kind.ToString(),
			*T->GetActorLocation().ToString(), *T->GetActorRotation().ToString(), T->ModelParts());
		if (T->ModelParts() > 0) Pass(TEXT("spawn:real-truck"));
		else
		{
			Fail(TEXT("spawn:real-truck"), FString::Printf(TEXT("%s is drawn as boxes: her meshes weren't found (imported and cooked?)"), *T->GetName()));
			bAll = false;
		}
		// Whole: every part she comes with on her and drawn (0.3.0-b5's Wayfarer had no roof: Docs/NewTruck.md).
		const TArray<FString> NotShown = T->PartsNotShown();
		if (T->ModelParts() > 0 && NotShown.IsEmpty()) Pass(TEXT("spawn:whole-truck"));
		else if (T->ModelParts() > 0)
		{
			Fail(TEXT("spawn:whole-truck"), FString::Printf(TEXT("%s is missing parts she comes with: %s"), *T->GetName(), *FString::Join(NotShown, TEXT(", "))));
			bAll = false;
		}
		// Her roof on her cab: no gap between it and the windscreen frame, sides and tail window (0.7.1's raised
		// Scout and Wayfarer roofs floated over windows imported before raise_cab.py stretched them).
		const TArray<FString> Gaps = T->RoofGaps();
		if (T->ModelParts() > 0 && Gaps.IsEmpty()) Pass(TEXT("spawn:roof-meets"));
		else if (T->ModelParts() > 0)
		{
			Fail(TEXT("spawn:roof-meets"), FString::Printf(TEXT("%s's roof floats over her cab: %s (meshes imported before a reshape? run ue_import_vehicles.py)"), *T->GetName(), *FString::Join(Gaps, TEXT(", "))));
			bAll = false;
		}
	}
	if (Trucks.Num() > 0 && OverWhy.IsEmpty()) Pass(TEXT("spawn:upright"));
	else if (Trucks.Num() > 0)
	{
		Fail(TEXT("spawn:upright"), OverWhy);
		bAll = false;
	}
	if (bAll) Pass(TEXT("spawn"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED spawn: see the lines above")); }
}
