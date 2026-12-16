#include "Shop/DIShopSubsystem.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Game/DISaveGames.h"
#include "GameFramework/Pawn.h"
#include "Gear/DICarryPlace.h"
#include "Kit/DIDrainTub.h"
#include "Kit/DIKitItem.h"
#include "Kit/DIKitTable.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/DIShopHands.h"
#include "Shop/DIShopRadio.h"
#include "Shop/SDIShopRadioPage.h"
#include "Radio/DIRadioPages.h"
#include "GameFramework/PlayerController.h"
#include "Shop/DIShopTest.h"
#include "Fix/DIFixComponent.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Contracts/Fixed.h"
#include "Sim/Loop/Scarcity.h"
#include "Sim/Fix/Faults.h"
#include "Wreck/DIWreckSubsystem.h"
#include "Sim/Vehicle/SimJson.h"
#include "Vehicle/DITruck.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Workshop/DILoosePart.h"
#include "Components/StaticMeshComponent.h"

const FName UDIShopSubsystem::BookTag(TEXT("DIShopBook"));
const FName UDIShopSubsystem::DeliveryTag(TEXT("DIShopDelivery"));
const FName UDIShopSubsystem::ShelfTag(TEXT("DIShopShelf"));
const FName UDIShopSubsystem::FirstShelfTag(TEXT("DIShopShelfFirst"));
const TCHAR* UDIShopSubsystem::StockTagStart = TEXT("DIShopStock_");

namespace
{
FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return TCHAR_TO_UTF8(*In); }
FString Money(int32 Pounds) { return S(DeadIronContracts::Pounds(Pounds)); }

FString TitleOf(const std::string& Kind)
{
	FString T = S(Kind);
	if (T.Len() > 0) T[0] = FChar::ToUpper(T[0]);
	return T;
}

bool ReadJson(const FString& Rel, DeadIronSim::Json& Out, FString& Why)
{
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data") / Rel);
	FString Text;
	std::string Err;
	if (!FFileHelper::LoadFileToString(Text, *Path)) { Why = TEXT("no ") + Path; return false; }
	if (!DeadIronSim::Json::Parse(U8(Text), Out, &Err)) { Why = Path + TEXT(": ") + S(Err); return false; }
	return true;
}

} // namespace

UDIShopSubsystem* UDIShopSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIShopSubsystem>() : nullptr;
}

namespace
{
DeadIronShop::Catalogue& TheCatalogue()
{
	static DeadIronShop::Catalogue C;
	return C;
}
DeadIronShop::TradeTuning& TheTrade(bool bBase)
{
	static DeadIronShop::TradeTuning Base, OnLevel;
	return bBase ? Base : OnLevel;
}
}

const DeadIronShop::Catalogue& UDIShopSubsystem::Catalogue()
{
	DeadIronShop::Catalogue& C = TheCatalogue();
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		DeadIronSim::Json Shop, Prices, Index, Kit;
		FString Why;
		std::string Err;
		if (!ReadJson(TEXT("Shop/shop.json"), Shop, Why) || !ReadJson(TEXT("Shop/prices.json"), Prices, Why) ||
			!ReadJson(TEXT("Vehicles/index.json"), Index, Why) || !ReadJson(TEXT("Kit/items.json"), Kit, Why))
			{ UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] shop: %s"), *Why); }
		else if (!C.Build(Shop, Prices, Index,
					 [](const std::string& Kind, DeadIronSim::Json& Out) {
						 FString W;
						 return ReadJson(TEXT("Vehicles/") + S(Kind) + TEXT("/vehicle.json"), Out, W);
					 },
					 Kit, &Err))
			{ UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] shop: the catalogue doesn't hold together: %s"), *S(Err)); }
		else
		{
			// A V3 variant that replaced its base kind gives it its name in the book (the Surveyor is the Surveyor III).
			for (const DeadIronV3::Variant& V : ADITruck::Variants())
				if (V.bOnly) C.RenameKind(V.Kind, V.Name);
			// (Game loop L3) The big parts of kinds that aren't common are scarce (Docs/RestoreOrBreak.md).
			C.SetScarcity(ScarcityRules());
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %d things in the catalogue, for %d kinds of vehicle"), int32(C.All().size()), int32(C.Kinds().size()));
		}
	}
	return C;
}

const DeadIronLoop::ScarcityTuning& UDIShopSubsystem::ScarcityRules()
{
	static DeadIronLoop::ScarcityTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		DeadIronSim::Json J;
		FString Why;
		if (ReadJson(TEXT("Loop/scarcity.json"), J, Why)) { T.Read(J); }
		else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shop: %s (scarce parts as the code has them)"), *Why); }
		// The new find vehicles' own file: each kind's rarity and whether it is find-only (optional).
		DeadIronSim::Json K;
		FString NoKinds;
		if (ReadJson(TEXT("Vehicles/kinds.json"), K, NoKinds)) T.ReadKinds(K);
	}
	return T;
}

const DeadIronShop::SupplyTuning& UDIShopSubsystem::SupplyRules()
{
	static DeadIronShop::SupplyTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		DeadIronSim::Json Shop;
		FString Why;
		if (ReadJson(TEXT("Shop/shop.json"), Shop, Why)) T.Read(Shop);
	}
	return T;
}

void UDIShopSubsystem::StartShelf()
{
	OnShelf.Clear();
	for (const auto& KV : SupplyRules().Start) OnShelf.Set(KV.first, KV.second);
	++ShelfCount;
}

double UDIShopSubsystem::AreaOf(const UStaticMeshComponent* Part)
{
	const UStaticMesh* M = Part ? Part->GetStaticMesh() : nullptr;
	if (!M) return SupplyRules().MinArea;
	// (Its own box, not the world's: a part on a truck parked askew is no bigger.)
	const FVector Size = M->GetBounds().BoxExtent * 2.0 * Part->GetComponentScale().GetAbs() / 100.0;
	return DeadIronShop::SupplyArea(Size.X, Size.Y, Size.Z, SupplyRules());
}

FString UDIShopSubsystem::SupplyCheck(const UObject* WorldContext, const UStaticMeshComponent* Part, const DeadIronWorkshop::Job& J)
{
	const UDIShopSubsystem* Shop = Get(WorldContext);
	if (!Shop) return FString();
	return S(Shop->OnShelf.Check(J, AreaOf(Part), SupplyRules()));
}

FString UDIShopSubsystem::HostTakeSupply(const UObject* WorldContext, const UStaticMeshComponent* Part, const DeadIronWorkshop::Job& J)
{
	UDIShopSubsystem* Shop = Get(WorldContext);
	if (!Shop || !Shop->IsHost()) return FString();
	const std::string Key = DeadIronShop::SupplyFor(J);
	if (Key.empty()) return FString();   // (a blast: grit is endless)
	const double Had = Shop->OnShelf.Have(Key);
	const double Took = Shop->OnShelf.Take(J, AreaOf(Part), SupplyRules());
	if (Took <= 0.0) return FString();
	++Shop->ShelfCount;
	const double Left = Had - Took;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %s used off the shelf, %s left"), *S(DeadIronShop::SupplyAmount(Key, Took) + " of " + DeadIronShop::SupplyName(Key)), *S(DeadIronShop::SupplyAmount(Key, Left)));
	if (Left < 0.05) return FString::Printf(TEXT("That's the last of the %s."), *S(DeadIronShop::SupplyName(Key)));
	return FString::Printf(TEXT("%s of %s left on the shelf."), *S(DeadIronShop::SupplyAmount(Key, Left)), *S(DeadIronShop::SupplyName(Key)));
}

