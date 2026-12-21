#include "Race/DIRaceSubsystem.h"

#include <cmath>

#include "Bike/DIBike.h"
#include "Bike/DIBikeSubsystem.h"
#include "CanvasItem.h"
#include "DeadIron.h"
#include "Director/DIDirectorSubsystem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Game/DIPlayerState.h"
#include "Game/DISaveGames.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Race/SDIRacePage.h"
#include "Radio/DIRadioPages.h"
#include "Sim/Chart/Grid.h"
#include "Sim/Vehicle/Ground.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

namespace
{
FString Un(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
std::string Std(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
const FName RaceBike(TEXT("corvano_mx"));

// The host's world time, the same on every machine (as near as the game state keeps it).
float ServerNow(const UWorld* W)
{
	if (!W) return 0.f;
	const AGameStateBase* GS = W->GetGameState();
	return GS ? float(GS->GetServerWorldTimeSeconds()) : W->GetTimeSeconds();
}

FString NameOf(const APawn* P)
{
	const APlayerState* PS = P ? P->GetPlayerState() : nullptr;
	return PS ? PS->GetPlayerName() : FString(TEXT("Rider"));
}
// The walker behind a player: their character, on a bike or on foot.
APawn* WalkerOf(APlayerController* PC)
{
	// (On foot or on a bike; in a truck's seat they are not lined up: Ready asks them out of the cab first.)
	APawn* P = PC ? PC->GetPawn() : nullptr;
	if (const ADIBike* B = Cast<ADIBike>(P)) return B->RiderPawn();
	return Cast<ADICharacter>(P);
}
} // namespace

// ---- the state everyone sees ----

ADIRaceState::ADIRaceState()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("At"));
}

void ADIRaceState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIRaceState, bStart);
	DOREPLIFETIME(ADIRaceState, bFinish);
	DOREPLIFETIME(ADIRaceState, Start);
	DOREPLIFETIME(ADIRaceState, Finish);
	DOREPLIFETIME(ADIRaceState, Via);
	DOREPLIFETIME(ADIRaceState, PointR);
	DOREPLIFETIME(ADIRaceState, StraightM);
	DOREPLIFETIME(ADIRaceState, ClimbM);
	DOREPLIFETIME(ADIRaceState, Agreed);
	DOREPLIFETIME(ADIRaceState, Players);
	DOREPLIFETIME(ADIRaceState, Phase);
	DOREPLIFETIME(ADIRaceState, Clock);
	DOREPLIFETIME(ADIRaceState, ClockAt);
	DOREPLIFETIME(ADIRaceState, Tracks);
	DOREPLIFETIME(ADIRaceState, ResultLines);
	DOREPLIFETIME(ADIRaceState, AwardLines);
	DOREPLIFETIME(ADIRaceState, BestLine);
	DOREPLIFETIME(ADIRaceState, Ghost);
	DOREPLIFETIME(ADIRaceState, GhostTime);
	DOREPLIFETIME(ADIRaceState, DoneAt);
}

ADIRaceState* ADIRaceState::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIRaceState> It(W); It; ++It) return *It;
	return nullptr;
}

float ADIRaceState::ClockNow() const
{
	// (Moved on from the host's last word by the time since, while it runs.)
	const UWorld* W = GetWorld();
	if (!W || Phase == uint8(DeadIronRace::Phase::Design) || Phase == uint8(DeadIronRace::Phase::Done)) return Clock;
	return Clock + (ServerNow(W) - ClockAt);
}

float ADIRaceState::ReplayEnd() const
{
	float End = 0.f;
	for (const FDIRaceTrack& T : Tracks)
		if (T.Samples.Num() > 0) End = FMath::Max(End, T.Samples.Last().Z);
	return End;
}

DeadIronRace::Design ADIRaceState::DesignNow() const
{
	DeadIronRace::Design D;
	D.bStart = bStart;
	D.bFinish = bFinish;
	D.Start = {Start.X, Start.Y, PointR};
	D.Finish = {Finish.X, Finish.Y, PointR};
	for (const FVector2D& V : Via) D.Via.push_back({V.X, V.Y, PointR});
	return D;
}

