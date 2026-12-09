#include "Loop/DILoopTest.h"

#include "DeadIron.h"
#include <algorithm>
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Loop/DILoopSubsystem.h"
#include "Loop/DITruckLoop.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Shop/Catalogue.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"

namespace DILoopTestDetail
{
const TCHAR* TestTag = TEXT("loop");
constexpr double MostSeconds = 240.0;
constexpr double GuestWaitSeconds = 120.0;
constexpr double StepMost = 20.0;

FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return std::string(TCHAR_TO_UTF8(*In)); }

int32 CountFate(const DeadIronLoop::History& H, DeadIronLoop::EFate F)
{
	int32 N = 0;
	for (const auto& KV : H.Places)
		if (KV.second.Fate == F) ++N;
	return N;
}
} // namespace DILoopTestDetail
using namespace DILoopTestDetail;

ADILoopTest::ADILoopTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADILoopTest::StartIfAsked(UWorld* World)
{
	if (!World) return;
	FString Value;
	const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("DILoopTest")) || FParse::Value(FCommandLine::Get(), TEXT("-DILoopTest="), Value);
	if (!bAsked) return;
	for (TActorIterator<ADILoopTest> It(World); It; ++It) return;
	const EMode M = Value.Equals(TEXT("guest"), ESearchCase::IgnoreCase) ? EMode::Guest : (Value.Equals(TEXT("host"), ESearchCase::IgnoreCase) ? EMode::Host : EMode::Solo);
	if ((M == EMode::Guest) != (World->GetNetMode() == NM_Client)) return;
	ADILoopTest* T = World->SpawnActor<ADILoopTest>();
	if (!T) return;
	T->Mode = M;
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: loop %s"), M == EMode::Guest ? TEXT("guest") : (M == EMode::Host ? TEXT("host") : TEXT("solo")));
}

UDITeardownComponent* ADILoopTest::Teardown() const
{
	ADITruck* T = Truck.Get();
	return T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
}

UDITruckLoop* ADILoopTest::Loop() const { return UDITruckLoop::Of(Truck.Get()); }

void ADILoopTest::Pass(const FString& Step_) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *Step_); }

void ADILoopTest::Fail(const FString& Step_, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *Step_, *Why);
	Quit();
}

void ADILoopTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADILoopTest::Next()
{
	++Step;
	StepAge = 0.0;
}

void ADILoopTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > MostSeconds)
	{
		Fail(FString::Printf(TEXT("step%d"), Step), TEXT("ran out of time"));
		return;
	}
	if (Mode == EMode::Guest) GuestWatch();
	else HostSteps();
}

FName ADILoopTest::PickPart()
{
	UDITeardownComponent* Td = Teardown();
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	if (!R) return NAME_None;
	const std::string Kind = DIPartIds::Std(Truck->Kind);
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		const FName Id(UTF8_TO_TCHAR(P.Id.c_str()));
		if (Tried.Contains(Id) || !P.Upgrade.empty() || P.bLeftOff || P.bAddon || P.Wheel >= 0 || P.Mass < 2 || P.Mass > 40) continue;
		if (!P.Fuel.empty() || !P.Swap.empty() || Td->IsGone(Id)) continue;
		// (Nothing over it and nothing hanging on it: it goes straight back on once it has come off.)
		if (!P.Under.empty()) continue;
		bool bHeld = false;
		for (const DeadIronWorkshop::Place& Q : R->Places)
			if (std::find(Q.On.begin(), Q.On.end(), P.Id) != Q.On.end() || std::find(Q.Under.begin(), Q.Under.end(), P.Id) != Q.Under.end()) bHeld = true;
		if (bHeld) continue;
		const DeadIronShop::Item* I = C.ForPlace(Kind, P.Id);
		if (!I || I->bShelf || I->Places.empty() || I->Places.front() != P.Id) continue;
		Tried.Add(Id);
		return Id;
	}
	return NAME_None;
}