void UDIShopSubsystem::HostSetSupply(const FString& Key, double Amount)
{
	if (!IsHost()) return;
	OnShelf.Set(U8(Key), Amount);
	++ShelfCount;
}

void UDIShopSubsystem::GuestSetShelf(const TArray<FString>& Keys, const TArray<float>& Amounts)
{
	if (IsHost() || Keys.Num() != Amounts.Num()) return;
	OnShelf.Clear();
	for (int32 K = 0; K < Keys.Num(); ++K) OnShelf.Set(U8(Keys[K]), Amounts[K]);
	++ShelfCount;
}

const DeadIronShop::TradeTuning& UDIShopSubsystem::TradeRules()
{
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		DeadIronSim::Json Prices;
		FString Why;
		if (ReadJson(TEXT("Shop/prices.json"), Prices, Why)) TheTrade(true).Read(Prices);
		TheTrade(false) = TheTrade(true);
	}
	return TheTrade(false);
}

void UDIShopSubsystem::KeepBookToKnown()
{
	const DeadIronShop::Catalogue& C = Catalogue();
	const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	std::vector<std::string> Hide;
	if (Con)
		for (const std::pair<std::string, std::string>& K : C.Kinds())
			if (!Con->Known(FName(UTF8_TO_TCHAR(K.first.c_str())))) Hide.push_back(K.first);
	TheCatalogue().Hide(Hide);
}

void UDIShopSubsystem::UseEconomy(const DeadIronContracts::EconomyLevel& L)
{
	Catalogue();
	TradeRules();
	TheCatalogue().Reprice(L.Prices, L.Fuel);
	TheTrade(false) = DeadIronShop::WithEconomy(TheTrade(true), L.PartSale, L.Stock);
	TruckSaleLever = L.TruckSale;
}

int32 UDIShopSubsystem::Day() const
{
	const UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	return C ? DeadIronShop::DayOf(C->Now(), TradeRules()) : 0;
}

FString UDIShopSubsystem::BoughtKey(const std::string& Sku, DeadIronShop::EGrade G) { return FString::Printf(TEXT("%s|%d"), *S(Sku), int32(G)); }

int32 UDIShopSubsystem::StockNow(const DeadIronShop::Item& I, DeadIronShop::EGrade G) const
{
	const int32 Today = Day();
	const int32 Has = DeadIronShop::Stock(I, G, Today, TradeRules());
	if (Has >= DeadIronShop::Plenty || Today != BoughtDay) return Has;
	const int32* Gone = Bought.Find(BoughtKey(I.Sku, G));
	return FMath::Max(0, Has - (Gone ? *Gone : 0));
}

bool UDIShopSubsystem::CanOrderIn(const DeadIronShop::Item& I) const
{
	return I.Aisle == DeadIronShop::EAisle::Parts && I.bSold && I.bBig && I.OrderDays > 0 && StockNow(I, DeadIronShop::EGrade::New) <= 0;
}

double UDIShopSubsystem::OrderInSeconds(const DeadIronShop::Item& I) const { return double(FMath::Max(1, I.OrderDays)) * TradeRules().DaySeconds; }

void UDIShopSubsystem::GuestSetBought(int32 OnDay, const TArray<FString>& Keys, const TArray<int32>& Counts)
{
	if (IsHost() || Keys.Num() != Counts.Num()) return;
	Bought.Reset();
	BoughtDay = OnDay;
	for (int32 K = 0; K < Keys.Num(); ++K) Bought.Add(Keys[K], Counts[K]);
	++ShelfCount;
}

void UDIShopSubsystem::Sellable(APawn* By, TArray<ADILoosePart*>& Out)
{
	UWorld* W = GetWorld();
	if (!W) return;
	FTransform Spot;
	const FVector Near = DeliverySpot(Spot) ? Spot.GetLocation() : (By ? By->GetActorLocation() : FVector::ZeroVector);
	const DeadIronShop::Catalogue& C = Catalogue();
	for (TActorIterator<ADILoosePart> It(W); It; ++It)
	{
		ADILoosePart* L = *It;
		if (!Lying(L) || FVector::Dist2D(L->GetComponentsBoundingBox().GetCenter(), Near) > 400.0) continue;
		if (!C.ForPlace(U8(L->Kind().ToString()), U8(L->Part().ToString()))) continue;
		// (An unused delivery goes back for all it cost: "Send back what's unused".)
		const FGoods* G = Goods.FindByPredicate([L](const FGoods& X) { return X.Thing.Get() == L; });
		if (G && L->Finish().SameLook(G->Was)) continue;
		Out.Add(L);
	}
}

int32 UDIShopSubsystem::HostOffer(APawn* By, int32& OutCount, FString& Say)
{
	OutCount = 0;
	if (!IsHost()) return 0;
	TArray<ADILoosePart*> Parts;
	Sellable(By, Parts);
	const DeadIronShop::Catalogue& C = Catalogue();
	int32 Pounds = 0;
	FString List;
	for (const ADILoosePart* L : Parts)
	{
		const DeadIronShop::Item* I = C.ForPlace(U8(L->Kind().ToString()), U8(L->Part().ToString()));
		const int32 Each = DeadIronShop::SellPrice(C, *I, L->Finish().ToSim(), TradeRules());
		Pounds += Each;
		if (OutCount < 6) List += FString::Printf(TEXT("%s%s %s"), OutCount ? TEXT(", ") : TEXT(""), *S(I->Name), *Money(Each));
		++OutCount;
	}
	if (OutCount == 0)
	{
		Say = TEXT("Nothing to sell is lying by the delivery spot. Put the parts you don't want there. A delivery nobody has used goes back for all it cost instead.");
		return 0;
	}
	if (OutCount > 6) List += FString::Printf(TEXT(" and %d more"), OutCount - 6);
	Say = FString::Printf(TEXT("Mr Hughes offers %s for %d part%s by the delivery spot: %s. Press Sell again to take it."), *Money(Pounds), OutCount, OutCount == 1 ? TEXT("") : TEXT("s"), *List);
	return Pounds;
}

int32 UDIShopSubsystem::HostSell(APawn* By, FString& Say)
{
	if (!IsHost()) return 0;
	TArray<ADILoosePart*> Parts;
	Sellable(By, Parts);
	const DeadIronShop::Catalogue& C = Catalogue();
	int32 Pounds = 0;
	for (ADILoosePart* L : Parts)
	{
		const DeadIronShop::Item* I = C.ForPlace(U8(L->Kind().ToString()), U8(L->Part().ToString()));
		Pounds += DeadIronShop::SellPrice(C, *I, L->Finish().ToSim(), TradeRules());
		Goods.RemoveAll([L](const FGoods& G) { return G.Thing.Get() == L; });
		L->Destroy();
	}
	if (Parts.Num() == 0)
	{
		Say = TEXT("Nothing to sell is lying by the delivery spot.");
		return 0;
	}
	if (Pounds > 0)
		if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(this)) Con->HostRefund(TEXT("Parts book: sold to Mr Hughes"), Pounds);
	Say = FString::Printf(TEXT("Sold: %d part%s to Mr Hughes, %s in the purse."), Parts.Num(), Parts.Num() == 1 ? TEXT("") : TEXT("s"), *Money(Pounds));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %d part(s) sold for %d"), Parts.Num(), Pounds);
	return Pounds;
}

