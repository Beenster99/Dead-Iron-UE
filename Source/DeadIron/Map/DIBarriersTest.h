// THE WALLS' AND FENCES' HANDS-OFF CHECK (-DIBarriersTest; Docs/Foliage.md "Walls, fences and ruins"). On the
// estate, from where the player starts: the barriers read and drawn; the player walks at a dry-stone dyke and
// at a fence post (both must stop her); a ranger drives at a deer fence (she must go through it: a truck
// pushes a fence over) and at a dyke (she must be stopped). "DI TEST PASS barriers:<step>" or
// "DI TEST FAILED barriers:<step>: why" for each, then the game quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIBarriersTest.generated.h"

class ADIBarriers;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIBarriersTest : public AActor
{
	GENERATED_BODY()

public:
	ADIBarriersTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

private:
	struct FSite
	{
		int32 Piece = INDEX_NONE;
		FVector At = FVector::ZeroVector;     // the piece's middle, on the ground
		FVector Across = FVector::XAxisVector;   // level, at right angles to the line, towards where she starts
		FString What;
	};
	void Pass(const FString& Step, const FString& What);
	void Fail(const FString& Step, const FString& Why);
	void Next(int32 S) { Stage = S, StageAt = Age; }
	bool Ground(const FVector& At, FVector& Out) const;
	bool PickSite(const TCHAR* Word, double Run, FSite& Out, bool bOwnCircles) const;
	double Side(const FSite& S, const FVector& P) const { return FVector::DotProduct(P - S.At, S.Across); }
	bool StartWalk(const FSite& S);
	bool StartDrive(const FSite& S);
	bool Drive(const FSite& S, bool bWantThrough, const FString& Step);

	int32 Stage = 0;
	double Age = 0, StageAt = 0;
	bool bAll = true;
	FVector Home = FVector::ZeroVector;
	FSite Dyke, Post, Fence, DykeCar;
	TWeakObjectPtr<ADITruck> Truck;
	bool bHealed = false;
	double Nearest = 1e9;   // cm: her nearest to the line on the way (the drives)
	double NextSay = 0;
};
