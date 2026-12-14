// The hands-off check of the game loop's stage L3, restore or break (Docs/RestoreOrBreak.md), on the host and as a
// co-op friend sees it. For Tools/stores_test.ps1 on the PC.
//
//   -DIStoresTest           one copy, alone: the steps below
//   -DIStoresTest=host      hosts and does the steps; stays until the guest has gone (or two minutes)
//   -DIStoresTest=guest     joined: reads the stores and the wants as a friend would
//
// The steps (host or alone):
//   scarce    a big part of a rare kind the makers haven't got today is refused new, and the book offers to order it in
//   orderin   ordered in, it is paid for and on the van (not laid down now)
//   verdict   a Ranger wreck (the donor) surveyed until the clipboard advises: it says restore, break and sell, and advises one
//   wanted    a second Ranger, sound (the one to fix), has its gearbox out: the parts book says it is wanted by your Ranger
//   break     the donor's gearbox and driver's door stripped and put down in the yard: both in stores, tagged off a wreck
//   sold      a yard wants a Ranger door: the door in stores is sold to it, the purse is paid and the door goes
//   ask       the team asks around for a Ranger engine: it is listening out, and nothing can be bought before it is found
//   save      the stores saved (the "stores" section), the gearbox taken away, read back: the gearbox lies in the yard again
//   fit       the salvaged gearbox fitted to the second Ranger and done up: its history says salvaged, off a wreck
//   drive     the second Ranger started and driven 3 m on the salvaged gearbox
// The guest:
//   seestores  its own machine counts the same gearbox in stores, off a wreck
//   seewants   the host's ask reaches its CB page
//
// Logs "DI TEST PASS stores:<step>" / "DI TEST FAILED stores:<step>: why", then "DI TEST PASS stores" and quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIStoresTest.generated.h"

class ADILoosePart;
class ADITruck;
class UDITeardownComponent;

UCLASS(NotPlaceable, Transient)
class ADIStoresTest : public AActor
{
	GENERATED_BODY()

public:
	ADIStoresTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	enum class EMode : uint8 { Solo, Host, Guest };
	EMode Mode = EMode::Solo;
	int32 Step = 0;
	double StepAge = 0.0, Age = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<ADITruck> Donor, Fixed;
	TWeakObjectPtr<ADILoosePart> Gearbox;
	// The second Ranger's parts over its gearbox, off while it is out (to go back on after), in the order they came off.
	TArray<TPair<FName, TWeakObjectPtr<ADILoosePart>>> Over;
	FString SavedText;
	FVector DriveFrom = FVector::ZeroVector;
	int32 PurseWas = 0;
	bool bSeenStores = false;

	static UDITeardownComponent* Teardown(ADITruck* T);
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void HostSteps();
	void GuestWatch();
	// Where a part is put down in the yard (by the delivery spot, a little to one side each time).
	FTransform YardSpot(int32 N) const;
	// Takes a part off T whatever is over it, those first (kept loose in Over when bKeepOver), the part itself loose.
	ADILoosePart* StripDown(ADITruck* T, FName Part, bool bKeepOver, FString& Why);
	// Does up every bolt of a part on T.
	void DoUp(ADITruck* T, FName Part);
};
