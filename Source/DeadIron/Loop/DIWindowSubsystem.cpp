#include "Loop/DIWindowSubsystem.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Director/DIDirectorSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DISaveGames.h"
#include "Loop/DITruckLoop.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Director/Director.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Weather/EstateWeather.h"
#include "Sim/Workshop/Finish.h"
#include "Sim/Wreck/Wreck.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruck.h"
#include "Weather/DIWeather.h"
#include "Workshop/DITeardownComponent.h"

namespace DIWindowDetail
{
FString WinStr(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string WinStd(const FString& In) { return std::string(TCHAR_TO_UTF8(*In)); }
// (1: the first.)
constexpr int32 WindowSaveVersion = 1;
// How often the host looks (s of play), and the weather's hours between ageing steps.
constexpr float LookEvery = 2.f;
// A low part rusts this much faster waiting (it sits in the wet).
constexpr double LowRust = 1.4;
} // namespace DIWindowDetail
using namespace DIWindowDetail;

const TCHAR* UDIWindowSubsystem::OutlookMark = TEXT("\n\nGetting in: ");

UDIWindowSubsystem* UDIWindowSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIWindowSubsystem>() : nullptr;
}

const DeadIronLoop::WindowTuning& UDIWindowSubsystem::Tune()
{
	static DeadIronLoop::WindowTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		DeadIronSim::Json J;
		std::string Err;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Loop/loop.json"));
		if (DeadIronSim::Json::ParseFile(WinStd(Path), J, &Err) && J.Get("window")) T.Read(*J.Get("window"));
		else
		{
			UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] windows: can't read Data/Loop/loop.json's window (%s): its numbers as built in"), *WinStr(Err));
		}
	}
	return T;
}

bool UDIWindowSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIWindowSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIWindowSubsystem, STATGROUP_Tickables); }

void UDIWindowSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	UDISaveGames::RegisterSection(TEXT("windows"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDIWindowSubsystem* S = Get(W)) S->SaveTo(Bytes);
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDIWindowSubsystem* S = Get(W)) S->LoadFrom(Bytes);
		});
}

double UDIWindowSubsystem::ClockNow() const
{
	const ADIWeather* Wx = ADIWeather::Get(this);
	if (!Wx) return 12.0;
	DeadIronSim::FEstateClock C;
	C.Hours = Wx->GetState().Hours;
	return C.Clock(DeadIronSim::EstateCalendar());
}

DeadIronLoop::Place UDIWindowSubsystem::PlaceOf(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S) const
{
	return DeadIronLoop::PlaceOf(DeadIronDirector::SpotName(S.Kind), D.Lie, S.Y, Tune());
}

DeadIronLoop::WindowFleet UDIWindowSubsystem::TeamFleet() const
{
	DeadIronLoop::WindowFleet F;
	if (UWorld* W = GetWorld())
		for (TActorIterator<ADITruck> It(W); It; ++It)
			if (It->ActorHasTag(ADITruck::OwnedTag))
				if (const UDITruckLoop* L = UDITruckLoop::Of(*It)) F.Add(L->GetCapabilities());
	return F;
}

bool UDIWindowSubsystem::OutlookOf(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S, DeadIronLoop::Outlook& Out) const
{
	const ADIWeather* Wx = ADIWeather::Get(this);
	const DeadIronLoop::Place P = PlaceOf(D, S);
	if (!Wx || P.Kind == DeadIronLoop::EWindow::None) return false;
	Out = DeadIronLoop::OutlookOf(P, Wx->GetState(), DeadIronSim::EstateCalendar(), TeamFleet(), Tune());
	return true;
}

FString UDIWindowSubsystem::CallerLine(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S) const
{
	DeadIronLoop::Outlook O;
	if (D.Lie.empty() || !OutlookOf(D, S, O)) return FString();
	return WinStr(DeadIronLoop::CallerLine(PlaceOf(D, S), O, Tune(), D.Luck));
}

FString UDIWindowSubsystem::CardLine(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S) const
{
	DeadIronLoop::Outlook O;
	if (D.Lie.empty() || !OutlookOf(D, S, O)) return FString();
	return WinStr(DeadIronLoop::OutlookLine(PlaceOf(D, S), O, ClockNow()));
}

FString UDIWindowSubsystem::RadioWords() const
{
	const UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
	if (!Dir) return FString();
	FString Out;
	int32 N = 0;
	for (const DeadIronDirector::Deal& D : Dir->GetDirector().All())
	{
		const DeadIronDirector::Site* S = Dir->GetDirector().SiteOf(D);
		if (D.bEnded || D.Contract == 0 || D.Lie.empty() || !S) continue;
		const FString Line = CardLine(D, *S);
		if (Line.IsEmpty()) continue;
		const double Deg = DeadIronDirector::BearingTo(Dir->Yard().X, Dir->Yard().Z, S->X, S->Z);
		Out += FString::Printf(TEXT(" The wreck out on bearing %03d: %s"), int32(FMath::RoundToInt(Deg)) % 360, *Line);
		if (++N >= 3) break;
	}
	return Out.TrimStart();
}

void UDIWindowSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	Every += DeltaTime;
	if (Every < LookEvery) return;
	const float Seconds = Every;
	Every = 0.f;
	const ADIWeather* Wx = ADIWeather::Get(this);
	if (!Wx) return;
	const double H = Wx->GetState().Hours;
	const double Dh = LastHours < 0 ? 0.0 : FMath::Clamp(H - LastHours, 0.0, 6.0);
	LastHours = H;
	HostStep(Dh, Seconds);
}