double UDIShopSubsystem::TruckSaleLever = 1.0;

const DeadIronShop::SaleTuning& UDIShopSubsystem::SaleRules()
{
	static DeadIronShop::SaleTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		DeadIronSim::Json Prices;
		FString Why;
		if (ReadJson(TEXT("Shop/prices.json"), Prices, Why)) T.Read(Prices);
	}
	return T;
}

int32 UDIShopSubsystem::ListPrice(FName Kind)
{
	static DeadIronContracts::Prices P;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		DeadIronSim::Json J;
		FString Why;
		if (ReadJson(TEXT("Contracts/prices.json"), J, Why)) { P = DeadIronContracts::Prices::Read(J); }
		else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shop: no truck list prices (%s)"), *Why); }
	}
	return P.Of(U8(Kind.ToString().ToLower()));
}

int32 UDIShopSubsystem::HostTruckOffer(ADITruck* T, FString& Say) const
{
	Say.Reset();
	if (!IsValid(T)) return 0;
	const int32 List = ListPrice(T->Kind);
	const UDIWreckSubsystem* Wrecks = UDIWreckSubsystem::Get(T);
	if (List <= 0 || !Wrecks) return 0;
	DeadIronShop::SaleLook Look;
	int32 Off = 0;
	Wrecks->HostSaleLook(T, Look.Parts, Off);
	if (Look.Parts.empty() && Off == 0) return 0;
	Look.Off = Off;
	if (const UDIFixComponent* Fix = T->FindComponentByClass<UDIFixComponent>())
		for (const FString& Id : Fix->HostFaults())
			if (const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(U8(Id))) Look.FaultNeeds.push_back(F->Needs);
	// (The Economy setting's lever on what buyers pay; the conditions are the base ones, as the board's shares.)
	DeadIronShop::SaleTuning Rules = SaleRules();
	Rules.Buyer *= TruckSaleLever;
	const DeadIronShop::SaleValue V = DeadIronShop::Value(List, Look, TradeRules().Conditions, Wrecks->SurveyRules(), Rules);
	Say = S(DeadIronShop::OfferLine(U8(T->KindTitle()), Look, V));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %s worth %d of %d (body score %.2f, share %.2f, running %.2f, %d off, %d faults)"), *T->GetName(), V.Pounds, List, V.Score, V.Body, V.Running, Off, int32(Look.FaultNeeds.size()));
	return V.Pounds;
}

bool UDIShopSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIShopSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIShopSubsystem, STATGROUP_Tickables); }

bool UDIShopSubsystem::IsHost() const
{
	const UWorld* W = GetWorld();
	return W && W->GetNetMode() != NM_Client;
}

void UDIShopSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Catalogue();
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	// The save: what was delivered and is still lying about, a line each.
	UDISaveGames::RegisterSection(TEXT("shop"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDIShopSubsystem* Sub = Get(W))
			{
				const FTCHARToUTF8 T(*Sub->SaveText());
				Bytes.Append(reinterpret_cast<const uint8*>(T.Get()), T.Length());
			}
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDIShopSubsystem* Sub = Get(W))
			{
				const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
				Sub->HostLoad(FString(T.Length(), T.Get()));
			}
		});
}

void UDIShopSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Vehicles are ordered from the parts book's Vehicles chapter (SDIShopBook), so the board's own
	// vehicles page comes off, on every machine. The book has no page on the board or in the order book.
	DIBoardPages::Unpin(TEXT("vehicles"));
	// The CB's "Parts order" page (Radio/DIRadioPages), on every machine.
	FDIRadioPage Radio;
	Radio.Id = TEXT("parts");
	Radio.Title = NSLOCTEXT("DeadIron", "PartsRadioPage", "Parts order");
	Radio.Order = 20;
	Radio.Make = [](UDIRadioHands* Hands) -> TSharedRef<SWidget> { return SNew(SDIShopRadioPage).Hands(Hands); };
	DIRadioPages::Register(Radio);
	Books();
	// (A game that is loaded lays its own shelf over this in HostLoad.)
	if (OnShelf.All().empty()) StartShelf();
	FTransform Spot;
	const bool bSpot = DeliverySpot(Spot);
	ADIShopTest::StartIfAsked(&InWorld);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %d parts book(s) in this level, %s"), BookList.Num(), bSpot ? TEXT("a delivery spot") : TEXT("no delivery spot (goods are laid by whoever orders)"));
}

void UDIShopSubsystem::Tagged(FName Tag, TArray<TWeakObjectPtr<AActor>>& List, double& LookedAt)
{
	UWorld* W = GetWorld();
	if (!W) return;
	List.RemoveAll([](const TWeakObjectPtr<AActor>& A) { return !A.IsValid(); });
	// (A client's level, or the shed's dressing, may still be arriving: look again every 2 s while there are none.)
	if (List.Num() > 0 || (LookedAt >= 0.0 && W->GetTimeSeconds() - LookedAt < 2.0)) return;
	LookedAt = W->GetTimeSeconds();
	for (TActorIterator<AActor> It(W); It; ++It)
		if (It->ActorHasTag(Tag)) List.Add(*It);
}

const TArray<TWeakObjectPtr<AActor>>& UDIShopSubsystem::Books()
{
	Tagged(BookTag, BookList, BooksLookedAt);
	return BookList;
}

bool UDIShopSubsystem::DeliverySpot(FTransform& Out)
{
	Tagged(DeliveryTag, SpotList, SpotLookedAt);
	if (SpotList.Num() == 0 || !SpotList[0].IsValid()) return false;
	Out = FTransform(FRotator(0.0, SpotList[0]->GetActorRotation().Yaw, 0.0), SpotList[0]->GetActorLocation());
	return true;
}

TArray<AActor*> UDIShopSubsystem::Racks()
{
	Tagged(ShelfTag, RackList, RacksLookedAt);
	TArray<AActor*> Out;
	for (int32 Pass = 0; Pass < 2; ++Pass)
		for (const TWeakObjectPtr<AActor>& W : RackList)
		{
			AActor* A = W.Get();
			// (A rack of the shelves upgrade stands hidden, without collision, until it is bought.)
			if (!A || A->IsHidden() || !A->GetActorEnableCollision()) continue;
			if (A->ActorHasTag(FirstShelfTag) == (Pass == 0)) Out.Add(A);
		}
	return Out;
}

int32 UDIShopSubsystem::StockProps()
{
	UWorld* W = GetWorld();
	if (!W) return 0;
	StockList.RemoveAll([](const TWeakObjectPtr<AActor>& A) { return !A.IsValid(); });
	if (StockList.Num() > 0 || (StockLookedAt >= 0.0 && W->GetTimeSeconds() - StockLookedAt < 2.0)) return StockList.Num();
	StockLookedAt = W->GetTimeSeconds();
	for (TActorIterator<AActor> It(W); It; ++It)
		for (const FName& T : It->Tags)
			if (T.ToString().StartsWith(StockTagStart, ESearchCase::IgnoreCase))
			{
				StockList.Add(*It);
				break;
			}
	return StockList.Num();
}

