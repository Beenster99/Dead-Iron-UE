#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Sim/V3/Pilot.h"

#include "DeadIron.h"
#include "Contracts/DIContractSubsystem.h"
#include "Diagnosis/DIClipboard.h"
#include "Diagnosis/DIDiagnosisBoardView.h"
#include "Diagnosis/DIDiagnosisHands.h"
#include "Diagnosis/DIDiagnosisState.h"
#include "Diagnosis/DIDiagnosisTest.h"
#include "Engine/World.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixSubsystem.h"
#include "GameFramework/PlayerState.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Game/DISaveGames.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"

using namespace DeadIronDiagnosis;

const FName UDIDiagnosisSubsystem::BoardTag(TEXT("DIDiagnosisBoard"));
const FName UDIDiagnosisSubsystem::ClipboardKind(TEXT("clipboard"));

namespace DIDiagnosisDetail
{
// The painted bays (Docs/Shed.md "Bays and pit"): 3 m wide side by side, numbered 1 to 4 left to right as you
// walk in (Tools/shed/bays.py, PR #320): bay 2 is the truck bay (the actor tagged DITruckBay, her nose out of
// the shed) over the pit; bay 1 on its right as it faces (east), 3 and 4 on its left (west).
const float DiagBayWidth = 300.f, DiagBayLength = 1300.f;
const FName DiagTruckBayTag(TEXT("DITruckBay"));

FString DiagUtf(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
std::string DiagU8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
} // namespace DIDiagnosisDetail
using namespace DIDiagnosisDetail;

UDIDiagnosisSubsystem* UDIDiagnosisSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDIDiagnosisSubsystem>() : nullptr;
}

const Charts& UDIDiagnosisSubsystem::Charts()
{
	static DeadIronDiagnosis::Charts C;
	static bool bLoaded = false;
	if (bLoaded) return C;
	bLoaded = true;
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Diagnosis"));
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.json")), true, false);
	Files.Sort();
	std::vector<std::string> Errors;
	for (const FString& F : Files)
	{
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *(Dir / F))) C.AddText(DiagU8(F), DiagU8(Text), Errors);
	}
	C.Finish(Errors);
	for (const std::string& E : Errors)
	{
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] diagnosis: %s"), *DiagUtf(E));
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] diagnosis: %d chart file(s) from %s: %d symptoms, %d checks, %d suspects"), Files.Num(), *Dir,
		int32(C.Symptoms.size()), int32(C.Checks.size()), int32(C.Suspects.size()));
	return C;
}

void UDIDiagnosisSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Charts();
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	// The save: the board's own text (Sim/Diagnosis/Board.h Save).
	UDISaveGames::RegisterSection(TEXT("diagnosis"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDIDiagnosisSubsystem* Sub = Get(W))
			{
				const FTCHARToUTF8 T(*Sub->HostSaveText());
				Bytes.Append(reinterpret_cast<const uint8*>(T.Get()), T.Length());
			}
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDIDiagnosisSubsystem* Sub = Get(W))
			{
				const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
				Sub->HostLoad(FString(T.Length(), T.Get()));
			}
		});
}

void UDIDiagnosisSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client)
	{
		SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
		for (TActorIterator<AActor> It(&InWorld); It; ++It) Arrived.Add(*It);
		// (D6) The "find what's wrong" contracts' goal (Data/Director "diagnose"): her card has found a fault she has.
		if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(&InWorld))
		{
			TWeakObjectPtr<UDIDiagnosisSubsystem> Self(this);
			TWeakObjectPtr<UDIContractSubsystem> ConW(Con);
			Con->SetCustomFacts(DiagnosedKey(), [Self, ConW](const DeadIronContracts::Contract&, const DeadIronContracts::Goal& G) {
				const ADITruck* T = ConW.IsValid() ? ConW->HostTruckOf(FString(UTF8_TO_TCHAR(G.Who.c_str()))) : nullptr;
				return Self.IsValid() && T && Self->HostDiagnosed(T);
			});
		}
	}
	ADIDiagnosisTest::StartIfAsked(&InWorld);
}