// ---- the host ----

UDIRaceSubsystem* UDIRaceSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIRaceSubsystem>() : nullptr;
}

bool UDIRaceSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }
TStatId UDIRaceSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIRaceSubsystem, STATGROUP_Tickables); }

void UDIRaceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	static bool bSection = false;
	if (!bSection)
	{
		bSection = true;
		UDISaveGames::RegisterSection(TEXT("races"),
			[](UWorld* W, TArray<uint8>& Out) { if (UDIRaceSubsystem* S = Get(W)) S->SaveTo(Out); },
			[](UWorld* W, const TArray<uint8>& In) { if (UDIRaceSubsystem* S = Get(W)) S->LoadFrom(In); });
	}
}

void UDIRaceSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// The CB's Race page, on every machine.
	DIRadioPages::Register({TEXT("race"), FText::FromString(TEXT("Race")), 30, [](UDIRadioHands* Hands) { return SNew(SDIRacePage).Hands(Hands); }});
	if (InWorld.GetNetMode() != NM_Client) State();
}

ADIRaceState* UDIRaceSubsystem::State()
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return nullptr;
	if (ADIRaceState* S = ADIRaceState::Find(W)) return S;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return W->SpawnActor<ADIRaceState>(ADIRaceState::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, P);
}

void UDIRaceSubsystem::Publish(bool bTracks)
{
	ADIRaceState* S = State();
	if (!S) return;
	UWorld* W = GetWorld();
	S->bStart = R.D.bStart;
	S->bFinish = R.D.bFinish;
	S->Start = FVector2D(R.D.Start.X, R.D.Start.Z);
	S->Finish = FVector2D(R.D.Finish.X, R.D.Finish.Z);
	S->Via.Reset();
	for (const DeadIronRace::Point& P : R.D.Via) S->Via.Add(FVector2D(P.X, P.Z));
	S->PointR = float(R.D.Start.R);
	S->StraightM = float(R.D.StraightM());
	const UDITruckSubsystem* TS = UDITruckSubsystem::Get(this);
	S->ClimbM = TS && TS->GetTerrain() ? float(R.D.ClimbM(*TS->GetTerrain())) : 0.f;
	S->Players = W ? W->GetNumPlayerControllers() : 0;
	S->Phase = uint8(R.At);
	S->Clock = float(R.Clock);
	S->ClockAt = ServerNow(W);
	if (const DeadIronRace::Best* B = R.D.Ready() ? Best.Of(R.D.Key()) : nullptr)
	{
		S->BestLine = FString::Printf(TEXT("Best: %s, %s"), *Un(B->Name), *Un(DeadIronRace::Race::TimeText(B->Time)));
		S->GhostTime = float(B->Time);
		S->Ghost.Reset();
		for (const DeadIronRace::Sample& G : B->Track) S->Ghost.Add(FVector4f(G.X, G.Z, G.T, float(G.Flags)));
	}
	else
	{
		S->BestLine.Reset();
		S->Ghost.Reset();
	}
	if (bTracks)
	{
		S->Tracks.SetNum(int32(R.Riders.size()));
		for (int32 I = 0; I < S->Tracks.Num(); ++I)
		{
			const DeadIronRace::Rider& Rd = R.Riders[size_t(I)];
			FDIRaceTrack& T = S->Tracks[I];
			T.Name = Un(Rd.Name);
			T.Colour = ADIPlayerState::PaletteColour(Rd.Colour);
			T.bFinished = Rd.bFinished;
			T.FinishT = float(Rd.FinishT);
			T.NextVia = Rd.NextVia;
			for (int32 K = T.Samples.Num(); K < int32(Rd.Track.size()); ++K)
			{
				const DeadIronRace::Sample& G = Rd.Track[size_t(K)];
				T.Samples.Add(FVector4f(G.X, G.Z, G.T, float(G.Flags)));
			}
		}
	}
	S->ForceNetUpdate();
}