void UDIShopSubsystem::ShowStock()
{
	// (Again only when the shelf has changed here, or the props have just been found.)
	const int32 Props = StockProps();
	if (Props == 0 || (StockFor == ShelfCount && StockSeen == Props)) return;
	StockFor = ShelfCount;
	StockSeen = Props;
	const int32 Start = FCString::Strlen(StockTagStart);
	for (const TWeakObjectPtr<AActor>& W : StockList)
	{
		AActor* A = W.Get();
		if (!A) continue;
		bool bShow = false;
		// (A tag's letters may come back in another case: classes are lower case, compared so.)
		for (const FName& T : A->Tags)
			if (T.ToString().StartsWith(StockTagStart, ESearchCase::IgnoreCase))
			{
				// (Primer is endless, the person 2026-12-16: its tin always stands there.)
				const FString Class = T.ToString().Mid(Start).ToLower();
				bShow = bShow || Class == TEXT("primer") || OnShelf.HaveOf(U8(Class)) > 0.001;
			}
		A->SetActorHiddenInGame(!bShow);
		A->SetActorEnableCollision(bShow);
	}
}

int32 UDIShopSubsystem::StockShown()
{
	ShowStock();
	int32 N = 0;
	for (const TWeakObjectPtr<AActor>& W : StockList)
		if (W.IsValid() && !W->IsHidden()) ++N;
	return N;
}

bool UDIShopSubsystem::ShelfPlace(const FVector& Size, FVector& OutFoot, FQuat& OutTurn)
{
	UWorld* W = GetWorld();
	if (!W) return false;
	if (ShelvedFrame != GFrameCounter)
	{
		ShelvedFrame = GFrameCounter;
		ShelvedNow.Reset();
	}
	StockProps();
	// It takes a square of a board as wide as its longer side (so it may lie either way round).
	const double Side = FMath::Max3(Size.X, Size.Y, 8.0);
	const double Tall = FMath::Max(Size.Z, 4.0);
	for (AActor* Rack : Racks())
	{
		const FBox Box = FDICarryPlace::LocalBox(Rack);
		const FTransform T = Rack->GetActorTransform();
		const FVector Ext = Box.GetExtent(), Mid = Box.GetCenter();
		const bool bAlongX = Ext.X >= Ext.Y;
		const double Wide = 2.0 * (bAlongX ? Ext.X : Ext.Y) * FMath::Abs(bAlongX ? T.GetScale3D().X : T.GetScale3D().Y);
		const double Deep = 2.0 * (bAlongX ? Ext.Y : Ext.X) * FMath::Abs(bAlongX ? T.GetScale3D().Y : T.GetScale3D().X);
		// (8 cm for its uprights, 4 cm between things.)
		const int32 Columns = FMath::FloorToInt32((Wide - 8.0) / (Side + 4.0));
		if (Columns < 1 || Side > Deep) continue;
		const FVector Along = T.GetRotation().RotateVector(bAlongX ? FVector::ForwardVector : FVector::RightVector);
		const FVector Top = T.TransformPosition(FVector(Mid.X, Mid.Y, Box.Max.Z)), Bottom = T.TransformPosition(FVector(Mid.X, Mid.Y, Box.Min.Z));
		// Its boards: every flat top under its middle, by its own triangles (the top of the rack too).
		TArray<double> Boards;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIShopShelf), true);
		double From = Top.Z + 5.0;
		for (int32 N = 0; N < 12 && From > Bottom.Z + 2.0; ++N)
		{
			FHitResult Hit;
			if (!Rack->ActorLineTraceSingle(Hit, FVector(Top.X, Top.Y, From), FVector(Top.X, Top.Y, Bottom.Z - 1.0), ECC_Visibility, Q)) break;
			if (Hit.ImpactNormal.Z > 0.7 && (Boards.Num() == 0 || Boards.Last() - Hit.ImpactPoint.Z > 8.0)) Boards.Add(Hit.ImpactPoint.Z);
			From = Hit.ImpactPoint.Z - 2.0;
		}
		// Within reach, the ones nearest the waist first.
		Boards.RemoveAll([&](double Z) { return Z - Bottom.Z > 175.0; });
		Boards.Sort([&](double A, double B) { return FMath::Abs(A - Bottom.Z - 100.0) < FMath::Abs(B - Bottom.Z - 100.0); });
		const double Step = (Wide - 8.0) / Columns;
		for (const double Z : Boards)
			for (int32 C = 0; C < Columns; ++C)
			{
				const FVector Mid2 = Top + Along * (-0.5 * (Wide - 8.0) + Step * (C + 0.5));
				const FVector Foot(Mid2.X, Mid2.Y, Z);
				bool bTaken = false;
				for (const FVector& P : ShelvedNow) bTaken = bTaken || (FVector::Dist2D(P, Foot) < Side && FMath::Abs(P.Z - Z) < 30.0);
				// (Never where the stock of supplies stands, shown or not yet.)
				for (const TWeakObjectPtr<AActor>& St : StockList)
					if (St.IsValid()) bTaken = bTaken || St->GetComponentsBoundingBox(true).ExpandBy(FVector(Side * 0.5, Side * 0.5, 4.0)).IsInside(Foot + FVector(0.0, 0.0, 2.0));
				if (bTaken) continue;
				// (Its height less 1.5 cm, from 2.7 cm over the board: as the carry rule's room test, FDICarryPlace.)
				const FVector Half(Side * 0.45, Side * 0.45, FMath::Max(2.0, Tall * 0.5 - 1.5));
				if (W->OverlapBlockingTestByChannel(Foot + FVector(0.0, 0.0, Tall * 0.5 + 1.2), T.GetRotation(), ECC_PhysicsBody, FCollisionShape::MakeBox(Half), FCollisionQueryParams(SCENE_QUERY_STAT(DIShopShelfRoom), false)))
					continue;
				OutFoot = Foot;
				OutTurn = T.GetRotation();
				return true;
			}
	}
	return false;
}

bool UDIShopSubsystem::HostShelve(ADIKitItem* Item)
{
	if (!IsHost() || !Item) return false;
	const FVector Scale = Item->GetActorScale3D();
	FBox Box = FDICarryPlace::LocalBox(Item);
	Box = FBox(Box.Min * Scale, Box.Max * Scale);
	Box = FBox(Box.Min.ComponentMin(Box.Max), Box.Min.ComponentMax(Box.Max));
	FVector Foot;
	FQuat Turn;
	if (!ShelfPlace(Box.GetSize(), Foot, Turn)) return false;
	// The middle of its bottom on the board (half a centimetre proud: it settles by its own weight).
	const FVector Mid = Box.GetCenter();
	Item->HostLay(FTransform(Turn, Foot - Turn.RotateVector(FVector(Mid.X, Mid.Y, Box.Min.Z)) + FVector(0.0, 0.0, 0.5), Scale));
	ShelvedNow.Add(Foot);
	return true;
}

bool UDIShopSubsystem::ByDelivery(const AActor* A, const FVector& Near)
{
	if (!A) return false;
	const FVector At = A->GetComponentsBoundingBox().GetCenter();
	if (FVector::Dist2D(At, Near) <= 400.0) return true;
	for (const AActor* Rack : Racks())
	{
		const FBox B = Rack->GetComponentsBoundingBox().ExpandBy(FVector(40.0, 40.0, 60.0));
		if (B.IsInside(At)) return true;
	}
	return false;
}

int32 UDIShopSubsystem::Purse() const
{
	const UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	return C ? C->Purse() : 0;
}

