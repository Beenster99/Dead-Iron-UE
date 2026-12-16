#include "Shop/DIShopTest.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Gear/DICarryHands.h"
#include "Gear/DICarryPlace.h"
#include "Kit/DIKitComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitItem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/DIShopHands.h"
#include "Shop/DIShopPreview.h"
#include "Shop/DIShopSubsystem.h"
#include "Shop/SDIShopBook.h"
#include "Components/StaticMeshComponent.h"
#include "Sim/Shop/Supplies.h"
#include "Sim/Shop/Trade.h"
#include "Fix/DIFixComponent.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DIEngineCrane.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"

namespace
{
FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }

// The rack a thing rests on: its middle within a rack's box and off the floor (null: on none).
AActor* RackUnder(UDIShopSubsystem* Shop, const AActor* Thing)
{
	if (!Shop || !Thing) return nullptr;
	const FVector At = Thing->GetComponentsBoundingBox().GetCenter();
	for (AActor* Rack : Shop->Racks())
	{
		const FBox Box = Rack->GetComponentsBoundingBox();
		if (Box.ExpandBy(12.0).IsInside(At) && At.Z > Box.Min.Z + 8.0) return Rack;
	}
	return nullptr;
}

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
	if (ADIShopTest* T = World->SpawnActor<ADIShopTest>(ADIShopTest::StaticClass(), FTransform::Identity, P))
	{
		T->Role = R;
		// (Tools/shop_test.ps1 waits for this line before the guest knocks.)
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: shop %s on %s"), *R, *World->GetMapName());
	}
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
		if (WithMesh < Parts) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shop: %d of %d parts have no mesh in this build: %s"), Parts - WithMesh, Parts, *Without); }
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
		// It opens at its contents: a line for every chapter and section. The Ranger's line opens her chapter
		// on page 2, a page of it at a time; her drivetrain is a section of it.
		// (One more line before the chapters: the vehicles' order sheet.)
		// (And since 15 Dec 2026 a line for each page of the old order book: the shed upgrades, the reports.)
		int32 ContentsWant = 1;
		for (const FDIBoardPage& P : DIBoardPages::All()) ContentsWant += P.Id == DIBoardPages::ContractsPage ? 0 : 1;
		for (const DeadIronShop::Chapter& Ch : C.Contents(SDIShopBook::LinesPerPage)) ContentsWant += 1 + int32(Ch.Sections.size());
		if (!Page->AtContents() || Page->ContentsLines() != ContentsWant || ContentsWant < 30) { Fail(TEXT("contents"), FString::Printf(TEXT("the book opens %s with %d lines (%d chapters and sections)"), Page->AtContents() ? TEXT("at its contents") : TEXT("past its contents"), Page->ContentsLines(), ContentsWant)); return; }
		// The vehicles' order sheet: a line for everything the shed can have brought to the yard.
		Page->OpenVehicles();
		UDIShedSubsystem* YardShed = UDIShedSubsystem::Get(this);
		const int32 OnOffer = YardShed ? int32(YardShed->Offers().size()) : 0;
		if (!Page->AtVehicles() || Page->VehicleLines() != OnOffer || OnOffer < 2) { Fail(TEXT("vehicles"), FString::Printf(TEXT("the order sheet lists %d vehicles, the shed offers %d"), Page->VehicleLines(), OnOffer)); return; }
		// A price for each condition a truck comes in, none dearer than the one before.
		if (YardShed)
		{
			int32 Before = MAX_int32;
			for (const DeadIronShop::VehicleCondition& Cond : UDIShopSubsystem::TradeRules().Conditions)
			{
				const int32 Costs = YardShed->PriceIn(TEXT("ranger"), FName(UTF8_TO_TCHAR(Cond.Id.c_str())));
				if (Costs > Before) { Fail(TEXT("vehicles"), FString::Printf(TEXT("a %s Ranger costs %d, more than the condition above it"), UTF8_TO_TCHAR(Cond.Id.c_str()), Costs)); return; }
				Before = Costs;
			}
			if (UDIShopSubsystem::TradeRules().Conditions.size() != 4) { Fail(TEXT("vehicles"), TEXT("the order sheet does not offer four conditions")); return; }
		}
		if (!DIBoardPages::IsUnpinned(TEXT("vehicles"))) { Fail(TEXT("vehicles"), TEXT("the noticeboard still carries its own vehicles page")); return; }
		for (const FDIBoardPage& P : DIBoardPages::All())
			if (P.Id == FName(TEXT("parts"))) { Fail(TEXT("vehicles"), TEXT("the parts book still has a page on the noticeboard")); return; }
		Page->OpenSection(DeadIronShop::EAisle::Parts, TEXT("ranger"), FString());
		if (Page->AtContents() || Page->AtVehicles() || Page->PageNumber() != 2 || Page->ShownRows() < 1 || Page->ShownRows() > SDIShopBook::LinesPerPage || Page->Sheets() < 2)
		{
			Fail(TEXT("contents"), FString::Printf(TEXT("the Ranger's chapter: page %d (2), %d lines on the sheet (%d at most), %d sheets"), Page->PageNumber(), Page->ShownRows(), SDIShopBook::LinesPerPage, Page->Sheets()));
			return;
		}
		Page->TurnPage(1);
		if (Page->SheetOpen() != 1 || Page->PageNumber() != 3) { Fail(TEXT("contents"), FString::Printf(TEXT("a page turned: sheet %d, page %d (3)"), Page->SheetOpen() + 1, Page->PageNumber())); return; }
		// (15 Dec 2026) The Scout's chapter ends with the upgrades that fit it, on their own page: only the Scout's.
		{
			const int32 UpPage = C.PageOf(DeadIronShop::EAisle::Upgrades, "scout", "", SDIShopBook::LinesPerPage);
			DeadIronShop::Filter Ups;
			Ups.Aisle = DeadIronShop::EAisle::Upgrades;
			Ups.Kinds = {"scout"};
			Page->OpenSection(DeadIronShop::EAisle::Upgrades, TEXT("scout"), FString());
			if (UpPage < 3 || Page->PageNumber() != UpPage || Page->Rows() != int32(C.List(Ups).size()) || Page->Rows() < 10)
			{
				Fail(TEXT("contents"), FString::Printf(TEXT("the Scout's upgrades: page %d (the contents say %d), %d lines (the catalogue has %d)"), Page->PageNumber(), UpPage, Page->Rows(), int32(C.List(Ups).size())));
				return;
			}
		}
		const int32 DrivePage = C.PageOf(DeadIronShop::EAisle::Parts, "ranger", "drivetrain", SDIShopBook::LinesPerPage);
		Page->OpenSection(DeadIronShop::EAisle::Parts, TEXT("ranger"), TEXT("drivetrain"));
		if (Page->PageNumber() != DrivePage || DrivePage < 2 || Page->Rows() < 3) { Fail(TEXT("contents"), FString::Printf(TEXT("the Ranger's drivetrain: page %d (the contents say %d), %d lines"), Page->PageNumber(), DrivePage, Page->Rows())); return; }
		// Two vehicles ticked in the drop-down list both, and only those. (Every section again first: the
		// drivetrain stays ticked from the line above, as it does for a player, and build 9's check counted
		// two drivetrains against two whole vehicles.)
		Page->SetGroup(FString());
		Page->SetKind(TEXT("ranger"));
		Page->ToggleKind(TEXT("scout"));
		DeadIronShop::Filter Two;
		Two.Kinds = {"ranger", "scout"};
		if (Page->Rows() != int32(C.List(Two).size()) || Page->Rows() <= Ranger) { Fail(TEXT("drop-down"), FString::Printf(TEXT("the Ranger and the Scout ticked: %d lines, the catalogue lists %d (the Ranger alone %d)"), Page->Rows(), int32(C.List(Two).size()), Ranger)); return; }
		Page->ToggleKind(TEXT("scout"));
		Pass(FString::Printf(TEXT("contents %d lines, the Ranger from page 2, her drivetrain on page %d"), ContentsWant, DrivePage));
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
		if (!Page->Pick(TEXT("use/filler")) || Page->AddPicked()) { Fail(TEXT("page"), TEXT("body filler, not sold yet, went on the slip")); return; }
		// A used bumper on the slip at the used price; kit only comes new.
		const int32 UsedBumper = C.Price(*C.Find("ranger/bumper"), DeadIronShop::EGrade::Used);
		if (!Page->Pick(TEXT("ranger/bumper"))) { Fail(TEXT("page"), TEXT("no Ranger bumper to pick")); return; }
		const int32 NewLines = Page->DetailLines();
		Page->SetGrade(DeadIronShop::EGrade::Used);
		if (Page->Grade() != DeadIronShop::EGrade::Used || Page->DetailLines() <= NewLines || !Page->AddPicked() || Page->BasketTotal() != UsedBumper)
		{
			Fail(TEXT("page"), FString::Printf(TEXT("a used bumper: %d lines of detail (new %d), the slip comes to %d, used costs %d"), Page->DetailLines(), NewLines, Page->BasketTotal(), UsedBumper));
			return;
		}
		Page->RemoveLine(0);
		Page->Pick(TEXT("kit/plank"));
		Page->SetGrade(DeadIronShop::EGrade::Used);
		if (Page->Grade() != DeadIronShop::EGrade::New) { Fail(TEXT("page"), TEXT("a plank was picked used")); return; }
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
		if (Shop->HostOrder({Line(TEXT("use/filler"), 1)}, Me, Say) || Money->Purse() != PurseBefore) { Fail(TEXT("refused"), TEXT("body filler, not sold yet, was ordered")); return; }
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
			// (A can of diesel, a consumable, may be on the shelves: a board it fits under takes it.)
			const bool bShelved = G.Sku.StartsWith(TEXT("use/")) && RackUnder(Shop, A);
			if (!bShelved && (FVector::Dist2D(P, Spot.GetLocation()) > 400.0 || P.Z < Spot.GetLocation().Z - 60.0))
			{
				Fail(TEXT("delivered"), FString::Printf(TEXT("%s is at %s, not by the delivery spot at %s nor on the shelves"), *G.Sku, *P.ToCompactString(), *Spot.GetLocation().ToCompactString()));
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
		// (0.17.0) The engine crane and ratchet straps on one slip, as the person ordered them: the crane stands
		// by the truck bay, the straps lie by the spot; and the crane's line has its plate.
		{
			const DeadIronShop::Item* CraneItem = C.Find("kit/engineCrane");
			if (!CraneItem || !ADIShopPreview::HasModel(*CraneItem)) { Fail(TEXT("crane"), TEXT("the engine crane has no plate (Tools/crane/ue_import_crane.py)")); return; }
			if (View)
			{
				View->Show(CraneItem);
				const int32 Pieces = View->MeshCount();
				View->Show(nullptr);
				if (Pieces < 8) { Fail(TEXT("crane"), FString::Printf(TEXT("the crane's plate shows %d pieces (14)"), Pieces)); return; }
			}
			for (TActorIterator<ADIEngineCrane> It(W); It; ++It) It->Destroy();
			Money->HostAward(TEXT("shop-test"), TEXT("Shop check"), 2000);
			if (!Shop->HostOrder({Line(TEXT("kit/ratchetStrap"), 2), Line(TEXT("kit/engineCrane"), 1)}, Me, Say)) { Fail(TEXT("crane"), TEXT("the crane and two straps: ") + Say); return; }
			int32 Cranes = 0, Straps = 0;
			for (TActorIterator<ADIEngineCrane> It(W); It; ++It) ++Cranes;
			for (const UDIShopSubsystem::FGoods& G : Shop->Delivered())
				if (const ADIKitItem* K = Cast<ADIKitItem>(G.Thing.Get())) Straps += K->Kind() == FName(TEXT("ratchetStrap")) ? 1 : 0;
			if (Cranes != 1 || Straps != 2) { Fail(TEXT("crane"), FString::Printf(TEXT("%d crane(s) stood, %d of 2 straps by the spot: %s"), Cranes, Straps, *Say)); return; }
			Pass(TEXT("crane and straps on one slip: ") + Say);
			for (TActorIterator<ADIEngineCrane> It(W); It; ++It) It->Destroy();
			Shop->HostSendBack(Me, Say);
		}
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
		{
			// The shelf of supplies (S3): a tin of primer and a tin of red go on it, the workshop's own priming
			// of the door takes its primer off, a blast takes nothing (grit is endless: the person, 2026-11-30),
			// an empty shelf says what to order, and the save keeps what is left.
			ADILoosePart* Door = DoorHere(GetWorld());
			const UStaticMeshComponent* DoorMesh = Door ? Door->MeshComponent() : nullptr;
			if (!DoorMesh) { Fail(TEXT("shelf"), TEXT("no door to work on")); return; }
			const DeadIronShop::SupplyTuning& Rules = UDIShopSubsystem::SupplyRules();
			DeadIronWorkshop::Job Red, Blast, Prime;
			Red.Act = DeadIronWorkshop::EAct::Paint;
			Red.Colour = 0;
			Red.Finish = "gloss";
			Blast.Act = DeadIronWorkshop::EAct::Blast;
			Blast.Quality = 0.8;
			Prime.Act = DeadIronWorkshop::EAct::Prime;
			Prime.Quality = 0.8;
			const double Primer0 = Shop->Supplies().Have("primer");
			// (A new game's shelf is empty: no free supplies, the person, 2026-11-29.)
			if (!Rules.Start.empty() || Primer0 > 0.0) { Fail(TEXT("shelf"), FString::Printf(TEXT("a new game's shelf has %.1f litres of primer on it that nobody bought (shop.json supplies.start)"), Primer0)); return; }
			if (C.Find("use/grit")) { Fail(TEXT("shelf"), TEXT("blast grit is still sold: it is endless")); return; }
			const FString Blasts = UDIShopSubsystem::SupplyCheck(this, DoorMesh, Blast);
			if (!Blasts.IsEmpty()) { Fail(TEXT("shelf"), FString::Printf(TEXT("with an empty shelf the blaster said '%s' (grit is endless)"), *Blasts)); return; }
			const FString NoRed = UDIShopSubsystem::SupplyCheck(this, DoorMesh, Red);
			if (!NoRed.Contains(TEXT("parts book"))) { Fail(TEXT("shelf"), FString::Printf(TEXT("with no red paint on the shelf the gun said '%s'"), *NoRed)); return; }
			Money->HostAward(TEXT("shop-test-shelf"), TEXT("Shop check"), 100);
			const int32 Had = Money->Purse();
			const int32 Bill = C.Price(*C.Find("use/primer")) + C.Price(*C.Find("use/paint0"));
			FString Said;
			if (!Shop->HostOrder({Line(TEXT("use/primer"), 1), Line(TEXT("use/paint0"), 1)}, Me, Said)) { Fail(TEXT("shelf"), Said); return; }
			if (Had - Money->Purse() != Bill || Shop->Delivered().Num() != 1 || !FMath::IsNearlyEqual(Shop->Supplies().Have("primer"), Primer0 + 2.5, 0.01) ||
				!FMath::IsNearlyEqual(Shop->Supplies().Have("paint0"), 2.5, 0.01))
			{
				Fail(TEXT("shelf"), FString::Printf(TEXT("two tins: %d paid of %d, %.1f litres of primer (was %.1f), %.1f litres of red, %d things lying about"), Had - Money->Purse(), Bill,
					Shop->Supplies().Have("primer"), Primer0, Shop->Supplies().Have("paint0"), Shop->Delivered().Num()));
				return;
			}
			if (!UDIShopSubsystem::SupplyCheck(this, DoorMesh, Red).IsEmpty()) { Fail(TEXT("shelf"), TEXT("a tin of red on the shelf and the gun still won't spray a door")); return; }
			const double Area = UDIShopSubsystem::AreaOf(DoorMesh);
			const double Need = DeadIronShop::SupplyNeed(Prime, Area, Rules);
			if (Area < 0.3 || Area > 6.0) { Fail(TEXT("shelf"), FString::Printf(TEXT("a Ranger's door comes out at %.2f square metres"), Area)); return; }
			FString Did;
			if (!UDIWorkshopHands::HostFinishJob(nullptr, NAME_None, Door, Blast, Did)) { Fail(TEXT("shelf"), TEXT("the door wouldn't blast: ") + Did); return; }
			if (!FMath::IsNearlyEqual(Shop->Supplies().Have("primer"), Primer0 + 2.5, 0.01)) { Fail(TEXT("shelf"), TEXT("blasting the door took something off the shelf")); return; }
			if (!UDIWorkshopHands::HostFinishJob(nullptr, NAME_None, Door, Prime, Did)) { Fail(TEXT("shelf"), TEXT("the door wouldn't prime: ") + Did); return; }
			if (!FMath::IsNearlyEqual(Shop->Supplies().Have("primer"), Primer0 + 2.5 - Need, 0.01))
			{
				Fail(TEXT("shelf"), FString::Printf(TEXT("priming the door (%.2f m2) should take %.2f litres: %.2f left of %.2f"), Area, Need, Shop->Supplies().Have("primer"), Primer0 + 2.5));
				return;
			}
			Pass(FString::Printf(TEXT("shelf two tins for %d, the blast took nothing, a %.2f m2 door took %.2f litres of primer: %s"), Bill, Area, Need, *Did));
			Shop->HostSetSupply(TEXT("primer"), 0.0);
			const FString NoPrimer = UDIShopSubsystem::SupplyCheck(this, DoorMesh, Prime);
			if (!NoPrimer.StartsWith(TEXT("No primer"))) { Fail(TEXT("shelf"), FString::Printf(TEXT("with the primer gone the gun said '%s'"), *NoPrimer)); return; }
			Shop->HostSetSupply(TEXT("primer"), 1.5);
			const FString Kept = Shop->SaveText();
			Shop->HostSetSupply(TEXT("primer"), 99.0);
			Shop->HostLoad(Kept);
			if (!FMath::IsNearlyEqual(Shop->Supplies().Have("primer"), 1.5, 0.01) || !FMath::IsNearlyEqual(Shop->Supplies().Have("paint0"), 2.5, 0.01) || Shop->Delivered().Num() != 1)
			{
				Fail(TEXT("shelf"), FString::Printf(TEXT("the save gave back %.1f litres of primer (1.5 saved), %.1f litres of red (2.5), %d things"), Shop->Supplies().Have("primer"), Shop->Supplies().Have("paint0"), Shop->Delivered().Num()));
				return;
			}
			Pass(TEXT("shelf saved and loaded: ") + NoPrimer);
		}
		{
			// Second-hand, stock and selling (S4): a used bumper from Mr Hughes arrives rusty as the page said,
			// more than he has is refused, an unused delivery is not for sale, and once it has been worked on
			// his offer is the catalogue's and the purse is paid it.
			const DeadIronShop::Item* Bumper = C.Find("ranger/bumper");
			const DeadIronShop::TradeTuning& Trade = UDIShopSubsystem::TradeRules();
			if (!Bumper) { Fail(TEXT("used"), TEXT("the Ranger has no bumper in the catalogue")); return; }
			const int32 Has = Shop->StockNow(*Bumper, DeadIronShop::EGrade::Used);
			if (Has < 1 || Has >= DeadIronShop::Plenty) { Fail(TEXT("used"), FString::Printf(TEXT("Mr Hughes has %d used Ranger bumpers on day %d (SimTest says at least one on a game's first days)"), Has, Shop->Day())); return; }
			Money->HostAward(TEXT("shop-test-used"), TEXT("Shop check"), 200);
			const int32 Had = Money->Purse();
			FDIShopLine Used = Line(TEXT("ranger/bumper"), 1);
			Used.Grade = uint8(DeadIronShop::EGrade::Used);
			FDIShopLine TooMany = Used;
			TooMany.Count = Has + 1;
			FString Said;
			if (Shop->HostOrder({TooMany}, Me, Said) || Money->Purse() != Had || !Said.Contains(TEXT("Mr Hughes"))) { Fail(TEXT("used"), FString::Printf(TEXT("%d used bumpers were ordered of his %d: '%s'"), Has + 1, Has, *Said)); return; }
			FDIShopLine UsedPlank = Line(TEXT("kit/plank"), 1);
			UsedPlank.Grade = uint8(DeadIronShop::EGrade::Used);
			if (Shop->HostOrder({UsedPlank}, Me, Said) || Money->Purse() != Had) { Fail(TEXT("used"), TEXT("a used plank was ordered: kit only comes new")); return; }
			const DeadIronWorkshop::PartFinish Told = DeadIronShop::Condition(*Bumper, DeadIronShop::EGrade::Used, Shop->Day());
			if (!Shop->HostOrder({Used}, Me, Said)) { Fail(TEXT("used"), Said); return; }
			ADILoosePart* Got = nullptr;
			for (TActorIterator<ADILoosePart> It(GetWorld()); It; ++It)
				if (It->Kind() == FName(TEXT("ranger")) && It->Part() == FName(TEXT("bumper"))) Got = *It;
			const int32 UsedPrice = C.Price(*Bumper, DeadIronShop::EGrade::Used);
			if (!Got || Had - Money->Purse() != UsedPrice || UsedPrice >= C.Price(*Bumper) || Shop->StockNow(*Bumper, DeadIronShop::EGrade::Used) != Has - 1 ||
				!FMath::IsNearlyEqual(Got->Finish().Rust, float(Told.Rust), 0.01f) || Told.Rust < 0.25)
			{
				Fail(TEXT("used"), FString::Printf(TEXT("a used bumper: %s, %d paid (used %d, new %d), %d left of %d, rust %.2f (the page said %.2f)"), Got ? TEXT("delivered") : TEXT("not delivered"),
					Had - Money->Purse(), UsedPrice, C.Price(*Bumper), Shop->StockNow(*Bumper, DeadIronShop::EGrade::Used), Has, Got ? Got->Finish().Rust : -1.f, Told.Rust));
				return;
			}
			Pass(FString::Printf(TEXT("used bumper for %d (new %d), %s: %s"), UsedPrice, C.Price(*Bumper), *S(DeadIronShop::Note(Told)), *Said));
			int32 Count = 0;
			if (Shop->HostOffer(Me, Count, Said) != 0 || Count != 0) { Fail(TEXT("sell"), FString::Printf(TEXT("unused deliveries were offered for: '%s'"), *Said)); return; }
			DeadIronWorkshop::Job Blast;
			Blast.Act = DeadIronWorkshop::EAct::Blast;
			Blast.Quality = 0.8;
			FString Did;
			if (!UDIWorkshopHands::HostFinishJob(nullptr, NAME_None, Got, Blast, Did)) { Fail(TEXT("sell"), TEXT("the used bumper wouldn't blast: ") + Did); return; }
			const int32 Worth = DeadIronShop::SellPrice(C, *Bumper, Got->Finish().ToSim(), Trade);
			const int32 Offer = Shop->HostOffer(Me, Count, Said);
			if (Count != 1 || Offer != Worth || Worth >= UsedPrice) { Fail(TEXT("sell"), FString::Printf(TEXT("%d parts offered for at %d: the blasted bumper is worth %d (a used one costs %d): '%s'"), Count, Offer, Worth, UsedPrice, *Said)); return; }
			const int32 Before = Money->Purse();
			const int32 Paid = Shop->HostSell(Me, Said);
			if (Paid != Worth || Money->Purse() != Before + Worth || Shop->Delivered().Num() != 1) { Fail(TEXT("sell"), FString::Printf(TEXT("sold for %d of %d, the purse went up %d, %d deliveries left (the door)"), Paid, Worth, Money->Purse() - Before, Shop->Delivered().Num())); return; }
			Pass(TEXT("sold: ") + Said);
			// By radio (S5): paid for at once, on order through a save, and at the shed after the wait.
			const int32 Lying = Shop->Delivered().Num();
			const int32 HadNow = Money->Purse();
			const int32 Plank = C.Price(*C.Find("kit/plank"));
			if (!Shop->HostOrder({Line(TEXT("kit/plank"), 1)}, Me, Said, true) || Money->Purse() != HadNow - Plank || Shop->Delivered().Num() != Lying || Shop->OnOrder() != 1)
			{
				Fail(TEXT("radio"), FString::Printf(TEXT("a plank by radio: %d paid of %d, %d on order, %d things lying about (%d before): '%s'"), HadNow - Money->Purse(), Plank, Shop->OnOrder(), Shop->Delivered().Num(), Lying, *Said));
				return;
			}
			if (Shop->HostDeliverDue(Money->Now() + Trade.RadioWait * 0.5) != 0) { Fail(TEXT("radio"), TEXT("the plank came at half the wait")); return; }
			const FString OnItsWay = Shop->SaveText();
			Shop->HostLoad(OnItsWay);
			if (Shop->OnOrder() != 1) { Fail(TEXT("radio"), FString::Printf(TEXT("the save gave back %d things on order, 1 saved"), Shop->OnOrder())); return; }
			const int32 Came = Shop->HostDeliverDue(Money->Now() + Trade.RadioWait + 1.0);
			if (Came != 1 || Shop->OnOrder() != 0 || Shop->Delivered().Num() != Lying + 1) { Fail(TEXT("radio"), FString::Printf(TEXT("after the wait %d came, %d still on order, %d things lying about (%d before)"), Came, Shop->OnOrder(), Shop->Delivered().Num(), Lying)); return; }
			Pass(TEXT("radio order came after the wait: ") + Said);
		}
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
		if (Role == TEXT("host"))
		{
			// A truck comes in the condition picked on the order sheet (the person, 2026-11-30): a new one
			// sound and unrusted, a wreck old and with something to find; an unknown condition is refused.
			UDIShedSubsystem* YardShed = UDIShedSubsystem::Get(this);
			APawn* Buyer = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
			FString Told;
			if (!YardShed) { Fail(TEXT("conditions"), TEXT("no shed to order from")); return; }
			if (YardShed->HostOrderIn(TEXT("ranger"), Buyer, Told, TEXT("mint"))) { Fail(TEXT("conditions"), TEXT("a Ranger was stood in a condition the sheet does not list")); return; }
			// Through the book's own buttons, as a player clicks them (0.5.0: "New" was refused, the id's case
			// changed on its way to the host): the host stands at the book, opens the order sheet and presses
			// each of the Ranger's conditions; each press stands a truck at once, of that age and state.
			UDIShopSubsystem* BookShop = UDIShopSubsystem::Get(this);
			AActor* BookAt = nullptr;
			if (BookShop)
				for (const TWeakObjectPtr<AActor>& A : BookShop->Books())
					if (A.IsValid()) { BookAt = A.Get(); break; }
			UDIShopHands* BuyerHands = Buyer ? UDIShopHands::Of(Buyer) : nullptr;
			if (!BookAt || !BuyerHands) { Fail(TEXT("conditions"), TEXT("no parts book, or no hands to press its buttons with")); return; }
			{
				FVector Off = Buyer->GetActorLocation() - BookAt->GetActorLocation();
				Off.Z = 0.f;
				if (Off.Size() > 250.f) Buyer->SetActorLocation(BookAt->GetActorLocation() + Off.GetSafeNormal() * 200.f + FVector(0.f, 0.f, Buyer->GetActorLocation().Z - BookAt->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
			}
			// The book's click (the person, 0.7.1: "very fussy and often selects the noticeboard"): from where
			// she stands, a look at the open book low on its shelf is the book's and passes through its click
			// box; stood the same way in front of the noticeboard looking at its middle, it is not; and the
			// book lights up when looked at.
			{
				FVector BookMid, BookHalf;
				BookAt->GetActorBounds(true, BookMid, BookHalf);
				const FVector Eye = Buyer->GetActorLocation() + FVector(0.f, 0.f, Buyer->BaseEyeHeight);
				const FVector Low = BookMid - FVector(0.f, 0.f, BookHalf.Z * 0.6f);
				float AimD = 0.f;
				bool bSquare = false;
				if (UDIShopHands::BookLookedAt(this, Eye, (Low - Eye).GetSafeNormal(), AimD, bSquare) != BookAt || !bSquare)
				{
					Fail(TEXT("book-click"), FString::Printf(TEXT("a look at the open book from %.0f cm off is not on the parts book"), FVector::Dist(Eye, Low)));
					return;
				}
				int32 BoardsTried = 0;
				for (const TWeakObjectPtr<AActor>& B : YardShed->Boards())
				{
					if (!B.IsValid()) continue;
					FVector Mid, Half;
					B->GetActorBounds(true, Mid, Half);
					// (Only the board the book hangs by.)
					if (FVector::Dist(Mid, BookMid) > 300.f) continue;
					++BoardsTried;
					const FVector From = Mid + (Eye - BookMid) * FVector(1.f, 1.f, 0.f) + FVector(0.f, 0.f, Eye.Z - Mid.Z);
					if (UDIShopHands::BookLookedAt(this, From, (Mid - From).GetSafeNormal(), AimD, bSquare))
					{
						Fail(TEXT("book-click"), TEXT("a look at the noticeboard's middle, stood in front of it, is taken by the parts book"));
						return;
					}
				}
				BuyerHands->LightBook(BookAt);
				const bool bLit = BuyerHands->BookLit();
				BuyerHands->LightBook(nullptr);
				if (!bLit) { Fail(TEXT("book-click"), TEXT("the parts book does not light up when looked at (/Game/Workshop/Materials/M_FitGlow: run Tools/ue_build_workshop.py)")); return; }
				Pass(FString::Printf(TEXT("book-click: the open book is the book's click, the noticeboard keeps its own (%d by it), and the book lights up"), BoardsTried));
			}
			TSharedRef<SDIShopBook> Sheet = SNew(SDIShopBook).Hands(BuyerHands).Context(this);
			Sheet->OpenVehicles();
			const std::vector<DeadIronShop::VehicleCondition>& Offered = UDIShopSubsystem::TradeRules().Conditions;
			int32 Stood = 0;
			TArray<TPair<ADITruck*, FString>> StoodNow;
			for (const DeadIronShop::VehicleCondition& Want : Offered)
			{
				const FString Id = UTF8_TO_TCHAR(Want.Id.c_str());
				ADITruck* Was = UDIShedSubsystem::LastStood(this);
				const int32 Button = Sheet->VehicleButtonOf(TEXT("ranger"), Id);
				if (Button == INDEX_NONE || !Sheet->PressVehicleButton(Button))
				{
					Fail(TEXT("conditions"), FString::Printf(TEXT("the Ranger's '%s' button %s (%d buttons on the sheet)"), *Id, Button == INDEX_NONE ? TEXT("is not on the order sheet") : TEXT("is disabled"), Sheet->VehicleButtons_Num()));
					return;
				}
				ADITruck* Her = UDIShedSubsystem::LastStood(this);
				const UDITeardownComponent* Body = Her ? Her->FindComponentByClass<UDITeardownComponent>() : nullptr;
				const UDIFixComponent* Found = Her ? Her->FindComponentByClass<UDIFixComponent>() : nullptr;
				if (!Her || Her == Was) { Fail(TEXT("conditions"), FString::Printf(TEXT("pressing the Ranger's '%s' button stood no truck: %s"), *Id, *BuyerHands->LastSaid)); return; }
				if (!Body || !Found || FMath::Abs(Body->Age - float(Want.Age)) > 0.01f || (Want.Fix == "healthy") != (Found->Condition == TEXT("healthy")))
				{
					Fail(TEXT("conditions"), FString::Printf(TEXT("the %s Ranger came at age %.2f found '%s' (wanted age %.2f, '%s')"), *Id, Body ? Body->Age : -1.f,
						Found ? *Found->Condition : TEXT("nothing"), float(Want.Age), UTF8_TO_TCHAR(Want.Fix.c_str())));
					return;
				}
				++Stood;
				StoodNow.Add({Her, Id});
			}
			if (Stood != 4) { Fail(TEXT("conditions"), FString::Printf(TEXT("%d of the Ranger's four conditions stood a truck"), Stood)); return; }
			// (And straight to the host by the id as an Unreal name gives it back: "New" for "new".)
			if (YardShed->PriceIn(TEXT("ranger"), TEXT("NEW")) != YardShed->PriceIn(TEXT("ranger"), TEXT("new")) || !DeadIronShop::ConditionOf(UDIShopSubsystem::TradeRules(), "New"))
			{
				Fail(TEXT("conditions"), TEXT("a condition is not found when its id comes in another case"));
				return;
			}
			Pass(TEXT("conditions: each of the Ranger's four buttons stood her, a new one sound, a wreck old and seized"));
			// Selling a whole truck (the economy plan, 9 Dec 2026; Your trucks, F2: Sell): a buyer offers for each
			// by her real condition, a new one more than a wreck, and none for more than the board charged for her
			// as she is; the wreck then sold: paid into the purse and gone from the yard.
			{
				UDIContractSubsystem* Purse = UDIContractSubsystem::Get(this);
				int32 NewOffer = 0, WreckOffer = 0;
				ADITruck* SoldWreck = nullptr;
				FString Lines;
				for (const TPair<ADITruck*, FString>& One : StoodNow)
				{
					FString Offer;
					const int32 Pounds = YardShed->HostSellTruck(One.Key, Buyer, false, Offer);
					const int32 Charged = YardShed->PriceIn(TEXT("ranger"), FName(*One.Value));
					Lines += FString::Printf(TEXT(" %s %d (board %d);"), *One.Value, Pounds, Charged);
					if (Pounds <= 0 || !Offer.Contains(TEXT("buyer offers")) || (Charged > 0 && Pounds >= Charged))
					{
						Fail(TEXT("truck-sale"), FString::Printf(TEXT("the %s Ranger: offered %d, the board charges %d: '%s'"), *One.Value, Pounds, Charged, *Offer));
						return;
					}
					if (One.Value == TEXT("new")) NewOffer = Pounds;
					if (One.Value == TEXT("wreck")) { WreckOffer = Pounds; SoldWreck = One.Key; }
				}
				if (!SoldWreck || NewOffer <= WreckOffer) { Fail(TEXT("truck-sale"), TEXT("a new Ranger is not worth more than a wreck:") + Lines); return; }
				const int32 PurseAtSale = Purse ? Purse->Purse() : 0;
				FString Sold;
				const int32 Paid = YardShed->HostSellTruck(SoldWreck, Buyer, true, Sold);
				if (Paid != WreckOffer || !Purse || Purse->Purse() != PurseAtSale + Paid || (IsValid(SoldWreck) && !SoldWreck->IsActorBeingDestroyed()))
				{
					Fail(TEXT("truck-sale"), FString::Printf(TEXT("the wreck sold for %d of %d offered, the purse went up %d: '%s'"), Paid, WreckOffer, Purse ? Purse->Purse() - PurseAtSale : -1, *Sold));
					return;
				}
				Pass(TEXT("truck-sale: offers") + Lines + TEXT(" ") + Sold);
			}
			// Max my money (Settings > Debug), then buy from the book (the person, 0.5.0: the book said the
			// purse had nothing after the debug button filled it). The button's own call; the book must then
			// show that purse, let a part on the slip and be charged from it.
			UDIContractSubsystem* Bank = UDIContractSubsystem::Get(this);
			const DeadIronShop::Item* Door = UDIShopSubsystem::Catalogue().Find("ranger/doorL");
			if (!Bank || !Door) { Fail(TEXT("max-money"), TEXT("no purse, or no Ranger door in the book")); return; }
			Bank->HostMaxPurse();
			if (Bank->Purse() != UDIContractSubsystem::DebugPurse || BookShop->Purse() != Bank->Purse())
			{
				Fail(TEXT("max-money"), FString::Printf(TEXT("after Max my money the purse holds %d and the book reads %d (wanted %d in both)"), Bank->Purse(), BookShop->Purse(), UDIContractSubsystem::DebugPurse));
				return;
			}
			const int32 DoorCosts = UDIShopSubsystem::Catalogue().Price(*Door);
			Sheet->OpenSection(DeadIronShop::EAisle::Parts, TEXT("ranger"), FString());
			if (!Sheet->Pick(TEXT("ranger/doorL")) || !Sheet->AddPicked() || Sheet->BasketTotal() != DoorCosts)
			{
				Fail(TEXT("max-money"), FString::Printf(TEXT("a Ranger door would not go on the slip with %d in the purse (slip %d, door %d)"), BookShop->Purse(), Sheet->BasketTotal(), DoorCosts));
				return;
			}
			const int32 RangBefore = BuyerHands->Rings;
			Sheet->SendOrder();
			// "Telephone the order" rings in the earpiece (the person, 2026-11-30), and its sound is in this build.
			if (BuyerHands->Rings != RangBefore + 1 || !UDIShopHands::RingSound())
			{
				Fail(TEXT("telephone"), FString::Printf(TEXT("the order rang %d time(s), the ringing tone is %s"), BuyerHands->Rings - RangBefore, UDIShopHands::RingSound() ? TEXT("loaded") : TEXT("not in this build (/Game/Workshop/Sounds/telephone_ring_0: run Tools/ue_build_workshop.py)")));
				return;
			}
			Pass(TEXT("telephone: the order rang once, in the earpiece"));
			if (Bank->Purse() != UDIContractSubsystem::DebugPurse - DoorCosts || BookShop->Purse() != Bank->Purse())
			{
				Fail(TEXT("max-money"), FString::Printf(TEXT("a %d door ordered from the book left %d in the purse of %d: %s"), DoorCosts, Bank->Purse(), UDIContractSubsystem::DebugPurse, *BuyerHands->LastSaid));
				return;
			}
			Pass(FString::Printf(TEXT("max-money: the book read %d and a door ordered from it was charged to the same purse"), UDIContractSubsystem::DebugPurse));
		}
		Next();
		return;
	case 9:
	{
		// The shelves (the person, 2026-11-30: "add shelves into the shed for consumable to be delivered to.
		// Items should be placeable on these shelves"). A level with none (no shed) has nothing to check.
		// A shed with a parts book and no racks is a failure (the person, 0.5.2: "place them in the shed as
		// empty so that we can store delivered items to them").
		if (Role != TEXT("guest") && Shop->Racks().Num() == 0 && Shop->Books().Num() > 0)
		{
			Fail(TEXT("shelves"), TEXT("this level has a parts book and no delivery shelves (tag DIShopShelf: run Tools/shed/ue_shed.py and bake the estate again)"));
			return;
		}
		if (Role == TEXT("guest") || Shop->Racks().Num() == 0 || !Me || !PC)
		{
			Pass(TEXT("shelves: none in this level (not checked)"));
			Pass(TEXT("host-done"));
			Quit();
			return;
		}
		// The stock on the supplies shelves follows the shelf of supplies, a prop for each class.
		if (Shop->StockProps() != 3) { Fail(TEXT("stock"), FString::Printf(TEXT("%d stock props on the supplies shelves (three wanted: primer, paint, coat)"), Shop->StockProps())); return; }
		const std::map<std::string, double> Was = Shop->Supplies().All();
		for (const auto& KV : Was) Shop->HostSetSupply(UTF8_TO_TCHAR(KV.first.c_str()), 0.0);
		const int32 Bare = Shop->StockShown();
		Shop->HostSetSupply(TEXT("primer"), 1.0);
		Shop->HostSetSupply(TEXT("paint3"), 1.0);
		const int32 Two = Shop->StockShown();
		Shop->HostSetSupply(TEXT("coat_clear"), 1.0);
		const int32 Three = Shop->StockShown();
		// (The shelf as it was: the guest's machine is still checking its copy.)
		for (const TCHAR* N : {TEXT("paint3"), TEXT("primer"), TEXT("coat_clear")}) Shop->HostSetSupply(N, 0.0);
		for (const auto& KV : Was) Shop->HostSetSupply(UTF8_TO_TCHAR(KV.first.c_str()), KV.second);
		if (Bare != 0 || Two != 2 || Three != 3) { Fail(TEXT("stock"), FString::Printf(TEXT("the supplies shelves showed %d, %d and %d props with nothing, primer and a colour, and all three on the shelf"), Bare, Two, Three)); return; }
		Pass(TEXT("stock: the supplies shelves show what the shelf of supplies has"));
		// Two cans of engine oil ordered: both come on the delivery shelves, on a board, not on the floor.
		FString Said;
		if (!Shop->HostOrder({Line(TEXT("use/engineOil"), 2)}, Me, Said)) { Fail(TEXT("shelved"), Said); return; }
		int32 OnRacks = 0;
		ADIKitItem* Can = nullptr;
		for (const UDIShopSubsystem::FGoods& G : Shop->Delivered())
			if (G.Sku == TEXT("use/engineOil") && RackUnder(Shop, G.Thing.Get()))
			{
				++OnRacks;
				Can = Cast<ADIKitItem>(G.Thing.Get());
			}
		if (OnRacks != 2 || !Can || !Said.Contains(TEXT("shelves"))) { Fail(TEXT("shelved"), FString::Printf(TEXT("%d of two cans of oil ordered came on the shelves: %s"), OnRacks, *Said)); return; }
		// (On a board a thing lies at rest, not simulated: nothing can throw it off as it settles.)
		if (!Can->OnShelf() || !Can->AtRest())
		{
			Fail(TEXT("shelved"), FString::Printf(TEXT("a can of oil delivered to the shelves %s and %s"), Can->OnShelf() ? TEXT("has a board under it") : TEXT("finds no shelf board under it"),
				Can->AtRest() ? TEXT("lies at rest") : TEXT("is simulated, not at rest")));
			return;
		}
		Pass(TEXT("shelved: ") + Said);
		// Water comes as a big bottle (the person, 0.5.2: ordering water said "There's nothing to carry it
		// home in yet", its id having changed case on the way to the kit table).
		{
			FString Watered;
			const int32 Had = Shop->Delivered().Num();
			if (!Shop->HostOrder({Line(TEXT("use/water"), 1)}, Me, Watered)) { Fail(TEXT("water"), Watered); return; }
			const ADIKitItem* Bottle = nullptr;
			for (const UDIShopSubsystem::FGoods& G : Shop->Delivered())
				if (G.Sku == TEXT("use/water")) Bottle = Cast<ADIKitItem>(G.Thing.Get());
			if (!Bottle || Shop->Delivered().Num() != Had + 1) { Fail(TEXT("water"), FString::Printf(TEXT("a bottle of water ordered brought no bottle: %s"), *Watered)); return; }
			Pass(TEXT("water: a big bottle of water was delivered"));
		}
		// One of them taken in hand, to be put on another board by the carry rule: stand in front of the
		// rack, looking at a free place on it.
		AActor* Rack = RackUnder(Shop, Can);
		FQuat Turn;
		const FVector CanSize = FDICarryPlace::LocalBox(Can).GetSize() * Can->GetActorScale3D();
		UDIKitComponent* Kit = UDIKitComponent::Of(Me);
		if (!Rack || !Kit || !Shop->ShelfPlace(CanSize.GetAbs(), ShelfAim, Turn)) { Fail(TEXT("shelf-place"), TEXT("no free place on the shelves for a third can, or no hands to carry one")); return; }
		const FBox Local = FDICarryPlace::LocalBox(Rack);
		FVector Front = Rack->GetActorQuat().RotateVector(Local.GetExtent().X < Local.GetExtent().Y ? FVector::ForwardVector : FVector::RightVector);
		FTransform Spot;
		if (Shop->DeliverySpot(Spot) && FVector::DotProduct(Front, Spot.GetLocation() - Rack->GetComponentsBoundingBox().GetCenter()) < 0.0) Front = -Front;
		const FVector Stand = FVector(ShelfAim.X, ShelfAim.Y, Me->GetActorLocation().Z) + Front * 105.0;
		Me->TeleportTo(Stand, (-Front).Rotation(), false, true);
		PC->SetControlRotation((ShelfAim + FVector(0.0, 0.0, 1.0) - (Stand + FVector(0.0, 0.0, Me->BaseEyeHeight))).Rotation());
		if (!Kit->HostTake(Can)) { Fail(TEXT("shelf-place"), TEXT("the can would not come off the shelf into the hands")); return; }
		ShelfCan = Can;
		Next();
		return;
	}
	case 10:
	{
		// The orange square is on the board looked at, with room; the put-down the click makes lays it there.
		// The look is set from where the camera really is (0.8.0 build 15: aimed from the pawn's eye height,
		// the square came on the board above; the camera is on her head, not at that height over her feet),
		// each frame for a second so it settles as the head turns down.
		if (In < 1.0) return;
		if (In < 2.0)
		{
			if (PC && PC->PlayerCameraManager) PC->SetControlRotation((ShelfAim + FVector(0.0, 0.0, 1.0) - PC->PlayerCameraManager->GetCameraLocation()).Rotation());
			return;
		}
		ADIKitItem* Can = ShelfCan.Get();
		UDIKitComponent* Kit = UDIKitComponent::Of(Me);
		UDICarryHands* Carry = Me ? Me->FindComponentByClass<UDICarryHands>() : nullptr;
		if (!Can || !Kit || Kit->Carrying() != Can || !Carry || !PC) { Fail(ShelfStep, TEXT("the can off the shelf is not in hand, or there are no carrying hands")); return; }
		const FBox Box = FDICarryPlace::KitBox(Can);
		FDICarryPlace Place;
		Place.Update(Me, PC, Can, Box, Can->GetActorScale3D(), 0.f, 0, {Can});
		if (!Place.bShown || !Place.bShelf || !Place.bOk || FVector::Dist(Place.Foot, ShelfAim) > 30.0)
		{
			// (Where she and the camera are and what the look meets first, to tell a wrong stand from a wrong square.)
			const FVector Cam = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
			const FVector LookDir = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Vector() : FVector::ForwardVector;
			FHitResult Met;
			FCollisionQueryParams LookQ(SCENE_QUERY_STAT(DIShopTestLook), false, Me);
			LookQ.AddIgnoredActor(Can);
			const bool bMet = GetWorld()->LineTraceSingleByChannel(Met, Cam, Cam + LookDir * 400.0, ECC_Visibility, LookQ);
			Fail(ShelfStep, FString::Printf(TEXT("looking at the board at %s the square is %s, %s, %s, at %s; she stands at %s, the camera at %s (%.0f cm from the board), and the look meets %s at %s (normal %s)"),
				*ShelfAim.ToCompactString(), Place.bShown ? TEXT("shown") : TEXT("not shown"),
				Place.bShelf ? TEXT("on a shelf") : TEXT("on the floor"), Place.bOk ? TEXT("orange") : *(TEXT("red: ") + Place.WhyNot), *Place.Foot.ToCompactString(),
				*Me->GetActorLocation().ToCompactString(), *Cam.ToCompactString(), FVector::Dist(Cam, ShelfAim),
				bMet && Met.GetActor() ? *Met.GetActor()->GetActorNameOrLabel() : TEXT("nothing"), *Met.ImpactPoint.ToCompactString(), *Met.ImpactNormal.ToCompactString()));
			return;
		}
		// (What else came on the shelves, and where it lies now: it must not have moved by the end either.)
		ShelfOthers.Reset();
		ShelfOthersAt.Reset();
		for (const UDIShopSubsystem::FGoods& G : Shop->Delivered())
			if (G.Thing.IsValid() && G.Thing.Get() != Can && RackUnder(Shop, G.Thing.Get()))
			{
				ShelfOthers.Add(G.Thing);
				ShelfOthersAt.Add(G.Thing->GetComponentsBoundingBox().GetCenter());
			}
		ShelfLaidAt = Place.ActorAt.GetLocation();
		Carry->ServerLayKit(Place.ActorAt.GetLocation(), Place.Yaw);
		ShelfJustAfter = Can->GetComponentsBoundingBox().GetCenter();
		bShelfSoonSeen = false;
		Next();
		return;
	}
	case 11:
	{
		// It stays on that board (it has not fallen through or off), and nothing is in the hands.
		if (In >= 0.5 && !bShelfSoonSeen && ShelfCan.IsValid())
		{
			bShelfSoonSeen = true;
			ShelfSoonAfter = ShelfCan->GetComponentsBoundingBox().GetCenter();
		}
		if (In < 3.0) return;
		const ADIKitItem* Can = ShelfCan.Get();
		const UDIKitComponent* Kit = UDIKitComponent::Of(Me);
		const FVector At = Can ? Can->GetComponentsBoundingBox().GetCenter() : FVector::ZeroVector;
		if (!Can || (Kit && Kit->Carrying()) || !RackUnder(Shop, Can) || FVector::Dist2D(At, ShelfAim) > 30.0 || At.Z < ShelfAim.Z - 3.0 || At.Z > ShelfAim.Z + 45.0)
		{
			// (0.9.0 build 16: the can was 85 cm off, on no rack. Everything that tells why: whether it is
			// still in the hands, where it was asked to lie and was just after, and what it rests on now.)
			FString Under = TEXT("nothing");
			if (Can)
			{
				FHitResult Down;
				FCollisionQueryParams DownQ(SCENE_QUERY_STAT(DIShopTestUnder), false, Can);
				if (GetWorld()->LineTraceSingleByChannel(Down, At, At - FVector(0.0, 0.0, 300.0), ECC_Visibility, DownQ) && Down.GetActor())
					Under = FString::Printf(TEXT("%s, %.0f cm under its middle"), *Down.GetActor()->GetActorNameOrLabel(), Down.Distance);
			}
			Fail(ShelfStep, FString::Printf(TEXT("put down on the board at %s the can is at %s (%s); %s; asked to lie at %s, was at %s just after and %s half a second on; its size %s; under it: %s; she stands at %s"),
				*ShelfAim.ToCompactString(), *At.ToCompactString(), Can && RackUnder(Shop, Can) ? TEXT("on a rack") : TEXT("on no rack"),
				Kit && Kit->Carrying() == Can ? TEXT("still in her hands") : Kit && Kit->Carrying() ? TEXT("something else in her hands") : Can && Can->Holder() ? TEXT("held by someone")
					: Can && Can->AtRest() ? TEXT("in no hands, at rest") : TEXT("in no hands, simulated"),
				*ShelfLaidAt.ToCompactString(), *ShelfJustAfter.ToCompactString(), *ShelfSoonAfter.ToCompactString(),
				Can ? *Can->GetComponentsBoundingBox().GetSize().ToCompactString() : TEXT("?"), *Under, Me ? *Me->GetActorLocation().ToCompactString() : TEXT("?")));
			return;
		}
		// What was delivered to the shelves is still on its board: nothing is thrown off as it settles.
		for (int32 N = 0; N < ShelfOthers.Num(); ++N)
		{
			const AActor* Other = ShelfOthers[N].Get();
			if (!Other) continue;
			const FVector Now = Other->GetComponentsBoundingBox().GetCenter();
			if (!RackUnder(Shop, Other) || FVector::Dist(Now, ShelfOthersAt[N]) > 12.0)
			{
				Fail(TEXT("shelf-stays"), FString::Printf(TEXT("%s delivered to the shelves at %s is at %s a few seconds on (%s)"), *Other->GetActorNameOrLabel(), *ShelfOthersAt[N].ToCompactString(), *Now.ToCompactString(),
					RackUnder(Shop, Other) ? TEXT("on a rack") : TEXT("on no rack")));
				return;
			}
		}
		if (ShelfStep == TEXT("shelf-jerry"))
		{
			Pass(TEXT("shelf-jerry: a jerry can carried to the shelves went down on the board looked at and stays there"));
			Pass(TEXT("host-done"));
			Quit();
			return;
		}
		Pass(FString::Printf(TEXT("shelf-stays: %d other thing(s) delivered to the shelves are still on their boards"), ShelfOthers.Num()));
		Pass(TEXT("shelf-place: a can carried to the shelves went down on the board looked at and stays there"));
		// Then a jerry can, the same way: in hand, a free board looked at, put down, and it stays there.
		{
			ADIKitItem* Jerry = ADIKitItem::SpawnKind(GetWorld(), TEXT("jerry"), Me->GetActorTransform());
			UDIKitComponent* JKit = UDIKitComponent::Of(Me);
			ShelfStep = TEXT("shelf-jerry");
			if (!Jerry || !JKit) { Fail(ShelfStep, TEXT("no jerry can, or no hands to carry one")); return; }
			const FVector JSize = (FDICarryPlace::LocalBox(Jerry).GetSize() * Jerry->GetActorScale3D()).GetAbs();
			FQuat JTurn;
			if (!Shop->ShelfPlace(JSize, ShelfAim, JTurn)) { Fail(ShelfStep, FString::Printf(TEXT("no free place on any shelf for a jerry can %s in size"), *JSize.ToCompactString())); return; }
			AActor* JRack = nullptr;
			for (AActor* R : Shop->Racks())
				if (R->GetComponentsBoundingBox().ExpandBy(5.0).IsInside(ShelfAim + FVector(0.0, 0.0, 2.0))) JRack = R;
			if (!JRack) { Fail(ShelfStep, FString::Printf(TEXT("the free place at %s is on no rack"), *ShelfAim.ToCompactString())); return; }
			// (In front of that rack: its narrow side's normal, the way that has the floor clear.)
			const FBox JLocal = FDICarryPlace::LocalBox(JRack);
			FVector JFront = JRack->GetActorQuat().RotateVector(JLocal.GetExtent().X < JLocal.GetExtent().Y ? FVector::ForwardVector : FVector::RightVector);
			FCollisionQueryParams JQ(SCENE_QUERY_STAT(DIShopTestJerry), false, Me);
			JQ.AddIgnoredActor(Jerry);
			auto Clear = [&](const FVector& Way) {
				const FVector StandAt = FVector(ShelfAim.X, ShelfAim.Y, Me->GetActorLocation().Z) + Way * 105.0;
				return !GetWorld()->OverlapBlockingTestByChannel(StandAt, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 80.f), JQ);
			};
			if (!Clear(JFront) && Clear(-JFront)) JFront = -JFront;
			const FVector JStand = FVector(ShelfAim.X, ShelfAim.Y, Me->GetActorLocation().Z) + JFront * 105.0;
			if (!JKit->HostTake(Jerry)) { Fail(ShelfStep, TEXT("the jerry can would not go into the hands")); return; }
			Me->TeleportTo(JStand, (-JFront).Rotation(), false, true);
			PC->SetControlRotation((ShelfAim + FVector(0.0, 0.0, 1.0) - (JStand + FVector(0.0, 0.0, Me->BaseEyeHeight))).Rotation());
			UE_LOG(LogDeadIron, Display, TEXT("shop test: a jerry can %s to the board at %s on %s, from %s"), *JSize.ToCompactString(), *ShelfAim.ToCompactString(), *JRack->GetActorNameOrLabel(), *JStand.ToCompactString());
			ShelfCan = Jerry;
			Step = 10;
			StepAt = Age;
			return;
		}
		Quit();
		return;
	}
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
		// And the host's shelf of supplies, as sent to this machine: its tin of red.
		if (Shop->Supplies().Have("paint0") < 2.4) { if (In > 20.0) Fail(TEXT("guest-shelf"), FString::Printf(TEXT("%.1f litres of red on the shelf here, the host has 2.5"), Shop->Supplies().Have("paint0"))); return; }
		Pass(TEXT("guest-done"));
		Quit();
		return;
	default:
		return;
	}
}
