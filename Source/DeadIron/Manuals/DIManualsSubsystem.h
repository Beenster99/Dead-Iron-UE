// The workshop manuals on the shed's shelf (Docs/Manuals.md): one book per vehicle, made outside the game
// (Tools/manual) as page pictures in Data/Manuals/<kind>/ and listed in shelf order in Data/Manuals/shelf.json.
//
// On every machine (nothing here goes over the network): the books on the shelf are shed props tagged
// DIManual (Data/Shed/layout.json); this gives them their vehicles left to right as shelf.json lists them,
// tints each one's cloth, prints the vehicle's name down its spine and hides any spare. Each player's own
// hands (UDIManualHands) light up the book they look at and open it (SDIManualReader) on a left click. A
// book is read on the reader's own screen only, so every player can read at once, the same book or another.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Manuals/Manual.h"
#include "DIManualsSubsystem.generated.h"

class UTextRenderComponent;

UCLASS()
class UDIManualsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIManualsSubsystem* Get(const UObject* WorldContext);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// The tags on the shelf's props (Data/Shed/layout.json).
	static const FName BookTag, ShelfTag;
	// Where the books are: <project>/Data/Manuals.
	static FString Dir();

	// A book standing on the shelf with a vehicle given to it.
	struct FOnShelf
	{
		TWeakObjectPtr<AActor> Actor;
		DeadIronManuals::ShelfBook Book;
	};
	// The books on the shelf, left to right (set up once the shelf's props have arrived).
	const TArray<FOnShelf>& Books() const { return Shelf; }
	// The shelf entry for a book prop (null: not a book with a vehicle).
	const FOnShelf* Find(const AActor* A) const;
	// The way out of the shelf, toward whoever faces it (flat).
	FVector Front() const { return Out; }

	// A book's pages, read once (null when its pages.json won't read: the log says why).
	TSharedPtr<const DeadIronManuals::Book> Open(const FString& Kind);
	// For the fault-finding board: the page of a fault's entry (its Sim/Fix fault id) or of the job for a
	// part or job id, in a kind's book; -1 when the book or the entry isn't there.
	int32 FaultPage(FName Kind, const FString& FaultId);
	int32 JobPage(FName Kind, const FString& PartOrJob);

private:
	TArray<FOnShelf> Shelf;
	FVector Out = FVector::XAxisVector;
	bool bSetUp = false, bTestLooked = false;
	double LookedAt = -1.0;
	TMap<FString, TSharedPtr<const DeadIronManuals::Book>> Read;
	void SetUp();
	void Dress(AActor* A, const DeadIronManuals::ShelfBook& B);
	void GiveHands();
};