bool UDIShopSubsystem::CanDeliver(const DeadIronShop::Item& I, FString* Why)
{
	// (A vehicle upgrade comes as a loose part too: the first kind it fits's model, Docs/VehicleUpgrades.md.)
	if (I.Aisle == DeadIronShop::EAisle::Parts || I.Aisle == DeadIronShop::EAisle::Upgrades)
	{
		if (!I.Places.empty() && ADITruck::PartMeshOf(TitleOf(I.Kind), S(I.Places.front()))) return true;
		if (Why) *Why = TEXT("Her model for that part isn't in this build yet.");
		return false;
	}
	// (What goes on the shelf of supplies needs nothing to come in; the engine crane stands by itself.)
	if (I.bShelf || !I.Stands.empty()) return true;
	if (!I.KitId.empty() && DIKit::Kind(FName(*S(I.KitId)))) return true;
	if (Why) *Why = TEXT("There's nothing to carry it home in yet.");
	return false;
}

bool UDIShopSubsystem::Lying(const AActor* A)
{
	if (const ADILoosePart* L = Cast<ADILoosePart>(A)) return !L->Holder() && !L->Hook() && !L->StowedOn();
	if (const ADIKitItem* K = Cast<ADIKitItem>(A)) return !K->Holder() && !K->FittedTo();
	return false;
}

const TArray<UDIShopSubsystem::FGoods>& UDIShopSubsystem::Delivered()
{
	// (Fitted to her, a part is hers again and its own actor is gone; a can poured away is still a can.)
	Goods.RemoveAll([](const FGoods& G) { return !G.Thing.IsValid(); });
	return Goods;
}

FTransform UDIShopSubsystem::NextPlace(APawn* By)
{
	FTransform Spot;
	if (!DeliverySpot(Spot))
	{
		// No spot in this level: a pace and a half in front of whoever ordered, at their feet.
		FVector At = By ? By->GetActorLocation() + By->GetActorForwardVector().GetSafeNormal2D() * 150.0 : FVector::ZeroVector;
		if (By) At.Z -= By->GetSimpleCollisionHalfHeight();
		Spot = FTransform(FRotator(0.0, By ? By->GetActorRotation().Yaw : 0.0, 0.0), At);
	}
	// Three by three across the spot, 50 cm apart, a layer higher each time round so nothing is made
	// inside the last thing (they settle by their own weight).
	const int32 N = NextSlot++;
	const int32 Cell = N % 9, Layer = (N / 9) % 4;
	const FVector Off((Cell % 3 - 1) * 50.0, (Cell / 3 - 1) * 50.0, 4.0 + Layer * 45.0);
	return FTransform(Spot.GetRotation(), Spot.GetLocation() + Spot.GetRotation().RotateVector(Off));
}

AActor* UDIShopSubsystem::HostMakeSample(const DeadIronShop::Item& I, const FTransform& At)
{
	if (I.bShelf) return nullptr;
	const FString Place = I.Places.empty() ? FString() : S(I.Places.front());
	return HostMake(I, Place, At, false);
}

AActor* UDIShopSubsystem::HostMake(const DeadIronShop::Item& I, const FString& Place, const FTransform& At, bool bSettle, const FDIPartFinish& Finish, int32 Grade)
{
	UWorld* W = GetWorld();
	if (!W) return nullptr;
	if (I.Aisle == DeadIronShop::EAisle::Parts || I.Aisle == DeadIronShop::EAisle::Upgrades)
	{
		UStaticMesh* Mesh = ADITruck::PartMeshOf(TitleOf(I.Kind), Place);
		if (!Mesh) return nullptr;
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADILoosePart* L = W->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), At, SP);
		if (!L) return nullptr;
		// New from the makers: clean, in her own colours, no rust (a default finish). Second-hand: as the page said.
		L->HostInit(FName(*S(I.Kind)), FName(*Place), Mesh, float(I.Kg), Finish);
		// (Game loop L0) New or reconditioned: renewed on whatever truck it goes on. Used: a part off some truck.
		const bool bNew = Grade < 0 ? (Finish.Rust <= 0.f && Finish.Grime <= 0.f && Finish.Holes <= 0.f && Finish.Dents.Num() == 0) : Grade < 2;
		DeadIronLoop::PartTag Tag = DeadIronLoop::PartTag::New(I.Kind, U8(Place));
		if (!bNew)
		{
			Tag.bNew = false;
			Tag.Fate = DeadIronLoop::EFate::Original;
		}
		L->HostSetTag(Tag);
		if (bSettle) L->HostPutDown(At);
		else L->HostDrop();
		return L;
	}
	if (I.KitId.empty()) return nullptr;
	// (Kit comes full: a jerry can of diesel, charged batteries.)
	return ADIKitItem::SpawnKind(W, FName(*S(I.KitId)), FTransform(At.GetRotation(), At.GetLocation() + FVector(0.0, 0.0, bSettle ? 20.0 : 0.0)), -1.f);
}

void UDIShopSubsystem::HostAddDue(const DeadIronShop::Item& I, const FString& Place, DeadIronShop::EGrade G, int32 Paid, int32 OnDay, double At)
{
	if (!IsHost()) return;
	FDue D;
	D.Sku = S(I.Sku);
	D.Place = Place.IsEmpty() && !I.Places.empty() ? S(I.Places.front()) : Place;
	D.Grade = uint8(G);
	D.Paid = Paid;
	D.Day = OnDay;
	D.At = At;
	Due.Add(D);
}

int32 UDIShopSubsystem::HostDeliverDue(double Now)
{
	if (!IsHost()) return 0;
	const DeadIronShop::Catalogue& C = Catalogue();
	int32 Brought = 0, Back = 0;
	for (int32 K = 0; K < Due.Num(); ++K)
	{
		const FDue D = Due[K];
		if (D.At > Now) continue;
		Due.RemoveAt(K--);
		const DeadIronShop::Item* I = C.Find(U8(D.Sku));
		if (!I) { Back += D.Paid; continue; }
		if (I->bShelf)
		{
			OnShelf.Add(I->Shelf, I->Amount);
			++ShelfCount;
			++Brought;
			continue;
		}
		const DeadIronShop::EGrade Grade = DeadIronShop::EGrade(FMath::Clamp<int32>(D.Grade, 0, 2));
		AActor* A = HostMake(*I, D.Place, NextPlace(nullptr), true, FDIPartFinish::FromSim(NAME_None, DeadIronShop::Condition(*I, Grade, D.Day)), int32(Grade));
		if (!A) { Back += D.Paid; continue; }
		// (A can or a pair of batteries: on the shelves while there is room, the floor slot kept for the next.)
		if (I->Aisle == DeadIronShop::EAisle::Consumables && HostShelve(Cast<ADIKitItem>(A))) --NextSlot;
		FGoods G;
		G.Thing = A;
		G.Sku = D.Sku;
		G.Place = D.Place;
		G.Paid = D.Paid;
		if (const ADIKitItem* Kit = Cast<ADIKitItem>(A)) G.Amount = Kit->Amount();
		if (const ADILoosePart* L = Cast<ADILoosePart>(A)) G.Was = L->Finish();
		Goods.Add(G);
		++Brought;
	}
	if (Back > 0)
		if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(this)) Con->HostRefund(TEXT("Parts by radio: not delivered"), Back);
	if (Brought > 0)
	{
		// Everyone hears the van has been.
		FString Said = FString::Printf(TEXT("The parts van has been: %d thing%s ordered by radio %s in the shed."), Brought, Brought == 1 ? TEXT("") : TEXT("s"), Brought == 1 ? TEXT("is") : TEXT("are"));
		if (const float Waste = HostVanTakesWaste(); Waste > 0.f) Said += FString::Printf(TEXT(" It took %.0f l of waste oil from the drum."), Waste);
		if (UWorld* W = GetWorld())
			for (TActorIterator<ADICharacter> It(W); It; ++It)
				if (UDIShopHands* H = It->FindComponentByClass<UDIShopHands>()) H->HostTell(Said);
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: the van brought %d thing(s) ordered by radio (%d given back)"), Brought, Back);
	}
	return Brought;
}