bool UDIDiagnosisSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDIDiagnosisSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

TStatId UDIDiagnosisSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIDiagnosisSubsystem, STATGROUP_Tickables); }

bool UDIDiagnosisSubsystem::IsHost() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() != NM_Client;
}

void UDIDiagnosisSubsystem::FindState()
{
	if (State) return;
	UWorld* World = GetWorld();
	for (TActorIterator<ADIDiagnosisState> It(World); It; ++It)
	{
		State = *It;
		return;
	}
	if (!IsHost()) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.ObjectFlags |= RF_Transient;
	State = World->SpawnActor<ADIDiagnosisState>(ADIDiagnosisState::StaticClass(), FTransform::Identity, P);
	bDirty = true;
}

const TArray<TWeakObjectPtr<AActor>>& UDIDiagnosisSubsystem::Boards()
{
	UWorld* W = GetWorld();
	BoardList.RemoveAll([](const TWeakObjectPtr<AActor>& A) { return !A.IsValid(); });
	// (Looked for again every 2 s while there are none: a guest's level may still be arriving.)
	if (W && BoardList.Num() == 0 && (BoardsLookedAt < 0.0 || W->GetTimeSeconds() - BoardsLookedAt > 2.0))
	{
		BoardsLookedAt = W->GetTimeSeconds();
		for (TActorIterator<AActor> It(W); It; ++It)
			if (It->ActorHasTag(BoardTag)) BoardList.Add(*It);
	}
	return BoardList;
}

void UDIDiagnosisSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W) return;
	FindState();
	if (IsHost())
	{
		// Hands for every player who arrived (a tick after they're spawned).
		if (Arrived.Num() > 0)
		{
			TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
			Arrived.Reset();
			for (const TWeakObjectPtr<AActor>& A : Now)
			{
				ADICharacter* P = Cast<ADICharacter>(A.Get());
				if (!P || P->FindComponentByClass<UDIDiagnosisHands>()) continue;
				UDIDiagnosisHands* H = NewObject<UDIDiagnosisHands>(P, TEXT("DiagnosisHands"));
				P->AddInstanceComponent(H);
				H->RegisterComponent();
			}
		}
		// The trucks' names (a guest's copies of them have names of their own).
		SinceTrucks += DeltaTime;
		if (State && SinceTrucks > 1.f)
		{
			SinceTrucks = 0.f;
			TArray<FDIDiagnosisTruckNet> Now;
			if (const UDITruckSubsystem* TS = UDITruckSubsystem::Get(this))
				for (ADITruck* T : TS->AllTrucks())
					if (IsValid(T))
					{
						FDIDiagnosisTruckNet N;
						N.Truck = T;
						N.Key = T->GetName();
						Now.Add(N);
					}
			if (Now != State->Trucks) State->Trucks = Now;
		}
		HostHangClipboard();
		HostWatchCranks(DeltaTime);
		if (bDirty) HostPublish();
	}
	ReadShown();
	// The writing on the whiteboard: one view on each board, on every machine that draws.
	SinceViews += DeltaTime;
	if (SinceViews >= 1.f && W->GetNetMode() != NM_DedicatedServer)
	{
		SinceViews = 0.f;
		for (const TWeakObjectPtr<AActor>& B : Boards())
			if (B.IsValid() && !ADIDiagnosisBoardView::Of(B.Get()))
			{
				FActorSpawnParameters P;
				P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				P.ObjectFlags |= RF_Transient;
				ADIDiagnosisBoardView* V = W->SpawnActor<ADIDiagnosisBoardView>(ADIDiagnosisBoardView::StaticClass(), FTransform::Identity, P);
				if (V && !V->Hang(B.Get())) V->Destroy();
			}
	}
}

void UDIDiagnosisSubsystem::ReadShown()
{
	if (IsHost()) return;   // (the host's is its own: HostPublish)
	if (!State || State->Revision == ReadRevision) return;
	ReadRevision = State->Revision;
	DeadIronDiagnosis::Board B;
	if (B.Load(DiagU8(State->Text)))
	{
		Shown = MoveTemp(B);
		++ShownRevision;
	}
}

