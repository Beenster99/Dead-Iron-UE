#include "Shop/DIShopSubsystem.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Game/DISaveGames.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitItem.h"
#include "Kit/DIKitTable.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DINoticeboardHands.h"
#include "Shop/DIShopHands.h"
#include "Shop/DIShopTest.h"
#include "Sim/Contracts/Contracts.h"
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

// The noticeboard's Parts tab: a word on the book, and a button that opens it.
class SDIShopBoardPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIShopBoardPage) : _Hands(nullptr) {}
	SLATE_ARGUMENT(UDINoticeboardHands*, Hands)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Hands = InArgs._Hands;
		ChildSlot
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("Parts for every vehicle, kit and supplies are ordered from the parts book, on its shelf under the telephone beside this board. Each part has its picture, what it weighs, what holds it on and what it costs. What you order is laid on the delivery spot in the shed straight away, and the purse pays.")))
				.Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(DIBoardPages::Paper)
				.ContentPadding(FMargin(16.f, 8.f))
				.OnClicked(this, &SDIShopBoardPage::Open)
				[SNew(STextBlock).Text(FText::FromString(TEXT("Open the parts book"))).Font(DIBoardPages::Font(15, true)).ColorAndOpacity(DIBoardPages::Ink)]
			]
		];
	}

private:
	TWeakObjectPtr<UDINoticeboardHands> Hands;
	FReply Open()
	{
		if (const UDINoticeboardHands* H = Hands.Get())
			if (UDIShopHands* SH = UDIShopHands::Of(H->GetOwner())) SH->OpenBook();
		return FReply::Handled();
	}
};
} // namespace

UDIShopSubsystem* UDIShopSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIShopSubsystem>() : nullptr;
}

const DeadIronShop::Catalogue& UDIShopSubsystem::Catalogue()
{
	static DeadIronShop::Catalogue C;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		DeadIronSim::Json Shop, Prices, Index, Kit;
		FString Why;
		std::string Err;
		if (!ReadJson(TEXT("Shop/shop.json"), Shop, Why) || !ReadJson(TEXT("Shop/prices.json"), Prices, Why) ||
			!ReadJson(TEXT("Vehicles/index.json"), Index, Why) || !ReadJson(TEXT("Kit/items.json"), Kit, Why))
			UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] shop: %s"), *Why);
		else if (!C.Build(Shop, Prices, Index,
					 [](const std::string& Kind, DeadIronSim::Json& Out) {
						 FString W;
						 return ReadJson(TEXT("Vehicles/") + S(Kind) + TEXT("/vehicle.json"), Out, W);
					 },
					 Kit, &Err))
			UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] shop: the catalogue doesn't hold together: %s"), *S(Err));
		else
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %d things in the catalogue, for %d kinds of vehicle"), int32(C.All().size()), int32(C.Kinds().size()));
	}
	return C;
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
	// The noticeboard's Parts tab (vehicles 10, contracts 20, upgrades 30, parts 40), on every machine.
	FDIBoardPage Page;
	Page.Id = TEXT("parts");
	Page.Title = NSLOCTEXT("DeadIron", "PartsPage", "Parts");
	Page.Order = 40;
	Page.Make = [](UDINoticeboardHands* Hands) -> TSharedRef<SWidget> { return SNew(SDIShopBoardPage).Hands(Hands); };
	DIBoardPages::Register(Page);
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

int32 UDIShopSubsystem::Purse() const
{
	const UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	return C ? C->Purse() : 0;
}

bool UDIShopSubsystem::CanDeliver(const DeadIronShop::Item& I, FString* Why)
{
	if (I.Aisle == DeadIronShop::EAisle::Parts)
	{
		if (!I.Places.empty() && ADITruck::PartMeshOf(TitleOf(I.Kind), S(I.Places.front()))) return true;
		if (Why) *Why = TEXT("Her model for that part isn't in this build yet.");
		return false;
	}
	// (What goes on the shelf of supplies needs nothing to come in.)
	if (I.bShelf) return true;
	if (!I.KitId.empty() && DIKit::Kind(FName(*S(I.KitId)))) return true;
	if (Why) *Why = TEXT("There's nothing to carry it home in yet.");
	return false;
}

