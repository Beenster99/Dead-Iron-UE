#include "Shop/DIShopTest.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitItem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shop/DIShopHands.h"
#include "Shop/DIShopPreview.h"
#include "Shop/DIShopSubsystem.h"
#include "Shop/SDIShopBook.h"
#include "Workshop/DILoosePart.h"

namespace
{
FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }

FDIShopLine Line(const TCHAR* Sku, int32 Count, const TCHAR* Place = TEXT(""))
{
	FDIShopLine L;
	L.Sku = Sku;
	L.Count = Count;
	L.Place = Place;
	return L;
}

// A loose Ranger door lying in this machine's world.
ADILoosePart* DoorHere(UWorld* W)
{
	for (TActorIterator<ADILoosePart> It(W); It; ++It)
		if (It->Kind() == FName(TEXT("ranger")) && It->Part() == FName(TEXT("doorL"))) return *It;
	return nullptr;
}
} // namespace

ADIShopTest::ADIShopTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIShopTest::StartIfAsked(UWorld* World)
{
	FString R;
	const TCHAR* Cmd = FCommandLine::Get();
	if (!FParse::Value(Cmd, TEXT("DIShopTest="), R))
	{
		if (!FParse::Param(Cmd, TEXT("DIShopTest"))) return;
		R = TEXT("solo");
	}
	if (!World || TActorIterator<ADIShopTest>(World)) return;
	const bool bClient = World->GetNetMode() == NM_Client;
	if ((R == TEXT("guest")) != bClient) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADIShopTest* T = World->SpawnActor<ADIShopTest>(ADIShopTest::StaticClass(), FTransform::Identity, P)) T->Role = R;
}

void ADIShopTest::Pass(const FString& What) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS shop:%s"), *What); }

void ADIShopTest::Fail(const FString& What, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED shop:%s: %s"), *What, *Why);
	Quit();
}

void ADIShopTest::Quit()
{
	Step = 1000;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIShopTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Step >= 1000) return;
	if (Age > 600.0) { Fail(TEXT("time"), FString::Printf(TEXT("stuck at step %d after 10 minutes"), Step)); return; }
	if (Role == TEXT("guest")) TickGuest();
	else TickHost();
}