void UDIDiagnosisSubsystem::HostPublish()
{
	bDirty = false;
	Shown = Hosted;
	++ShownRevision;
	ReadRevision = ShownRevision;
	if (!State) return;
	State->Text = DiagUtf(Hosted.Save());
	++State->Revision;
}

bool UDIDiagnosisSubsystem::HostApply(const FString& Line, const FString& Who, FString* Why)
{
	if (!IsHost()) return false;
	std::vector<std::string> W = Words(DiagU8(Line));
	const std::string Op = Lower(W[0]);
	// The host writes who answered and when (a player's machine can't say a test wrote it).
	const std::string Name = DiagU8(Who.IsEmpty() ? FString(TEXT("someone")) : Who);
	const std::string At = std::to_string(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
	if (Op == "answer")
	{
		W.resize(7);
		W[4] = Name;
		W[5] = "0";
		W[6] = At;
	}
	else if (Op == "fixed")
	{
		W.resize(5);
		W[3] = Name;
		W[4] = At;
	}
	std::string Err;
	if (!Hosted.Apply(Command(W), &Charts(), &Err))
	{
		if (Why) *Why = DiagUtf(Err);
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] diagnosis: %s's '%s' refused: %s"), *Who, *Line.Replace(TEXT("\t"), TEXT(" ")), *DiagUtf(Err));
		return false;
	}
	UE_LOG(LogDeadIron, Log, TEXT("DI DIAG: %s: %s"), *Who, *DiagUtf(Command(W)).Replace(TEXT("\t"), TEXT(" ")));
	bDirty = true;
	return true;
}

bool UDIDiagnosisSubsystem::HostTestAnswer(const ADITruck* Truck, const FString& CheckId, const FString& AnswerId, const FString& Who)
{
	if (!IsHost() || !Truck) return false;
	const BoardCard* B = Hosted.CardOf(DiagU8(KeyOf(Truck)));
	const Check* Ch = Charts().CheckById(DiagU8(CheckId));
	if (!B || B->K.Symptom.empty() || !Ch || !Ch->AnswerById(DiagU8(AnswerId))) return false;
	// (Only a check the card can use: one asked on her chart for what she does.)
	bool bOnChart = false;
	const Vehicle V = VehicleOf(Truck);
	for (const Suspect* S : Charts().SuspectsFor(B->K.Symptom, V))
	{
		auto It = S->Expect.find(Lower(Ch->Id));
		if (It != S->Expect.end() || S->ShowsAt(*Ch)) bOnChart = true;
	}
	if (!bOnChart || !NeedsHold(Ch->Needs, V)) return false;
	const Given* Was = B->K.AnswerTo(Ch->Id);
	if (Was && Was->bByTest && Lower(Was->Answer) == Lower(DiagU8(AnswerId))) return false;   // (the same again: nothing new)
	const std::string Line = Command({"answer", B->Truck, Ch->Id, DiagU8(AnswerId), DiagU8(Who), "1", std::to_string(GetWorld()->GetTimeSeconds())});
	std::string Err;
	if (!Hosted.Apply(Line, &Charts(), &Err)) return false;
	UE_LOG(LogDeadIron, Log, TEXT("DI DIAG: test by %s on %s: %s = %s"), *Who, *KeyOf(Truck), *CheckId, *AnswerId);
	bDirty = true;
	return true;
}