bool UDIShopSubsystem::Lying(const AActor* A)
{
	if (const ADILoosePart* L = Cast<ADILoosePart>(A)) return !L->Holder() && !L->Hook() && !L->StowedOn() && !L->IsHung();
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

AActor* UDIShopSubsystem::HostMake(const DeadIronShop::Item& I, const FString& Place, const FTransform& At, bool bSettle)
{
	UWorld* W = GetWorld();
	if (!W) return nullptr;
	if (I.Aisle == DeadIronShop::EAisle::Parts)
	{
		UStaticMesh* Mesh = ADITruck::PartMeshOf(TitleOf(I.Kind), Place);
		if (!Mesh) return nullptr;
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADILoosePart* L = W->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), At, SP);
		if (!L) return nullptr;
		// New from the makers: clean, in her own colours, no rust (a default finish).
		L->HostInit(FName(*S(I.Kind)), FName(*Place), Mesh, float(I.Kg), FDIPartFinish());
		if (bSettle) L->HostPutDown(At);
		else L->HostDrop();
		return L;
	}
	if (I.KitId.empty()) return nullptr;
	// (Kit comes full: a jerry can of diesel, charged batteries.)
	return ADIKitItem::SpawnKind(W, FName(*S(I.KitId)), FTransform(At.GetRotation(), At.GetLocation() + FVector(0.0, 0.0, bSettle ? 20.0 : 0.0)), -1.f);
}

bool UDIShopSubsystem::HostOrder(const TArray<FDIShopLine>& Lines, APawn* By, FString& Say)
{
	if (!IsHost()) return false;
	const DeadIronShop::Catalogue& C = Catalogue();
	std::vector<DeadIronShop::Line> Basket;
	int32 Things = 0;
	for (const FDIShopLine& L : Lines)
	{
		DeadIronShop::Line B;
		B.Sku = U8(L.Sku);
		B.Count = L.Count;
		B.Place = U8(L.Place);
		Basket.push_back(B);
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
	for (const DeadIronShop::Line& B : Basket)
	{
		FString Why;
		if (!CanDeliver(*C.Find(B.Sku), &Why)) { Say = S(C.Find(B.Sku)->Name) + TEXT(": ") + Why; return false; }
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
	int32 Made = 0, Back = 0, Shelved = 0;
	for (const DeadIronShop::Line& B : Basket)
	{
		const DeadIronShop::Item& I = *C.Find(B.Sku);
		const FString Place = S(C.PlaceOf(B));
		const int32 Each = C.Price(I);
		// Grit, primer, paint and top coats go straight on the shelf of supplies.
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
			AActor* A = HostMake(I, Place, NextPlace(By), true);
			if (!A) { Back += Each; continue; }
			FGoods G;
			G.Thing = A;
			G.Sku = S(I.Sku);
			G.Place = Place;
			G.Paid = Each;
			if (const ADIKitItem* K = Cast<ADIKitItem>(A)) G.Amount = K->Amount();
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
		Shelved == Made ? TEXT("On the shelf of supplies in the shed now.")
		: Shelved > 0 ? TEXT("The supplies are on the shelf, the rest on the delivery spot in the shed.")
		: DeliverySpot(Spot) ? TEXT("On the delivery spot in the shed now.") : TEXT("Laid in front of you."));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %s ordered %s for %d (%d made, %d given back)"), By ? *By->GetName() : TEXT("someone"), *What, Total, Made, Back);
	return Made > 0;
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
		if (!A || !Lying(A) || FVector::Dist2D(A->GetComponentsBoundingBox().GetCenter(), Near) > 400.0) continue;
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
		Say = TEXT("Nothing unused is lying by the delivery spot to send back.");
		return 0;
	}
	if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(this)) Con->HostRefund(TEXT("Parts book: sent back"), Pounds);
	Say = FString::Printf(TEXT("Sent back: %d thing%s, %s back in the purse."), Count, Count == 1 ? TEXT("") : TEXT("s"), *Money(Pounds));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: %d sent back for %d"), Count, Pounds);
	return Pounds;
}

FString UDIShopSubsystem::SaveText()
{
	// sku|place|paid|amount|x|y|z|pitch|yaw|roll for each delivered thing lying loose.
	FString Out;
	for (const FGoods& G : Delivered())
	{
		const AActor* A = G.Thing.Get();
		if (!A || !Lying(A)) continue;
		const FVector P = A->GetActorLocation();
		const FRotator R = A->GetActorRotation();
		float Amount = G.Amount;
		if (const ADIKitItem* K = Cast<ADIKitItem>(A)) Amount = K->Amount();
		Out += FString::Printf(TEXT("%s|%s|%d|%.2f|%.1f|%.1f|%.1f|%.1f|%.1f|%.1f\n"), *G.Sku, *G.Place, G.Paid, Amount, P.X, P.Y, P.Z, R.Pitch, R.Yaw, R.Roll);
	}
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
		const DeadIronShop::Item* I = F.Num() >= 10 ? C.Find(U8(F[0])) : nullptr;
		if (!I) continue;
		const FTransform At(FRotator(FCString::Atod(*F[7]), FCString::Atod(*F[8]), FCString::Atod(*F[9])), FVector(FCString::Atod(*F[4]), FCString::Atod(*F[5]), FCString::Atod(*F[6])));
		AActor* A = HostMake(*I, F[1], At, false);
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
	if (!W || !IsHost()) return;
	// Every player on foot gets their hands at the book.
	HandsClock += DeltaTime;
	if (HandsClock < 1.0) return;
	HandsClock = 0.0;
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
		}
	}
}
