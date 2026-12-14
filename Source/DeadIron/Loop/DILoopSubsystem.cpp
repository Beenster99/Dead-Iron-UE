#include "Loop/DILoopSubsystem.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DISaveGames.h"
#include "Loop/DILoopTest.h"
#include "Loop/DITruckLoop.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruck.h"
#include "Sim/Vehicle/SimJson.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"

namespace DILoopDetail
{
FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return std::string(TCHAR_TO_UTF8(*In)); }
// (1: the first.)
constexpr int32 SaveVersion = 1;
// How long saved histories wait for their trucks to be stood again (s), and how often the lists are looked at.
constexpr float MostWait = 30.f;
constexpr float CheckEvery = 0.5f;

const DeadIronSim::Json& LoopJson()
{
	static DeadIronSim::Json J;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		std::string Err;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Loop/loop.json"));
		if (!DeadIronSim::Json::ParseFile(U8(Path), J, &Err))
		{
			UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] loop: can't read Data/Loop/loop.json (%s): its numbers as built in"), *S(Err));
		}
	}
	return J;
}

bool IsWreck(const ADITruck* T)
{
	const UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	return Td && Td->Age >= UDILoopSubsystem::HistoryTune().WreckAge;
}
} // namespace DILoopDetail

using namespace DILoopDetail;

UDILoopSubsystem* UDILoopSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDILoopSubsystem>() : nullptr;
}

const DeadIronLoop::HistoryTuning& UDILoopSubsystem::HistoryTune()
{
	static DeadIronLoop::HistoryTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		if (const DeadIronSim::Json* H = LoopJson().Get("history")) T.Load(*H);
	}
	return T;
}

const DeadIronLoop::CapabilityTuning& UDILoopSubsystem::CapabilityTune()
{
	static DeadIronLoop::CapabilityTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		if (const DeadIronSim::Json* C = LoopJson().Get("capability")) T.Load(*C);
	}
	return T;
}

std::vector<std::string> UDILoopSubsystem::GoneOf(const ADITruck* Truck)
{
	std::vector<std::string> Out;
	const UDITeardownComponent* Td = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	if (!Td) return Out;
	for (const FName& G : Td->GoneParts()) Out.push_back(DIPartIds::Std(G));
	return Out;
}

bool UDILoopSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDILoopSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDILoopSubsystem, STATGROUP_Tickables); }

void UDILoopSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	UDISaveGames::RegisterSection(TEXT("loop"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDILoopSubsystem* L = Get(W)) L->SaveTo(Bytes);
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDILoopSubsystem* L = Get(W)) L->LoadFrom(Bytes);
		});
}

void UDILoopSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADILoopTest::StartIfAsked(&InWorld);   // (the guest's copy too)
	if (InWorld.GetNetMode() == NM_Client) return;
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<ADITruck> It(&InWorld); It; ++It) Arrived.Add(*It);
}

void UDILoopSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDILoopSubsystem::FitOut(AActor* A)
{
	ADITruck* T = Cast<ADITruck>(A);
	if (!T || T->FindComponentByClass<UDITruckLoop>()) return;
	UDITruckLoop* C = NewObject<UDITruckLoop>(T, TEXT("Loop"));
	T->AddInstanceComponent(C);
	C->RegisterComponent();
}

double UDILoopSubsystem::PlayedHours() const
{
	const UDISaveGames* G = UDISaveGames::Get(this);
	return (G ? G->PlayedNow() : double(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0)) / 3600.0;
}

void UDILoopSubsystem::HostBecame(ADITruck* Truck, DeadIronLoop::EOrigin Origin, const FString& Condition, const FString& Lie)
{
	UDILoopSubsystem* L = Get(Truck);
	if (!Truck || !L) return;
	L->FitOut(Truck);
	UDITruckLoop* C = UDITruckLoop::Of(Truck);
	if (!C || C->GetHistory().IsTeams()) return;
	const UDITeardownComponent* Td = Truck->FindComponentByClass<UDITeardownComponent>();
	C->HostHistory().Became(Origin, U8(Condition), Td ? Td->Age : 0.0, L->PlayedHours(), U8(Lie));
	C->HostPublish();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] loop: %s (a %s) is the team's: %s%s%s"), *Truck->GetName(), *Truck->Kind.ToString(),
		*S(DeadIronLoop::OriginWord(Origin)), Lie.IsEmpty() ? TEXT("") : TEXT(", "), *Lie);
}