bool UDIShopSubsystem::HostOrder(const TArray<FDIShopLine>& Lines, APawn* By, FString& Say, bool bByRadio)
{
	if (!IsHost()) return false;
	FTransform RadioSpot;
	if (bByRadio && !DeliverySpot(RadioSpot)) { Say = TEXT("There's no shed here for the van to deliver to."); return false; }
	const DeadIronShop::Catalogue& C = Catalogue();
	// Shed equipment that is a machine of its own (the engine crane, on the Kit aisle): stood by the
	// shed's own order (UDIShedSubsystem::HostOrderIn, which charges its price and finds it a clear spot
	// by the truck bay), one to a shed and only from the book in the shed. The rest of the slip is then
	// delivered as any order (0.17.0: a crane on the same slip as ratchet straps refused the lot).
	for (int32 K = 0; K < Lines.Num(); ++K)
	{
		const DeadIronShop::Item* I = C.Find(U8(Lines[K].Sku));
		if (!I || I->Stands.empty()) continue;
		if (bByRadio) { Say = FString::Printf(TEXT("The %s is too big for the van: order it from the parts book in the shed."), *S(I->Name).ToLower()); return false; }
		if (Lines[K].Count != 1) { Say = FString::Printf(TEXT("One %s to a shed: order just one."), *S(I->Name).ToLower()); return false; }
		UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
		if (!Shed) { Say = TEXT("There's no shed here to stand it in."); return false; }
		if (!Shed->HostOrderIn(FName(*S(I->Stands)), By, Say, FName())) return false;
		++OrderCount;
		TArray<FDIShopLine> Rest = Lines;
		Rest.RemoveAt(K);
		if (Rest.Num() == 0) return true;
		const FString Stood = Say;
		FString RestSay;
		const bool bRest = HostOrder(Rest, By, RestSay, bByRadio);
		Say = Stood + TEXT(". ") + RestSay;
		return bRest;
	}
	std::vector<DeadIronShop::Line> Basket;
	// (Game loop L3) Which lines are big parts ordered in, none being in today.
	TArray<bool> ToOrder;
	int32 Things = 0, OrderedIn = 0;
	for (const FDIShopLine& L : Lines)
	{
		DeadIronShop::Line B;
		B.Sku = U8(L.Sku);
		B.Count = L.Count;
		B.Place = U8(L.Place);
		B.Grade = DeadIronShop::EGrade(FMath::Clamp<int32>(L.Grade, 0, 2));
		Basket.push_back(B);
		ToOrder.Add(L.bToOrder);
		Things += FMath::Max(0, L.Count);
	}
	const DeadIronShop::ERefusal R = C.CanOrder(Basket, Purse());
	if (R != DeadIronShop::ERefusal::None)
	{
		Say = S(DeadIronShop::RefusalText(R));
		if (R == DeadIronShop::ERefusal::CantAfford) Say = FString::Printf(TEXT("That's %s and the purse has %s."), *Money(C.Total(Basket)), *Money(Purse()));
		return false;
	}
	if (Things > 40) { Say = TEXT("That's more than the van brings at once: 40 things an order."); return false; }
	// What there is today: the makers are out of the odd part, and Mr Hughes has only so many second-hand.
	const int32 Today = Day();
	if (Today != BoughtDay)
	{
		Bought.Reset();
		BoughtDay = Today;
		++ShelfCount;
	}
	{
		TMap<FString, int32> Asked;
		for (int32 K = 0; K < int32(Basket.size()); ++K)
		{
			const DeadIronShop::Line& B = Basket[size_t(K)];
			const DeadIronShop::Item& I = *C.Find(B.Sku);
			if (B.Grade != DeadIronShop::EGrade::New && I.Aisle != DeadIronShop::EAisle::Parts) { Say = S(I.Name) + TEXT(" only comes new."); return false; }
			// (Game loop L3) Ordered in: only a big part, new, with none in today.
			if (ToOrder[K])
			{
				if (B.Grade != DeadIronShop::EGrade::New || !CanOrderIn(I)) { Say = FString::Printf(TEXT("The %s is in today: no need to order it in."), *S(I.Name).ToLower()); return false; }
				OrderedIn += B.Count;
				continue;
			}
			const int32 Want = (Asked.FindOrAdd(BoughtKey(I.Sku, B.Grade)) += B.Count);
			const int32 Has = StockNow(I, B.Grade);
			if (Want <= Has) continue;
			// (Game loop L3) A big part the makers haven't got: refused, and the order offered.
			if (B.Grade == DeadIronShop::EGrade::New && CanOrderIn(I))
				Say = FString::Printf(TEXT("The makers have no %s %s in: %s. It can be ordered in for %s and comes on the van in %s. Press \"Order it in\" for that."), *S(I.KindName),
					*S(I.Name).ToLower(), *S(I.Supply), *Money(C.Price(I)), *S(DeadIronLoop::DaysWords(I.OrderDays)));
			else if (B.Grade == DeadIronShop::EGrade::New) Say = FString::Printf(TEXT("The makers are out of the %s today. Tomorrow they'll have it."), *S(I.Name).ToLower());
			else if (Has == 0) Say = FString::Printf(TEXT("Mr Hughes has no %s %s today."), B.Grade == DeadIronShop::EGrade::Recon ? TEXT("reconditioned") : TEXT("used"), *S(I.Name).ToLower());
			else Say = FString::Printf(TEXT("Mr Hughes has only %d %s %s today."), Has, B.Grade == DeadIronShop::EGrade::Recon ? TEXT("reconditioned") : TEXT("used"), *S(I.Name).ToLower());
			return false;
		}
	}
	for (const DeadIronShop::Line& B : Basket)
	{
		FString Why;
		if (!CanDeliver(*C.Find(B.Sku), &Why)) { Say = S(C.Find(B.Sku)->Name) + TEXT(": ") + Why; return false; }
	}
	// (V6) Nothing above the team's open contract tier (a vehicle upgrade's, Docs/VehicleUpgrades.md).
	{
		const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
		for (const DeadIronShop::Line& B : Basket)
		{
			const std::string Why = DeadIronShop::TierWhy(*C.Find(B.Sku), Con ? Con->TierOpen() : 1);
			if (!Why.empty()) { Say = S(C.Find(B.Sku)->Name) + TEXT(": ") + S(Why); return false; }
		}
	}
	const int32 Total = C.Total(Basket);
	const FString What = Things == 1 ? S(C.Find(Basket[0].Sku)->Name) : FString::Printf(TEXT("%d things"), Things);
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	FString Why;
	if (!Con || !Con->HostCharge(FString::Printf(TEXT("Parts book: %s"), *What), Total, &Why))
	{
		Say = Why.IsEmpty() ? TEXT("The team's money isn't here.") : Why;
		return false;
	}
	int32 Made = 0, Back = 0, Shelved = 0, Racked = 0;
	for (int32 K = 0; K < int32(Basket.size()); ++K)
	{
		const DeadIronShop::Line& B = Basket[size_t(K)];
		const DeadIronShop::Item& I = *C.Find(B.Sku);
		const FString Place = S(C.PlaceOf(B));
		const int32 Each = C.Price(I, B.Grade);
		const FDIPartFinish Finish = FDIPartFinish::FromSim(NAME_None, DeadIronShop::Condition(I, B.Grade, Today));
		// (Game loop L3) Ordered in: paid now, on the van after its kind's wait (or the radio's, if longer).
		if (ToOrder[K])
		{
			for (int32 N = 0; N < B.Count; ++N)
			{
				FDue D;
				D.Sku = S(I.Sku);
				D.Place = Place;
				D.Grade = uint8(DeadIronShop::EGrade::New);
				D.Paid = Each;
				D.Day = Today;
				D.At = Con->Now() + FMath::Max(OrderInSeconds(I), bByRadio ? TradeRules().RadioWait : 0.0);
				Due.Add(D);
			}
			Made += B.Count;
			continue;
		}
		// By radio: paid for now, on the van, at the shed after its wait.
		if (bByRadio)
		{
			for (int32 N = 0; N < B.Count; ++N)
			{
				FDue D;
				D.Sku = S(I.Sku);
				D.Place = Place;
				D.Grade = uint8(B.Grade);
				D.Paid = Each;
				D.Day = Today;
				D.At = Con->Now() + TradeRules().RadioWait;
				Due.Add(D);
				if (B.Grade != DeadIronShop::EGrade::New)
				{
					++Bought.FindOrAdd(BoughtKey(I.Sku, B.Grade));
					++ShelfCount;
				}
			}
			Made += B.Count;
			continue;
		}
		// Primer, paint and top coats go straight on the shelf of supplies.
		if (I.bShelf)
		{
			OnShelf.Add(I.Shelf, I.Amount * B.Count);
			++ShelfCount;
			Made += B.Count;
			Shelved += B.Count;
			continue;
		}
		for (int32 N = 0; N < B.Count; ++N)
		{
			AActor* A = HostMake(I, Place, NextPlace(By), true, Finish, int32(B.Grade));
			if (!A) { Back += Each; continue; }
			// A consumable that comes as a thing (a can, a pair of batteries) goes on the shelves while they
			// have room (the person, 2026-11-30); the floor slot is kept for the next thing.
			if (I.Aisle == DeadIronShop::EAisle::Consumables && HostShelve(Cast<ADIKitItem>(A)))
			{
				--NextSlot;
				++Racked;
			}
			if (B.Grade != DeadIronShop::EGrade::New)
			{
				++Bought.FindOrAdd(BoughtKey(I.Sku, B.Grade));
				++ShelfCount;
			}
			FGoods G;
			G.Thing = A;
			G.Sku = S(I.Sku);
			G.Place = Place;
			G.Paid = Each;
			if (const ADIKitItem* KitMade = Cast<ADIKitItem>(A)) G.Amount = KitMade->Amount();
			if (const ADILoosePart* L = Cast<ADILoosePart>(A)) G.Was = L->Finish();
			Goods.Add(G);
			++Made;
		}
	}
	// (Anything that couldn't be made after all is given back at once.)
	if (Back > 0) Con->HostRefund(TEXT("Parts book: not delivered"), Back);
	++OrderCount;
	FTransform Spot;
	Say = FString::Printf(TEXT("Ordered: %s, %s. %s"), *What, *Money(Total - Back),
		OrderedIn == Made ? TEXT("Ordered in: the van brings it to the shed's delivery spot when it comes.")
		: OrderedIn > 0 ? TEXT("What is ordered in comes on the van later; the rest is here now.")
		: bByRadio ? *FString::Printf(TEXT("The van will have it on the shed's delivery spot in about %d minutes."), FMath::RoundToInt(float(TradeRules().RadioWait / 60.0)))
		: Shelved == Made ? TEXT("On the shelf of supplies in the shed now.")
		: Shelved + Racked == Made ? TEXT("On the shelves in the shed now.")
		: Shelved + Racked > 0 ? TEXT("Some is on the shelves, the rest on the delivery spot in the shed.")
		: DeliverySpot(Spot) ? TEXT("On the delivery spot in the shed now.") : TEXT("Laid in front of you."));
	// (Brought now, the van has called: it takes the waste drum's oil away.)
	if (!bByRadio && Made > 0)
		if (const float Waste = HostVanTakesWaste(); Waste > 0.f) Say += FString::Printf(TEXT(" The van took %.0f l of waste oil from the drum."), Waste);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %s ordered %s for %d (%d made, %d given back)"), By ? *By->GetName() : TEXT("someone"), *What, Total, Made, Back);
	return Made > 0;
}