bool UDIRaceSubsystem::HostSetPoint(APawn* By, int32 What, double X, double Z, FString& Said)
{
	if (R.At == DeadIronRace::Phase::Countdown || R.At == DeadIronRace::Phase::Running)
	{
		Said = TEXT("A race is on: wait for it to finish.");
		return false;
	}
	if (R.At == DeadIronRace::Phase::Done) R.At = DeadIronRace::Phase::Design;
	DeadIronRace::Point P{X, Z, 25.0};
	if (What == 0) R.D.Start = P, R.D.bStart = true;
	else if (What == 1) R.D.Finish = P, R.D.bFinish = true;
	else if (R.D.Via.size() < 8) R.D.Via.push_back(P);
	else
	{
		Said = TEXT("Eight points between is the most.");
		return false;
	}
	// (A change of design: everyone agrees again.)
	if (ADIRaceState* S = State())
	{
		S->Agreed.Reset();
		S->Tracks.Reset();
		S->ResultLines.Reset();
		S->AwardLines.Reset();
	}
	Publish(false);
	Said = FString::Printf(TEXT("%s set the %s."), *NameOf(By), What == 0 ? TEXT("start") : What == 1 ? TEXT("finish") : TEXT("next point"));
	return true;
}

bool UDIRaceSubsystem::HostClear(APawn* By, FString& Said)
{
	if (R.At == DeadIronRace::Phase::Countdown || R.At == DeadIronRace::Phase::Running) return false;
	R.D = DeadIronRace::Design();
	R.At = DeadIronRace::Phase::Design;
	if (ADIRaceState* S = State()) S->Agreed.Reset();
	Publish(false);
	Said = FString::Printf(TEXT("%s cleared the race."), *NameOf(By));
	return true;
}

bool UDIRaceSubsystem::HostAgree(APawn* By, bool bYes, FString& Said)
{
	ADIRaceState* S = State();
	if (!S) return false;
	if (R.At == DeadIronRace::Phase::Countdown || R.At == DeadIronRace::Phase::Running)
	{
		Said = TEXT("A race is on.");
		return false;
	}
	if (!R.D.Ready())
	{
		Said = TEXT("Set a start and a finish on the map first.");
		return false;
	}
	if (bYes && !Cast<ADICharacter>(By))
	{
		Said = TEXT("Ready from the shed's set, out of the cab: the race puts you on a bike where you stand.");
		return false;
	}
	if (R.At == DeadIronRace::Phase::Done) R.At = DeadIronRace::Phase::Design;
	const FString Name = NameOf(By);
	if (bYes) S->Agreed.AddUnique(Name);
	else S->Agreed.Remove(Name);
	Publish(false);
	Said = bYes ? FString::Printf(TEXT("%s is ready (%d of %d)."), *Name, S->Agreed.Num(), S->Players) : FString::Printf(TEXT("%s isn't ready."), *Name);
	return true;
}

bool UDIRaceSubsystem::HostAbandon(APawn* By, FString& Said)
{
	if (R.At != DeadIronRace::Phase::Countdown && R.At != DeadIronRace::Phase::Running) return false;
	for (int32 I = 0; I < int32(R.Riders.size()); ++I) R.Out(I);
	R.Step(0.0, {});
	R.At = DeadIronRace::Phase::Done;
	EndRace();
	Said = FString::Printf(TEXT("%s called the race off."), *NameOf(By));
	return true;
}

