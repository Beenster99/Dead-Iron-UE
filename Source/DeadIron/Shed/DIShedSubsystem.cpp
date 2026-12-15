#include "Shed/DIShedSubsystem.h"

#include "Loop/DILoopSubsystem.h"
#include "Hoist/DIOverheadHoist.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "Loop/DIEarnSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Net/DISession.h"
#include "Shed/DINoticeboardHands.h"
#include "Shed/DIPitTest.h"
#include "Shed/DIShedLights.h"
#include "Sim/Vehicle/Hitch.h"
#include "Sim/Vehicle/SimJson.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckPhysics.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DIEngineCrane.h"
#include "Workshop/DIWorkshopSubsystem.h"
#include "Fix/DIFixSubsystem.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Fix/Faults.h"
#include "Sim/Leak/OilRuns.h"
#include "Sim/Shop/Trade.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"

const FName UDIShedSubsystem::BoardTag(TEXT("DINoticeboard"));
const FName UDIShedSubsystem::BookTag(TEXT("DIOrderBook"));

UDIShedSubsystem* UDIShedSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIShedSubsystem>() : nullptr;
}

bool UDIShedSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIShedSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIShedSubsystem, STATGROUP_Tickables); }

bool UDIShedSubsystem::HasBoard(UWorld* World)
{
	if (!World) return false;
	for (TActorIterator<AActor> It(World); It; ++It)
		if (It->ActorHasTag(BoardTag)) return true;
	return false;
}

bool UDIShedSubsystem::StartsEmpty(UWorld* World)
{
	if (!HasBoard(World)) return false;
	if (!UDISession::IsTestRun()) return true;
	// (The checks that walk the player's own way order their truck at the board; the others want hers there.)
	const TCHAR* Cmd = FCommandLine::Get();
	return FParse::Param(Cmd, TEXT("DISpawnTest")) || FParse::Param(Cmd, TEXT("DIStartTest")) || FParse::Param(Cmd, TEXT("DIStandTest")) || !UDIContractSubsystem::TestRole().IsEmpty();
}

void UDIShedSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_Client) return;
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<AActor> It(&InWorld); It; ++It) Arrived.Add(*It);
	// The lamps' switch: one replicated actor says whether they're on (they start on).
	if (Switches().Num() > 0 && !ADIShedLights::Find(&InWorld))
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		InWorld.SpawnActor<ADIShedLights>(ADIShedLights::StaticClass(), FTransform::Identity, P);
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shed: %d noticeboard(s), %d light switch(es); the yard starts %s."), Boards().Num(), Switches().Num(),
		StartsEmpty(&InWorld) ? TEXT("empty (order a vehicle from the parts book)") : TEXT("with the Ranger in the truck bay"));
	ADIPitTest::StartIfAsked(&InWorld);   // (-DIPitTest: the inspection pit and the painted bays, Docs/Shed.md)
}

void UDIShedSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIShedSubsystem::Tick(float)
{
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
	{
		ADICharacter* P = Cast<ADICharacter>(A.Get());
		if (!P || P->FindComponentByClass<UDINoticeboardHands>()) continue;
		UDINoticeboardHands* H = NewObject<UDINoticeboardHands>(P, TEXT("NoticeboardHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

void UDIShedSubsystem::Tagged(FName Tag, TArray<TWeakObjectPtr<AActor>>& List, double& LookedAt)
{
	UWorld* W = GetWorld();
	List.RemoveAll([](const TWeakObjectPtr<AActor>& A) { return !A.IsValid(); });
	// (Looked for again every 2 s while there are none: a client's level may still be arriving.)
	if (W && List.Num() == 0 && (LookedAt < 0.0 || W->GetTimeSeconds() - LookedAt > 2.0))
	{
		LookedAt = W->GetTimeSeconds();
		for (TActorIterator<AActor> It(W); It; ++It)
			if (It->ActorHasTag(Tag)) List.Add(*It);
	}
}

const TArray<TWeakObjectPtr<AActor>>& UDIShedSubsystem::Boards()
{
	Tagged(BoardTag, BoardList, BoardsLookedAt);
	return BoardList;
}

const TArray<TWeakObjectPtr<AActor>>& UDIShedSubsystem::Books()
{
	Tagged(BookTag, BookList, BooksLookedAt);
	return BookList;
}

const TArray<TWeakObjectPtr<AActor>>& UDIShedSubsystem::Switches()
{
	Tagged(ADIShedLights::SwitchTag, SwitchList, SwitchesLookedAt);
	return SwitchList;
}

const std::vector<DeadIronShed::Offer>& UDIShedSubsystem::Offers()
{
	if (bOffersRead) return OfferList;
	bOffersRead = true;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles/index.json"));
	DeadIronSim::Json Index;
	std::string Err;
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), Index, &Err))
		{ UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] shed: the noticeboard can't read %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str())); }
	auto Ported = [Trucks](const std::string& K) { return Trucks && Trucks->SimOf(FName(UTF8_TO_TCHAR(K.c_str()))) != nullptr; };
	auto Trailer = [Trucks](const std::string& K) {
		const DeadIronSim::HitchSpec* H = Trucks ? Trucks->HitchOf(FName(UTF8_TO_TCHAR(K.c_str()))) : nullptr;
		return H && H->IsTrailer;
	};
	// (A find-only kind is never on the board: Data/Vehicles/kinds.json, Docs/NewVehicles.md.)
	DeadIronSim::Json KindsFile;
	const FString KindsPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles/kinds.json"));
	const bool bKinds = DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*KindsPath), KindsFile, &Err);
	if (!bKinds) { UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] shed: the noticeboard can't read %s: %s"), *KindsPath, UTF8_TO_TCHAR(Err.c_str())); }
	OfferList = DeadIronShed::ReadOffers(Index, Ported, Trailer, bKinds ? &KindsFile : nullptr);
	// (V3, Docs/V3.md) The pilot variants, each beside its base kind.
	DeadIronShed::AddVariants(OfferList, ADITruck::Variants());
	return OfferList;
}

const DeadIronShed::Offer* UDIShedSubsystem::Find(FName Kind)
{
	const std::string K = TCHAR_TO_UTF8(*Kind.ToString());
	for (const DeadIronShed::Offer& O : Offers())
		if (O.Kind == K) return &O;
	// (A variant that replaced its base kind, asked for by its own old line id: "surveyor3" is the Surveyor's line.)
	if (const DeadIronV3::Variant* V = DeadIronV3::FindByOffer(ADITruck::Variants(), K); V && V->bOnly)
		for (const DeadIronShed::Offer& O : Offers())
			if (O.Kind == V->Kind) return &O;
	return nullptr;
}

bool UDIShedSubsystem::Bay(APawn* For, FVector& At, float& Yaw) const
{
	UWorld* W = GetWorld();
	if (!W) return false;
	static const FName BayTag(TEXT("DITruckBay"));
	for (TActorIterator<AActor> It(W); It; ++It)
		if (It->ActorHasTag(BayTag))
		{
			At = It->GetActorLocation();
			Yaw = float(It->GetActorRotation().Yaw);
			return true;
		}
	// No bay: 10 m in front of whoever ordered (or the first player start), side on to them.
	const AActor* From = For;
	if (!From)
		for (TActorIterator<APlayerStart> It(W); It; ++It)
			if (It->PlayerStartTag != TEXT("Title"))
			{
				From = *It;
				break;
			}
	if (!From) return false;
	const FRotator R(0.f, From->GetActorRotation().Yaw, 0.f);
	At = From->GetActorLocation() + R.Vector() * 1000.f;
	Yaw = R.Yaw + 90.f;
	return true;
}

bool UDIShedSubsystem::GroundNear(const FVector& At, FVector& Out) const
{
	UWorld* W = GetWorld();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIShedGround), false);
	if (!W || !W->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 1500), ECC_WorldStatic, Q)) return false;
	Out = Hit.ImpactPoint + FVector(0, 0, 5);
	return true;
}

