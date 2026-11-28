// A truck in trouble as a job (Docs/Severity.md): on every ADITruck that is not a trailer, added by
// UDISeveritySubsystem on every machine. What every machine sees: whether she has been found (made a
// job), what she is called on the board, the scout's report on her (the class, who made it), and
// whether it may still be changed (she lies where she was found). Never her class: that is the host's,
// worked out from her faults and her parts gone (Sim/Severity), for the scouts to find out.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sim/Severity/Severity.h"
#include "DISeverityComponent.generated.h"

class ADITruck;

UCLASS(ClassGroup = (DeadIron))
class UDISeverityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDISeverityComponent();

	static UDISeverityComponent* Of(const AActor* Truck);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	ADITruck* Truck() const;

	// ---- every machine ----
	bool IsJob() const { return bJob; }
	const FString& Name() const { return JobName; }
	int32 Reported() const { return Report; }
	const FString& ReportedBy() const { return ReportBy; }
	bool ReportOpen() const { return bOpen; }
	bool ReportPaid() const { return bPaid; }

	// ---- host (UDISeveritySubsystem) ----
	DeadIronSeverity::Found At;
	void HostSetJob(const FString& InName, const DeadIronSeverity::Found& InAt);
	void HostSetReport(int32 Cls, const FString& By);
	void HostSetPaid() { bPaid = true; }
	void HostForget();

private:
	UPROPERTY(Replicated)
	bool bJob = false;
	UPROPERTY(Replicated)
	FString JobName;
	UPROPERTY(Replicated)
	uint8 Report = 0;
	UPROPERTY(Replicated)
	FString ReportBy;
	UPROPERTY(Replicated)
	bool bOpen = false;
	UPROPERTY(Replicated)
	bool bPaid = false;
};