float UDIShopSubsystem::HostVanTakesWaste()
{
	UWorld* W = GetWorld();
	FTransform Spot;
	if (!IsHost() || !W || !DeliverySpot(Spot)) return 0.f;
	float Took = 0.f;
	for (TActorIterator<ADIDrainTub> It(W); It; ++It)
		if (ADIDrainTub* D = *It)
			if (D->IsDrum() && Lying(D) && ByDelivery(D, Spot.GetLocation())) Took += D->HostEmpty();
	if (Took > 0.f)
	{
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: the van took %.1f l of waste oil"), Took);
	}
	return Took;
}

int32 UDIShopSubsystem::HostSendBack(APawn* By, FString& Say)
{
	if (!IsHost()) return 0;
	FTransform Spot;
	const bool bSpot = DeliverySpot(Spot);
	const FVector Near = bSpot ? Spot.GetLocation() : (By ? By->GetActorLocation() : FVector::ZeroVector);
	int32 Pounds = 0, Count = 0;
	for (FGoods& G : Goods)
	{
		AActor* A = G.Thing.Get();
		if (!A || !Lying(A) || !ByDelivery(A, Near)) continue;
		// (A can that's been poured from stays: it's used.)
		if (const ADIKitItem* K = Cast<ADIKitItem>(A))
			if (K->Amount() < G.Amount - 0.01f) continue;
		// (A part that's been blasted, primed or painted stays: it's yours now.)
		if (const ADILoosePart* L = Cast<ADILoosePart>(A))
			if (!L->Finish().SameLook(G.Was)) continue;
		Pounds += G.Paid;
		++Count;
		A->Destroy();
		G.Thing = nullptr;
	}
	Goods.RemoveAll([](const FGoods& G) { return !G.Thing.IsValid(); });
	if (Count == 0)
	{
		Say = TEXT("Nothing unused is lying by the delivery spot or on the shelves to send back.");
		return 0;
	}
	if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(this)) Con->HostRefund(TEXT("Parts book: sent back"), Pounds);
	Say = FString::Printf(TEXT("Sent back: %d thing%s, %s back in the purse."), Count, Count == 1 ? TEXT("") : TEXT("s"), *Money(Pounds));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %d sent back for %d"), Count, Pounds);
	return Pounds;
}

