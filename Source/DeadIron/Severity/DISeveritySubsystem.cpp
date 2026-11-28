#include "Severity/DISeveritySubsystem.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixSubsystem.h"
#include "Game/DICharacter.h"
#include "Game/DISaveGames.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Misc/Paths.h"
#include "Severity/DISeverityComponent.h"
#include "Severity/DIRecceTest.h"
#include "Severity/DISeverityHands.h"
#include "Severity/SDIReportsPage.h"
#include "Sim/Fix/FixSpec.h"
#include "Sim/Fix/Service.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DIPartShapes.h"

// The contract core's purse (stage C0, thread "Contract system") and the noticeboard's pages: used once
// they are in the game, so this builds before and after they land.
#if __has_include("Contracts/DIContractSubsystem.h")
#include "Contracts/DIContractSubsystem.h"
#define DI_SEVERITY_PURSE 1
#else
#define DI_SEVERITY_PURSE 0
#endif
#if __has_include("Shed/DIBoardPages.h")
#include "Shed/DIBoardPages.h"
#define DI_SEVERITY_PAGE 1
#else
#define DI_SEVERITY_PAGE 0
#endif

UDISeveritySubsystem* UDISeveritySubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDISeveritySubsystem>() : nullptr;
}

bool UDISeveritySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDISeveritySubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDISeveritySubsystem, STATGROUP_Tickables); }

void UDISeveritySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	std::string Err;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Severity/severity.json"));
	if (!Tu.LoadFile(TCHAR_TO_UTF8(*Path), &Err)) UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] severity: %s"), UTF8_TO_TCHAR(Err.c_str()));
	// The jobs and their reports, in the host's save (section "severity").
	static bool bSection = false;
	if (!bSection)
	{
		bSection = true;
		UDISaveGames::RegisterSection(TEXT("severity"),
			[](UWorld* W, TArray<uint8>& Out) { if (UDISeveritySubsystem* S = Get(W)) S->SaveTo(Out); },
			[](UWorld* W, const TArray<uint8>& In) { if (UDISeveritySubsystem* S = Get(W)) S->LoadFrom(In); });
	}
#if DI_SEVERITY_PAGE
	// The board's Reports page (after the contracts, before the upgrades: Docs/Severity.md).
	static bool bPage = false;
	if (!bPage)
	{
		bPage = true;
		DIBoardPages::Register({TEXT("reports"), FText::FromString(TEXT("Reports")), 25, [](UDINoticeboardHands* Hands) { return SDIReportsPage::Make(Hands); }});
	}
#endif
}

void UDISeveritySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<AActor> It(&InWorld); It; ++It) Arrived.Add(*It);
	ADIRecceTest::StartIfAsked(&InWorld);
}

void UDISeveritySubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDISeveritySubsystem::FitOut(AActor* A)
{
	if (ADITruck* T = Cast<ADITruck>(A))
	{
		if (!T->Sim() || T->IsTrailer() || UDISeverityComponent::Of(T)) return;
		UDISeverityComponent* C = NewObject<UDISeverityComponent>(T, TEXT("Severity"));
		T->AddInstanceComponent(C);
		C->RegisterComponent();
	}
	else if (ADICharacter* P = Cast<ADICharacter>(A))
	{
		if (P->FindComponentByClass<UDISeverityHands>()) return;
		UDISeverityHands* H = NewObject<UDISeverityHands>(P, TEXT("SeverityHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

std::string UDISeveritySubsystem::KeyOf(const ADITruck* Truck) { return Truck ? std::string(TCHAR_TO_UTF8(*Truck->GetName())) : std::string(); }

bool UDISeveritySubsystem::SubjectOf(ADITruck* Truck, DeadIronSeverity::Subject& Out) const
{
	UDIFixComponent* Fix = Truck ? Truck->FindComponentByClass<UDIFixComponent>() : nullptr;
	const FDIKindFix* K = Fix ? Fix->KindFix() : nullptr;
	if (!Fix || !K || !Fix->HostReady() || !Truck->SimState()) return false;
	Out.T = Truck->SimState();
	Out.F = Fix->HostFixState();
	Out.S = &K->Spec;
	Out.Reg = DIPartShapes::RegisterOf(Truck->Kind);
	return Out.F != nullptr;
}

TArray<ADITruck*> UDISeveritySubsystem::Jobs() const
{
	TArray<ADITruck*> Out;
	// (The host's order; a guest's, every truck that is a job, by name.)
	for (const TWeakObjectPtr<ADITruck>& T : Order)
		if (ADITruck* Tr = T.Get(); Tr && UDISeverityComponent::Of(Tr) && UDISeverityComponent::Of(Tr)->IsJob()) Out.Add(Tr);
	if (const UWorld* W = GetWorld(); W && W->GetNetMode() == NM_Client)
	{
		for (TActorIterator<ADITruck> It(const_cast<UWorld*>(W)); It; ++It)
			if (const UDISeverityComponent* C = UDISeverityComponent::Of(*It); C && C->IsJob()) Out.AddUnique(*It);
		Out.Sort([](const ADITruck& A, const ADITruck& B) { return UDISeverityComponent::Of(&A)->Name() < UDISeverityComponent::Of(&B)->Name(); });
	}
	return Out;
}

bool UDISeveritySubsystem::HostMakeJob(ADITruck* Truck, int32 Cls, double Seed, const FString& Name)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || !IsValid(Truck) || Truck->IsTrailer() || !Truck->FindComponentByClass<UDIFixComponent>()) return false;
	FitOut(Truck);
	FPending P{Truck, FMath::Clamp(Cls, 0, 4), Seed, Name.IsEmpty() ? Truck->GetName() : Name};
	if (!Deal(P)) Pending.Add(P);
	return true;
}

bool UDISeveritySubsystem::Deal(const FPending& P)
{
	ADITruck* T = P.Truck.Get();
	UDISeverityComponent* C = UDISeverityComponent::Of(T);
	DeadIronSeverity::Subject Of;
	if (!C || !SubjectOf(T, Of)) return false;
	const DeadIronSeverity::Found At = DeadIronSeverity::DealClass(Of, P.Cls, P.Seed, Tu);
	Book.Forget(KeyOf(T));
	C->HostSetJob(P.Name, At);
	Order.Remove(T);
	Order.Add(T);
	if (UDIFixComponent* Fix = T->FindComponentByClass<UDIFixComponent>()) Fix->HostRepublish();
	Rev++;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] severity: %s is a job, '%s', class %d (asked %d) at (%.0f, %.0f): %s"), *T->GetName(), *P.Name, At.Cls, P.Cls, At.X, At.Z,
		   *T->FindComponentByClass<UDIFixComponent>()->HostFaultsText());
	return true;
}