void UDILoopSubsystem::HostPartOff(ADITruck* Truck, FName Part, ADILoosePart* Loose)
{
	if (!Truck) return;
	if (UDILoopSubsystem* L = Get(Truck)) L->FitOut(Truck);
	UDITruckLoop* C = UDITruckLoop::Of(Truck);
	if (!C) return;
	const bool bWreck = C->GetHistory().Origin == DeadIronLoop::EOrigin::Wreck || IsWreck(Truck);
	const DeadIronLoop::PartTag Tag = C->HostHistory().TakeOff(U8(Truck->GetName()), DIPartIds::Std(Truck->Kind), DIPartIds::Std(Part), bWreck);
	C->HostPublish();
	if (Loose) Loose->HostSetTag(Tag);
}

void UDILoopSubsystem::HostPartOn(ADITruck* Truck, FName Part, const ADILoosePart* Loose)
{
	if (!Truck || !Loose) return;
	if (UDILoopSubsystem* L = Get(Truck)) L->FitOut(Truck);
	UDITruckLoop* C = UDITruckLoop::Of(Truck);
	if (!C) return;
	DeadIronLoop::PartTag Tag = Loose->Tag();
	// (A part from before L0, or a test's, knows at least its own kind and place.)
	if (Tag.Kind.empty()) Tag.Kind = DIPartIds::Std(Loose->Kind());
	if (Tag.Place.empty()) Tag.Place = DIPartIds::Std(Loose->Part());
	C->HostHistory().Fit(U8(Truck->GetName()), DIPartIds::Std(Truck->Kind), DIPartIds::Std(Part), Tag);
	C->HostPublish();
}

FString UDILoopSubsystem::SignatureOf(const ADITruck* Truck) const
{
	FString Sig;
	if (const UDIVehicleUpgradeSubsystem* U = UDIVehicleUpgradeSubsystem::Get(this))
		Sig = S(DeadIronVehicleUpgrades::Signature(U->FittedOn(Truck)));
	if (const UDITeardownComponent* Td = Truck->FindComponentByClass<UDITeardownComponent>())
	{
		Sig += TEXT("|");
		for (const FName& G : Td->GoneParts()) Sig += G.ToString().ToLower() + TEXT(",");
		Sig += TEXT("|") + Td->EngineOn().ToString();
	}
	return Sig;
}

bool UDILoopSubsystem::Work(const ADITruck* Truck, DeadIronLoop::Capabilities& Out) const
{
	UDIVehicleUpgradeSubsystem* U = UDIVehicleUpgradeSubsystem::Get(this);
	const UDITeardownComponent* Td = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	if (!U || !Td || !Td->Reg()) return false;
	const DeadIronVehicleUpgrades::Fitted F = U->FittedOn(Truck);
	DeadIronSim::Json J;
	if (!U->TuningFor(Truck, F, Td->EngineOn(), J)) return false;
	DeadIronLoop::CapabilityInputs In;
	In.Kind = DIPartIds::Std(Truck->Kind);
	In.Tuned = &J;
	In.Gone = GoneOf(Truck);
	In.Upgrades = &UDIVehicleUpgradeSubsystem::Upgrades();
	In.On = F;
	// Her own crane (the Drover's), while its part is on her.
	if (const FDIUpgradeRig* R = Truck->OwnCraneRig(); R && !Td->IsGone(R->Part))
	{
		In.OwnCraneKg = R->OwnMaxKg;
		In.OwnCraneReach = R->OwnReach[1];
	}
	Out = DeadIronLoop::CapabilitiesOf(CapabilityTune(), In);
	return true;
}