FString UDIShopSubsystem::SaveText()
{
	// sku|place|paid|amount|x|y|z|pitch|yaw|roll|rust|grime|holes|bend for each delivered thing lying
	// loose (the last four: a second-hand part's condition as it lies).
	FString Out;
	for (const FGoods& G : Delivered())
	{
		const AActor* A = G.Thing.Get();
		if (!A || !Lying(A)) continue;
		const FVector P = A->GetActorLocation();
		const FRotator R = A->GetActorRotation();
		float Amount = G.Amount;
		if (const ADIKitItem* K = Cast<ADIKitItem>(A)) Amount = K->Amount();
		FDIPartFinish Fin;
		if (const ADILoosePart* L = Cast<ADILoosePart>(A)) Fin = L->Finish();
		Out += FString::Printf(TEXT("%s|%s|%d|%.2f|%.1f|%.1f|%.1f|%.1f|%.1f|%.1f|%.3f|%.3f|%.3f|%.3f\n"), *G.Sku, *G.Place, G.Paid, Amount, P.X, P.Y, P.Z, R.Pitch, R.Yaw, R.Roll,
			Fin.Rust, Fin.Grime, Fin.Holes, Fin.Bend);
	}
	// due|sku|place|grade|paid|day|at: ordered by radio, on its way.
	for (const FDue& D : Due) Out += FString::Printf(TEXT("due|%s|%s|%d|%d|%d|%.1f\n"), *D.Sku, *D.Place, int32(D.Grade), D.Paid, D.Day, D.At);
	// bought|day|sku|grade|count: what has come off today's second-hand stock.
	for (const TPair<FString, int32>& KV : Bought) Out += FString::Printf(TEXT("bought|%d|%s|%d\n"), BoughtDay, *KV.Key, KV.Value);
	// supply|name|amount for everything on the shelf of supplies (an empty one too: it was used up).
	for (const auto& KV : OnShelf.All()) Out += FString::Printf(TEXT("supply|%s|%.3f\n"), *S(KV.first), KV.second);
	return Out;
}

void UDIShopSubsystem::HostLoad(const FString& Text)
{
	if (!IsHost()) return;
	for (const FGoods& G : Goods)
		if (AActor* A = G.Thing.Get()) A->Destroy();
	Goods.Reset();
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	const DeadIronShop::Catalogue& C = Catalogue();
	// The shelf: as saved, or (a game saved before there was one) as a new game's.
	StartShelf();
	Bought.Reset();
	Due.Reset();
	BoughtDay = Day();
	bool bShelfSaved = false;
	for (const FString& Line : Lines)
	{
		TArray<FString> F;
		Line.ParseIntoArray(F, TEXT("|"), false);
		if (F.Num() == 3 && F[0] == TEXT("supply"))
		{
			if (!bShelfSaved) OnShelf.Clear();
			bShelfSaved = true;
			OnShelf.Set(U8(F[1]), FCString::Atod(*F[2]));
			continue;
		}
		if (F.Num() == 7 && F[0] == TEXT("due"))
		{
			FDue D;
			D.Sku = F[1];
			D.Place = F[2];
			D.Grade = uint8(FCString::Atoi(*F[3]));
			D.Paid = FCString::Atoi(*F[4]);
			D.Day = FCString::Atoi(*F[5]);
			D.At = FCString::Atod(*F[6]);
			Due.Add(D);
			continue;
		}
		if (F.Num() == 5 && F[0] == TEXT("bought"))
		{
			if (FCString::Atoi(*F[1]) == BoughtDay) Bought.Add(F[2] + TEXT("|") + F[3], FCString::Atoi(*F[4]));
			continue;
		}
		const DeadIronShop::Item* I = F.Num() >= 10 ? C.Find(U8(F[0])) : nullptr;
		if (!I) continue;
		const FTransform At(FRotator(FCString::Atod(*F[7]), FCString::Atod(*F[8]), FCString::Atod(*F[9])), FVector(FCString::Atod(*F[4]), FCString::Atod(*F[5]), FCString::Atod(*F[6])));
		FDIPartFinish Fin;
		if (F.Num() >= 14)
		{
			Fin.Rust = FCString::Atof(*F[10]);
			Fin.Grime = FCString::Atof(*F[11]);
			Fin.Holes = FCString::Atof(*F[12]);
			Fin.Bend = FCString::Atof(*F[13]);
		}
		AActor* A = HostMake(*I, F[1], At, false, Fin, -1);
		if (!A) continue;
		FGoods G;
		G.Thing = A;
		G.Sku = F[0];
		G.Place = F[1];
		G.Paid = FCString::Atoi(*F[2]);
		G.Amount = FCString::Atof(*F[3]);
		if (ADIKitItem* K = Cast<ADIKitItem>(A))
			if (G.Amount >= 0.f) K->HostSetAmount(G.Amount);
		if (const ADILoosePart* L = Cast<ADILoosePart>(A)) G.Was = L->Finish();
		Goods.Add(G);
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %d delivered thing(s) from the saved game"), Goods.Num());
}

void UDIShopSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W) return;
	// Every machine: the stock on the supplies shelves follows the shelf of supplies.
	ShowStock();
	// Every machine: the book leaves out the kinds the team hasn't discovered (Docs/Discovery.md).
	KnownClock += DeltaTime;
	if (KnownClock >= 0.5)
	{
		KnownClock = 0.0;
		KeepBookToKnown();
	}
	if (!IsHost()) return;
	// Every player on foot gets their hands at the book.
	HandsClock += DeltaTime;
	if (HandsClock < 1.0) return;
	HandsClock = 0.0;
	// The van's round: what was ordered by radio and is due.
	if (Due.Num() > 0)
		if (const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this)) HostDeliverDue(Con->Now());
	// Every player's controller gets its radio orders (with them in a seat as on foot).
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
		if (APlayerController* PC = It->Get())
			if (!PC->FindComponentByClass<UDIShopRadio>())
			{
				UDIShopRadio* R = NewObject<UDIShopRadio>(PC, TEXT("ShopRadio"));
				PC->AddInstanceComponent(R);
				R->RegisterComponent();
			}
	// A new day: yesterday's purchases no longer count against the stock.
	if (Day() != BoughtDay)
	{
		Bought.Reset();
		BoughtDay = Day();
		++ShelfCount;
	}
	for (TActorIterator<ADICharacter> It(W); It; ++It)
	{
		UDIShopHands* H = It->FindComponentByClass<UDIShopHands>();
		if (!H)
		{
			H = NewObject<UDIShopHands>(*It, TEXT("ShopHands"));
			It->AddInstanceComponent(H);
			H->RegisterComponent();
			continue;   // (its copy of the shelf goes next time round, once it is on the guest's machine)
		}
		// Each player's machine is sent the shelf of supplies when it has changed since it last was.
		if (H->ShelfSent != ShelfCount)
		{
			H->ShelfSent = ShelfCount;
			TArray<FString> Keys;
			TArray<float> Amounts;
			for (const auto& KV : OnShelf.All())
			{
				Keys.Add(S(KV.first));
				Amounts.Add(float(KV.second));
			}
			H->ClientShelf(Keys, Amounts);
			TArray<FString> BoughtKeys;
			TArray<int32> BoughtCounts;
			for (const TPair<FString, int32>& KV : Bought)
			{
				BoughtKeys.Add(KV.Key);
				BoughtCounts.Add(KV.Value);
			}
			H->ClientBought(BoughtDay, BoughtKeys, BoughtCounts);
		}
	}
}