void UDIWindowSubsystem::HostRefresh()
{
	const ADIWeather* Wx = ADIWeather::Get(this);
	if (Wx) LastHours = Wx->GetState().Hours;
	HostStep(0.0, 0.f);
}

void UDIWindowSubsystem::HostStep(double Dh, float Seconds)
{
	const UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
	UDIContractSubsystem* Cs = UDIContractSubsystem::Get(this);
	const ADIWeather* Wx = ADIWeather::Get(this);
	DeadIronContracts::Book* Book = Cs ? Cs->HostBook() : nullptr;
	if (!Dir || !Book || !Wx) return;
	const DeadIronLoop::WindowTuning& T = Tune();
	const DeadIronLoop::WindowFleet F = TeamFleet();
	const double Clock = ClockNow();
	TSet<int32> Live;
	for (const DeadIronDirector::Deal& D : Dir->GetDirector().All())
	{
		const DeadIronDirector::Site* S = Dir->GetDirector().SiteOf(D);
		if (D.bEnded || D.Contract == 0 || D.Lie.empty() || !S) continue;
		const DeadIronLoop::Place P = PlaceOf(D, *S);
		if (P.Kind == DeadIronLoop::EWindow::None) continue;
		const DeadIronContracts::Contract* C = Book->Find(D.Contract);
		if (!C || (C->At != DeadIronContracts::Stage::Offered && C->At != DeadIronContracts::Stage::Taken)) continue;
		Live.Add(D.N);
		const DeadIronLoop::Outlook O = DeadIronLoop::OutlookOf(P, Wx->GetState(), DeadIronSim::EstateCalendar(), F, T);
		// Its card: the brief as posted, then the outlook.
		FString Brief = WinStr(C->What.Brief);
		const int32 Mark = Brief.Find(OutlookMark);
		if (Mark != INDEX_NONE) Brief.LeftInline(Mark);
		Brief += OutlookMark + WinStr(DeadIronLoop::OutlookLine(P, O, Clock));
		Cs->HostRebrief(D.Contract, Brief);
		// Shut: it waits on the board.
		if (O.Now.At == DeadIronLoop::EReach::Shut && C->At == DeadIronContracts::Stage::Offered && Seconds > 0.f) Cs->HostHold(D.Contract, Seconds);
		// Its wait.
		DeadIronLoop::Weathering& Wt = Waits.FindOrAdd(D.N);
		Wt.Step(P, Wx->GetState(), Dh, T);
		HostAge(D.N, Wt);
	}
	// Deals that are over: their waits go (the wreck is the team's or gone).
	for (auto It = Waits.CreateIterator(); It; ++It)
		if (!Live.Contains(It.Key()) && !Dir->GetDirector().Find(It.Key())) It.RemoveCurrent();
	for (auto It = Applied.CreateIterator(); It; ++It)
		if (!Live.Contains(It.Key())) It.RemoveCurrent();
}

void UDIWindowSubsystem::HostAge(int32 Deal, const DeadIronLoop::Weathering& Wt)
{
	const UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
	ADITruck* Truck = Dir ? Dir->TruckOf(Deal) : nullptr;
	UDITeardownComponent* Td = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	if (!Td || !Td->HasStarted()) return;
	FApplied& A = Applied.FindOrAdd(Deal);
	if (A.Truck.Get() != Truck)
	{
		// (A wreck stood afresh, from a save or at first: all its wait goes on it.)
		A.Truck = Truck;
		A.Rust = A.Grime = 0;
	}
	const double Rust = Wt.Rust(Tune()) - A.Rust, Grime = Wt.Grime(Tune()) - A.Grime;
	if (Rust < 0.005 && Grime < 0.005) return;
	for (const FName Part : Td->HostFinishedParts())
		if (DeadIronWorkshop::PartFinish* Fin = Td->HostFinishFor(Part))
		{
			const bool bLow = DeadIronWreck::Low(DIPartIds::Std(Part));
			Fin->Rust = FMath::Min(1.0, Fin->Rust + FMath::Max(0.0, Rust) * (bLow ? LowRust : 1.0));
			if (bLow) Fin->Grime = FMath::Min(1.0, Fin->Grime + FMath::Max(0.0, Grime));
		}
	Td->HostFinishChanged();
	A.Rust = Wt.Rust(Tune());
	A.Grime = Wt.Grime(Tune());
}

void UDIWindowSubsystem::SaveTo(TArray<uint8>& Out) const
{
	FMemoryWriter Ar(Out);
	int32 Version = WindowSaveVersion, N = Waits.Num();
	Ar << Version << N;
	for (const TPair<int32, DeadIronLoop::Weathering>& P : Waits)
	{
		int32 K = P.Key;
		FString Text = WinStr(P.Value.Save());
		Ar << K << Text;
	}
}

void UDIWindowSubsystem::LoadFrom(const TArray<uint8>& In)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || In.Num() == 0) return;
	FMemoryReader Ar(In);
	int32 Version = 0, N = 0;
	Ar << Version << N;
	if (Version != WindowSaveVersion || N < 0 || N > 4096)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: the windows section is version %d (this build reads %d): wrecks start their wait afresh"), Version, WindowSaveVersion);
		return;
	}
	Waits.Reset();
	Applied.Reset();
	for (int32 I = 0; I < N && !Ar.IsError(); ++I)
	{
		int32 K = 0;
		FString Text;
		Ar << K << Text;
		DeadIronLoop::Weathering Wt;
		if (!Ar.IsError() && Wt.Load(WinStd(Text))) Waits.Add(K, Wt);
	}
}