void UDIRaceSubsystem::StartRace()
{
	UWorld* W = GetWorld();
	UDIBikeSubsystem* Bikes = UDIBikeSubsystem::Get(this);
	const UDITruckSubsystem* TS = UDITruckSubsystem::Get(this);
	const DeadIronSim::ITerrain* G = TS ? TS->GetTerrain() : nullptr;
	if (!W || !Bikes) return;
	// Everyone in the game, in their order.
	Walkers.Reset();
	std::vector<std::string> Names;
	std::vector<int> Colours;
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
		if (APawn* P = WalkerOf(It->Get()))
		{
			Walkers.Add(P);
			Names.push_back(Std(NameOf(P)));
			const ADIPlayerState* PS = P->GetPlayerState<ADIPlayerState>();
			Colours.push_back(PS ? PS->GetColourIndex() : int(Names.size()) - 1);
		}
	if (!R.Begin(Names, Colours))
	{
		// (Nobody on foot or on a bike: everyone agrees again.)
		if (ADIRaceState* S = State()) S->Agreed.Reset();
		Publish(false);
		return;
	}
	// Lined up across the way to the first point, 3 m apart, facing it.
	const DeadIronRace::Point& First = R.D.Via.empty() ? R.D.Finish : R.D.Via[0];
	double Dx = First.X - R.D.Start.X, Dz = First.Z - R.D.Start.Z;
	const double L = FMath::Max(std::sqrt(Dx * Dx + Dz * Dz), 1e-3);
	Dx /= L;
	Dz /= L;
	const float Yaw = float(FMath::RadiansToDegrees(FMath::Atan2(Dz, Dx)));
	TSet<ADIBike*> Taken;
	for (int32 I = 0; I < Walkers.Num(); ++I)
	{
		APawn* P = Walkers[I].Get();
		if (!P) continue;
		const double Off = (I - (Walkers.Num() - 1) * 0.5) * 3.0;
		const double X = R.D.Start.X - Dz * Off, Z = R.D.Start.Z + Dx * Off;
		const FVector At = DITruckFrame::ToUnreal(DeadIronSim::V3(X, G ? G->Height(X, Z) : 0.0, Z)) + FVector(0, 0, 30);
		ADIBike* B = Cast<ADIBike>(P->GetAttachParentActor());
		if (!B)
			for (ADIBike* Free : Bikes->All())
				if (IsValid(Free) && !Free->HasRider() && !Taken.Contains(Free))
				{
					B = Free;
					break;
				}
		if (!B)
		{
			B = Bikes->HostSpawn(RaceBike, At, Yaw);
			if (B) RaceBikes.Add(B);
		}
		if (!B) continue;
		Taken.Add(B);
		B->HostRaceStart(P, At, Yaw);
	}
	if (ADIRaceState* S = State())
	{
		S->Tracks.Reset();
		S->ResultLines.Reset();
		S->AwardLines.Reset();
		S->Agreed.Reset();
	}
	Publish(true);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] race: %d riders, %s"), Walkers.Num(), *Un(R.D.Key()));
}

void UDIRaceSubsystem::EndRace()
{
	ADIRaceState* S = State();
	const bool bBest = Best.Offer(R);
	Publish(true);
	if (!S) return;
	S->ResultLines.Reset();
	for (const DeadIronRace::Result& Re : R.Results())
	{
		const DeadIronRace::Rider& Rd = R.Riders[size_t(Re.Rider)];
		S->ResultLines.Add(Re.Place > 0 ? FString::Printf(TEXT("%d. %s  %s  (%d crash%s)"), Re.Place, *Un(Rd.Name), *Un(DeadIronRace::Race::TimeText(Re.Time)), Rd.Crashes, Rd.Crashes == 1 ? TEXT("") : TEXT("es"))
										: FString::Printf(TEXT("-  %s  didn't finish (%.0f m from point %d)"), *Un(Rd.Name), Re.Left, Re.Points + 1));
	}
	S->AwardLines.Reset();
	for (const DeadIronRace::Award& A : R.Awards()) S->AwardLines.Add(FString::Printf(TEXT("%s: %s, %s"), *Un(A.Title), *Un(R.Riders[size_t(A.Rider)].Name), *Un(A.What)));
	if (bBest) S->AwardLines.Add(TEXT("A new best time for this start and finish."));
	UWorld* W = GetWorld();
	S->DoneAt = ServerNow(W);
	for (const TWeakObjectPtr<APawn>& P : Walkers)
		if (ADIBike* B = P.IsValid() ? Cast<ADIBike>(P->GetAttachParentActor()) : nullptr) B->SetHeld(false);
	SendAt = W ? W->GetTimeSeconds() + 60.f : 0.f;
	S->ForceNetUpdate();
}