ADITruck* UDIShedSubsystem::HostOrder(const UObject* WorldContext, FName Kind, APawn* For, FString* Why)
{
	UDIShedSubsystem* S = Get(WorldContext);
	if (!S)
	{
		if (Why) *Why = TEXT("No shed in this world");
		return nullptr;
	}
	FString Said;
	const bool bOk = S->HostOrderAny(Kind, For, Said);
	if (Why) *Why = Said;
	return bOk ? S->LastOrdered.Get() : nullptr;
}

ADITruck* UDIShedSubsystem::LastStood(const UObject* WorldContext)
{
	const UDIShedSubsystem* S = Get(WorldContext);
	return S ? S->LastOrdered.Get() : nullptr;
}

int32 UDIShedSubsystem::UsedPriceOf(FName Kind)
{
	const DeadIronShed::Offer* O = Find(Kind);
	const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	if (!O || O->bCrane || O->bTrailer || !Con) return 0;
	return DeadIronShop::SecondHandVehicle(Con->PriceOf(FName(UTF8_TO_TCHAR(O->Stands().c_str())), true), UDIShopSubsystem::TradeRules());
}

int32 UDIShedSubsystem::PriceIn(FName Kind, FName Condition)
{
	const DeadIronShed::Offer* O = Find(Kind);
	const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	if (!O || !Con) return 0;
	const bool bTruck = !O->bCrane && !O->bTrailer;
	const int32 List = Con->PriceOf(FName(UTF8_TO_TCHAR(O->Stands().c_str())), bTruck);
	const DeadIronShop::VehicleCondition* In = bTruck ? DeadIronShop::ConditionOf(UDIShopSubsystem::TradeRules(), std::string(TCHAR_TO_UTF8(*Condition.ToString()))) : nullptr;
	return In ? DeadIronShop::VehiclePriceIn(List, *In) : List;
}

bool UDIShedSubsystem::HostOrderAny(FName Kind, APawn* For, FString& Said, bool bSecondHand)
{
	if (bSecondHand && UsedPriceOf(Kind) <= 0)
	{
		const DeadIronShed::Offer* O = Find(Kind);
		const FString Name = O ? FString(UTF8_TO_TCHAR(O->Name.c_str())) : Kind.ToString();
		LastOrdered.Reset();
		Said = O && (O->bCrane || O->bTrailer) ? FString::Printf(TEXT("Mr Hughes has no second-hand %s"), *Name.ToLower()) : FString(TEXT("Mr Hughes has no second-hand one in"));
		return false;
	}
	return HostOrderIn(Kind, For, Said, bSecondHand ? FName(TEXT("dead")) : FName());
}

bool UDIShedSubsystem::HostStandStart(FName Kind, APawn* For, FName Condition, const FString& Fix, FString& Said)
{
	bStartGift = true;
	StartFix = Fix;
	const bool bOk = HostOrderIn(Kind, For, Said, Condition.IsNone() ? FName(TEXT("rough")) : Condition);
	bStartGift = false;
	StartFix.Reset();
	return bOk;
}

