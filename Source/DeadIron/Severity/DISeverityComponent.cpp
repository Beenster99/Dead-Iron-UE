#include "Severity/DISeverityComponent.h"

#include "Net/UnrealNetwork.h"
#include "Severity/DISeveritySubsystem.h"
#include "Vehicle/DITruck.h"

UDISeverityComponent::UDISeverityComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.5f;
	SetIsReplicatedByDefault(true);
}

UDISeverityComponent* UDISeverityComponent::Of(const AActor* Truck) { return Truck ? Truck->FindComponentByClass<UDISeverityComponent>() : nullptr; }

void UDISeverityComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDISeverityComponent, bJob);
	DOREPLIFETIME(UDISeverityComponent, JobName);
	DOREPLIFETIME(UDISeverityComponent, Report);
	DOREPLIFETIME(UDISeverityComponent, ReportBy);
	DOREPLIFETIME(UDISeverityComponent, bOpen);
	DOREPLIFETIME(UDISeverityComponent, bPaid);
}

ADITruck* UDISeverityComponent::Truck() const { return Cast<ADITruck>(GetOwner()); }

void UDISeverityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwnerRole() != ROLE_Authority || !bJob) return;
	// Whether a report may still be made: she lies where she was found.
	ADITruck* T = Truck();
	const UDISeveritySubsystem* S = UDISeveritySubsystem::Get(this);
	const DeadIronSim::TruckState* St = T ? T->SimState() : nullptr;
	if (!St || !S) return;
	const bool bNow = DeadIronSeverity::ReportOpen(*St, At, S->Tuning());
	if (bNow != bOpen) bOpen = bNow;
}

void UDISeverityComponent::HostSetJob(const FString& InName, const DeadIronSeverity::Found& InAt)
{
	At = InAt;
	bJob = At.bSet;
	JobName = InName;
	bOpen = true;
	bPaid = false;
	Report = 0;
	ReportBy.Reset();
}

void UDISeverityComponent::HostSetReport(int32 Cls, const FString& By)
{
	Report = uint8(FMath::Clamp(Cls, 0, 4));
	ReportBy = Cls > 0 ? By : FString();
}

void UDISeverityComponent::HostForget()
{
	At = DeadIronSeverity::Found();
	bJob = bOpen = bPaid = false;
	Report = 0;
	JobName.Reset();
	ReportBy.Reset();
}