namespace DIDiagnosisDetail
{
// A truck as the recorder reads her: her kind's numbers and her live state (host). False if she has no sim yet.
bool DiagBench(ADITruck* Truck, Bench& Out)
{
	const UDIFixComponent* F = Truck ? Truck->FindComponentByClass<UDIFixComponent>() : nullptr;
	const DeadIronSim::TruckSim* S = Truck ? Truck->Sim() : nullptr;
	const DeadIronSim::TruckState* T = Truck ? Truck->SimState() : nullptr;
	const FDIKindFix* KF = F ? F->KindFix() : nullptr;
	const DeadIronFix::FixState* FS = F ? F->HostFixState() : nullptr;
	if (!S || !T || !KF || !FS) return false;
	Out.Spec = &S->Spec();
	// Her own kind's sim, for the tests that run her a moment on the bench (the stop lever, cranking). The
	// subsystem keeps it; the bench only borrows it. (0.13.0 playtest crash: left empty, working her stop
	// lever stepped a null sim.)
	Out.Sim = std::shared_ptr<DeadIronSim::TruckSim>(const_cast<DeadIronSim::TruckSim*>(S), [](DeadIronSim::TruckSim*) {});
	Out.Fix = &KF->Spec;
	Out.T = *T;
	Out.F = *FS;
	return true;
}
} // namespace DIDiagnosisDetail

int32 UDIDiagnosisSubsystem::HostSparkSeen(ADITruck* Truck)
{
	Bench B;
	return IsHost() && DIDiagnosisDetail::DiagBench(Truck, B) ? int32(DeadIronDiagnosis::SparkSeen(B)) : -1;
}

void UDIDiagnosisSubsystem::HostWrite(ADITruck* Truck, const std::vector<Recorded>& R, const FString& Who)
{
	for (const Recorded& Rc : R) HostTestAnswer(Truck, DiagUtf(Rc.Check), DiagUtf(Rc.Answer), Who);
}

void UDIDiagnosisSubsystem::HostLookedAt(ADITruck* Truck, const FString& Place, const FString& Who)
{
	if (!IsHost() || !CardOf(Truck)) return;
	Bench B;
	if (!DiagBench(Truck, B)) return;
	if (Place.StartsWith(TEXT("tyre")))
	{
		// The gauge on every wheel of hers in turn, then the worst of them.
		FTruckTests& Te = Tests.FindOrAdd(Truck);
		Te.Tyres.Add(FCString::Atoi(*Place.Mid(4)));
		// (The pump's gauge on a tyre a moment: whether it holds what it's pumped to.)
		HostWrite(Truck, ReadAt("check:pump-hold", B), Who);
		if (B.T.Wheels.empty() || Te.Tyres.Num() < int32(B.T.Wheels.size())) return;
		Te.Tyres.Reset();
		HostWrite(Truck, ReadAt("tyres", B), Who);
		return;
	}
	if (Place == TEXT("terminals")) HostMeterOn(Truck);
	HostWrite(Truck, ReadAt(DiagU8(Place), B), Who);
}

void UDIDiagnosisSubsystem::HostBled(ADITruck* Truck, uint8 Bleed, const FString& Who)
{
	if (!IsHost() || !CardOf(Truck)) return;
	HostWrite(Truck, {Bled(DeadIronFix::EBleed(Bleed))}, Who);
}

void UDIDiagnosisSubsystem::HostPartOut(ADITruck* Truck, const FString& Slot, bool bFouled, bool bBurnt, const FString& Who)
{
	if (!IsHost() || !Truck || !Truck->Sim()) return;
	std::vector<Recorded> R;
	// (Watched whether she has a card or not: the plugs that came out before the card was begun still count.)
	if (!Tests.FindOrAdd(Truck).Plugs.Out(Truck->Sim()->Spec(), DiagU8(Slot), bFouled, bBurnt, R)) return;
	if (CardOf(Truck)) HostWrite(Truck, R, Who);
}

void UDIDiagnosisSubsystem::HostEnginePartOut(ADITruck* Truck, const FString& Slot, const TMap<FString, float>& Faults, const FString& Who)
{
	if (!IsHost() || !Truck || !Truck->Sim()) return;
	std::vector<Recorded> R;
	const auto FaultOf = [&Faults](const char* Name) -> double {
		const float* V = Faults.Find(DiagUtf(Name));
		return V ? double(*V) : 0.0;
	};
	if (!Tests.FindOrAdd(Truck).EngineParts.Out(Truck->Sim()->Spec(), DiagU8(Slot), FaultOf, R)) return;
	if (CardOf(Truck)) HostWrite(Truck, R, Who);
}