bool UDIShedSubsystem::HostOrderIn(FName Kind, APawn* For, FString& Said, FName Condition)
{
	UWorld* W = GetWorld();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	LastOrdered.Reset();
	if (!W || W->GetNetMode() == NM_Client || !Trucks)
	{
		Said = TEXT("Only the host stands vehicles");
		return false;
	}
	const DeadIronShed::Offer* O = Find(Kind);
	if (!O)
	{
		Said = FString::Printf(TEXT("The order sheet has no %s on it"), *Kind.ToString());
		return false;
	}
	const FString Name = UTF8_TO_TCHAR(O->Name.c_str());
	// (V3) The line's own id stays Kind for the purse and the log; the truck stands as Stands (its base kind
	// for a variant's line) and carries the line's variant.
	const FName OfferId = Kind;
	const FName Variant = O->Variant.empty() ? NAME_None : FName(UTF8_TO_TCHAR(O->Variant.c_str()));
	Kind = FName(UTF8_TO_TCHAR(O->Stands().c_str()));
	// What she costs from the team's purse (Contracts/DIContractSubsystem, on the game's Economy level; hands-off test runs are charged nothing), and the condition she was asked for.
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	const bool bTruck = !O->bCrane && !O->bTrailer;
	const DeadIronShop::VehicleCondition* In = nullptr;
	if (bTruck && !Condition.IsNone())
	{
		In = DeadIronShop::ConditionOf(UDIShopSubsystem::TradeRules(), std::string(TCHAR_TO_UTF8(*Condition.ToString())));
		if (!In)
		{
			Said = FString::Printf(TEXT("The order sheet has no %s in that condition"), *Name);
			return false;
		}
	}
	const int32 ListPrice = Con && !bStartGift ? Con->PriceOf(Kind, bTruck) : 0;
	const int32 Price = In ? DeadIronShop::VehiclePriceIn(ListPrice, *In) : ListPrice;
	// (Under the list price she is paid for by HostCharge, as Mr Hughes's second-hand trucks were; at
	// the list price, or free, by HostBought, which also marks the free first truck taken.)
	const bool bCutPrice = In && Price < ListPrice;
	if (Con && Price > Con->Purse())
	{
		Said = FString::Printf(TEXT("The %s costs %s and the purse holds %s. Contracts fill the purse"), *Name, UTF8_TO_TCHAR(DeadIronContracts::Pounds(Price).c_str()),
			UTF8_TO_TCHAR(DeadIronContracts::Pounds(Con->Purse()).c_str()));
		return false;
	}
	const FString Who = For && For->GetPlayerState() ? For->GetPlayerState()->GetPlayerName() : FString(TEXT("the test"));
	FVector BayAt;
	float Yaw = 0.f;
	if (!Bay(For, BayAt, Yaw))
	{
		Said = TEXT("Nowhere in this yard to stand her");
		return false;
	}
	const FRotator R(0.f, Yaw, 0.f);
	const FVector Ahead = R.Vector(), Right = FRotationMatrix(R).GetUnitAxis(EAxis::Y);
	const std::vector<DeadIronShed::Spot> Spots = DeadIronShed::SpotsRound();

	if (O->bCrane)
	{
		for (TActorIterator<ADIEngineCrane> It(W); It; ++It)
		{
			Said = TEXT("There's an engine crane in the yard already");
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shed: %s ordered the engine crane, but one stands at %s already."), *Who, *It->GetActorLocation().ToString());
			return false;
		}
		UDIWorkshopSubsystem* Shop = UDIWorkshopSubsystem::Get(this);
		if (!Shop) return false;
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		Objects.AddObjectTypesToQuery(ECC_Pawn);
		Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
		Objects.AddObjectTypesToQuery(DITruckPhysics::TruckChannel);
		// The crane's own footprint (Data/Crane/crane.json: castors from the mast to 1.5 m out along the boom,
		// 1.1 m across, under 2 m high folded), with a hand's breadth round it, from 10 cm off the floor.
		const FVector Half(105.f, 65.f, 95.f);
		const float Out = 75.f;
		auto Clear = [&](const FVector& Floor, float FaceYaw)
		{
			const FQuat Q = FRotator(0.f, FaceYaw, 0.f).Quaternion();
			const FVector Centre = Floor + Q.RotateVector(FVector(Out, 0.f, 0.f)) + FVector(0.f, 0.f, Half.Z + 10.f);
			return !W->OverlapAnyTestByObjectType(Centre, Q, Objects, FCollisionShape::MakeBox(Half));
		};
		// The shed's floor height: under whoever ordered (at the parts book), else the bay's own.
		float FloorZ = BayAt.Z;
		if (For)
		{
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DICraneOrderFloor), false, For);
			if (W->LineTraceSingleByChannel(Hit, For->GetActorLocation(), For->GetActorLocation() - FVector(0, 0, 400), ECC_WorldStatic, Q)) FloorZ = Hit.ImpactPoint.Z;
		}
		auto TryAt = [&](const FVector& At) -> bool
		{
			FVector Floor;
			if (!GroundNear(At, Floor)) return false;
			// (On the floor: not down the pit, nor up on a bench or a shelf.)
			if (FMath::Abs(Floor.Z - FloorZ) > 40.f) return false;
			// Its boom towards the bay if it fits that way, else along the bay.
			const float ToBay = float((BayAt - Floor).GetSafeNormal2D().Rotation().Yaw);
			for (const float FaceYaw : {ToBay, Yaw, Yaw + 180.f})
			{
				if (!Clear(Floor, FaceYaw)) continue;
				if (!Shop->SpawnCrane(Floor, FaceYaw)) return false;
				UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] shed: %s ordered the engine crane: it stands at %s."), *Who, *Floor.ToString());
				Said = TEXT("The engine crane stands out by the truck bay");
				if (Con) Con->HostBought(Kind, bTruck, Name);
				return true;
			}
			return false;
		};
		// Round the bay, nearest first (0.17.0: the three spots beside it were all taken, and nothing came).
		for (const DeadIronShed::Spot& Sp : DeadIronShed::FloorSpotsNear())
			if (TryAt(BayAt + Ahead * (Sp.Ahead * 100.0) + Right * (Sp.Right * 100.0))) return true;
		// Else on clear floor in front of whoever ordered it.
		if (For)
		{
			const FVector Fwd = FRotator(0.f, For->GetActorRotation().Yaw, 0.f).Vector();
			for (float D = 150.f; D <= 500.f; D += 50.f)
				if (TryAt(For->GetActorLocation() + Fwd * D))
				{
					Said = TEXT("The engine crane stands in front of you");
					return true;
				}
		}
		Said = TEXT("No clear floor for the engine crane: make room by the truck bay and order it again");
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shed: %s ordered the engine crane, but there's no clear floor for it near the bay at %s."), *Who, *BayAt.ToString());
		return false;
	}

	Ordered.RemoveAll([](const TWeakObjectPtr<ADITruck>& T) { return !T.IsValid(); });
	if (Ordered.Num() >= DeadIronShed::MostOrdered)
	{
		Said = FString::Printf(TEXT("The yard's full: %d vehicles stand about already"), Ordered.Num());
		return false;
	}
	// (A kind too long for the bay, her nose over the pit's steps, stands beside it: the Sixty's
	// `shedBay` in her tuning, Tools/shed/bays.py.)
	bool bBayFits = true;
	{
		DeadIronSim::Json J;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sim/Vehicles") / (Kind.ToString() + TEXT(".json")));
		if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J))
			if (const DeadIronSim::Json* B = J.Get("shedBay"); B && B->IsObject() && !B->Bool("on", true)) bBayFits = false;
	}
	for (const DeadIronShed::Spot& Sp : Spots)
	{
		if (!bBayFits && &Sp == &Spots[0]) continue;
		FVector At = BayAt + Ahead * (Sp.Ahead * 100.0) + Right * (Sp.Right * 100.0);
		if (&Sp != &Spots[0])
		{
			FVector Floor;
			if (!GroundNear(At, Floor)) continue;
			// (The bay's own height, unless the ground there is more than a step off it.)
			if (FMath::Abs(Floor.Z - BayAt.Z) < 150.f) At.Z = Floor.Z;
			else continue;
		}
		if (!Trucks->ClearFor(Kind, At, Yaw)) continue;
		ADITruck* T = Trucks->Spawn(Kind, At, Yaw);
		if (!T) break;
		if (!Variant.IsNone()) T->HostSetVariant(Variant);
		if (In)
		{
			const FString InWords = FString(UTF8_TO_TCHAR(In->Name.c_str())).ToLower();
			FString Why;
			if (bCutPrice && Con && !Con->HostCharge(Name + TEXT(", ") + InWords, Price, &Why))
			{
				T->Destroy();
				Said = Why.IsEmpty() ? FString(TEXT("The purse can't pay for her")) : Why;
				return false;
			}
			// (Its papers come with it: buying one discovers its kind, quietly, so the purse's line stays up.
			// Docs/Discovery.md.)
			if (bCutPrice && Con) Con->HostMarkSurveyed(Kind, true);
			// Her body at the condition's age, and her engine and systems found in its state (one her kind
			// can be found in: otherwise one of the yard's faults, or sound for a runner).
			if (UDIWorkshopSubsystem* Work = UDIWorkshopSubsystem::Get(this)) Work->HostFitOutAged(T, float(In->Age));
			// Not new: fewer than one in four arrives with an old vehicle upgrade on her (Docs/VehicleUpgrades.md).
			if (UDIVehicleUpgradeSubsystem* Ups = UDIVehicleUpgradeSubsystem::Get(this)) Ups->HostArrival(T, float(In->Age));
			if (UDIFixSubsystem* Fix = UDIFixSubsystem::Get(this))
			{
				FString Found = bStartGift && !StartFix.IsEmpty() ? StartFix : FString(UTF8_TO_TCHAR(In->Fix.c_str()));
				const std::string FixAs = TCHAR_TO_UTF8(*Found);
				const bool bRuns = DeadIronFix::ConditionFaults(FixAs).empty() && FixAs != "random";
				if (FixAs != "random" && T->Sim() && !DeadIronFix::ConditionFits(FixAs, T->Sim()->Spec())) Found = bRuns ? TEXT("healthy") : TEXT("random");
				Fix->HostFitOutAs(T, Found);
			}
			// Older and rougher: likelier one or two oil leaks, mostly the cheap ones, each found grimed with fresh
			// oil at its top (Docs/OilLeaks.md); a new one never.
			if (T->Sim() && T->SimState())
			{
				const std::vector<int> Leaks = DeadIronLeak::DealAgedOil(T->Sim()->Spec(), *T->SimState(), In->Age, []() { return double(FMath::FRand()); });
				for (const int L : Leaks) UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] shed: she comes with an oil leak: %s"), UTF8_TO_TCHAR(DeadIronSim::OilLeaks::WordsOf(L)));
			}
			T->bRightIfPlacedOver = true;
			Ordered.Add(T);
			T->Tags.AddUnique(ADITruck::OwnedTag);
			// (Game loop L0: where it came from, and how it came.)
			UDILoopSubsystem::HostBecame(T, bStartGift ? DeadIronLoop::EOrigin::Start : DeadIronLoop::EOrigin::Bought, Condition.ToString());
			LastOrdered = T;
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] shed: %s ordered a %s (%s) for %d: she stands at %s, yaw %.0f."), *Who, *OfferId.ToString(), *Condition.ToString(), Price, *At.ToString(), Yaw);
			const std::string FixSaid = bStartGift && !StartFix.IsEmpty() ? std::string(TCHAR_TO_UTF8(*StartFix)) : In->Fix;
			const bool bSound = FixSaid == "healthy";
			const bool bRunner = DeadIronFix::ConditionFaults(FixSaid).empty() && FixSaid != "random";
			Said = FString::Printf(TEXT("The %s stands out in the yard%s%s"), *Name, &Sp == &Spots[0] ? TEXT(", in the truck bay") : TEXT(""),
				bSound ? TEXT("") : bRunner ? TEXT(". She has stood a while: check her oil and water") : TEXT(". She won't start as she is: find what's wrong"));
			if (!bCutPrice && Con && !bStartGift) Con->HostBought(Kind, bTruck, Name);
			return true;
		}
		// (Rights herself if she lands over in her first seconds, as the start's truck does.)
		if (!T->IsTrailer()) T->bRightIfPlacedOver = true;
		Ordered.Add(T);
		T->Tags.AddUnique(ADITruck::OwnedTag);
		UDILoopSubsystem::HostBecame(T, DeadIronLoop::EOrigin::Bought, TEXT("new"));
		LastOrdered = T;
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] shed: %s ordered a %s: she stands at %s, yaw %.0f."), *Who, *OfferId.ToString(), *At.ToString(), Yaw);
		Said = FString::Printf(TEXT("The %s stands out in the yard%s"), *Name, &Sp == &Spots[0] ? TEXT(", in the truck bay") : TEXT(""));
		if (Con) Con->HostBought(Kind, bTruck, Name);
		return true;
	}
	Said = FString::Printf(TEXT("No clear place in the yard for the %s: drive one of the others off first"), *Name);
	return false;
}