int32 UDISeveritySubsystem::HostClassNow(ADITruck* Truck) const
{
	DeadIronSeverity::Subject Of;
	return SubjectOf(Truck, Of) ? DeadIronSeverity::SeverityOf(Of, Tu) : 0;
}

int32 UDISeveritySubsystem::HostClassFound(ADITruck* Truck) const
{
	const UDISeverityComponent* C = UDISeverityComponent::Of(Truck);
	return C && C->IsJob() ? C->At.Cls : 0;
}

bool UDISeveritySubsystem::HostReport(ADITruck* Truck, int32 Cls, APawn* By, FString* Why)
{
	UDISeverityComponent* C = UDISeverityComponent::Of(Truck);
	const DeadIronSim::TruckState* S = Truck ? Truck->SimState() : nullptr;
	if (!C || !S || !C->IsJob())
	{
		if (Why) *Why = TEXT("Nobody has found her yet");
		return false;
	}
	const APlayerState* PS = By ? By->GetPlayerState() : nullptr;
	const FString Who = PS ? PS->GetPlayerName() : (By ? By->GetName() : FString(TEXT("someone")));
	std::string W;
	if (!Book.Report(KeyOf(Truck), *S, C->At, Cls, TCHAR_TO_UTF8(*Who), Tu, &W))
	{
		if (Why) *Why = UTF8_TO_TCHAR(W.c_str());
		return false;
	}
	C->HostSetReport(Cls, Who);
	Rev++;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] severity: %s reports %s ('%s') as class %d"), *Who, *Truck->GetName(), *C->Name(), Cls);
	return true;
}

bool UDISeveritySubsystem::HostGoodReport(ADITruck* Truck) const
{
	const UDISeverityComponent* C = UDISeverityComponent::Of(Truck);
	return C && C->IsJob() && Book.Good(KeyOf(Truck), C->At);
}

bool UDISeveritySubsystem::HostPayIfGood(ADITruck* Truck)
{
	UDISeverityComponent* C = UDISeverityComponent::Of(Truck);
	if (!C || C->ReportPaid() || !HostGoodReport(Truck)) return false;
	C->HostSetPaid();
	Rev++;
	const FString Label = FString::Printf(TEXT("A good report: %s"), *C->Name());
#if DI_SEVERITY_PURSE
	if (UDIContractSubsystem* Purse = UDIContractSubsystem::Get(this)) Purse->HostAward(FString::Printf(TEXT("scouted:%s"), *Truck->GetName()), Label, Tu.Scouted);
#endif
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] severity: %s, %d pounds"), *Label, Tu.Scouted);
	return true;
}

void UDISeveritySubsystem::HostForget(ADITruck* Truck)
{
	if (UDISeverityComponent* C = UDISeverityComponent::Of(Truck)) C->HostForget();
	Book.Forget(KeyOf(Truck));
	Order.Remove(Truck);
	Rev++;
}