bool UDIDiagnosisSubsystem::HostDiagnosed(const ADITruck* Truck) const
{
	const BoardCard* B = CardOf(Truck);
	if (!B || B->K.Symptom.empty()) return false;
	const CardView View = Evaluate(Charts(), B->K, VehicleOf(Truck));
	if (View.State != ECardState::Found || !View.Found) return false;
	// (The contract's own check, not the board's: the board never reads her faults. A wrong answer earns nothing.)
	const UDIFixComponent* F = Truck->FindComponentByClass<UDIFixComponent>();
	return F && F->HostFaults().Contains(DiagUtf(View.Found->Fault));
}

void UDIDiagnosisSubsystem::HostMeterOn(ADITruck* Truck)
{
	if (IsHost() && Truck) Tests.FindOrAdd(Truck).MeterAt = GetWorld()->GetTimeSeconds();
}

void UDIDiagnosisSubsystem::HostWatchCranks(float Dt)
{
	const UDITruckSubsystem* TS = UDITruckSubsystem::Get(this);
	if (!TS) return;
	const double Now = GetWorld()->GetTimeSeconds();
	for (ADITruck* T : TS->AllTrucks())
	{
		const DeadIronSim::TruckState* S = IsValid(T) ? T->SimState() : nullptr;
		if (!S || !T->Sim()) continue;
		FTruckTests* Te = Tests.Find(T);
		if (!Te && !S->Starter) continue;
		if (!Te) Te = &Tests.Add(T);
		const UDIFixComponent* F = T->FindComponentByClass<UDIFixComponent>();
		const FDIKindFix* KF = F ? F->KindFix() : nullptr;
		if (!KF) continue;
		// (The meter counts as on her terminals while someone looked at it within the last second and a half.)
		std::vector<Recorded> R;
		const APlayerState* PS = T->GetPlayerState();
		const FString Driver = PS ? PS->GetPlayerName() : FString(TEXT("the driver"));
		// Her driving tests, done for real at her wheel (Recorder.h DriveWatch): only while she has a card.
		if (CardOf(T))
		{
			Bench B;
			if (DiagBench(T, B))
			{
				std::vector<Recorded> Dr;
				Te->Drive.Step(B, Dt, Dr);
				if (!Dr.empty()) HostWrite(T, Dr, Driver);
			}
		}
		if (!Te->Crank.Step(T->Sim()->Spec(), KF->Spec, *S, S->Starter, Now - Te->MeterAt < 1.5, Dt, R)) continue;
		// Cranked with a plug or injector out of her: what came out of the hole (cylinder-water).
		bool bOpen = false;
		for (int32 c = 0; c < 16 && !bOpen; c++)
			for (const char* Stem : {"plug", "glow", "injector"})
				bOpen = bOpen || S->IsGone((std::string(Stem) + std::to_string(c)).c_str());
		if (bOpen)
		{
			Bench B;
			if (DiagBench(T, B))
			{
				const std::vector<Recorded> W = ReadAt("check:cylinder-water", B);
				R.insert(R.end(), W.begin(), W.end());
			}
		}
		if (CardOf(T)) HostWrite(T, R, Driver);
	}
	for (auto It = Tests.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
}

FString UDIDiagnosisSubsystem::HostSaveText() const { return DiagUtf(Hosted.Save()); }

void UDIDiagnosisSubsystem::HostLoad(const FString& Text)
{
	DeadIronDiagnosis::Board B;
	if (!B.Load(DiagU8(Text))) return;
	Hosted = MoveTemp(B);
	bDirty = true;
}

void UDIDiagnosisSubsystem::HostHangClipboard()
{
	// No clipboard hangs by the board any more (the person, 2026-12-03: "remove the clipboard called job
	// card on the wall next to the fault finder"): none is hung, and one from an older saved game goes.
	for (TActorIterator<ADIClipboard> It(GetWorld()); It; ++It)
		if (!It->Holder()) It->Destroy();
}

bool UDIDiagnosisSubsystem::BayCentre(int32 Bay, FVector& At, FVector& Along) const
{
	UWorld* W = GetWorld();
	if (!W || Bay < 1 || Bay > DeadIronDiagnosis::Board::Bays) return false;
	for (TActorIterator<AActor> It(W); It; ++It)
		if (It->ActorHasTag(DiagTruckBayTag))
		{
			const FRotator R(0.f, It->GetActorRotation().Yaw, 0.f);
			Along = R.Vector();
			const FVector Right = FRotationMatrix(R).GetUnitAxis(EAxis::Y);
			At = It->GetActorLocation() + Right * ((2 - Bay) * DiagBayWidth);
			return true;
		}
	return false;
}

int32 UDIDiagnosisSubsystem::BayOf(const ADITruck* Truck) const
{
	if (!Truck) return 0;
	const FVector P = Truck->GetActorLocation();
	for (int32 Bay = 1; Bay <= DeadIronDiagnosis::Board::Bays; ++Bay)
	{
		FVector At, Along;
		if (!BayCentre(Bay, At, Along)) return 0;
		const FVector D = P - At;
		const FVector Across = FVector::CrossProduct(FVector::UpVector, Along);
		if (FMath::Abs(FVector::DotProduct(D, Across)) < 0.5f * DiagBayWidth && FMath::Abs(FVector::DotProduct(D, Along)) < 0.5f * DiagBayLength && FMath::Abs(D.Z) < 400.f)
			return Bay;
	}
	return 0;
}

ADITruck* UDIDiagnosisSubsystem::TruckInBay(int32 Bay) const
{
	FVector At, Along;
	if (!BayCentre(Bay, At, Along)) return nullptr;
	const UDITruckSubsystem* TS = UDITruckSubsystem::Get(this);
	ADITruck* Best = nullptr;
	float BestD = 1e9f;
	if (TS)
		for (ADITruck* T : TS->AllTrucks())
			if (IsValid(T) && BayOf(T) == Bay)
			{
				const float D = float(FVector::Dist2D(T->GetActorLocation(), At));
				if (D < BestD)
				{
					BestD = D;
					Best = T;
				}
			}
	return Best;
}

ADITruck* UDIDiagnosisSubsystem::TruckNear(const FVector& At, float Cm) const
{
	const UDITruckSubsystem* TS = UDITruckSubsystem::Get(this);
	ADITruck* Best = nullptr;
	float BestD = Cm;
	if (TS)
		for (ADITruck* T : TS->AllTrucks())
		{
			if (!IsValid(T)) continue;
			FVector Mid, Half;
			T->GetActorBounds(true, Mid, Half);
			// (From her nearest side, not her middle: a long truck's cab is a way from it.)
			const FVector Off = At - Mid;
			const FVector Near = Mid + FVector(FMath::Clamp(Off.X, -Half.X, Half.X), FMath::Clamp(Off.Y, -Half.Y, Half.Y), FMath::Clamp(Off.Z, -Half.Z, Half.Z));
			const float D = float(FVector::Dist(Near, At));
			if (D < BestD)
			{
				BestD = D;
				Best = T;
			}
		}
	return Best;
}

FString UDIDiagnosisSubsystem::KeyOf(const ADITruck* Truck) const
{
	if (!Truck) return FString();
	if (IsHost()) return Truck->GetName();
	if (State)
		for (const FDIDiagnosisTruckNet& N : State->Trucks)
			if (N.Truck == Truck) return N.Key;
	return FString();
}

ADITruck* UDIDiagnosisSubsystem::TruckOf(const FString& Key) const
{
	if (Key.IsEmpty()) return nullptr;
	if (State)
		for (const FDIDiagnosisTruckNet& N : State->Trucks)
			if (N.Key == Key && IsValid(N.Truck)) return N.Truck;
	if (IsHost())
		if (const UDITruckSubsystem* TS = UDITruckSubsystem::Get(this))
			for (ADITruck* T : TS->AllTrucks())
				if (IsValid(T) && T->GetName() == Key) return T;
	return nullptr;
}

Vehicle UDIDiagnosisSubsystem::VehicleOf(const ADITruck* Truck)
{
	Vehicle V;
	if (!Truck) return V;
	V.Kind = DiagU8(Truck->Kind.ToString().ToLower());
	if (const DeadIronSim::TruckSim* S = Truck->Sim()) V.Spec = &S->Spec();
	if (const UDIVehicleUpgradeSubsystem* U = UDIVehicleUpgradeSubsystem::Get(Truck))
		for (const auto& F : U->FittedOn(Truck)) V.Upgrades.push_back(F.first);
	// (V3 M7b) The Surveyor III's air-assisted brakes: the board's air checks.
	if (const DeadIronV3::Variant* P = Truck->Pilot()) V.bAirBrakes = P->bMech;
	return V;
}

FString UDIDiagnosisSubsystem::TitleOf(const ADITruck* Truck)
{
	if (!Truck) return FString();
	FString K = Truck->Kind.ToString();
	if (K.Len() > 0) K = K.Left(1).ToUpper() + K.Mid(1);
	return FString::Printf(TEXT("the %s"), *K);
}

ManualRef UDIDiagnosisSubsystem::ManualPage(const ADITruck* Truck, const std::string& Fault)
{
	if (!Truck || Fault.empty()) return ManualRef();
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Manuals") / Truck->Kind.ToString().ToLower() / TEXT("pages.json"));
	// (Read once a fault: the books don't change while the game runs.)
	static TMap<FString, ManualRef> Read;
	const FString Key = Path + TEXT("|") + DiagUtf(Fault);
	if (const ManualRef* M = Read.Find(Key)) return *M;
	const ManualRef M = DeadIronDiagnosis::ManualFor(DiagU8(Path), Fault);
	Read.Add(Key, M);
	return M;
}

FDIFlowSheet UDIDiagnosisSubsystem::SheetOf(const ADITruck* Truck, bool bBoard) const
{
	FDIFlowSheet S;
	S.Head = bBoard ? TEXT("FAULT FINDING") : TEXT("JOB CARD");
	if (bBoard) S.Bay = FString::Printf(TEXT("BAY %d"), Board().Bay);
	if (!Truck)
	{
		S.Title = bBoard ? FString::Printf(TEXT("BAY %d: NO TRUCK"), Board().Bay) : FString(TEXT("NO TRUCK"));
		S.Message = bBoard ? TEXT("Bring a truck into the bay's painted lines, or pick another bay on the board.") : TEXT("The truck isn't here any more.");
		return S;
	}
	const BoardCard* Card = CardOf(Truck);
	if (!Card || Card->K.Symptom.empty())
	{
		S.Title = (TitleOf(Truck) + TEXT(": what does she do?")).ToUpper();
		S.Message = TEXT("Pick what she does on the board to start her card: it asks the tests that tell its causes apart, one at a time.");
		return S;
	}
	const DeadIronDiagnosis::Charts& C = Charts();
	const Vehicle V = VehicleOf(Truck);
	const Symptom* Sy = C.SymptomById(Card->K.Symptom);
	S.Title = (TitleOf(Truck) + TEXT(": ") + (Sy ? DiagUtf(Sy->Title) : DiagUtf(Card->K.Symptom))).ToUpper();
	const CardView View = Evaluate(C, Card->K, V);
	const Suspect* Named = View.State == ECardState::Found ? View.Found : View.State == ECardState::Nothing ? View.Likely : nullptr;
	if (Named)
	{
		S.Fault = Named->Fault;
		S.Manual = ManualPage(Truck, Named->Fault);
		if (S.Manual.Page > 0 && S.Manual.Book.empty()) S.Manual.Book = DiagU8(TitleOf(Truck).Mid(4) + TEXT(" workshop manual"));
	}
	S.Flow = BuildFlow(C, Card->K, V, S.Manual.Page > 0 ? &S.Manual : nullptr);
	return S;
}

const BoardCard* UDIDiagnosisSubsystem::CardOf(const ADITruck* Truck) const
{
	const FString Key = KeyOf(Truck);
	return Key.IsEmpty() ? nullptr : Shown.CardOf(DiagU8(Key));
}