void UDIShedSubsystem::HostAdopt(ADITruck* T)
{
	if (!T) return;
	Ordered.AddUnique(T);
	T->Tags.AddUnique(ADITruck::OwnedTag);
}

bool UDIShedSubsystem::CanLetGo(ADITruck* T, FString& Said)
{
	if (!IsValid(T))
	{
		Said = TEXT("That vehicle has gone already");
		return false;
	}
	const FString Name = T->KindTitle();
	if (T->GetController())
	{
		Said = FString::Printf(TEXT("Someone is driving the %s: get out of it first"), *Name);
		return false;
	}
	if (T->HasRiders())
	{
		Said = FString::Printf(TEXT("Someone is riding in the %s: get out of it first"), *Name);
		return false;
	}
	UWorld* W = GetWorld();
	for (TActorIterator<ADIOverheadHoist> It(W); It; ++It)
		if (It->RiggedTruck() == T)
		{
			Said = FString::Printf(TEXT("The %s hangs on the hoist: unhook it first"), *Name);
			return false;
		}
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
	{
		if (Trucks->TugOf(T))
		{
			Said = FString::Printf(TEXT("The %s is hitched up: unhitch it first"), *Name);
			return false;
		}
		for (const TObjectPtr<ADITruck>& O : Trucks->AllTrucks())
			if (IsValid(O) && O != T && Trucks->TugOf(O) == T)
			{
				Said = FString::Printf(TEXT("The %s has something hitched to it: unhitch it first"), *Name);
				return false;
			}
	}
	return true;
}

