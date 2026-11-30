// The notes pinned to a noticeboard in the world (Docs/Contracts.md "The pinned notes"): a sheet of
// paper for each contract on offer or taken, written with its title, pay, place and clocks, a message
// slip for work that came over the CB or was come upon, and a red TAKEN across the ones the team has on.
// Nothing else hangs on the cork. One of these stands on each board, on every machine: it is not sent,
// it draws what ADIContractState says, laid out by Sim/Contracts/Pinboard.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Contracts/Pinboard.h"
#include "DIContractPinboard.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTextRenderComponent;

USTRUCT()
struct FDIPinnedNote
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Paper;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Pin;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Title;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Body;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Stamp;
	int32 Id = 0;
};

UCLASS(NotPlaceable)
class ADIContractPinboard : public AActor
{
	GENERATED_BODY()

public:
	ADIContractPinboard();
	virtual void Tick(float DeltaSeconds) override;

	// Stands this on a board (an actor tagged DINoticeboard). False if the board has no mesh to read.
	bool Hang(AActor* Board);
	AActor* Board() const { return On.Get(); }
	// The one on this board, if any.
	static ADIContractPinboard* Of(const AActor* Board);

	// What hangs now (for the hands-off check): how many notes, and whether one for this contract is up
	// with its title written on it.
	int32 Pinned() const { return Up; }
	bool Shows(int32 ContractId, const FString& TitleWord) const;
	bool ShowsTaken(int32 ContractId) const;

private:
	TWeakObjectPtr<AActor> On;
	// The cork's bottom left corner as you face it, and its right, up and outward (unit vectors).
	FVector Corner = FVector::ZeroVector, Right = FVector::RightVector, Upward = FVector::UpVector, Outward = FVector::ForwardVector;
	DeadIronContracts::Pinboard Layout;
	UPROPERTY() TArray<FDIPinnedNote> Notes;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SheetLook;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SlipLook;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PinLook;
	int32 DrawnFrom = -1, Up = 0;
	double DrawnAt = -1e9;

	void Make();
	void Draw();
};
