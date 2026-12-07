#include "Wreck/DISurveyHands.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DITeardownComponent.h"
#include "Wreck/DIWreckSubsystem.h"

const FName UDISurveyHands::Claim(TEXT("survey"));

UDISurveyHands::UDISurveyHands()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

UDISurveyHands* UDISurveyHands::Of(const AActor* Pawn) { return Pawn ? Pawn->FindComponentByClass<UDISurveyHands>() : nullptr; }

bool UDISurveyHands::Aimed(const APawn* Me, const APlayerController* PC, ADITruck*& OutTruck, FName& OutPart, float& OutDist)
{
	OutTruck = nullptr;
	OutPart = NAME_None;
	OutDist = Reach;
	const UDITruckSubsystem* TS = Me ? UDITruckSubsystem::Get(Me) : nullptr;
	if (!TS || !PC) return false;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	for (ADITruck* T : TS->AllTrucks())
	{
		if (!IsValid(T) || T->GetController() || FVector::Dist(T->GetActorLocation(), Eye) > 1500.f) continue;
		const UDITeardownComponent* Td = T->FindComponentByClass<UDITeardownComponent>();
		if (!Td || Td->Age < WreckAge) continue;
		double D = 0.0;
		const FName P = Td->PartAt(Eye, Dir, OutDist, D);
		const DeadIronWorkshop::Register* R = Td->Reg();
		if (P.IsNone() || !R || !R->Find(DIPartIds::Std(P)) || D >= OutDist) continue;
		OutTruck = T;
		OutPart = P;
		OutDist = float(D);
	}
	return OutTruck != nullptr;
}

FString UDISurveyHands::PartName(const ADITruck* Truck, FName Part)
{
	const UDITeardownComponent* Td = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	const DeadIronWorkshop::Place* P = R ? R->Find(DIPartIds::Std(Part)) : nullptr;
	return FString(TEXT("the ")) + (P && !P->Label.empty() ? FString(UTF8_TO_TCHAR(P->Label.c_str())).ToLower() : Part.ToString());
}

void UDISurveyHands::Survey(ADITruck* Truck, FName Part)
{
	if (Truck && !Part.IsNone()) ServerSurvey(Truck, Part);
}

void UDISurveyHands::ServerSurvey_Implementation(ADITruck* Truck, FName Part)
{
	UDIWreckSubsystem* W = UDIWreckSubsystem::Get(this);
	FString S;
	const bool bTaken = W && W->HostSurvey(Cast<APawn>(GetOwner()), Truck, Part, S);
	ClientSaid(S, bTaken);
}

void UDISurveyHands::ClientSaid_Implementation(const FString& S, bool bTaken)
{
	Said = S;
	if (bTaken) ++TakenCount;
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, 9.f);
}