void UDIRaceSubsystem::Tick(float DeltaTime)
{
	// (The host alone: the hands are replicated components, and the race is the host's.) Every player's
	// controller gets its race hands, in a seat as on foot (the CB's pages are the controller's).
	if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client) return;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (APlayerController* PC = It->Get(); PC && !PC->FindComponentByClass<UDIRaceHands>())
		{
			UDIRaceHands* H = NewObject<UDIRaceHands>(PC, TEXT("RaceHands"));
			PC->AddInstanceComponent(H);
			H->RegisterComponent();
		}
	UWorld* W = GetWorld();
	ADIRaceState* S = State();
	if (!W || !S) return;
	// The bikes stood for the last race go home a minute after it, once nobody rides them.
	if (SendAt > 0.f && W->GetTimeSeconds() > SendAt)
	{
		if (UDIBikeSubsystem* Bikes = UDIBikeSubsystem::Get(this))
			for (const TWeakObjectPtr<ADIBike>& B : RaceBikes)
				if (B.IsValid() && !B->HasRider()) Bikes->HostSendHome(B.Get());
		RaceBikes.RemoveAll([](const TWeakObjectPtr<ADIBike>& B) { return !B.IsValid() || !B->HasRider(); });
		SendAt = RaceBikes.Num() > 0 ? W->GetTimeSeconds() + 60.f : 0.f;
	}
	if (R.At == DeadIronRace::Phase::Design || R.At == DeadIronRace::Phase::Done)
	{
		// Everyone agreed: go.
		const int32 Players = W->GetNumPlayerControllers();
		if (S->Players != Players) Publish(false);
		if (R.D.Ready() && Players > 0 && S->Agreed.Num() >= Players) StartRace();
		return;
	}
	// The race: each rider's bike.
	std::vector<DeadIronRace::Feel> Feels;
	for (int32 I = 0; I < Walkers.Num(); ++I)
	{
		DeadIronRace::Feel F;
		APawn* P = Walkers[I].Get();
		if (!P)
		{
			R.Out(I);
			Feels.push_back(F);
			continue;
		}
		const ADIBike* B = Cast<ADIBike>(P->GetAttachParentActor());
		const DeadIronSim::V3 At = DITruckFrame::FromUnreal(B ? B->GetActorLocation() : P->GetActorLocation());
		F.X = At.x;
		F.Y = At.y;
		F.Z = At.z;
		if (B)
		{
			const FDIBikeShow& Sh = B->Shown();
			F.Speed = FMath::Abs(Sh.Speed);
			F.bFront = (Sh.Touch & 1) != 0;
			F.bRear = (Sh.Touch & 2) != 0;
			F.bCrashed = Sh.bCrashed;
		}
		else
		{
			F.Speed = 0.0;
			F.bCrashed = true;   // (off it: thrown, or walking)
		}
		Feels.push_back(F);
	}
	const DeadIronRace::Phase Was = R.At;
	R.Step(DeltaTime, Feels);
	if (Was == DeadIronRace::Phase::Countdown && R.At == DeadIronRace::Phase::Running)
		for (const TWeakObjectPtr<APawn>& P : Walkers)
			if (ADIBike* B = P.IsValid() ? Cast<ADIBike>(P->GetAttachParentActor()) : nullptr) B->SetHeld(false);
	if (R.At == DeadIronRace::Phase::Done)
	{
		EndRace();
		return;
	}
	// (Twice a second: the clock and the routes so far.)
	SincePublish += DeltaTime;
	if (SincePublish >= 0.5f || Was != R.At)
	{
		SincePublish = 0.f;
		Publish(true);
	}
}

void UDIRaceSubsystem::SaveTo(TArray<uint8>& Out) const
{
	const std::string S = Best.Write();
	Out.Append(reinterpret_cast<const uint8*>(S.data()), int32(S.size()));
}

void UDIRaceSubsystem::LoadFrom(const TArray<uint8>& In)
{
	Best.Read(std::string(reinterpret_cast<const char*>(In.GetData()), size_t(In.Num())));
	Publish(false);
}

// ---- on screen ----