bool UDIShedSubsystem::HostSendAway(ADITruck* T, APawn* For, FString& Said)
{
	if (!CanLetGo(T, Said)) return false;
	const FString Name = T->KindTitle();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] shed: %s sent the %s (%s) away."), For ? *For->GetName() : TEXT("someone"), *Name, *T->GetName());
	if (UDIEarnSubsystem* Earn = UDIEarnSubsystem::Get(this)) Earn->HostTruckLeaving(T, FString::Printf(TEXT("you sent the %s away"), *Name));
	Ordered.Remove(T);
	T->Destroy();
	Said = FString::Printf(TEXT("The %s has gone: there's room for another"), *Name);
	return true;
}

int32 UDIShedSubsystem::HostSellTruck(ADITruck* T, APawn* For, bool bTake, FString& Said)
{
	if (!CanLetGo(T, Said)) return 0;
	const FString Name = T->KindTitle();
	if (!T->ActorHasTag(ADITruck::OwnedTag))
	{
		Said = FString::Printf(TEXT("The %s isn't yours to sell"), *Name);
		return 0;
	}
	const UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	FString Offer;
	const int32 Pounds = Shop ? Shop->HostTruckOffer(T, Offer) : 0;
	if (Pounds <= 0)
	{
		Said = FString::Printf(TEXT("Nobody is buying the %s"), *Name);
		return 0;
	}
	// (Closing the game loop L1) What selling it would lose: its standing work, the work only it can do.
	UDIEarnSubsystem* Earn = UDIEarnSubsystem::Get(this);
	if (!bTake)
	{
		const FString Lose = Earn ? Earn->SaleWords(T) : FString();
		Said = Offer + (Lose.IsEmpty() ? FString() : TEXT(" ") + Lose) + TEXT(" Click Sell again to take it.");
		return Pounds;
	}
	if (Earn) Earn->HostTruckLeaving(T, FString::Printf(TEXT("you sold the %s"), *Name));
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	if (Con) Con->HostRefund(FString::Printf(TEXT("Sold the %s"), *Name), Pounds);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] shed: %s sold the %s (%s) for %d."), For ? *For->GetName() : TEXT("someone"), *Name, *T->GetName(), Pounds);
	Ordered.Remove(T);
	T->Destroy();
	Said = FString::Printf(TEXT("Sold: the %s went for %s pounds, in the purse"), *Name, *FString(UTF8_TO_TCHAR(DeadIronContracts::Pounds(Pounds).c_str())));
	return Pounds;
}