void ADILoopTest::HostSteps()
{
	UWorld* W = GetWorld();
	// (Hosting: the guest in first, so it sees every step.)
	if (Mode == EMode::Host && Step == 0 && W->GetGameState() && W->GetGameState()->PlayerArray.Num() < 2 && StepAge < 60.0) return;
	UDILoopSubsystem* Ls = UDILoopSubsystem::Get(this);
	UDITeardownComponent* Td = Teardown();
	UDITruckLoop* L = Loop();
	switch (Step)
	{
	case 0:
	{
		UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
		APlayerController* PC = W->GetFirstPlayerController();
		if (!Shed || !Ls || !PC || !PC->GetPawn()) return;
		FString Said;
		// (A rough runner, as most trucks are bought; else whatever the board stands, if the purse won't run to it.)
		if (Shed->HostOrderIn(TEXT("ranger"), PC->GetPawn(), Said, TEXT("rough"))) WantCondition = TEXT("rough");
		else if (!UDIShedSubsystem::HostOrder(this, TEXT("ranger"), PC->GetPawn(), &Said)) return Fail(TEXT("origin"), TEXT("no Ranger stood: ") + Said);
		Truck = UDIShedSubsystem::LastStood(this);
		if (!Truck.IsValid()) return Fail(TEXT("origin"), TEXT("the ordered Ranger isn't in the world"));
		Next();
		return;
	}
	case 1:
	{
		if (!L || !Td || !Td->HasStarted())
		{
			if (StepAge > StepMost) Fail(TEXT("origin"), TEXT("its loop or teardown never came"));
			return;
		}
		const DeadIronLoop::History& H = L->GetHistory();
		if (H.Origin != DeadIronLoop::EOrigin::Bought || (!WantCondition.IsEmpty() && H.Condition != U8(WantCondition)))
			return Fail(TEXT("origin"), FString::Printf(TEXT("its history says %s, %s"), *S(DeadIronLoop::OriginWord(H.Origin)), *S(H.Condition)));
		Pass(TEXT("origin"));
		Next();
		return;
	}
	case 2:
	{
		const DeadIronLoop::Capabilities& C = L->GetCapabilities();
		if (L->CapabilityWords().IsEmpty())
		{
			if (StepAge > StepMost) Fail(TEXT("caps"), TEXT("never worked out"));
			return;
		}
		if (C.WinchKg <= 0 || C.TowKg <= 0 || C.PayloadKg <= 0 || C.WadeM <= 0) return Fail(TEXT("caps"), TEXT("a Ranger as it comes should winch, tow, carry and wade: ") + L->CapabilityWords());
		Wade0 = C.WadeM;
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] loop test: the Ranger can: %s"), *L->CapabilityWords());
		Pass(TEXT("caps"));
		const FString Why = Td->HostPutOn(TEXT("snorkel"));
		if (!Why.IsEmpty()) return Fail(TEXT("kiton"), TEXT("its snorkel wouldn't go on: ") + Why);
		Next();
		return;
	}
	case 3:
		if (L->GetCapabilities().WadeM < Wade0 + 0.3)
		{
			if (StepAge > StepMost) Fail(TEXT("kiton"), FString::Printf(TEXT("its snorkel on, it still wades %.2f m (%.2f without)"), L->GetCapabilities().WadeM, Wade0));
			return;
		}
		Pass(TEXT("kiton"));
		{
			ADILoosePart* Off = nullptr;
			const FString Why = Td->HostStrip(TEXT("snorkel"), false, Off);
			if (!Why.IsEmpty()) return Fail(TEXT("kitoff"), TEXT("its snorkel wouldn't come off: ") + Why);
			if (Off) Off->Destroy();
		}
		Next();
		return;
	case 4:
		if (FMath::Abs(L->GetCapabilities().WadeM - Wade0) > 0.01)
		{
			if (StepAge > StepMost) Fail(TEXT("kitoff"), FString::Printf(TEXT("its snorkel off, it wades %.2f m (%.2f before)"), L->GetCapabilities().WadeM, Wade0));
			return;
		}
		Pass(TEXT("kitoff"));
		Next();
		return;
	case 5:
	{
		// A part of its own off, and straight back on.
		for (int32 Tries = 0; Tries < 30; ++Tries)
		{
			Part = PickPart();
			if (Part.IsNone()) return Fail(TEXT("tag"), TEXT("no light part of its own that the parts book sells"));
			ADILoosePart* Off = nullptr;
			if (!Td->HostStrip(Part, true, Off).IsEmpty() || !Off) continue;
			const DeadIronLoop::PartTag& Tag = Off->Tag();
			if (Tag.From != U8(Truck->GetName()) || Tag.bFromWreck || Tag.bNew || Tag.Place != DIPartIds::Std(Part))
				return Fail(TEXT("tag"), FString::Printf(TEXT("its %s came off tagged \"%s\""), *Part.ToString(), *S(Tag.Save())));
			const FString Why = Td->HostFit(Off, Part);
			if (!Why.IsEmpty())
			{
				// (It won't go straight back on as it is: put back as it came, and another tried.)
				Off->Destroy();
				Td->HostPutOn(Part);
				continue;
			}
			Pass(TEXT("tag"));
			if (L->GetHistory().FateAt(DIPartIds::Std(Part)) != DeadIronLoop::EFate::Reused)
				return Fail(TEXT("reused"), FString::Printf(TEXT("its own %s back on reads %s"), *Part.ToString(), *S(DeadIronLoop::FateWord(L->GetHistory().FateAt(DIPartIds::Std(Part)))));
			Pass(TEXT("reused"));
			Next();
			return;
		}
		return Fail(TEXT("tag"), TEXT("no part of its own went back on"));
	}
	case 6:
	{
		// A new one from the parts book in its place.
		ADILoosePart* Off = nullptr;
		Td->HostStrip(Part, false, Off);
		if (Off) Off->Destroy();
		UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
		const DeadIronShop::Item* I = UDIShopSubsystem::Catalogue().ForPlace(DIPartIds::Std(Truck->Kind), DIPartIds::Std(Part));
		ADILoosePart* New = Shop && I ? Cast<ADILoosePart>(Shop->HostMakeSample(*I, Truck->GetActorTransform())) : nullptr;
		if (!New) return Fail(TEXT("renewed"), TEXT("no new ") + Part.ToString() + TEXT(" from the parts book"));
		if (!New->Tag().bNew) return Fail(TEXT("renewed"), TEXT("a part new from the book isn't tagged new"));
		const FString Why = Td->HostFit(New, Part);
		if (!Why.IsEmpty()) return Fail(TEXT("renewed"), TEXT("the new one wouldn't go on: ") + Why);
		if (L->GetHistory().FateAt(DIPartIds::Std(Part)) != DeadIronLoop::EFate::Renewed) return Fail(TEXT("renewed"), TEXT("a new part on reads as ") + S(DeadIronLoop::FateWord(L->GetHistory().FateAt(DIPartIds::Std(Part)))));
		Pass(TEXT("renewed"));
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] loop test: its history: %s"), *L->HistoryWords());
		Next();
		return;
	}
	case 7:
	{
		// Saved and read back over a wiped history.
		SavedText = L->HostSaveText();
		TArray<uint8> Bytes;
		Ls->SaveTo(Bytes);
		Ls->LoadFrom(Bytes);
		DeadIronLoop::History Wiped;
		L->HostHistory() = Wiped;
		L->HostPublish();
		Next();
		return;
	}
	case 8:
		if (Ls->Waiting() > 0)
		{
			if (StepAge > StepMost) Fail(TEXT("save"), TEXT("the saved history never went back on"));
			return;
		}
		if (L->HostSaveText() != SavedText) return Fail(TEXT("save"), TEXT("read back as:\n") + L->HostSaveText() + TEXT("\nsaved as:\n") + SavedText);
		Pass(TEXT("save"));
		Next();
		return;
	default:
	{
		// (Hosting: until the guest has gone.)
		const AGameStateBase* GS = W->GetGameState();
		if (Mode == EMode::Host && GS && GS->PlayerArray.Num() > 1 && StepAge < GuestWaitSeconds) return;
		Quit();
		return;
	}
	}
}