void UDIRaceSubsystem::DrawRace(UCanvas* Canvas, const APlayerController* PC, UFont* Font, UFont* Big)
{
	const ADIRaceState* S = PC ? ADIRaceState::Find(PC) : nullptr;
	if (!Canvas || !S || !PC->PlayerCameraManager) return;
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const DeadIronRace::Phase Ph = DeadIronRace::Phase(S->Phase);
	auto Say = [&](const FString& T, float X, float Y, const FLinearColor& C, UFont* F, bool bCentre) {
		FCanvasTextItem It(FVector2D(X, Y), FText::FromString(T), F, C);
		It.bCentreX = bCentre;
		It.bOutlined = true;
		It.OutlineColor = FLinearColor::Black;
		Canvas->DrawItem(It);
	};
	const float Now = S->ClockNow();
	const FString Me = PC->PlayerState ? PC->PlayerState->GetPlayerName() : FString();
	if (Ph == DeadIronRace::Phase::Countdown)
	{
		Say(FString::Printf(TEXT("%d"), FMath::Max(1, FMath::CeilToInt(-Now))), W * 0.5f, H * 0.35f, FLinearColor(1.f, 0.85f, 0.3f), Big, true);
		if (!S->BestLine.IsEmpty()) Say(S->BestLine, W * 0.5f, H * 0.35f + 70.f, FLinearColor::White, Font, true);
		return;
	}
	if (Ph == DeadIronRace::Phase::Running)
	{
		if (Now < 1.5f) Say(TEXT("GO"), W * 0.5f, H * 0.35f, FLinearColor(0.4f, 1.f, 0.4f), Big, true);
		// The clock and your next point.
		FString Line = FString::Printf(TEXT("Race  %s"), *Un(DeadIronRace::Race::TimeText(FMath::Max(0.f, Now))));
		const FDIRaceTrack* Mine = S->Tracks.FindByPredicate([&](const FDIRaceTrack& T) { return T.Name == Me; });
		const APawn* P = PC->GetPawn();
		if (Mine && P && !Mine->bFinished)
		{
			const bool bFinish = Mine->NextVia >= S->Via.Num();
			const FVector2D To = bFinish ? S->Finish : S->Via[Mine->NextVia];
			const DeadIronSim::V3 At = DITruckFrame::FromUnreal(P->GetActorLocation());
			const double M = FVector2D::Distance(FVector2D(At.x, At.z), To);
			const double Brg = DeadIronChart::BearingTo(At.x, At.z, To.X, To.Y);
			Line += bFinish ? FString::Printf(TEXT("    Finish: %.0f m, %03.0f deg"), M, Brg)
							: FString::Printf(TEXT("    Point %d of %d: %.0f m, %03.0f deg"), Mine->NextVia + 1, S->Via.Num(), M, Brg);
		}
		else if (Mine && Mine->bFinished)
			Line += FString::Printf(TEXT("    Finished: %s"), *Un(DeadIronRace::Race::TimeText(Mine->FinishT)));
		Say(Line, W * 0.5f, 24.f, FLinearColor(1.f, 0.9f, 0.5f), Font, true);
		// The ghost: the best run's place now, a white ring.
		if (S->Ghost.Num() > 1)
		{
			const FVector4f* A = nullptr;
			const FVector4f* B = nullptr;
			for (int32 K = 1; K < S->Ghost.Num(); ++K)
				if (S->Ghost[K].Z >= Now)
				{
					A = &S->Ghost[K - 1];
					B = &S->Ghost[K];
					break;
				}
			if (A && B)
			{
				const float F = B->Z > A->Z ? (Now - A->Z) / (B->Z - A->Z) : 1.f;
				const double Gx = A->X + (B->X - A->X) * F, Gz = A->Y + (B->Y - A->Y) * F;
				const UDITruckSubsystem* TS = UDITruckSubsystem::Get(PC);
				const double Gy = TS && TS->GetTerrain() ? TS->GetTerrain()->Height(Gx, Gz) : 0.0;
				const FVector World = DITruckFrame::ToUnreal(DeadIronSim::V3(Gx, Gy, Gz)) + FVector(0, 0, 100);
				const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
				if (FVector::DotProduct(World - Cam, PC->PlayerCameraManager->GetCameraRotation().Vector()) > 0.0)
				{
					const FVector Pr = Canvas->Project(World);
					for (int32 K = 0; K < 16; ++K)
					{
						const float A0 = K * UE_TWO_PI / 16.f, A1 = (K + 1) * UE_TWO_PI / 16.f;
						FCanvasLineItem Li(FVector2D(Pr.X + 10.f * FMath::Cos(A0), Pr.Y + 10.f * FMath::Sin(A0)), FVector2D(Pr.X + 10.f * FMath::Cos(A1), Pr.Y + 10.f * FMath::Sin(A1)));
						Li.LineThickness = 2.f;
						Li.SetColor(FLinearColor(1.f, 1.f, 1.f, 0.8f));
						Canvas->DrawItem(Li);
					}
					Say(TEXT("ghost"), Pr.X, Pr.Y + 12.f, FLinearColor(1.f, 1.f, 1.f, 0.8f), Font, true);
				}
			}
		}
		return;
	}
	// Over: the results and awards for half a minute.
	if (Ph == DeadIronRace::Phase::Done && S->ResultLines.Num() > 0 && ServerNow(PC->GetWorld()) - S->DoneAt < 30.f)
	{
		float Y = H * 0.25f;
		Say(TEXT("RESULTS"), W * 0.5f, Y, FLinearColor(1.f, 0.85f, 0.3f), Font, true);
		Y += 26.f;
		for (const FString& L : S->ResultLines)
		{
			Say(L, W * 0.5f, Y, FLinearColor::White, Font, true);
			Y += 22.f;
		}
		Y += 10.f;
		for (const FString& L : S->AwardLines)
		{
			Say(L, W * 0.5f, Y, FLinearColor(1.f, 0.9f, 0.6f), Font, true);
			Y += 22.f;
		}
		Say(TEXT("The replay is on the map's Race page."), W * 0.5f, Y + 10.f, FLinearColor(0.8f, 0.8f, 0.8f), Font, true);
	}
}