void ADIShopTest::TickHost()
{
	UWorld* W = GetWorld();
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	UDIContractSubsystem* Money = UDIContractSubsystem::Get(this);
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	APlayerController* PC = W->GetFirstPlayerController();
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	const double In = Age - StepAt;
	if (!Shop) { Fail(TEXT("subsystem"), TEXT("no shop subsystem")); return; }
	switch (Step)
	{
	case 0:
		// Settled; a guest has joined if hosting.
		if (In < 10.0) return;
		if (Role == TEXT("host"))
		{
			int32 Players = 0;
			for (TActorIterator<ADICharacter> It(W); It; ++It) Players += It->GetController() ? 1 : 0;
			if (Players < 2) { if (In > 120.0) Fail(TEXT("joined"), TEXT("no guest after 2 minutes")); return; }
			Pass(TEXT("joined"));
		}
		Next();
		return;
	case 1:
	{
		if (C.All().empty() || C.Kinds().size() < 10) { Fail(TEXT("catalogue"), FString::Printf(TEXT("%d things for %d kinds"), int32(C.All().size()), int32(C.Kinds().size()))); return; }
		FTransform Spot;
		if (Shop->Books().Num() == 0) { Fail(TEXT("book"), TEXT("no parts book in this level (run Tools/shed/ue_shed.py)")); return; }
		if (!Shop->DeliverySpot(Spot)) { Fail(TEXT("book"), TEXT("no delivery spot in this level (run Tools/shed/ue_shed.py)")); return; }
		if (!Me || !UDIShopHands::Of(Me)) { if (In > 10.0) Fail(TEXT("hands"), TEXT("the player has no hands at the book")); return; }
		// Every part's own mesh, for its picture and for laying it in the shed.
		int32 Parts = 0, WithMesh = 0;
		FString Without;
		for (const DeadIronShop::Item& I : C.All())
		{
			if (I.Aisle != DeadIronShop::EAisle::Parts) continue;
			++Parts;
			if (ADIShopPreview::HasModel(I)) ++WithMesh;
			else if (Without.Len() < 300) Without += S(I.Sku) + TEXT(" ");
		}
		if (WithMesh < Parts) UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shop: %d of %d parts have no mesh in this build: %s"), Parts - WithMesh, Parts, *Without);
		if (!C.Find("ranger/doorL") || !ADIShopPreview::HasModel(*C.Find("ranger/doorL"))) { Fail(TEXT("meshes"), TEXT("the Ranger's door has no mesh (vehicles imported?)")); return; }
		Pass(FString::Printf(TEXT("catalogue %d things, %d of %d parts with their mesh, %d book(s)"), int32(C.All().size()), WithMesh, Parts, Shop->Books().Num()));
		Next();
		return;
	}
	case 2:
	{
		// The page, built as the book builds it and worked through what its buttons do.
		TSharedRef<SDIShopBook> Page = SNew(SDIShopBook).Hands(nullptr).Context(this);
		DeadIronShop::Filter F;
		F.Aisle = DeadIronShop::EAisle::Parts;
		F.Kind = "ranger";
		const int32 Ranger = int32(C.List(F).size());
		if (Page->Rows() != Ranger || Ranger < 20) { Fail(TEXT("page"), FString::Printf(TEXT("%d rows for the Ranger, the catalogue lists %d"), Page->Rows(), Ranger)); return; }
		Page->SetGroup(TEXT("doors"));
		const int32 Doors = Page->Rows();
		Page->SetSide(0);
		if (Doors < 2 || Page->Rows() >= Doors || Page->Rows() < 1) { Fail(TEXT("page"), FString::Printf(TEXT("%d doors, %d on her left"), Doors, Page->Rows())); return; }
		Page->SetSide(-1);
		Page->SetGroup(FString());
		// (Looking something up goes through the whole book, every vehicle's.)
		Page->SetSearch(TEXT("ranger door"));
		if (Page->Rows() < 2 || Page->Rows() >= Ranger) { Fail(TEXT("page"), FString::Printf(TEXT("looking up 'ranger door' gave %d rows"), Page->Rows())); return; }
		Page->SetSearch(FString());
		if (!Page->Pick(TEXT("ranger/doorL")) || Page->DetailLines() < 5) { Fail(TEXT("page"), FString::Printf(TEXT("the door says %d things of itself"), Page->DetailLines())); return; }
		if (!Page->AddPicked() || !Page->AddPicked() || Page->Basket().Num() != 1 || Page->Basket()[0].Count != 2 || Page->BasketTotal() != 2 * C.Price(*C.Find("ranger/doorL")))
		{
			Fail(TEXT("page"), TEXT("two doors on the order slip don't add up"));
			return;
		}
		Page->RemoveLine(0);
		Page->RemoveLine(0);
		if (Page->Basket().Num() != 0) { Fail(TEXT("page"), TEXT("the slip didn't empty")); return; }
		if (!Page->Pick(TEXT("thane/trackPlate")) || Page->AddPicked()) { Fail(TEXT("page"), TEXT("a track plate, not sold yet, went on the slip")); return; }
		Page->SetAisle(DeadIronShop::EAisle::Kit);
		const int32 Kit = Page->Rows();
		Page->SetAisle(DeadIronShop::EAisle::Consumables);
		const int32 Use = Page->Rows();
		if (Kit < 5 || Use < 20) { Fail(TEXT("page"), FString::Printf(TEXT("%d kit rows, %d consumables"), Kit, Use)); return; }
		Pass(FString::Printf(TEXT("page %d Ranger parts, %d doors, %d kit, %d consumables"), Ranger, Doors, Kit, Use));
		// The picture: a door on the turntable.
		View = ADIShopPreview::For(PC);
		if (!View) { Fail(TEXT("picture"), TEXT("no preview for the player")); return; }
		View->Show(C.Find("ranger/doorL"));
		View->Picture();
		TurnAt = View->Turn();
		Next();
		return;
	}
	case 3:
	{
		// Filmed for a few seconds (the page asks for the picture every frame it draws).
		if (!View || !View->Picture() || View->MeshCount() != 1) { Fail(TEXT("picture"), TEXT("the door isn't on the turntable")); return; }
		if (In < 6.0 || (!View->MeterSettled() && In < 20.0)) return;
		const double Read = View->BackdropRead();
		if (Read >= 0.0 && (Read < 0.25 || Read > 0.75)) { Fail(TEXT("picture"), FString::Printf(TEXT("the studio's backdrop reads %.2f: it should sit near 0.5 (white-out or black)"), Read)); return; }
		if (FMath::IsNearlyEqual(View->Turn(), TurnAt, 1.0)) { Fail(TEXT("picture"), TEXT("the turntable isn't turning")); return; }
		Pass(FString::Printf(TEXT("picture backdrop %.2f, turning"), Read));
		View->Show(C.Find("ranger/doorL"), FString(), true);
		Next();
		return;
	}
	case 4:
	{
		if (!View || !View->Picture()) return;
		if (In < 2.0) return;
		if (View->MeshCount() < 20) { Fail(TEXT("on her"), FString::Printf(TEXT("only %d of the Ranger's parts shown"), View->MeshCount())); return; }
		Pass(FString::Printf(TEXT("on her %d parts"), View->MeshCount()));
		View->Show(nullptr);
		// Paid, then the order: a door, a wheel for her third corner, a plank and two cans of diesel.
		if (!Money) { Fail(TEXT("purse"), TEXT("no contract subsystem (the purse)")); return; }
		TArray<FDIShopLine> Order = {Line(TEXT("ranger/doorL"), 1), Line(TEXT("ranger/wheel"), 1, TEXT("wheel2")), Line(TEXT("kit/plank"), 1), Line(TEXT("use/diesel"), 2)};
		Cost = C.Price(*C.Find("ranger/doorL")) + C.Price(*C.Find("ranger/wheel")) + C.Price(*C.Find("kit/plank")) + 2 * C.Price(*C.Find("use/diesel"));
		Money->HostAward(TEXT("shop-test"), TEXT("Shop check"), Cost + 200);
		PurseBefore = Money->Purse();
		FString Say;
		// Refused, with nothing charged: what isn't sold yet, and what the purse can't pay.
		if (Shop->HostOrder({Line(TEXT("thane/trackPlate"), 1)}, Me, Say) || Money->Purse() != PurseBefore) { Fail(TEXT("refused"), TEXT("a track plate, not sold yet, was ordered")); return; }
		if (Shop->HostOrder({Line(TEXT("ranger/engine"), 30)}, Me, Say) || Money->Purse() != PurseBefore) { Fail(TEXT("refused"), TEXT("thirty engines were ordered on this purse")); return; }
		if (Shop->HostOrder({Line(TEXT("ranger/wheel"), 1, TEXT("doorL"))}, Me, Say) || Money->Purse() != PurseBefore) { Fail(TEXT("refused"), TEXT("a wheel was ordered for a door's place")); return; }
		Pass(TEXT("refused unsold, unaffordable, wrong place"));
		if (!Shop->HostOrder(Order, Me, Say)) { Fail(TEXT("order"), Say); return; }
		if (PurseBefore - Money->Purse() != Cost) { Fail(TEXT("order"), FString::Printf(TEXT("the purse went down by %d, not %d"), PurseBefore - Money->Purse(), Cost)); return; }
		if (Shop->Delivered().Num() != 5) { Fail(TEXT("order"), FString::Printf(TEXT("%d things delivered, not 5"), Shop->Delivered().Num())); return; }
		Pass(FString::Printf(TEXT("ordered 5 for %d: %s"), Cost, *Say));
		Next();
		return;
	}
	case 5:
	{
		// Settled by the delivery spot: the door and the wheel as loose parts of hers, the diesel full.
		if (In < 4.0) return;
		FTransform Spot;
		Shop->DeliverySpot(Spot);
		int32 Doors = 0, Wheels = 0, Cans = 0, Planks = 0;
		for (const UDIShopSubsystem::FGoods& G : Shop->Delivered())
		{
			const AActor* A = G.Thing.Get();
			if (!A) continue;
			const FVector P = A->GetComponentsBoundingBox().GetCenter();
			if (FVector::Dist2D(P, Spot.GetLocation()) > 400.0 || P.Z < Spot.GetLocation().Z - 60.0)
			{
				Fail(TEXT("delivered"), FString::Printf(TEXT("%s is at %s, not by the delivery spot at %s"), *G.Sku, *P.ToCompactString(), *Spot.GetLocation().ToCompactString()));
				return;
			}
			if (const ADILoosePart* L = Cast<ADILoosePart>(A))
			{
				Doors += (L->Kind() == FName(TEXT("ranger")) && L->Part() == FName(TEXT("doorL"))) ? 1 : 0;
				Wheels += (L->Kind() == FName(TEXT("ranger")) && L->Part() == FName(TEXT("wheel2"))) ? 1 : 0;
			}
			if (const ADIKitItem* K = Cast<ADIKitItem>(A))
			{
				Cans += (K->Kind() == FName(TEXT("jerry")) && K->Amount() > 19.f) ? 1 : 0;
				Planks += K->Kind() == FName(TEXT("plank")) ? 1 : 0;
			}
		}
		if (Doors != 1 || Wheels != 1 || Cans != 2 || Planks != 1) { Fail(TEXT("delivered"), FString::Printf(TEXT("%d door, %d wheel for corner 3, %d full cans, %d plank"), Doors, Wheels, Cans, Planks)); return; }
		Pass(TEXT("delivered by the spot"));
		// Sent back unused: all of it, and all its money.
		FString Say;
		const int32 Back = Shop->HostSendBack(Me, Say);
		if (Back != Cost || Money->Purse() != PurseBefore || Shop->Delivered().Num() != 0)
		{
			Fail(TEXT("sent back"), FString::Printf(TEXT("%d came back of %d, the purse is %d (was %d), %d things still listed"), Back, Cost, Money->Purse(), PurseBefore, Shop->Delivered().Num()));
			return;
		}
		Pass(TEXT("sent back: ") + Say);
		// A door again, kept by the save.
		if (!Shop->HostOrder({Line(TEXT("ranger/doorL"), 1)}, Me, Say)) { Fail(TEXT("save"), Say); return; }
		Next();
		return;
	}
	case 6:
	{
		if (In < 3.0) return;
		const FString Text = Shop->SaveText();
		Shop->HostLoad(Text);
		if (Shop->Delivered().Num() != 1 || !Text.StartsWith(TEXT("ranger/doorL|doorL|")) || !DoorHere(GetWorld()))
		{
			Fail(TEXT("save"), FString::Printf(TEXT("the save's text '%s' loaded back %d things"), *Text.Left(80), Shop->Delivered().Num()));
			return;
		}
		Pass(TEXT("save 1"));
		OrdersBefore = Shop->Orders();
		if (Role == TEXT("host"))
		{
			// Everyone to the book, for the guest to order from its own machine.
			const AActor* Book = Shop->Books()[0].Get();
			int32 K = 0;
			for (TActorIterator<ADICharacter> It(GetWorld()); It; ++It)
				if (It->GetController() && Book)
					It->SetActorLocation(FVector(Book->GetActorLocation().X - 180.0, Book->GetActorLocation().Y - 60.0 + 120.0 * (K++), It->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
		}
		Next();
		return;
	}
	case 7:
		if (Role == TEXT("host"))
		{
			if (Shop->Orders() == OrdersBefore) { if (In > 120.0) Fail(TEXT("guest-order"), TEXT("the guest's order never came")); return; }
			Pass(TEXT("guest-order-taken"));
		}
		Next();
		return;
	case 8:
		// Give the guest time to see it, then done.
		if (Role == TEXT("host") && In < 15.0) return;
		Pass(TEXT("host-done"));
		Quit();
		return;
	default:
		return;
	}
}

void ADIShopTest::TickGuest()
{
	UWorld* W = GetWorld();
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	APlayerController* PC = W->GetFirstPlayerController();
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDIShopHands* Hands = UDIShopHands::Of(Me);
	if (Age > 420.0) { Fail(TEXT("guest"), FString::Printf(TEXT("stuck at step %d: %s"), Step, Hands ? *Hands->LastSaid : TEXT("no hands at the book"))); return; }
	if (!Shop || !Me || !Hands) return;
	const double In = Age - StepAt;
	switch (Step)
	{
	case 0:
		// The host's door, lying in this machine's shed, and the book here too.
		if (!DoorHere(W) || Shop->Books().Num() == 0) return;
		Pass(TEXT("guest-sees the door"));
		Next();
		return;
	case 1:
	{
		// At the book (the host brings everyone), with money in the purse: a plank, from this machine.
		const AActor* Book = Shop->Books()[0].Get();
		if (!Book || FVector::Dist(Book->GetActorLocation(), Me->GetActorLocation()) > 450.0 || Shop->Purse() <= 0 || In < 3.0) return;
		PurseBefore = Shop->Purse();
		Hands->Order({Line(TEXT("kit/plank"), 1)});
		Next();
		return;
	}
	case 2:
		if (Hands->Taken < 1)
		{
			// (Asked a moment before the host had this player at the book: ask again.)
			if (In > 10.0) { --Step; StepAt = Age; }
			return;
		}
		if (!Hands->LastSaid.StartsWith(TEXT("Ordered"))) { Fail(TEXT("guest-ordered"), Hands->LastSaid); return; }
		Pass(TEXT("guest-ordered: ") + Hands->LastSaid);
		Next();
		return;
	case 3:
		// The purse, down on this machine too.
		if (Shop->Purse() >= PurseBefore) { if (In > 20.0) Fail(TEXT("guest-purse"), TEXT("the purse didn't go down here")); return; }
		Pass(TEXT("guest-done"));
		Quit();
		return;
	default:
		return;
	}
}
