#include "Contracts/DIContractState.h"

#include "Components/SceneComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Contracts/Contracts.h"

ADIContractState::ADIContractState()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(4.f);
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIContractState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIContractState, Purse);
	DOREPLIFETIME(ADIContractState, Reputation);
	DOREPLIFETIME(ADIContractState, TierOpen);
	DOREPLIFETIME(ADIContractState, NextTierAt);
	DOREPLIFETIME(ADIContractState, bFreeTruckUsed);
	DOREPLIFETIME(ADIContractState, bCharging);
	DOREPLIFETIME(ADIContractState, Economy);
	DOREPLIFETIME(ADIContractState, SurveyedKinds);
	DOREPLIFETIME(ADIContractState, Now);
	DOREPLIFETIME(ADIContractState, Contracts);
}

ADIContractState* ADIContractState::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIContractState> It(W); It; ++It) return *It;
	return nullptr;
}

void ADIContractState::OnRep_Contracts()
{
	++Seen;
	if (UDIContractSubsystem* S = UDIContractSubsystem::Get(this)) S->OnChanged.Broadcast();
}

void ADIContractState::MulticastFound_Implementation(const FString& Name)
{
	// (New vehicles plan N0b: the first time the team finds a kind, the book grows in front of them.)
	LastLine = FString::Printf(TEXT("New to the yard: the %s. Its section is in the parts book, its manual on the shelf and its chart on the fault board"), *Name);
	LastLineAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: %s"), *LastLine);
}

void ADIContractState::MulticastPaid_Implementation(const FString& Label, int32 Amount, int32 PurseNow)
{
	const FString Money = UTF8_TO_TCHAR(DeadIronContracts::Pounds(Amount < 0 ? -Amount : Amount).c_str());
	const FString Have = UTF8_TO_TCHAR(DeadIronContracts::Pounds(PurseNow).c_str());
	LastLine = Amount >= 0 ? FString::Printf(TEXT("Paid %s: %s. The purse holds %s"), *Money, *Label, *Have)
						   : FString::Printf(TEXT("Spent %s: %s. The purse holds %s"), *Money, *Label, *Have);
	LastLineAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: %s"), *LastLine);
	if (UDIContractSubsystem* S = UDIContractSubsystem::Get(this)) S->OnPaid.Broadcast(Label, Amount);
}