// ---- the hands ----

UDIRaceHands::UDIRaceHands() { SetIsReplicatedByDefault(true); }
UDIRaceHands* UDIRaceHands::Of(const APlayerController* PC) { return PC ? PC->FindComponentByClass<UDIRaceHands>() : nullptr; }

APawn* UDIRaceHands::AtSet()
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	APawn* Who = PC ? PC->GetPawn() : nullptr;
	const UDIDirectorSubsystem* Director = UDIDirectorSubsystem::Get(this);
	// (At a CB: in any truck's seat, or by the shed's set. The host checks, as for every other hand.)
	if (!Who || !Director || !Director->AtSet(Who))
	{
		ClientSaid(TEXT("You need to be at a CB for that: in a cab, or by the shed's set."));
		return nullptr;
	}
	return Who;
}

void UDIRaceHands::ServerSetPoint_Implementation(int32 What, float X, float Z)
{
	APawn* Who = AtSet();
	if (!Who) return;
	FString S;
	if (UDIRaceSubsystem* R = UDIRaceSubsystem::Get(this)) R->HostSetPoint(Who, What, X, Z, S);
	ClientSaid(S);
}
void UDIRaceHands::ServerClear_Implementation()
{
	APawn* Who = AtSet();
	if (!Who) return;
	FString S;
	if (UDIRaceSubsystem* R = UDIRaceSubsystem::Get(this)) R->HostClear(Who, S);
	ClientSaid(S);
}
void UDIRaceHands::ServerAgree_Implementation(bool bYes)
{
	APawn* Who = AtSet();
	if (!Who) return;
	FString S;
	if (UDIRaceSubsystem* R = UDIRaceSubsystem::Get(this)) R->HostAgree(Who, bYes, S);
	ClientSaid(S);
}
void UDIRaceHands::ServerAbandon_Implementation()
{
	FString S;
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (UDIRaceSubsystem* R = UDIRaceSubsystem::Get(this)) R->HostAbandon(PC ? PC->GetPawn() : nullptr, S);
	ClientSaid(S);
}
void UDIRaceHands::ClientSaid_Implementation(const FString& S) { Said = S; }