void ADILoopTest::GuestWatch()
{
	UWorld* W = GetWorld();
	if (!Truck.IsValid())
	{
		// The host's Ranger: the only one with a loop component and a bought history.
		for (TActorIterator<ADITruck> It(W); It; ++It)
			if (const UDITruckLoop* C = UDITruckLoop::Of(*It); C && C->GetHistory().Origin == DeadIronLoop::EOrigin::Bought && It->Kind == FName(TEXT("ranger"))) Truck = *It;
		if (!Truck.IsValid())
		{
			if (Age > MostSeconds - 30.0) Fail(TEXT("seehistory"), TEXT("never saw the host's Ranger with a history"));
			return;
		}
	}
	UDITruckLoop* L = Loop();
	if (!L) return;
	const DeadIronLoop::History& H = L->GetHistory();
	if (!bSeenHistory)
	{
		// (The host's last step puts a new part on: wait for it.)
		if (CountFate(H, DeadIronLoop::EFate::Renewed) < 1) return;
		bSeenHistory = true;
		Pass(TEXT("seehistory"));
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] loop test (guest): its history: %s"), *L->HistoryWords());
		StepAge = 0.0;
	}
	UDILoopSubsystem* Ls = UDILoopSubsystem::Get(this);
	DeadIronLoop::Capabilities Mine;
	if (!Ls || !Ls->Work(Truck.Get(), Mine))
	{
		if (StepAge > StepMost) Fail(TEXT("seecaps"), TEXT("couldn't work out the Ranger's list here"));
		return;
	}
	if (!(Mine == L->GetCapabilities()))
	{
		if (StepAge > StepMost) Fail(TEXT("seecaps"), TEXT("the host sent \"") + L->CapabilityWords() + TEXT("\", this machine works out \"") + S(Mine.Words()) + TEXT("\""));
		return;
	}
	Pass(TEXT("seecaps"));
	Quit();
}