void UDISeveritySubsystem::Tick(float DeltaTime)
{
	if (Arrived.Num() > 0)
	{
		TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
		Arrived.Reset();
		for (const TWeakObjectPtr<AActor>& A : Now)
			if (A.IsValid()) FitOut(A.Get());
	}
	UWorld* W = GetWorld();
	if (!W) return;
	if (W->GetNetMode() == NM_Client)
	{
		// (A guest's pages redraw when what the components show changes.)
		uint32 H = 0;
		for (TActorIterator<ADITruck> It(W); It; ++It)
			if (const UDISeverityComponent* C = UDISeverityComponent::Of(*It); C && C->IsJob())
				H = HashCombine(H, HashCombine(GetTypeHash(C->Name()), HashCombine(uint32(C->Reported()) * 7 + uint32(C->ReportOpen()) * 3 + uint32(C->ReportPaid()), GetTypeHash(C->ReportedBy()))));
		if (H != Seen)
		{
			Seen = H;
			Rev++;
		}
		return;
	}
	for (int32 i = Pending.Num() - 1; i >= 0; i--)
		if (!Pending[i].Truck.IsValid() || Deal(Pending[i])) Pending.RemoveAt(i);
	// Once a second: a good report on a job put right is paid; a report locked by moving her redraws.
	PayClock += DeltaTime;
	if (PayClock < 1.f) return;
	PayClock = 0.f;
	uint32 H = 0;
	for (const TWeakObjectPtr<ADITruck>& T : Order)
	{
		ADITruck* Tr = T.Get();
		const UDISeverityComponent* C = UDISeverityComponent::Of(Tr);
		if (!C || !C->IsJob()) continue;
		H = HashCombine(H, uint32(C->ReportOpen()));
		if (!C->ReportPaid() && C->Reported() > 0 && HostClassNow(Tr) == 0) HostPayIfGood(Tr);
	}
	if (H != Seen)
	{
		Seen = H;
		Rev++;
	}
}

void UDISeveritySubsystem::SaveTo(TArray<uint8>& Out) const
{
	FMemoryWriter Ar(Out);
	int32 Version = 1;
	Ar << Version;
	TArray<ADITruck*> List = Jobs();
	int32 N = List.Num();
	Ar << N;
	for (ADITruck* T : List)
	{
		const UDISeverityComponent* C = UDISeverityComponent::Of(T);
		FString Truck = T->GetName(), Name = C->Name(), By = C->ReportedBy();
		double X = C->At.X, Z = C->At.Z;
		int32 Cls = C->At.Cls, Rep = C->Reported();
		bool bPaid = C->ReportPaid();
		Ar << Truck << Name << X << Z << Cls << Rep << By << bPaid;
	}
}

void UDISeveritySubsystem::LoadFrom(const TArray<uint8>& In)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || In.Num() == 0) return;
	FMemoryReader Ar(In);
	int32 Version = 0, N = 0;
	Ar << Version << N;
	if (Version != 1) return;
	for (int32 i = 0; i < N && !Ar.IsError(); i++)
	{
		FString Truck, Name, By;
		double X = 0, Z = 0;
		int32 Cls = 0, Rep = 0;
		bool bPaid = false;
		Ar << Truck << Name << X << Z << Cls << Rep << By << bPaid;
		// Her by name, else the truck nearest where she was found (within 40 m).
		ADITruck* Best = nullptr;
		double BestD = 40.0;
		for (TActorIterator<ADITruck> It(W); It; ++It)
		{
			const DeadIronSim::TruckState* St = It->SimState();
			if (!St || It->IsTrailer()) continue;
			if (It->GetName() == Truck)
			{
				Best = *It;
				break;
			}
			const double D = FMath::Sqrt(FMath::Square(St->Pos.x - X) + FMath::Square(St->Pos.z - Z));
			if (D < BestD)
			{
				BestD = D;
				Best = *It;
			}
		}
		if (!Best) continue;
		FitOut(Best);
		UDISeverityComponent* C = UDISeverityComponent::Of(Best);
		if (!C) continue;
		DeadIronSeverity::Found At;
		At.bSet = true;
		At.X = X;
		At.Z = Z;
		At.Cls = Cls;
		C->HostSetJob(Name, At);
		Order.Remove(Best);
		Order.Add(Best);
		Book.Forget(KeyOf(Best));
		if (Rep > 0)
		{
			// (Put back as it was, even where she has since been moved.)
			DeadIronSim::TruckState Here;
			Here.Pos.x = X;
			Here.Pos.z = Z;
			Book.Report(KeyOf(Best), Here, At, Rep, TCHAR_TO_UTF8(*By), Tu);
			C->HostSetReport(Rep, By);
		}
		if (bPaid) C->HostSetPaid();
	}
	Rev++;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] severity: %d job(s) back from the save"), Order.Num());
}