void UDILoopSubsystem::HostRecheck(ADITruck* Truck)
{
	UDITruckLoop* C = UDITruckLoop::Of(Truck);
	const UDITeardownComponent* Td = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	DeadIronLoop::Capabilities Caps;
	if (!C || !Td || !Td->HasStarted() || !Work(Truck, Caps)) return;
	C->HostSetCapabilities(Caps);
	Signatures.Add(Truck, SignatureOf(Truck));
}

void UDILoopSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	if (Arrived.Num() > 0)
	{
		TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
		Arrived.Reset();
		for (const TWeakObjectPtr<AActor>& A : Now)
			if (A.IsValid()) FitOut(A.Get());
	}
	// Saved histories onto their trucks, once the trucks section has stood them again under their names.
	if (PendingHistories.Num() > 0)
	{
		PendingWaited += DeltaTime;
		for (TActorIterator<ADITruck> It(W); It; ++It)
		{
			const FString* Text = PendingHistories.Find(It->GetName());
			UDITruckLoop* C = Text ? UDITruckLoop::Of(*It) : nullptr;
			if (!C) continue;
			C->HostLoad(*Text);
			PendingHistories.Remove(It->GetName());
		}
		if (PendingWaited > MostWait && PendingHistories.Num() > 0)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] loop: %d saved histories found no truck of their name: dropped"), PendingHistories.Num());
			PendingHistories.Reset();
		}
	}
	Every += DeltaTime;
	if (Every < CheckEvery) return;
	Every = 0.f;
	for (TActorIterator<ADITruck> It(W); It; ++It)
	{
		ADITruck* T = *It;
		UDITruckLoop* C = UDITruckLoop::Of(T);
		const UDITeardownComponent* Td = T->FindComponentByClass<UDITeardownComponent>();
		if (!C || !Td || !Td->HasStarted()) continue;
		// The team's with no origin yet (a level's start truck, a save from before L0, or one waiting for its
		// saved history, which replaces this when it comes): the start's, or a wreck.
		if (T->ActorHasTag(ADITruck::OwnedTag) && !C->GetHistory().IsTeams() && PendingHistories.Num() == 0)
			HostBecame(T, IsWreck(T) ? DeadIronLoop::EOrigin::Wreck : DeadIronLoop::EOrigin::Start, IsWreck(T) ? TEXT("wreck") : TEXT(""));
		const FString* Had = Signatures.Find(T);
		if (!Had || *Had != SignatureOf(T)) HostRecheck(T);
	}
	for (auto It = Signatures.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
}

void UDILoopSubsystem::SaveTo(TArray<uint8>& Out) const
{
	UWorld* W = GetWorld();
	if (!W) return;
	TArray<TPair<FString, FString>> List;
	for (TActorIterator<ADITruck> It(W); It; ++It)
	{
		if (!It->ActorHasTag(ADITruck::OwnedTag)) continue;
		// (One still waiting for its saved history saves that history.)
		if (const FString* Pend = PendingHistories.Find(It->GetName()))
		{
			List.Add({It->GetName(), *Pend});
			continue;
		}
		if (const UDITruckLoop* C = UDITruckLoop::Of(*It)) List.Add({It->GetName(), C->HostSaveText()});
	}
	FMemoryWriter Ar(Out);
	int32 Version = SaveVersion, N = List.Num();
	Ar << Version << N;
	for (TPair<FString, FString>& P : List) Ar << P.Key << P.Value;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: %d truck histories saved"), N);
}

void UDILoopSubsystem::LoadFrom(const TArray<uint8>& In)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || In.Num() == 0) return;
	FMemoryReader Ar(In);
	int32 Version = 0, N = 0;
	Ar << Version << N;
	if (Version != SaveVersion || N < 0 || N > 256)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: the loop section is version %d (this build reads %d): trucks keep no history"), Version, SaveVersion);
		return;
	}
	PendingHistories.Reset();
	PendingWaited = 0.f;
	for (int32 I = 0; I < N && !Ar.IsError(); ++I)
	{
		FString Name, Text;
		Ar << Name << Text;
		if (!Ar.IsError()) PendingHistories.Add(Name, Text);
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: %d truck histories to put back"), PendingHistories.Num());
}
